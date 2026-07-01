#!/usr/bin/env python3
"""Audit DISA SymbolPackage corpus parity through the native C++ CLI."""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import Any


DEFAULT_SYMBOLS_DIR = Path("/Users/renyuxiao/Documents/文稿/原理图资料/disa/video/symbols")
KNOWN_SOURCE_DIFFERENCES = {("BUSPCI-5V", "video_schlib_BUSPCI-5V")}
ALLOWED_TARGET_FULL_DIFF_FIELDS = {"nameAt", "numberAt"}
ALLOWED_TARGET_FULL_DIFF_PATHS = {
    "$.symbols[*].properties[*].hidden",
    "$.symbols[*].properties[*].effects.hidden",
}


class AuditFailure(RuntimeError):
    pass


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Verify DISA JSON/XML DSYM corpus parity and target-format expressible semantics. "
            "The input corpus is read-only; no intermediate artifacts are written."
        )
    )
    parser.add_argument(
        "--symbols-dir",
        type=Path,
        default=Path(os.environ.get("KICAD_INTEROP_DISA_SYMBOLS_DIR", DEFAULT_SYMBOLS_DIR)),
        help="Directory containing paired *.json.dsym and *.xml.dsym files.",
    )
    parser.add_argument(
        "--tool",
        type=Path,
        default=Path("cpp/build/kicad-symbol-toolkit"),
        help="Path to the native kicad-symbol-toolkit executable.",
    )
    parser.add_argument(
        "--report",
        type=Path,
        default=None,
        help="Optional path for a JSON audit report. Stdout always receives the same report.",
    )
    return parser.parse_args()


