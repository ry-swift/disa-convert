#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ! -x $1 ]]; then
  printf 'usage: %s /absolute/path/to/disa-converter\n' "$0" >&2
  exit 2
fi

cli_path=$1
repo_root=$(cd "$(dirname "$0")/.." && pwd -P)
smoke_tmp=$(mktemp -d /tmp/disa-xml-forward-smoke.XXXXXX)
trap 'rm -rf "$smoke_tmp"' EXIT
removed_marker='__disa_converter_''ast_v1__'

fail() {
  printf 'error: %s\n' "$*" >&2
  exit 1
}

run_cli() {
  local label=$1
  local expected_exit=$2
  shift 2
  local actual_exit
  set +e
  "$cli_path" "$@" >"$smoke_tmp/$label.stdout.json" 2>"$smoke_tmp/$label.stderr.txt"
  actual_exit=$?
  set -e
  [[ $actual_exit -eq $expected_exit ]] || fail "$label expected exit $expected_exit, got $actual_exit"
  python3 - "$smoke_tmp/$label.stdout.json" "$expected_exit" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as stream:
    document = json.load(stream)
expected = int(sys.argv[2])
if document.get("schemaVersion") != "2.0" or document.get("exitCode") != expected:
    raise SystemExit("stdout contract mismatch")
if document.get("ok") is not (expected == 0):
    raise SystemExit("stdout ok mismatch")
if "native" + "Complete" in document.get("metrics", {}):
    raise SystemExit("retired completeness metric remains")
PY
}

assert_result() {
  local label=$1
  local code=${2:-}
  python3 - "$smoke_tmp/$label.stdout.json" "$code" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as stream:
    document = json.load(stream)
if sys.argv[2] and all(item.get("code") != sys.argv[2] or item.get("severity") != "blocking"
                       for item in document["diagnostics"]):
    raise SystemExit("expected diagnostic missing")
PY
}

assert_no_removed_marker() {
  ! rg -q "$removed_marker" "$1" || fail "$1 contains the removed XML AST marker"
}

forward_known() {
  local label=$1
  local input=$2
  local output=$3
  run_cli "$label" 0 convert --input "$input" --format auto --output "$output"
  assert_result "$label"
  [[ -s $output ]] || fail "$label output is missing or empty"
  assert_no_removed_marker "$output"
}

dsym_output="$smoke_tmp/known.gsym"
dfoo_output="$smoke_tmp/BUSPCI.gftp"
forward_known dsym "$repo_root/cpp/tests/fixtures/standard-symbol.dsym" "$dsym_output"
forward_known dfoo "$repo_root/cpp/tests/fixtures/standard-smd.dfoo" "$dfoo_output"

# 历史源原样执行：零长度引脚保留原值并独立回读。
legacy_output="$smoke_tmp/legacy-dsym.gsym"
run_cli legacy-netflag 1 convert --input "$repo_root/video_schlib_VCC.xml.dsym" \
  --output "$smoke_tmp/netflag.gsym"
assert_result legacy-netflag TARGET_SEMANTICS_UNCONFIRMED
[[ ! -e "$smoke_tmp/netflag.gsym" ]] || fail "unsupported Netflag created an output"
# 原件验证用途拒绝；临时器件副本独立覆盖历史零长引脚兼容。
python3 - "$repo_root/video_schlib_VCC.xml.dsym" "$smoke_tmp/legacy-component.dsym" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
assert source.count("<Purpose>Netflag</Purpose>") == 1
Path(sys.argv[2]).write_text(source.replace("<Purpose>Netflag</Purpose>", "<Purpose>Component</Purpose>"), encoding="utf-8")
PY
forward_known legacy-dsym "$smoke_tmp/legacy-component.dsym" "$legacy_output"
rg -Fq 'DISA_ZERO_LENGTH_PIN' "$smoke_tmp/legacy-dsym.stdout.json" || fail "zero-length source pin warning missing"
python3 "$repo_root/scripts/verify_disa_semantics.py" "$legacy_output" "$smoke_tmp/legacy-component.dsym"
forward_known legacy-dfoo "$repo_root/BUSPCI.xml.dfoo" "$smoke_tmp/legacy-BUSPCI.gftp"
python3 "$repo_root/scripts/verify_disa_semantics.py" "$smoke_tmp/legacy-BUSPCI.gftp" "$repo_root/BUSPCI.xml.dfoo"

