#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import re
import subprocess
import tempfile
import sys
from collections import Counter, defaultdict
from pathlib import Path
sys.dont_write_bytecode = True
from verify_disa_semantics import verify


REMOVED_MARKER = ("__disa_converter_" + "ast_v1__").encode()


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def snapshot(root: Path, files: list[Path]) -> list[tuple[str, int, int, str]]:
    result = []
    for path in sorted(files, key=lambda item: item.relative_to(root).as_posix()):
        stat = path.stat()
        result.append((path.relative_to(root).as_posix(), stat.st_size, stat.st_mtime_ns, sha256(path)))
    return result


def snapshot_digest(items: list[tuple[str, int, int, str]]) -> str:
    encoded = json.dumps(items, ensure_ascii=False, separators=(",", ":")).encode()
    return hashlib.sha256(encoded).hexdigest()


def convert(cli: Path, source: Path, output: Path, expected_metrics: dict[str, int] | None = None) -> dict:
    output.parent.mkdir(parents=True, exist_ok=True)
    completed = subprocess.run(
        [str(cli), "convert", "--input", str(source), "--format", "auto", "--output", str(output)],
        capture_output=True,
        text=True,
        encoding="utf-8",
        check=False,
    )
    output.with_name(output.name + ".stdout.json").write_text(completed.stdout, encoding="utf-8")
    output.with_name(output.name + ".stderr.txt").write_text(completed.stderr, encoding="utf-8")
    if completed.returncode != 0:
        raise AssertionError(f"{source}: exit {completed.returncode}: {completed.stderr.strip()}")
    document = json.loads(completed.stdout)
    metrics = document.get("metrics", {})
    if document.get("schemaVersion") != "2.0" or document.get("ok") is not True or document.get("exitCode") != 0:
        raise AssertionError(f"{source}: stdout contract mismatch")
    if "native" + "Complete" in metrics or len(document.get("outputFiles", [])) != 1:
        raise AssertionError(f"{source}: output contract mismatch")
    if expected_metrics and any(metrics.get(key) != value for key, value in expected_metrics.items()):
        raise AssertionError(f"{source}: metrics mismatch: {metrics}")
    if not output.is_file() or output.stat().st_size == 0 or REMOVED_MARKER in output.read_bytes():
        raise AssertionError(f"{source}: output missing, empty, or contains removed AST data")
    verify(output, [source])
    return document


def read_tree(path: Path) -> list:
    # 只用于验证已生成的 S 表达式；避免依靠非空文件判定转换成功。
    stack: list[list] = [[]]
    for match in re.finditer(r'\s+|"(?:\\.|[^"\\])*"|[()]|[^\s()"]+', path.read_text(encoding="utf-8")):
        token = match.group()
        if token.isspace():
            continue
        if token == "(":
            node: list = []
            stack[-1].append(node)
            stack.append(node)
        elif token == ")":
            if len(stack) == 1:
                raise AssertionError(f"unbalanced output: {path}")
            stack.pop()
        else:
            stack[-1].append(json.loads(token) if token.startswith('"') else token)
    if len(stack) != 1 or len(stack[0]) != 1 or not isinstance(stack[0][0], list):
        raise AssertionError(f"invalid output root: {path}")
    return stack[0][0]


def children(node: list, key: str) -> list[list]:
    return [part for part in node if isinstance(part, list) and part and part[0] == key]


def geometry_signature(tree: list) -> dict:
    def fields(node: list, keys: tuple[str, ...]) -> list:
        return [children(node, key) for key in keys]

    if tree[0] == "footprint":
        return {"name": tree[1], "pads": [p[2:3] + fields(p, ("padstack_name", "at")) for p in children(tree, "pad")],
                "stacks": [fields(s, ("name", "type", "design_layer", "mask_layer", "drill"))
                           for s in children(tree, "gpadstack")]}
    if tree[0] != "gsch_symbol_lib":
        raise AssertionError("unexpected generated format")
    return {"symbols": [symbol[1] for symbol in children(tree, "symbol")],
            "pins": [fields(pin, ("at", "length")) +
                     [children(pin, "name")[0][1:2], children(pin, "number")[0][1:2]]
                     for symbol in children(tree, "symbol") for unit in children(symbol, "symbol")
                     for pin in children(unit, "pin")]}


