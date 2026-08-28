#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: scripts/linux-cpp-release-smoke.sh TARGET [options]

Build, test, audit and package the CLI on a real UOS V20 or Kylin V10
desktop host. TARGET is uos-v20 or kylin-v10. The detected host distribution
must match TARGET; the CPU architecture is auto-detected.

Prerequisites:
  python3, cmake, a C++20 compiler, ctest, file, readelf, ldd, sha256sum and tar
  UOS V20 x86_64 additionally requires a matching JDK 8+ java and javac on PATH

Options:
  --build-dir PATH  CMake build directory (default: cpp/build-linux-release)
  --dist-dir PATH   Package output directory (default: dist-cpp)
  --report PATH     JSON report path (default: derived from target platform)
  --fetch-deps      Fetch pinned C++ dependencies when local packages are absent
  -h, --help        Show this help
EOF
}

repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)
build_dir="cpp/build-linux-release"
dist_dir="dist-cpp"
report=""
fetch_deps=false

if [[ ${1:-} == -h || ${1:-} == --help ]]; then
  usage
  exit 0
fi
if [[ $# -eq 0 ]]; then
  printf 'error: target is required; expected uos-v20 or kylin-v10\n' >&2
  exit 2
fi
case "$1" in
  uos-v20|kylin-v10) expected_distro=$1 ;;
  *) printf 'error: invalid target: %s; expected uos-v20 or kylin-v10\n' "$1" >&2; exit 2 ;;
esac
shift

