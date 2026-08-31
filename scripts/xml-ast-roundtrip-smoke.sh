#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ! -x $1 ]]; then
  printf 'usage: %s /absolute/path/to/disa-converter\n' "$0" >&2
  exit 2
fi

cli_path=$1
repo_root=$(cd "$(dirname "$0")/.." && pwd -P)
smoke_tmp=$(mktemp -d /tmp/disa-xml-ast-smoke.XXXXXX)
trap 'rm -rf "$smoke_tmp"' EXIT

fail() {
  printf 'error: %s\n' "$*" >&2
  exit 1
}

run_cli() {
  local label=$1
  local expected_exit=$2
  shift 2
  local stdout_file="$smoke_tmp/$label.stdout.json"
  local stderr_file="$smoke_tmp/$label.stderr.txt"
  local actual_exit
  set +e
  "$cli_path" "$@" >"$stdout_file" 2>"$stderr_file"
  actual_exit=$?
  set -e
  [[ $actual_exit -eq $expected_exit ]] || fail "$label expected exit $expected_exit, got $actual_exit"
  python3 - "$stdout_file" "$expected_exit" <<'PY'
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
expected = int(sys.argv[2])
if document.get("schemaVersion") != "1.0" or document.get("exitCode") != expected:
    raise SystemExit("stdout contract mismatch")
if document.get("ok") is not (expected == 0):
    raise SystemExit("stdout ok mismatch")
if not isinstance(document.get("metrics", {}).get("nativeComplete"), bool):
    raise SystemExit("stdout nativeComplete missing")
PY
}

assert_json() {
  local label=$1
  local native_complete=$2
  local code=$3
  python3 - "$smoke_tmp/$label.stdout.json" "$native_complete" "$code" <<'PY'
import json
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
expected_native = sys.argv[2] == "true"
expected_code = sys.argv[3]
if document["metrics"]["nativeComplete"] is not expected_native:
    raise SystemExit("nativeComplete mismatch")
if expected_code and all(item.get("code") != expected_code for item in document["diagnostics"]):
    raise SystemExit("expected diagnostic missing")
PY
}

payload_checksum() {
  python3 - "$1" <<'PY'
import re
import sys

text = open(sys.argv[1], encoding="utf-8").read()
match = re.search(r'"__disa_converter_ast_v1__000000__checksum"\s*"([0-9a-f]{16})"', text)
if not match:
    raise SystemExit("payload checksum property missing")
print(match.group(1))
PY
}

round_trip_known() {
  local label=$1
  local input=$2
  local native=$3
  local restored=$4
  local native_output="$smoke_tmp/$label.$native"
  local restored_output="$smoke_tmp/$label-restored.$restored"
  local repeated_output="$smoke_tmp/$label-repeated.$native"
  run_cli "$label-forward" 0 convert --input "$input" --format auto --require-native --output "$native_output"
  assert_json "$label-forward" true ""
  [[ -s $native_output ]] || fail "$label native artifact missing"
  local first_checksum
  first_checksum=$(payload_checksum "$native_output")
  run_cli "$label-reverse" 0 convert --input "$native_output" --format auto --output "$restored_output"
  assert_json "$label-reverse" true ""
  [[ -s $restored_output ]] || fail "$label restored XML missing"
  run_cli "$label-repeat" 0 convert --input "$restored_output" --format "$native" --require-native --output "$repeated_output"
  [[ $first_checksum == "$(payload_checksum "$repeated_output")" ]] || fail "$label AST checksum changed after round trip"
}

round_trip_known dsym "$repo_root/video_schlib_VCC.xml.dsym" gsch-symbol-lib xml.dsym
round_trip_known dfoo "$repo_root/BUSPCI.xml.dfoo" gftp-footprint xml.dfoo

sys_input="$repo_root/sys.dsym"
[[ -f $sys_input ]] || fail "required customer file is missing: $sys_input"
sys_output="$smoke_tmp/sys.gsym"
sys_restored="$smoke_tmp/sys.xml.dsym"
run_cli sys-forward 0 convert --input "$sys_input" --format auto --require-native --output "$sys_output"
assert_json sys-forward true ""
python3 - "$smoke_tmp/sys-forward.stdout.json" "$sys_output" <<'PY'
import json
import re
import sys

