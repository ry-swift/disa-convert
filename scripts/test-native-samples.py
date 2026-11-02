"""原生参考审计的压缩、归档、分类与只读边界回归。"""
from __future__ import annotations

import gzip
import hashlib
import importlib.util
import json
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location("native_audit", Path(__file__).with_name("audit-native-samples.py"))
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)


def rejected(action):
    try:
        action()
    except (OSError, ValueError):
        return
    raise AssertionError("应拒绝不安全请求")


def main():
    with tempfile.TemporaryDirectory(prefix="disa-native-contract-") as temporary:
        work = Path(temporary)
        source = work / "source"
        source.mkdir()
        content = b'(footprint "ok" (version 1))'
        fixtures = {"plain.gftp": content, "plain.gpad": b"(gpadstack)",
                    "plain.gfsm": b"(gshapesymbol)", "extensionless": content,
                    "gzip.gftp": gzip.compress(content[:12]) + gzip.compress(content[12:]),
                    "multiple.gftp": gzip.compress(content) + gzip.compress(b"(gpadstack)\n(gshapesymbol)"),
                    "unknown.gzip": gzip.compress(b"(unknown)"),
                    "truncated.gftp": gzip.compress(content)[:-4],
                    "bad.gfsm": b'(gshapesymbol "unterminated)',
                    "unknown.gpad": b"(unknown)", ".DS_Store": b"metadata",
                    "convert_log.txt": b"log", "symbol.dsym": b"<root/>",
                    "footprint.dfoo": b"<root/>", "opaque": b"\x00\xff", "excluded.ZIP": b"not a zip"}
        corrupted = bytearray(gzip.compress(content))
        corrupted[-8] ^= 1
        fixtures["crc.gftp"] = bytes(corrupted)
        for name, data in fixtures.items():
            (source / name).write_bytes(data)
        (source / "linked.gftp").symlink_to(work / "outside")
        (work / "outside").write_bytes(b"secret")
        before = {p.relative_to(source).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
                  for p in source.rglob("*") if p.is_file() and not p.is_symlink()}
        output = work / "result"
        original_open = Path.open

        def no_archive_reads(path, *args, **kwargs):
            assert path.suffix.lower() != ".zip", "ZIP 不得打开读取"
            return original_open(path, *args, **kwargs)

        with patch.object(Path, "open", no_archive_reads):
            summary = audit.run(source, output)
        rows = {row["source"]: row for row in map(json.loads, (output / "manifest.jsonl").read_text().splitlines())}
        assert summary["files"] == len(before) + 1 == len(rows)
        assert summary["xmlDelegated"] == 2 and summary["editorVerified"] is False
        assert summary["nativeFailed"] == 3 and summary["nativeUnverified"] == 1
        assert summary["byClassification"]["excluded_archive"] == 1
        assert rows["excluded.ZIP"]["checks"]["read"] == "not_run"
        assert rows["excluded.ZIP"]["sha256"] is None
        assert rows["excluded.ZIP"]["checkResult"] == "excluded"
        for name in ("plain.gftp", "plain.gpad", "plain.gfsm", "extensionless", "gzip.gftp"):
            assert rows[name]["checkResult"] == "passed", rows[name]
        assert rows["gzip.gftp"]["checks"]["gzipCrc"] == "passed"
        assert rows["gzip.gftp"]["expandedSha256"] == rows["plain.gftp"]["sha256"]
        assert rows["multiple.gftp"]["roots"] == {"footprint": 1, "gpadstack": 1, "gshapesymbol": 1}
        assert rows["multiple.gftp"]["checkResult"] == "passed"
        assert rows["unknown.gzip"]["classification"] == "unrecognized_reference"
        assert rows["unknown.gzip"]["encoding"] == "gzip" and rows["unknown.gzip"]["checkResult"] == "unverified"
        for name in ("truncated.gftp", "crc.gftp"):
            assert rows[name]["checks"]["gzipCrc"] == "failed"
            assert rows[name]["checks"]["syntax"] == "not_run"
        assert rows["bad.gfsm"]["classification"] == "native_reference"
        assert rows["bad.gfsm"]["checks"]["syntax"] == "failed"
        assert rows["unknown.gpad"]["checks"]["nativeRoots"] == "unverified"
        assert rows["linked.gftp"]["sha256"] is None
        after = {p.relative_to(source).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
                 for p in source.rglob("*") if p.is_file() and not p.is_symlink()}
        assert before == after
        rejected(lambda: audit.run(source, output))
        rejected(lambda: audit.run(source, source / "out"))
        rejected(lambda: audit.run(source, work))
        (work / "source-link").symlink_to(source, target_is_directory=True)
        rejected(lambda: audit.run(work / "source-link", work / "other"))
        for constant, limit in (("MAX_FILE_BYTES", 4), ("MAX_TOTAL_BYTES", 4), ("MAX_EXPANDED_BYTES", 4)):
            with patch.object(audit, constant, limit):
                limited_output = work / constant
                limited = audit.run(source, limited_output)
                assert limited["byResult"]["failed"] > 0
                limited_rows = list(map(json.loads, (limited_output / "manifest.jsonl").read_text().splitlines()))
                if constant == "MAX_TOTAL_BYTES":
                    assert all(row["sha256"] is None for row in limited_rows)
        with patch.object(audit, "MAX_FILES", 1):
            rejected(lambda: audit.run(source, work / "many-files"))
        print("native sample audit passed: 分类、语法、gzip CRC/截断、ZIP排除与预算边界")


if __name__ == "__main__":
    main()