while (($#)); do
  case "$1" in
    --build-dir)
      [[ $# -ge 2 ]] || { printf 'error: --build-dir requires a value\n' >&2; exit 2; }
      build_dir=$2
      shift 2
      ;;
    --dist-dir)
      [[ $# -ge 2 ]] || { printf 'error: --dist-dir requires a value\n' >&2; exit 2; }
      dist_dir=$2
      shift 2
      ;;
    --report)
      [[ $# -ge 2 ]] || { printf 'error: --report requires a value\n' >&2; exit 2; }
      report=$2
      shift 2
      ;;
    --fetch-deps)
      fetch_deps=true
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      printf 'error: unknown option: %s\n' "$1" >&2
      exit 2
      ;;
  esac
done

if [[ $(uname -s) != Linux ]]; then
  printf 'error: Linux release smoke must run on a real UOS V20 or Kylin V10 desktop host\n' >&2
  exit 1
fi

absolute_path() {
  case "$1" in
    /*) printf '%s\n' "$1" ;;
    *) printf '%s/%s\n' "$repo_root" "$1" ;;
  esac
}

[[ -r /etc/os-release ]] || { printf 'error: /etc/os-release is required\n' >&2; exit 1; }
# shellcheck disable=SC1091
. /etc/os-release
os_id=${ID:-}
os_version_id=${VERSION_ID:-}
os_version_name=${VERSION:-}
os_pretty_name=${PRETTY_NAME:-}
os_version="$os_version_id $os_version_name $os_pretty_name"
identity_text=$(for file in /etc/os-release /etc/os-version /etc/.kyinfo; do
  [[ -r $file ]] && sed -n '1,160p' "$file"
done)

if ! grep -Eiq '(desktop|桌面)' <<<"$identity_text"; then
  printf 'error: only desktop editions are eligible for release evidence\n' >&2
  exit 1
fi

if { [[ ${os_id,,} == uos ]] || grep -Eiq '(uniontech|统信)' <<<"$identity_text"; } &&
   grep -Eq '(^|[^0-9])20([^0-9]|$)' <<<"$os_version"; then
  distro=uos-v20
elif { [[ ${os_id,,} == kylin ]] || grep -Eiq '(kylin|麒麟)' <<<"$identity_text"; } &&
     grep -Eiq '(^|[^0-9])v?10([^0-9]|$)' <<<"$os_version $identity_text"; then
  distro=kylin-v10
else
  printf 'error: unsupported Linux distribution; require UOS V20 or Kylin V10 desktop\n' >&2
  exit 1
fi

if [[ $distro != "$expected_distro" ]]; then
  printf 'error: requested target %s does not match detected host %s\n' "$expected_distro" "$distro" >&2
  exit 1
fi

case "$(uname -m)" in
  x86_64) target_arch=x86_64 ;;
  aarch64) target_arch=arm64 ;;
  *)
    printf 'error: unsupported architecture: %s\n' "$(uname -m)" >&2
    exit 1
    ;;
esac

build_dir=$(absolute_path "$build_dir")
dist_dir=$(absolute_path "$dist_dir")
if [[ -z $report ]]; then
  report=".planning/validation/${distro}-${target_arch}-cpp-smoke-report.json"
fi
report=$(absolute_path "$report")
case "$distro:$target_arch" in
  uos-v20:x86_64) archive_name="disa-converter-0.1.0-uos-v20-x86_64.tar.gz" ;;
  uos-v20:arm64) archive_name="disa-converter-0.1.0-uos-v20-arm64.tar.gz" ;;
  kylin-v10:x86_64) archive_name="disa-converter-0.1.0-kylin-v10-x86_64.tar.gz" ;;
  kylin-v10:arm64) archive_name="disa-converter-0.1.0-kylin-v10-arm64.tar.gz" ;;
  *) printf 'error: unsupported release target\n' >&2; exit 1 ;;
esac
archive_path="$dist_dir/$archive_name"
sidecar_path="$archive_path.sha256"
cli_path="$build_dir/disa-converter"
java_gate_required=false
java_gate_status=not-required
javac_version=""
rm -f "$report"

tmp_root=$(mktemp -d)
trap 'rm -rf "$tmp_root"' EXIT

run_cli() {
  local executable=$1
  local expected_exit=$2
  shift 2
  local stdout_file="$tmp_root/cli-stdout"
  local stderr_file="$tmp_root/cli-stderr"
  local actual_exit
  set +e
  "$executable" "$@" >"$stdout_file" 2>"$stderr_file"
  actual_exit=$?
  set -e
  if [[ $actual_exit -ne $expected_exit ]]; then
    printf 'error: CLI expected exit %s but got %s: %q' "$expected_exit" "$actual_exit" "$executable" >&2
    printf ' %q' "$@" >&2
    printf '\n' >&2
    sed -n '1,40p' "$stderr_file" >&2
    return 1
  fi
  python3 - "$stdout_file" "$expected_exit" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as stream:
    document = json.load(stream)
expected_exit = int(sys.argv[2])
if not isinstance(document, dict):
    raise SystemExit("error: CLI stdout root must be one JSON object")
if document.get("schemaVersion") != "1.0":
    raise SystemExit("error: CLI stdout schemaVersion mismatch")
if type(document.get("exitCode")) is not int or document["exitCode"] != expected_exit:
    raise SystemExit("error: CLI stdout exitCode mismatch")
if type(document.get("ok")) is not bool or document["ok"] != (expected_exit == 0):
    raise SystemExit("error: CLI stdout ok mismatch")
PY
}

require_version_platform() {
  python3 - "$tmp_root/cli-stdout" "$1" "$2" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as stream:
    result = json.load(stream)
artifacts = result.get("artifacts", [])
document = json.loads(artifacts[0].get("content", "{}")) if artifacts else None
if not isinstance(document, dict) or document.get("os") != sys.argv[2] or document.get("arch") != sys.argv[3]:
    raise SystemExit("error: CLI version platform mismatch")
PY
}

cmake_args=(
  --fresh -S "$repo_root/cpp" -B "$build_dir"
  -DCMAKE_BUILD_TYPE=Release
  -DBUILD_SHARED_LIBS=OFF
  -DDISA_CONVERTER_CPP_BUILD_TESTS=ON
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
)
$fetch_deps && cmake_args+=(-DDISA_CONVERTER_CPP_FETCH_DEPS=ON)
cmake "${cmake_args[@]}"
cmake --build "$build_dir" --parallel
ctest --test-dir "$build_dir" --output-on-failure

forbidden="ki""cad"
active_paths=("$repo_root/AGENTS.md" "$repo_root/README.md" "$repo_root/cpp" "$repo_root/docs" "$repo_root/examples" "$repo_root/scripts")
content_hits=$(grep -Ril --exclude-dir='build*' "$forbidden" "${active_paths[@]}" || true)
name_hits=$(find "${active_paths[@]}" -path '*/build*' -prune -o -iname "*${forbidden}*" -print)
if [[ -n $content_hits || -n $name_hits ]]; then
  printf 'error: forbidden naming remains in the active delivery tree\n%s\n%s\n' "$content_hits" "$name_hits" >&2
  exit 1
fi

[[ -x $cli_path ]] || { printf 'error: built CLI is missing or not executable: %s\n' "$cli_path" >&2; exit 1; }
file_output=$(file "$cli_path")
readelf_output=$(readelf -h "$cli_path")
case "$target_arch" in
  x86_64)
    grep -Eq 'x86-64|x86_64' <<<"$file_output" || { printf 'error: file architecture audit failed\n' >&2; exit 1; }
    grep -Eq 'Machine:[[:space:]]+Advanced Micro Devices X86-64' <<<"$readelf_output" || {
      printf 'error: ELF header architecture audit failed\n' >&2
      exit 1
    }
    ;;
  arm64)
    grep -Eiq 'aarch64|ARM aarch64' <<<"$file_output" || { printf 'error: file architecture audit failed\n' >&2; exit 1; }
    grep -Eq 'Machine:[[:space:]]+AArch64' <<<"$readelf_output" || {
      printf 'error: ELF header architecture audit failed\n' >&2
      exit 1
    }
    ;;
esac

set +e
ldd_output=$(ldd "$cli_path" 2>&1)
ldd_exit=$?
set -e
[[ $ldd_exit -eq 0 ]] || { printf 'error: ldd dependency audit failed\n%s\n' "$ldd_output" >&2; exit 1; }
if grep -Eq 'not found|libstdc\+\+|libgcc_s|pugixml' <<<"$ldd_output"; then
  printf 'error: release CLI has missing or forbidden dynamic dependencies\n%s\n' "$ldd_output" >&2
  exit 1
fi

run_cli "$cli_path" 0 --version
require_version_platform linux "$target_arch"
dsym_output="$tmp_root/video-json.gsym"
run_cli "$cli_path" 0 convert --input "$repo_root/video_schlib_VCC.json.dsym" \
  --format auto --output "$dsym_output"
dsym_xml_output="$tmp_root/video-xml.gsym"
run_cli "$cli_path" 0 convert --input "$repo_root/video_schlib_VCC.xml.dsym" \
  --format gsch-symbol-lib --output "$dsym_xml_output"
[[ -s $dsym_output && -s $dsym_xml_output ]] || { printf 'error: DSYM to GSYM output is empty\n' >&2; exit 1; }

dfoo_output="$tmp_root/BUSPCI-json.gftp"
run_cli "$cli_path" 0 convert --input "$repo_root/BUSPCI.json.dfoo" \
  --format auto --output "$dfoo_output"
dfoo_xml_output="$tmp_root/BUSPCI-xml.gftp"
run_cli "$cli_path" 0 convert --input "$repo_root/BUSPCI.xml.dfoo" \
  --format gftp-footprint --output "$dfoo_xml_output"
[[ -s $dfoo_output && -s $dfoo_xml_output ]] || { printf 'error: DFOO to GFTP output is empty\n' >&2; exit 1; }

utf8_input_dir="$tmp_root/中文 输入"
utf8_output_dir="$tmp_root/中文 输出"
mkdir "$utf8_input_dir" "$utf8_output_dir"
cp "$repo_root/video_schlib_VCC.json.dsym" "$utf8_input_dir/符号 示例.json.dsym"
utf8_output="$utf8_output_dir/符号 输出.gsym"
run_cli "$cli_path" 0 convert --input "$utf8_input_dir/符号 示例.json.dsym" --format auto --output "$utf8_output"
[[ -s $utf8_output ]] || { printf 'error: UTF-8 path conversion output is empty\n' >&2; exit 1; }

protected_output="$utf8_output_dir/失败不得覆盖.gsym"
malformed_input="$tmp_root/malformed.json.dsym"
printf '{"Symbol":[' >"$malformed_input"
printf 'KEEP-EXISTING-OUTPUT\n' >"$protected_output"
run_cli "$cli_path" 1 convert --input "$malformed_input" --format auto --output "$protected_output"
grep -Fx 'KEEP-EXISTING-OUTPUT' "$protected_output" >/dev/null || {
  printf 'error: failed conversion overwrote an existing output\n' >&2
  exit 1
}
run_cli "$cli_path" 2 --bad-option
run_cli "$cli_path" 3 convert --input "$repo_root/does-not-exist.json.dsym"
run_cli "$cli_path" 3 convert --input "$repo_root/video_schlib_VCC.json.dsym" --max-bytes 1

mkdir -p "$dist_dir"
package_dir="$tmp_root/package"
mkdir -p "$package_dir/bin" "$package_dir/contracts" "$package_dir/docs"
install -m 0755 "$cli_path" "$package_dir/bin/disa-converter"
install -m 0644 "$repo_root/cpp/contracts/pc-stdout.schema.json" \
  "$package_dir/contracts/pc-stdout.schema.json"
install -m 0644 "$repo_root/docs/pc端使用指南.md" "$package_dir/docs/客户接入指南.md"
install -m 0644 "$repo_root/examples/customer-java/ProcessBuilderExample.java" \
  "$package_dir/docs/ProcessBuilderExample.java"
install -m 0644 "$repo_root/cpp/THIRD-PARTY-NOTICES.txt" "$package_dir/THIRD-PARTY-NOTICES.txt"
(
  cd "$package_dir"
  sha256sum \
    bin/disa-converter \
    contracts/pc-stdout.schema.json \
    docs/客户接入指南.md \
    docs/ProcessBuilderExample.java \
    THIRD-PARTY-NOTICES.txt >SHA256SUMS
)
rm -f "$archive_path" "$sidecar_path"
tar -C "$package_dir" -czf "$archive_path" \
  bin contracts docs THIRD-PARTY-NOTICES.txt SHA256SUMS
if tar -tzf "$archive_path" | grep -qi "$forbidden"; then
  printf 'error: forbidden naming remains in archive paths\n' >&2
  exit 1
fi
(
  cd "$dist_dir"
  sha256sum "$archive_name" >"$(basename "$sidecar_path")"
)
archive_hash=$(sha256sum "$archive_path" | awk '{print $1}')

unpack_dir="$tmp_root/unpacked"
mkdir "$unpack_dir"
tar -C "$unpack_dir" -xzf "$archive_path"
actual_files=$(cd "$unpack_dir" && find . -type f -print | sed 's#^\./##' | sort)
expected_files=$(printf '%s\n' \
  SHA256SUMS \
  THIRD-PARTY-NOTICES.txt \
  bin/disa-converter \
  contracts/pc-stdout.schema.json \
  docs/ProcessBuilderExample.java \
  docs/客户接入指南.md | sort)
[[ $actual_files == "$expected_files" ]] || { printf 'error: archive content differs from fixed contract\n' >&2; exit 1; }
(
  cd "$unpack_dir"
  sha256sum -c SHA256SUMS
)
run_cli "$unpack_dir/bin/disa-converter" 0 --version
require_version_platform linux "$target_arch"
run_cli "$unpack_dir/bin/disa-converter" 0 convert --input "$repo_root/video_schlib_VCC.json.dsym" --format auto

if [[ $distro == uos-v20 && $target_arch == x86_64 ]]; then
  java_gate_required=true
  command -v java >/dev/null || { printf 'error: UOS V20 x86_64 release gate requires JDK 8+ java on PATH\n' >&2; exit 1; }
  command -v javac >/dev/null || { printf 'error: UOS V20 x86_64 release gate requires JDK 8+ javac on PATH\n' >&2; exit 1; }
  javac_version=$(javac -version 2>&1)
  if [[ $javac_version =~ ^javac[[:space:]]+1\.([0-9]+) ]]; then
    javac_major=${BASH_REMATCH[1]}
  elif [[ $javac_version =~ ^javac[[:space:]]+([0-9]+) ]]; then
    javac_major=${BASH_REMATCH[1]}
  else
    printf 'error: cannot parse javac version: %s\n' "$javac_version" >&2
    exit 1
  fi
  ((javac_major >= 8)) || { printf 'error: JDK 8+ required; detected %s\n' "$javac_version" >&2; exit 1; }
  java_classes="$tmp_root/java-classes"
  java_output_dir="$tmp_root/java-output"
  java_output="$java_output_dir/video.java.gsym"
  mkdir "$java_classes" "$java_output_dir"
  if ((javac_major == 8)); then
    javac -encoding UTF-8 -source 8 -target 8 -d "$java_classes" \
      "$unpack_dir/docs/ProcessBuilderExample.java"
  else
    javac -encoding UTF-8 --release 8 -d "$java_classes" \
      "$unpack_dir/docs/ProcessBuilderExample.java"
  fi
  java -cp "$java_classes" ProcessBuilderExample \
    "$unpack_dir/bin/disa-converter" "$repo_root/video_schlib_VCC.json.dsym" "$java_output"
  [[ -s $java_output ]] || { printf 'error: Java ProcessBuilder smoke output is empty\n' >&2; exit 1; }
  java_gate_status=pass
fi

mkdir -p "$(dirname "$report")"
generated_at=$(date -u +'%Y-%m-%dT%H:%M:%SZ')
python3 - \
  "$report" "$distro" "$target_arch" "$archive_name" "$archive_hash" "$generated_at" \
  "$os_id" "$os_version_id" "$os_version_name" "$os_pretty_name" \
  "$java_gate_required" "$java_gate_status" "$javac_version" <<'PY'
import json
import sys

report = {
    "schemaVersion": "1.0",
    "status": "pass",
    "platform": {
        "os": "linux",
        "distro": sys.argv[2],
        "arch": sys.argv[3],
        "osRelease": {
            "ID": sys.argv[7],
            "VERSION_ID": sys.argv[8],
            "VERSION": sys.argv[9],
            "PRETTY_NAME": sys.argv[10],
        },
    },
    "archive": sys.argv[4],
    "archiveSha256": sys.argv[5],
    "javaProcessBuilderGate": {
        "required": sys.argv[11] == "true",
        "status": sys.argv[12],
        "compiler": sys.argv[13] or None,
    },
    "generatedAtUtc": sys.argv[6],
}
with open(sys.argv[1], "w", encoding="utf-8") as stream:
    json.dump(report, stream, ensure_ascii=False, indent=2)
    stream.write("\n")
PY

printf '%s %s release gate passed: %s\n' "$distro" "$target_arch" "$archive_path"
printf 'Report: %s\n' "$report"
