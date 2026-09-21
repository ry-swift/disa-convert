#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import tempfile
from pathlib import Path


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


def convert(cli: Path, source: Path, output: Path, expected_metrics: dict[str, int] | None = None,
            blocking_code: str | None = None) -> None:
    if blocking_code:
        output.write_bytes(b"KEEP-EXISTING-ARTIFACT")
    completed = subprocess.run(
        [str(cli), "convert", "--input", str(source), "--format", "auto", "--output", str(output)],
        capture_output=True,
        text=True,
        encoding="utf-8",
        check=False,
    )
    if blocking_code:
        document = json.loads(completed.stdout)
        if (completed.returncode != 1 or document.get("ok") is not False or
                document.get("schemaVersion") != "2.0" or document.get("outputFiles") or
                not any(d.get("code") == blocking_code and d.get("severity") == "blocking"
                        for d in document.get("diagnostics", []))):
            raise AssertionError(f"{source}: expected explicit standard-semantic rejection")
        if blocking_code == "TARGET_SEMANTICS_UNCONFIRMED" and not any(
                ".Depth[" in d.get("message", "") or ".Purpose[" in d.get("message", "")
                for d in document.get("diagnostics", [])):
            raise AssertionError(f"{source}: expected audited depth/purpose gap")
        if output.read_bytes() != b"KEEP-EXISTING-ARTIFACT":
            raise AssertionError(f"{source}: failure overwrote an existing artifact")
        # 第二次调用同时覆盖“不得创建新文件”。
        output.unlink()
        again = subprocess.run([str(cli), "convert", "--input", str(source), "--output", str(output)],
                               capture_output=True, check=False)
        if again.returncode != 1 or output.exists():
            raise AssertionError(f"{source}: failure created an artifact")
        return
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


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--repo", type=Path, required=True)
    parser.add_argument("--dsym-root", type=Path, required=True)
    parser.add_argument("--protected-gsym-root", type=Path, required=True)
    parser.add_argument("--dfoo", type=Path, required=True)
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
                convert(cli, source, output_root / f"{index:02d}.gsym",
                        blocking_code="TARGET_SEMANTICS_UNCONFIRMED")
            convert(cli, dfoo, output_root / "BUSPCI.gftp",
                    blocking_code="UNSUPPORTED_DFOO_PADSTACK_TYPE")
    except BaseException as error:
        failure = error
    finally:
        dsym_after = snapshot(dsym_root, [path for path in dsym_root.rglob("*.xml.dsym") if path.is_file()])
        if dsym_after != dsym_before:
            failure = AssertionError("DSYM input snapshot changed")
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
    print(f"standardConverted=2 historicalBlocked=14+BUSPCI dsymSnapshot={snapshot_digest(dsym_before)} "
          f"protectedSnapshot={protected_state} sys.dsym=unchanged")


if __name__ == "__main__":
    main()
