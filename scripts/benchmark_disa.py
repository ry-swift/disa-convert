#!/usr/bin/env python3
"""Release CLI 对照：逐字节合同、独立回读、耗时与 Windows 峰值工作集。"""
from __future__ import annotations

import argparse
import ctypes
import hashlib
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import sys
import time

sys.dont_write_bytecode = True
from disa_perf_cases import Case, REAL_ROOT, make_cases
from verify_disa_semantics import DEFAULT_MAX_SOURCE_BYTES, verify


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def files(source: Path) -> list[Path]:
    return sorted(source.iterdir()) if source.is_dir() else [source]


def normalize(content: bytes, output: Path) -> bytes:
    variants = {str(output), output.as_posix()}
    # JSON 中的反斜杠会被转义；只归一化本次输出目录，保留全部其余正文。
    tokens = variants | {json.dumps(value, ensure_ascii=False)[1:-1] for value in variants}
    for token in sorted(tokens, key=len, reverse=True):
        content = content.replace(token.encode("utf-8"), b"<OUTPUT_DIR>")
    return content


def stats(samples: list[dict]) -> dict:
    times = sorted(item["seconds"] for item in samples)
    peaks = [item["peakWorkingSetBytes"] for item in samples]
    return {"count": len(samples), "medianSeconds": statistics.median(times),
            "p95Seconds": times[max(0, math.ceil(len(times) * .95) - 1)],
            "peakWorkingSetBytes": max(peaks) if all(p is not None for p in peaks) else None,
            "peakMedianBytes": statistics.median(peaks) if all(p is not None for p in peaks) else None,
            "memoryStatus": "available" if all(p is not None for p in peaks) else "unavailable"}


def peak_memory(process: subprocess.Popen) -> tuple[int | None, str]:
    if os.name != "nt":
        return None, "unavailable: Windows PeakWorkingSetSize requires Windows"
    from ctypes import wintypes

    class Counters(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD)] + [
            (name, ctypes.c_size_t) for name in ("PeakWorkingSetSize", "WorkingSetSize",
            "QuotaPeakPagedPoolUsage", "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage",
            "QuotaNonPagedPoolUsage", "PagefileUsage", "PeakPagefileUsage")]

    counters = Counters()
    counters.cb = ctypes.sizeof(counters)
    query = ctypes.WinDLL("psapi", use_last_error=True).GetProcessMemoryInfo
    query.argtypes = [wintypes.HANDLE, ctypes.POINTER(Counters), wintypes.DWORD]
    query.restype = wintypes.BOOL
    if not query(int(process._handle), ctypes.byref(counters), counters.cb):
        return None, f"unavailable: GetProcessMemoryInfo error={ctypes.get_last_error()}"
    return int(counters.PeakWorkingSetSize), "Windows GetProcessMemoryInfo.PeakWorkingSetSize"


def run(cli: Path, case: Case, directory: Path) -> dict:
    directory.mkdir(parents=True, exist_ok=False)
    output = directory / "artifacts"
    output.mkdir()
    command = [str(cli), "convert", "--input", str(case.source), "--input-format", case.family,
               "--format", "auto", "--output", str(output)]
    if case.max_bytes is not None:
        command += ["--max-bytes", str(case.max_bytes)]
    stdout, stderr = directory / "stdout.json", directory / "stderr.txt"
    with stdout.open("wb") as out, stderr.open("wb") as err:
        start = time.perf_counter()
        process = subprocess.Popen(command, stdout=out, stderr=err)
        try:
            code = process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            raise TimeoutError(f"子进程超过 60 秒：{case.name}")
        elapsed = time.perf_counter() - start
        peak, memory_status = peak_memory(process)
    document = json.loads(stdout.read_bytes())
    if document.get("schemaVersion") != "2.0" or document.get("exitCode") != code:
        raise AssertionError(f"stdout 合同错误：{case.name} ({directory})")
    if case.success != (code == 0 and document.get("ok") is True):
        raise AssertionError(f"样本成败与预期不同：{case.name} exit={code} ({directory})")
    artifacts = {path.relative_to(output).as_posix(): {"sha256": sha256(path),
        "bytes": path.stat().st_size} for path in sorted(output.rglob("*")) if path.is_file()}
    if case.success and not artifacts:
        raise AssertionError(f"成功转换没有产物：{case.name}")
    if case.name == "large-symbol-output" and sum(item["bytes"] for item in artifacts.values()) <= 5 * 1024 * 1024:
        raise AssertionError("受控大输出样本未超过 5 MiB")
    return {"seconds": elapsed, "peakWorkingSetBytes": peak, "memoryStatus": memory_status,
            "exitCode": code, "directory": str(directory), "artifacts": artifacts,
            "metrics": document.get("metrics"), "diagnostics": document.get("diagnostics"),
            "outputBytes": sum(item["bytes"] for item in artifacts.values())}