document = json.load(open(sys.argv[1], encoding="utf-8"))
text = open(sys.argv[2], encoding="utf-8").read()
if document["metrics"]["symbolCount"] != 1:
    raise SystemExit("sys symbol count mismatch")
if len(re.findall(r"(?m)^\s*\(pin\b", text)) != 14:
    raise SystemExit("sys pin count mismatch")
if len(re.findall(r"(?m)^\s*\(circle\b", text)) != 2:
    raise SystemExit("sys circle count mismatch")
PY
run_cli sys-reverse 0 convert --input "$sys_output" --format auto --output "$sys_restored"
run_cli sys-repeat 0 convert --input "$sys_restored" --format gsch-symbol-lib --require-native --output "$smoke_tmp/sys-repeat.gsym"
[[ $(payload_checksum "$sys_output") == $(payload_checksum "$smoke_tmp/sys-repeat.gsym") ]] || fail "sys AST checksum changed"

for family in dsym dfoo; do
  unknown_input="$smoke_tmp/unknown.$family"
  unknown_output="$smoke_tmp/unknown.$family.out"
  strict_output="$smoke_tmp/unknown.$family.strict"
  printf '<Anything><Nested key="value">text</Nested></Anything>' >"$unknown_input"
  printf 'KEEP\n' >"$strict_output"
  run_cli "unknown-$family" 0 convert --input "$unknown_input" --format auto --output "$unknown_output"
  assert_json "unknown-$family" false PARTIAL_NATIVE_PROJECTION
  rg -q '__disa_converter_status' "$unknown_output" || fail "unknown $family missing partial status"
  run_cli "unknown-$family-strict" 1 convert --input "$unknown_input" --format auto --require-native --output "$strict_output"
  assert_json "unknown-$family-strict" false PARTIAL_NATIVE_PROJECTION
  [[ $(<"$strict_output") == KEEP ]] || fail "strict $family overwrote output"
done

printf '{}' >"$smoke_tmp/retired.json.dsym"
run_cli retired-auto 1 convert --input "$smoke_tmp/retired.json.dsym"
assert_json retired-auto true DISA_FORMAT_DETECTION_FAILED
run_cli retired-explicit 2 convert --input "$smoke_tmp/retired.json.dsym" --input-format disa-json-dsym
assert_json retired-explicit true CLI_ARGUMENT_ERROR

cp "$smoke_tmp/dsym.gsch-symbol-lib" "$smoke_tmp/corrupt.gsym"
python3 - "$smoke_tmp/corrupt.gsym" <<'PY'
from pathlib import Path
import re
import sys

path = Path(sys.argv[1])
text = path.read_text(encoding="utf-8")
text, count = re.subn(r'(__disa_converter_ast_v1__000000__checksum"\s*")[0-9a-f]{16}(")', r'\g<1>0000000000000000\2', text, count=1)
if count != 1:
    raise SystemExit("checksum mutation target missing")
path.write_text(text, encoding="utf-8")
PY
run_cli corrupt-reverse 1 convert --input "$smoke_tmp/corrupt.gsym" --format auto --output "$smoke_tmp/corrupt.xml.dsym"
assert_json corrupt-reverse true LOSSLESS_SOURCE_AST_INVALID

forbidden="ki""cad"
active_paths=("$repo_root/cpp/include" "$repo_root/cpp/src" "$repo_root/cpp/cli" "$repo_root/cpp/tests" "$repo_root/cpp/contracts" "$repo_root/scripts" "$repo_root/README.md" "$repo_root/cpp/README.md" "$repo_root/docs/pc端使用指南.md" "$repo_root/AGENTS.md")
content_hits=$(rg -nil --glob '!build*' "$forbidden" "${active_paths[@]}" || true)
name_hits=$(find "${active_paths[@]}" -path '*/build*' -prune -o -iname "*${forbidden}*" -print)
[[ -z $content_hits && -z $name_hits ]] || fail "forbidden naming remains"
git -C "$repo_root" diff --check
