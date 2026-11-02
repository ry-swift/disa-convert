"""只读清点全部样本；原生参考仅验完整性与语法，不代表编辑器验收或生产支持。"""
from __future__ import annotations

import argparse
from collections import Counter
import gzip
import hashlib
import io
import json
import os
from pathlib import Path
import stat
import sys
import tempfile
import zlib

sys.dont_write_bytecode = True
from verify_disa_semantics import read_tree

MAX_FILES = 10000
MAX_FILE_BYTES = 32 * 1024 * 1024
MAX_EXPANDED_BYTES = 64 * 1024 * 1024
MAX_TOTAL_BYTES = 512 * 1024 * 1024
ROOTS = {"footprint", "gpadstack", "gshapesymbol"}
FORMATS = {".gftp": "footprint", ".gpad": "gpadstack", ".gfsm": "gshapesymbol"}


def read_bounded(stream, limit, budget):
    if budget[0] < 0:
        raise ValueError("总读取字节预算已耗尽")
    data = bytearray()
    while True:
        chunk = stream.read(min(65536, limit - len(data) + 1, budget[0] + 1))
        if not chunk:
            return bytes(data)
        budget[0] -= len(chunk)
        if len(data) + len(chunk) > limit or budget[0] < 0:
            raise ValueError("读取或解压字节预算超限")
        data.extend(chunk)


def inventory(source):
    def fail(error):
        raise error

    result = []
    for directory, directories, files in os.walk(source, followlinks=False, onerror=fail):
        links = [name for name in directories if (Path(directory) / name).is_symlink()]
        directories[:] = [name for name in directories if name not in links]
        result.extend(Path(directory) / name for name in files + links)
        if len(result) > MAX_FILES:
            raise ValueError("源文件数量预算超限")
    return sorted(result)


def native_check(row, raw, temporary, budget):
    row["checks"]["syntax"] = "not_run"
    if row["encoding"] == "gzip":
        row["checks"]["gzipCrc"] = "failed"
        with gzip.GzipFile(fileobj=io.BytesIO(raw)) as stream:
            raw = read_bounded(stream, MAX_EXPANDED_BYTES, budget)
        row["checks"]["gzipCrc"] = "passed"
    row["expandedBytes"] = len(raw)
    row["expandedSha256"] = hashlib.sha256(raw).hexdigest()
    # 容器只供审计识别多根文本，复用现有严格字符串与括号校验。
    temporary.write_bytes(b"(audit_container\n" + raw + b"\n)")
    row["checks"]["syntax"] = "failed"
    nodes = read_tree(temporary)[1:]
    if not nodes or any(not isinstance(n, list) or not n or not isinstance(n[0], str) for n in nodes):
        raise ValueError("原生参考必须由非空 S-expression 根组成")
    row["roots"] = dict(Counter(node[0] for node in nodes))
    row["checks"]["syntax"] = "passed"
    expected = FORMATS.get(Path(row["source"]).suffix.lower())
    known = set(row["roots"]) <= ROOTS and (expected is None or expected in row["roots"])
    row["checks"]["nativeRoots"] = "passed" if known else "unverified"
    row["checkResult"] = "passed" if known else "unverified"
    if known:
        row["classification"] = "native_reference"
        if row["format"] == "unknown":
            row["format"] = "extensionless_native" if not Path(row["source"]).suffix else "native_unknown_suffix"


def run(source, output):
    if source.is_symlink() or not source.is_dir():
        raise ValueError("源目录必须是真实目录")
    source, output = source.resolve(), output.absolute()
    if output.exists() or output.is_symlink():
        raise ValueError("结果目录必须尚不存在")
    output = output.resolve()
    if output.is_relative_to(source) or source.is_relative_to(output):
        raise ValueError("结果目录必须与源目录隔离")
    paths = inventory(source)
    output.mkdir(parents=True, exist_ok=False)
    rows, budget = [], [MAX_TOTAL_BYTES]
    with tempfile.TemporaryDirectory(prefix="disa-native-audit-") as scratch:
        for path in paths:
            row = {"source": path.relative_to(source).as_posix(), "bytes": path.lstat().st_size,
                   "sha256": None, "classification": "unrecognized_reference", "format": "unknown",
                   "encoding": "unknown", "checks": {"read": "not_run"}, "checkResult": "unverified"}
            rows.append(row)
            if path.suffix.lower() == ".zip":
                row.update(classification="excluded_archive", format="zip", checkResult="excluded")
                continue
            if path.is_symlink() or not stat.S_ISREG(path.lstat().st_mode):
                row.update(classification="rejected_special_file", checkResult="failed")
                row["error"] = "拒绝读取符号链接或特殊文件"
                continue
            suffix = path.suffix.lower()
            if suffix in (".dsym", ".dfoo"):
                row.update(classification="xml_input", format=suffix[1:])
            elif suffix in FORMATS:
                row.update(classification="native_reference", format=suffix[1:])
            elif path.name == ".DS_Store" or path.name.startswith("._"):
                row.update(classification="system_metadata", format="system")
            elif path.name == "convert_log.txt":
                row.update(classification="conversion_log", format="txt")
            try:
                row["checks"]["read"] = "failed"
                with path.open("rb") as stream:
                    raw = read_bounded(stream, MAX_FILE_BYTES, budget)
                row.update(sha256=hashlib.sha256(raw).hexdigest(), bytes=len(raw))
                row["checks"]["read"] = "passed"
                row["encoding"] = "gzip" if raw.startswith(b"\x1f\x8b") else "plain"
                if row["classification"] == "xml_input":
                    row.update(checkResult="delegated", delegate="convert-disa-corpus.py")
                elif row["classification"] in ("system_metadata", "conversion_log"):
                    row["checkResult"] = "inventory_only"
                elif suffix in FORMATS or row["encoding"] == "gzip" or raw.lstrip().startswith(b"("):
                    native_check(row, raw, Path(scratch) / "native.sexpr", budget)
                else:
                    row["checks"]["nativeRoots"] = "unverified"
            except (OSError, ValueError, EOFError, zlib.error) as error:
                row.update(checkResult="failed", error=str(error))
    native = [row for row in rows if row["classification"] == "native_reference"]
    summary = {"sourceRoot": str(source), "files": len(rows),
               "byClassification": dict(Counter(row["classification"] for row in rows)),
               "byFormat": dict(Counter(row["format"] for row in rows)),
               "byEncoding": dict(Counter(row["encoding"] for row in rows)),
               "byResult": dict(Counter(row["checkResult"] for row in rows)),
               "xmlDelegated": sum(row["classification"] == "xml_input" for row in rows),
               "nativeReferences": len(native),
               "nativePassed": sum(row["checkResult"] == "passed" for row in native),
               "nativeFailed": sum(row["checkResult"] == "failed" for row in native),
               "nativeUnverified": sum(row["checkResult"] == "unverified" for row in native),
               "readBytes": MAX_TOTAL_BYTES - budget[0], "editorVerified": False,
               "scope": "完整性与原生参考语法；ZIP 排除；XML 转换结果由 convert-disa-corpus.py 单独提供"}
    with (output / "manifest.jsonl").open("w", encoding="utf-8") as stream:
        for row in rows:
            stream.write(json.dumps(row, ensure_ascii=False) + "\n")
    (output / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        summary = run(args.source, args.output)
    except (OSError, ValueError) as error:
        parser.exit(1, f"审计失败：{error}\n")
    print(json.dumps(summary, ensure_ascii=False))
    return int(bool(summary["byResult"].get("failed") or summary["byResult"].get("unverified")))


if __name__ == "__main__":
    sys.exit(main())