def compare(left: dict, right: dict) -> None:
    for key in ("exitCode", "artifacts", "metrics", "diagnostics", "outputBytes"):
        if left[key] != right[key]:
            raise AssertionError(f"差分不一致：{key} ({left['directory']}, {right['directory']})")
    for name in ("stdout.json", "stderr.txt"):
        paths = [Path(record["directory"]) for record in (left, right)]
        normalized = [normalize((path / name).read_bytes(), path / "artifacts") for path in paths]
        if normalized[0] != normalized[1]:
            raise AssertionError(f"完整 {name} 差分不一致：{paths}")


def independent_readback(case: Case, record: dict) -> list[dict]:
    if not case.success or not case.readback:
        return [{"status": "not_applicable", "reason": "负例无产物或样本显式不要求回读"}]
    sources = files(case.source)
    outputs = Path(record["directory"]) / "artifacts"
    result = []
    for relative in record["artifacts"]:
        path = outputs / relative
        matched = sources
        if case.source.is_dir() and case.family == "disa-xml-dfoo":
            matched = [s for s in sources if s.stem == path.stem]
        if not matched:
            raise AssertionError(f"独立回读找不到对应输入：{path}")
        result.append(verify(path, matched, max_bytes=case.max_bytes if case.max_bytes is not None
                             else DEFAULT_MAX_SOURCE_BYTES))
    return result


def source_manifest(repo: Path) -> dict:
    tracked = subprocess.run(["git", "ls-files", "-z", "cpp", "scripts", "CMakeLists.txt"], cwd=repo,
        check=True, capture_output=True, text=True, encoding="utf-8").stdout.split("\0")
    tracked.extend(("scripts/benchmark_disa.py", "scripts/disa_perf_cases.py"))
    return {name: sha256(repo / name) for name in sorted(set(tracked)) if (repo / name).is_file()}


def build_identity(cli: Path) -> dict:
    cache = cli.parent / "CMakeCache.txt"
    wanted = ("CMAKE_BUILD_TYPE:", "CMAKE_CXX_COMPILER:", "CMAKE_GENERATOR:",
              "CMAKE_CXX_FLAGS:", "CMAKE_CXX_FLAGS_RELEASE:")
    settings = [line for line in cache.read_text(encoding="utf-8").splitlines()
                if line.startswith(wanted)] if cache.is_file() else []
    compiler = next((line.split("=", 1)[1] for line in settings if line.startswith("CMAKE_CXX_COMPILER:")), None)
    version = subprocess.run([compiler, "--version"], capture_output=True, text=True,
        encoding="utf-8", timeout=10, check=True).stdout if compiler else None
    return {"path": str(cli), "sha256": sha256(cli), "buildSettings": settings,
            "compilerVersion": version}


def gate(records: list[dict], identical: bool) -> dict:
    if identical:
        return {"status": "not_applicable", "reason": "二进制摘要相同，只验证 harness 差分"}
    failures = []
    for case in records:
        if not case["performance"]:
            continue
        rounds = case["rounds"]
        if case["name"] in ("pads-unique-4000", "ellipses-300"):
            for i, pair in enumerate(rounds, 1):
                old, new = pair["baseline"], pair["candidate"]
                if new["medianSeconds"] >= old["medianSeconds"]:
                    failures.append(f"{case['name']} 第 {i} 轮热点耗时未改善")
                if new["peakWorkingSetBytes"] is None or old["peakWorkingSetBytes"] is None:
                    failures.append(f"{case['name']} 第 {i} 轮没有 Windows 峰值内存证据")
                elif new["peakWorkingSetBytes"] > old["peakWorkingSetBytes"]:
                    failures.append(f"{case['name']} 第 {i} 轮峰值工作集增加")
        if case["real"] and all(pair["candidate"]["medianSeconds"] >
            pair["baseline"]["medianSeconds"] * 1.1 for pair in rounds):
            failures.append(f"{case['name']} 真实样本持续劣化超过 10%")
    return {"status": "fail" if failures else "pass", "failures": failures}