python3 - "$smoke_tmp/dfoo.stdout.json" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as stream:
    metrics = json.load(stream)["metrics"]
if (metrics["footprintCount"], metrics["padCount"], metrics["graphicCount"]) != (1, 1, 1):
    raise SystemExit("standard SMD metrics mismatch")
PY

for native in gsym gftp; do
  native_input=$dsym_output
  input_format=gsch-symbol-lib
  [[ $native == gftp ]] && native_input=$dfoo_output && input_format=gftp-footprint

  auto_output="$smoke_tmp/$native-auto-rejected.xml"
  run_cli "$native-auto" 1 convert --input "$native_input" --format auto --output "$auto_output"
  assert_result "$native-auto" DISA_FORMAT_DETECTION_FAILED
  [[ ! -e $auto_output ]] || fail "auto $native input created an artifact"

  explicit_output="$smoke_tmp/$native-explicit-rejected.xml"
  printf 'KEEP\n' >"$explicit_output"
  run_cli "$native-explicit" 2 convert --input "$native_input" --input-format "$input_format" \
    --format auto --output "$explicit_output"
  assert_result "$native-explicit" CLI_ARGUMENT_ERROR
  [[ $(<"$explicit_output") == KEEP ]] || fail "explicit $native input overwrote the output"
done

for family in dsym dfoo; do
  unknown_input="$smoke_tmp/unknown.$family"
  unknown_output="$smoke_tmp/unknown.$family.out"
  protected_output="$smoke_tmp/unknown.$family.protected"
  printf '<Anything><Nested key="value">text</Nested></Anything>' >"$unknown_input"
  run_cli "unknown-$family" 1 convert --input "$unknown_input" --format auto --output "$unknown_output"
  assert_result "unknown-$family" XML_NAMESPACE_MISMATCH
  [[ ! -e $unknown_output ]] || fail "unknown $family created an output"

  printf 'KEEP\n' >"$protected_output"
  run_cli "unknown-$family-protected" 1 convert --input "$unknown_input" --format auto --output "$protected_output"
  assert_result "unknown-$family-protected" XML_NAMESPACE_MISMATCH
  [[ $(<"$protected_output") == KEEP ]] || fail "unknown $family overwrote output"
done

retired_flag_output="$smoke_tmp/retired-flag.gsym"
retired_option=--require-
retired_option+=native
run_cli retired-flag 2 convert --input "$repo_root/video_schlib_VCC.xml.dsym" \
  "$retired_option" --output "$retired_flag_output"
assert_result retired-flag CLI_ARGUMENT_ERROR
rg -Fq "Unknown option: $retired_option" "$smoke_tmp/retired-flag.stdout.json" || fail "old flag was not rejected"
[[ ! -e $retired_flag_output ]] || fail "old flag created an output"

forbidden="ki""cad"
active_paths=("$repo_root/cpp/include" "$repo_root/cpp/src" "$repo_root/cpp/cli" "$repo_root/cpp/tests"
  "$repo_root/cpp/contracts" "$repo_root/scripts" "$repo_root/README.md" "$repo_root/cpp/README.md"
  "$repo_root/docs/pc端使用指南.md" "$repo_root/AGENTS.md")
content_hits=$(rg -nil --glob '!build*' "$forbidden" "${active_paths[@]}" || true)
name_hits=$(find "${active_paths[@]}" -path '*/build*' -prune -o -iname "*${forbidden}*" -print)
[[ -z $content_hits && -z $name_hits ]] || fail "forbidden naming remains"
git -C "$repo_root" diff --check