def verify_recursive(cli: Path, root: Path, baseline: Path | None) -> None:
    files = sorted(p for p in root.rglob("*") if p.is_file() and p.suffix.lower() in (".dsym", ".dfoo"))
    if not files:
        raise AssertionError("recursive corpus is empty")
    before = snapshot(root, files)
    output_root = Path(tempfile.mkdtemp(prefix="disa-video-verified-"))
    records, batches = [], []
    groups: dict[tuple[Path, str], list[Path]] = defaultdict(list)
    try:
        for source in files:
            relative = source.relative_to(root)
            suffix = ".gsym" if source.suffix.lower() == ".dsym" else ".gftp"
            output = output_root / "single" / (str(relative) + suffix)
            item = {"source": relative.as_posix(), "output": str(output), "ok": False}
            try:
                doc = convert(cli, source, output)
                tree = read_tree(output)
                item.update(ok=True, metrics=doc["metrics"], sha256=sha256(output),
                            warnings=dict(Counter(d["code"] for d in doc["diagnostics"])))
                if baseline:
                    old = baseline / re.sub(r"(?i)(\.xml)?\.(dsym|dfoo)$", suffix, str(relative))
                    item["historicalGeometryEqual"] = geometry_signature(tree) == geometry_signature(read_tree(old))
                    previous = json.loads(old.with_name(old.name + ".stdout.json").read_text(encoding="utf-8-sig"))["metrics"]
                    item["historicalMetrics"] = previous
                    item["historicalCountsEqual"] = all(doc["metrics"][key] == previous[key]
                        for key in ("symbolCount", "footprintCount", "padCount"))
                    if not item["historicalCountsEqual"]:
                        raise AssertionError("historical symbol/footprint/pin/pad counts changed")
                    if not item["historicalGeometryEqual"]:
                        raise AssertionError("historical pin/pad geometry changed")
            except (AssertionError, ValueError, OSError) as error:
                item.update(ok=False, error=str(error))
            records.append(item)
            groups[source.parent, source.suffix.lower()].append(source)
        for (directory, extension), sources in sorted(groups.items()):
            relative = directory.relative_to(root)
            target = output_root / "batch" / relative / extension[1:]
            target.mkdir(parents=True)
            family = "disa-xml-dsym" if extension == ".dsym" else "disa-xml-dfoo"
            completed = subprocess.run([str(cli), "convert", "--input", str(directory), "--input-format", family,
                                        "--output", str(target)], capture_output=True, text=True, encoding="utf-8")
            (target / "stdout.json").write_text(completed.stdout, encoding="utf-8")
            (target / "stderr.txt").write_text(completed.stderr, encoding="utf-8")
            doc = json.loads(completed.stdout)
            outputs = list(target.glob("*.gsym" if extension == ".dsym" else "*.gftp"))
            expected = 1 if extension == ".dsym" else len(sources)
            metric = "symbolCount" if extension == ".dsym" else "footprintCount"
            ok = (completed.returncode == 0 and doc.get("ok") is True and doc.get("schemaVersion") == "2.0" and
                  doc.get("exitCode") == 0 and len(outputs) == expected and len(doc["outputFiles"]) == expected and
                  doc["metrics"][metric] == len(sources) and all(p.stat().st_size > 0 for p in outputs))
            for path in outputs:
                read_tree(path)
                if extension == ".dsym":
                    verify(path, sorted(sources, key=lambda p: p.name))
                else:
                    matched = [s for s in sources if re.sub(r"(?i)(\.xml)?\.dfoo$", ".gftp", s.name) == path.name]
                    verify(path, matched)
            batches.append({"directory": relative.as_posix(), "family": family, "files": len(sources), "ok": ok})
    finally:
        after = snapshot(root, [p for p in root.rglob("*") if p.is_file() and p.suffix.lower() in (".dsym", ".dfoo")])
        summary = {"cli": str(cli), "cliSha256": sha256(cli), "sourceRoot": str(root), "outputRoot": str(output_root),
                   "total": len(files), "success": sum(r["ok"] for r in records), "sourceUnchanged": before == after,
                   "batches": batches, "baseline": str(baseline) if baseline else None}
        for name, content in (("summary.json", summary), ("results.json", records), ("source-manifest.json", before)):
            (output_root / name).write_text(json.dumps(content, ensure_ascii=False, indent=2), encoding="utf-8")
        print(json.dumps(summary, ensure_ascii=False), flush=True)
    if before != after or len(records) != len(files) or not all(r["ok"] for r in records) or not all(b["ok"] for b in batches):
        raise AssertionError(f"recursive corpus failed; inspect {output_root / 'results.json'}")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--repo", type=Path, required=True)
    parser.add_argument("--dsym-root", type=Path, required=True)
    parser.add_argument("--protected-gsym-root", type=Path, required=True)
    parser.add_argument("--dfoo", type=Path, required=True)
    parser.add_argument("--corpus-root", type=Path, help="递归验收 DSYM/DFOO 并在临时目录保留结果")
    parser.add_argument("--baseline-root", type=Path, help="历史逐文件 GSYM/GFTP 输出目录，用于关键几何比较")
    args = parser.parse_args()

    cli = args.cli.resolve()
    repo = args.repo.resolve()
    dsym_root = args.dsym_root.resolve()
    protected_root = args.protected_gsym_root.resolve()
    dfoo = args.dfoo.resolve()
    protected_existed = protected_root.exists()
    sys_path = repo / "sys.dsym"
    sys_before = sha256(sys_path) if sys_path.is_file() else None
    sys_status_before = subprocess.run(["git", "status", "--short", "--", "sys.dsym"], cwd=repo,
        capture_output=True, text=True, check=True).stdout
    if not cli.is_file() or not dsym_root.is_dir() or not dfoo.is_file():
        raise SystemExit("CLI or corpus path is missing")
    if protected_existed and not protected_root.is_dir():
        raise SystemExit("protected GSYM root exists but is not a directory")

    dsym_files = [path for path in dsym_root.rglob("*.xml.dsym") if path.is_file()]
    if len(dsym_files) != 14:
        raise SystemExit(f"expected 14 DSYM files, found {len(dsym_files)}")
    dsym_before = snapshot(dsym_root, dsym_files)
    dfoo_before = snapshot(dfoo.parent, [dfoo])
    protected_before = (snapshot(protected_root, [path for path in protected_root.rglob("*") if path.is_file()])
                        if protected_existed else [])

    failure: BaseException | None = None
    try:
        with tempfile.TemporaryDirectory(prefix="disa-forward-corpus-") as directory:
            output_root = Path(directory)
            ordered = sorted(dsym_files, key=lambda path: path.relative_to(dsym_root).as_posix())
            convert(cli, repo / "cpp/tests/fixtures/standard-symbol.dsym", output_root / "standard.gsym")
            convert(cli, repo / "cpp/tests/fixtures/standard-smd.dfoo", output_root / "standard.gftp",
                    {"footprintCount": 1, "padCount": 1, "graphicCount": 1})
            for index, source in enumerate(ordered):
                convert(cli, source, output_root / f"{index:02d}.gsym")
            convert(cli, dfoo, output_root / "BUSPCI.gftp",
                    {"footprintCount": 1, "padCount": 120, "graphicCount": 10})
        if args.corpus_root:
            verify_recursive(cli, args.corpus_root.resolve(), args.baseline_root.resolve() if args.baseline_root else None)
    except BaseException as error:
        failure = error
    finally:
        dsym_after = snapshot(dsym_root, [path for path in dsym_root.rglob("*.xml.dsym") if path.is_file()])
        if dsym_after != dsym_before:
            failure = AssertionError("DSYM input snapshot changed")
        if snapshot(dfoo.parent, [dfoo]) != dfoo_before:
            failure = AssertionError("DFOO input snapshot changed")
        if protected_existed:
            protected_after = snapshot(protected_root, [path for path in protected_root.rglob("*") if path.is_file()])
            if protected_after != protected_before:
                failure = AssertionError("protected GSYM snapshot changed")
        elif protected_root.exists():
            failure = AssertionError("protected GSYM root was created")
    if failure:
        raise failure

    status = subprocess.run(
        ["git", "status", "--short", "--", "sys.dsym"], cwd=repo,
        capture_output=True, text=True, encoding="utf-8", check=True,
    ).stdout.splitlines()
    if status != sys_status_before.splitlines() or (sha256(sys_path) if sys_path.is_file() else None) != sys_before:
        raise AssertionError(f"unexpected sys.dsym status: {status}")

    protected_state = f"present:{snapshot_digest(protected_before)}" if protected_existed else "absent"
    print(f"standardConverted=2 historicalConverted=14+BUSPCI dsymSnapshot={snapshot_digest(dsym_before)} "
          f"protectedSnapshot={protected_state} sys.dsym=unchanged")


if __name__ == "__main__":
    main()