def self_test() -> None:
    output = Path("C:/temporary/output").resolve()
    content = json.dumps({"outputFiles": [str(output / "a.gsym")], "input": "original"}).encode()
    normalized = normalize(content, output)
    assert b"<OUTPUT_DIR>" in normalized and b"original" in normalized
    other = output.parent / "second"
    assert normalized == normalize(json.dumps({"outputFiles": [str(other / "a.gsym")],
        "input": "original"}).encode(), other)
    assert stats([{"seconds": i, "peakWorkingSetBytes": 100 + i} for i in range(1, 11)]) == {
        "count": 10, "medianSeconds": 5.5, "p95Seconds": 10, "peakWorkingSetBytes": 110,
        "peakMedianBytes": 105.5, "memoryStatus": "available"}
    assert stats([{"seconds": 1, "peakWorkingSetBytes": None}])["memoryStatus"] == "unavailable"
    try:
        compare({"exitCode": 0, "artifacts": {"a": "old"}, "directory": "baseline"},
                {"exitCode": 0, "artifacts": {"a": "new"}, "directory": "candidate"})
    except AssertionError:
        pass
    else:
        raise AssertionError("产物差分未拒绝变化")
    print("harness self-test passed", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--warmup", type=int, default=3)
    parser.add_argument("--repeat", type=int, default=10)
    parser.add_argument("--rounds", type=int, default=2)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if not all((args.baseline, args.candidate, args.output_dir)):
        parser.error("--baseline、--candidate 与 --output-dir 必填")
    if args.warmup < 0 or args.repeat < 1 or args.rounds < 1:
        parser.error("warmup 必须非负，repeat 与 rounds 必须为正")
    repo = Path(__file__).resolve().parent.parent
    output = args.output_dir.resolve()
    if any(output == protected or protected in output.parents
           for protected in (repo, REAL_ROOT.resolve())):
        parser.error("输出必须在仓库及真实语料外的临时目录")
    if output.exists() and any(output.iterdir()):
        parser.error("输出目录必须为空，避免混入历史产物")
    output.mkdir(parents=True, exist_ok=True)
    binaries = {key: value.resolve() for key, value in (
        ("baseline", args.baseline), ("candidate", args.candidate))}
    report = {"schemaVersion": 1, "startedUtc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "configuration": {"warmup": args.warmup, "repeat": args.repeat,
        "rounds": args.rounds, "timeoutSeconds": 60, "order": "每轮、每次交替先运行 baseline 或 candidate",
        "timing": "进程启动、转换及写盘；独立回读在计时外", "memory": "Windows PeakWorkingSetSize"},
        "binaries": {key: build_identity(value) for key, value in binaries.items()},
        "sourceBefore": source_manifest(repo), "cases": [], "status": "running"}
    inputs = {}
    try:
        cases = make_cases(output / "cases", repo)
        inputs = {str(source): sha256(source) for case in cases for source in files(case.source)}
        report["inputs"] = inputs
        for case in cases:
            case_output = output / "runs" / case.name
            first = {key: run(cli, case, case_output / key / "check") for key, cli in binaries.items()}
            compare(first["baseline"], first["candidate"])
            readback = {key: independent_readback(case, record) for key, record in first.items()}
            record = {"name": case.name, "source": str(case.source), "performance": case.performance,
                "real": case.real, "inputBytes": sum(path.stat().st_size for path in files(case.source)),
                "outputBytes": first["baseline"]["outputBytes"], "correctness": "pass", "readback": readback,
                "reference": first, "rounds": []}
            report["cases"].append(record)
            if case.performance:
                for round_index in range(args.rounds):
                    samples = {key: [] for key in binaries}
                    for iteration in range(args.warmup + args.repeat):
                        keys = list(binaries)
                        if (round_index + iteration) % 2:
                            keys.reverse()
                        for key in keys:
                            sample = run(binaries[key], case, case_output / key /
                                f"round-{round_index + 1}-{iteration + 1:02d}")
                            compare(first["baseline"], sample)
                            if iteration >= args.warmup:
                                samples[key].append(sample)
                    record["rounds"].append({key: stats(value) for key, value in samples.items()})
                    record.setdefault("samples", []).append(samples)
            print(json.dumps({"case": case.name, "correctness": "pass", "rounds": record["rounds"]}), flush=True)
        identical = report["binaries"]["baseline"]["sha256"] == report["binaries"]["candidate"]["sha256"]
        report["performanceGate"] = gate(report["cases"], identical)
        report["status"] = "pass" if report["performanceGate"]["status"] != "fail" else "fail"
    except (AssertionError, OSError, ValueError, TimeoutError) as error:
        report.update(status="fail", error=str(error))
    finally:
        report["sourceAfter"] = source_manifest(repo)
        report["sourceSnapshotStable"] = report["sourceBefore"] == report["sourceAfter"]
        if (not report["sourceSnapshotStable"] and report["binaries"]["baseline"]["sha256"] !=
                report["binaries"]["candidate"]["sha256"]):
            report.update(status="fail", error="测量期间源码发生变化，需在源码稳定后重新测量")
        report["inputUnchanged"] = all(path.is_file() and sha256(path) == digest
            for name, digest in inputs.items() for path in [Path(name)])
        report["binaryUnchanged"] = all(sha256(cli) == report["binaries"][key]["sha256"]
            for key, cli in binaries.items())
        if not report["inputUnchanged"] or not report["binaryUnchanged"]:
            report["status"] = "fail"
        (output / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({"status": report["status"], "report": str(output / "report.json"),
        "performanceGate": report.get("performanceGate"), "error": report.get("error")}, ensure_ascii=False), flush=True)
    raise SystemExit(0 if report["status"] == "pass" else 1)


if __name__ == "__main__":
    main()