def run_tool(tool: Path, args: list[str], stdin: str | None = None) -> dict[str, Any]:
    completed = subprocess.run(
        [str(tool), *args],
        input=stdin,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    try:
        envelope = json.loads(completed.stdout)
    except json.JSONDecodeError as error:
        raise AuditFailure(
            f"CLI stdout is not JSON for {' '.join(args)}: {error}; stderr={completed.stderr.strip()}"
        ) from error
    if completed.returncode != 0 or not envelope.get("ok"):
        diagnostics = envelope.get("diagnostics") or []
        raise AuditFailure(
            f"CLI command failed for {' '.join(args)}: exit={completed.returncode}, diagnostics={diagnostics}, "
            f"stderr={completed.stderr.strip()}"
        )
    return envelope


def artifact_content(envelope: dict[str, Any], format_id: str) -> str:
    for artifact in envelope.get("artifacts") or []:
        if artifact.get("formatId") == format_id:
            return artifact.get("content") or ""
    raise AuditFailure(f"Missing artifact format: {format_id}")


def convert_file_to_ir(tool: Path, source: Path, input_format: str) -> dict[str, Any]:
    envelope = run_tool(
        tool,
        ["convert", "--input", str(source), "--input-format", input_format, "--format", "symbol-ir-json"],
    )
    return json.loads(artifact_content(envelope, "symbol-ir-json"))


def convert_text_to_ir(tool: Path, source_text: str, input_format: str) -> dict[str, Any]:
    envelope = run_tool(
        tool,
        ["convert", "--input", "-", "--input-format", input_format, "--format", "symbol-ir-json"],
        stdin=source_text,
    )
    return json.loads(artifact_content(envelope, "symbol-ir-json"))


def convert_file_to_text(tool: Path, source: Path, input_format: str, output_format: str) -> str:
    envelope = run_tool(
        tool,
        ["convert", "--input", str(source), "--input-format", input_format, "--format", output_format],
    )
    return artifact_content(envelope, output_format)


def normalize_stable_ir(value: Any) -> Any:
    if isinstance(value, dict):
        return {
            key: normalize_stable_ir(child)
            for key, child in value.items()
            if key not in {"id", "generator", "generatorVersion", "version"}
        }
    if isinstance(value, list):
        return [normalize_stable_ir(child) for child in value]
    return value


def is_target_omitted_property_hide(path: tuple[str, ...]) -> bool:
    return path[-5:] == ("symbols", "[]", "properties", "[]", "hidden") or path[-6:] == (
        "symbols",
        "[]",
        "properties",
        "[]",
        "effects",
        "hidden",
    )


def normalize_expressible_target_ir(value: Any, path: tuple[str, ...] = ()) -> Any:
    if isinstance(value, dict):
        return {
            key: normalize_expressible_target_ir(child, (*path, key))
            for key, child in value.items()
            if key not in {"id", "generator", "generatorVersion", "version", "nameAt", "numberAt"}
            and not is_target_omitted_property_hide((*path, key))
        }
    if isinstance(value, list):
        return [normalize_expressible_target_ir(child, (*path, "[]")) for child in value]
    return value


def normalize_prefixed_duplicate_ir(value: Any) -> Any:
    normalized = normalize_stable_ir(value)

    def strip_prefix(child: Any) -> Any:
        if isinstance(child, dict):
            result = {key: strip_prefix(inner) for key, inner in child.items()}
            if isinstance(result.get("name"), str) and result["name"].startswith("video_schlib_"):
                result["name"] = result["name"][len("video_schlib_") :]
            if (
                result.get("key") == "Value"
                and isinstance(result.get("value"), str)
                and result["value"].startswith("video_schlib_")
            ):
                result["value"] = result["value"][len("video_schlib_") :]
            return result
        if isinstance(child, list):
            return [strip_prefix(inner) for inner in child]
        return child

    return strip_prefix(normalized)


def diff_values(left: Any, right: Any, path: str = "$", limit: int = 200) -> list[dict[str, Any]]:
    differences: list[dict[str, Any]] = []

    def walk(a: Any, b: Any, current_path: str) -> None:
        if len(differences) >= limit:
            return
        if type(a) is not type(b):
            differences.append({"path": current_path, "left": a, "right": b})
            return
        if isinstance(a, dict):
            for key in sorted(set(a) | set(b)):
                next_path = f"{current_path}.{key}"
                if key not in a or key not in b:
                    differences.append(
                        {
                            "path": next_path,
                            "left": "<missing>" if key not in a else a[key],
                            "right": "<missing>" if key not in b else b[key],
                        }
                    )
                else:
                    walk(a[key], b[key], next_path)
                if len(differences) >= limit:
                    return
            return
        if isinstance(a, list):
            if len(a) != len(b):
                differences.append({"path": f"{current_path}.length", "left": len(a), "right": len(b)})
                return
            for index, (left_item, right_item) in enumerate(zip(a, b)):
                walk(left_item, right_item, f"{current_path}[{index}]")
                if len(differences) >= limit:
                    return
            return
        if a != b:
            differences.append({"path": current_path, "left": a, "right": b})

    walk(left, right, path)
    return differences


def collapse_path(path: str) -> str:
    return re.sub(r"\[\d+\]", "[*]", path)


def allowed_target_full_diff(diff: dict[str, Any]) -> bool:
    field = diff["path"].split(".")[-1]
    return diff.get("right") == "<missing>" and (
        field in ALLOWED_TARGET_FULL_DIFF_FIELDS or collapse_path(diff["path"]) in ALLOWED_TARGET_FULL_DIFF_PATHS
    )


def paired_corpus(symbols_dir: Path) -> tuple[dict[str, Path], dict[str, Path], list[dict[str, Any]]]:
    json_files = {path.name[: -len(".json.dsym")]: path for path in symbols_dir.glob("*.json.dsym")}
    xml_files = {path.name[: -len(".xml.dsym")]: path for path in symbols_dir.glob("*.xml.dsym")}
    missing = []
    for name in sorted(set(json_files) | set(xml_files)):
        if name not in json_files or name not in xml_files:
            missing.append({"name": name, "hasJson": name in json_files, "hasXml": name in xml_files})
    return json_files, xml_files, missing


def audit_pairs(tool: Path, json_files: dict[str, Path], xml_files: dict[str, Path]) -> tuple[dict[str, Any], dict[str, Any]]:
    source_ir_by_name: dict[str, Any] = {}
    mismatches = []
    for name in sorted(set(json_files) & set(xml_files)):
        json_ir = convert_file_to_ir(tool, json_files[name], "disa-json-dsym")
        xml_ir = convert_file_to_ir(tool, xml_files[name], "disa-xml-dsym")
        source_ir_by_name[name] = json_ir
        if json_ir != xml_ir:
            mismatches.append({"name": name, "diffSample": diff_values(json_ir, xml_ir, limit=4)})
    return source_ir_by_name, {"mismatchCount": len(mismatches), "mismatches": mismatches[:8]}


def audit_target(tool: Path, source_ir_by_name: dict[str, Any], json_files: dict[str, Path], target: str) -> dict[str, Any]:
    target_input_format = target
    full_mismatches = []
    expressible_mismatches = []
    disallowed_full_diffs = []
    collapsed_allowed_paths: dict[str, int] = {}

    for name in sorted(source_ir_by_name):
        target_text = convert_file_to_text(tool, json_files[name], "disa-json-dsym", target)
        target_ir = convert_text_to_ir(tool, target_text, target_input_format)
        full_diff = diff_values(normalize_stable_ir(source_ir_by_name[name]), normalize_stable_ir(target_ir))
        if full_diff:
            full_mismatches.append({"name": name, "diffSample": full_diff[:4]})
        for diff in full_diff:
            if allowed_target_full_diff(diff):
                collapsed = collapse_path(diff["path"])
                collapsed_allowed_paths[collapsed] = collapsed_allowed_paths.get(collapsed, 0) + 1
            else:
                disallowed_full_diffs.append({"name": name, "diff": diff})

        expressible_diff = diff_values(
            normalize_expressible_target_ir(source_ir_by_name[name]),
            normalize_expressible_target_ir(target_ir),
        )
        if expressible_diff:
            expressible_mismatches.append({"name": name, "diffSample": expressible_diff[:4]})

    return {
        "target": target,
        "fullIrMismatchCount": len(full_mismatches),
        "fullIrMismatchSample": full_mismatches[:4],
        "allowedFullDiffPathCounts": collapsed_allowed_paths,
        "disallowedFullDiffCount": len(disallowed_full_diffs),
        "disallowedFullDiffSample": disallowed_full_diffs[:8],
        "expressibleMismatchCount": len(expressible_mismatches),
        "expressibleMismatchSample": expressible_mismatches[:8],
    }


def audit_prefixed_duplicates(source_ir_by_name: dict[str, Any]) -> dict[str, Any]:
    missing_base = []
    expected_prefix_only = []
    known_source_differences = []
    unexpected = []

    for prefixed_name in sorted(name for name in source_ir_by_name if name.startswith("video_schlib_")):
        base_name = prefixed_name[len("video_schlib_") :]
        if base_name not in source_ir_by_name:
            missing_base.append({"prefixed": prefixed_name, "base": base_name})
            continue
        raw_diff = diff_values(normalize_stable_ir(source_ir_by_name[base_name]), normalize_stable_ir(source_ir_by_name[prefixed_name]))
        normalized_diff = diff_values(
            normalize_prefixed_duplicate_ir(source_ir_by_name[base_name]),
            normalize_prefixed_duplicate_ir(source_ir_by_name[prefixed_name]),
        )
        pair = (base_name, prefixed_name)
        if not normalized_diff:
            expected_prefix_only.append({"base": base_name, "prefixed": prefixed_name, "rawDiffSample": raw_diff[:2]})
        elif pair in KNOWN_SOURCE_DIFFERENCES:
            known_source_differences.append(
                {"base": base_name, "prefixed": prefixed_name, "normalizedDiffSample": normalized_diff[:6]}
            )
        else:
            unexpected.append({"base": base_name, "prefixed": prefixed_name, "normalizedDiffSample": normalized_diff[:6]})

    return {
        "prefixedPairCount": len(expected_prefix_only) + len(known_source_differences) + len(unexpected),
        "missingBaseCount": len(missing_base),
        "missingBase": missing_base,
        "expectedPrefixOnlyCount": len(expected_prefix_only),
        "knownSourceDifferences": known_source_differences,
        "unexpectedSourceDifferenceCount": len(unexpected),
        "unexpectedSourceDifferences": unexpected[:8],
    }


def build_report(args: argparse.Namespace) -> dict[str, Any]:
    symbols_dir = args.symbols_dir.resolve()
    tool = args.tool.resolve()
    if not symbols_dir.is_dir():
        raise AuditFailure(f"symbols directory does not exist: {symbols_dir}")
    if not tool.is_file():
        raise AuditFailure(f"kicad-symbol-toolkit executable does not exist: {tool}")

    json_files, xml_files, missing_pairs = paired_corpus(symbols_dir)
    source_ir_by_name, pair_report = audit_pairs(tool, json_files, xml_files)
    kicad_report = audit_target(tool, source_ir_by_name, json_files, "kicad-symbol-lib")
    gsch_report = audit_target(tool, source_ir_by_name, json_files, "gsch-symbol-lib")
    duplicate_report = audit_prefixed_duplicates(source_ir_by_name)

    failures = []
    if missing_pairs:
        failures.append("JSON/XML DSYM pairs are missing.")
    if pair_report["mismatchCount"] != 0:
        failures.append("JSON/XML DSYM complete IR parity failed.")
    for target_report in (kicad_report, gsch_report):
        if target_report["expressibleMismatchCount"] != 0:
            failures.append(f"{target_report['target']} expressible semantic parity failed.")
        if target_report["disallowedFullDiffCount"] != 0:
            failures.append(
                f"{target_report['target']} full IR diff contains fields beyond target-format omitted fields."
            )
    if duplicate_report["missingBaseCount"] != 0 or duplicate_report["unexpectedSourceDifferenceCount"] != 0:
        failures.append("Prefixed duplicate source-difference audit found unexpected differences.")

    return {
        "schemaVersion": "1.0",
        "status": "pass" if not failures else "fail",
        "symbolsDir": str(symbols_dir),
        "tool": str(tool),
        "pairing": {
            "jsonCount": len(json_files),
            "xmlCount": len(xml_files),
            "pairCount": len(set(json_files) & set(xml_files)),
            "missingPairCount": len(missing_pairs),
            "missingPairs": missing_pairs[:20],
        },
        "jsonXmlCompleteIrParity": pair_report,
        "targetParity": [kicad_report, gsch_report],
        "prefixedDuplicates": duplicate_report,
        "failures": failures,
    }


def main() -> int:
    args = parse_args()
    try:
        report = build_report(args)
    except AuditFailure as error:
        report = {"schemaVersion": "1.0", "status": "fail", "failures": [str(error)]}
    payload = json.dumps(report, ensure_ascii=False, indent=2)
    if args.report is not None:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(payload + "\n", encoding="utf-8")
    print(payload)
    return 0 if report.get("status") == "pass" else 1


if __name__ == "__main__":
    raise SystemExit(main())
