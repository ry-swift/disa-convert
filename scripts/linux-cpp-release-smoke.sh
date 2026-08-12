#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: scripts/linux-cpp-release-smoke.sh [options]

Build, test, audit and package the CLI on a real UOS V20 or Kylin V10
desktop host. The host distribution and CPU architecture are auto-detected;
they cannot be overridden.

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
os_version="${VERSION_ID:-} ${VERSION:-} ${PRETTY_NAME:-}"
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
  uos-v20:x86_64) archive_name="kicad-symbol-toolkit-0.1.0-uos-v20-x86_64.tar.gz" ;;
  uos-v20:arm64) archive_name="kicad-symbol-toolkit-0.1.0-uos-v20-arm64.tar.gz" ;;
  kylin-v10:x86_64) archive_name="kicad-symbol-toolkit-0.1.0-kylin-v10-x86_64.tar.gz" ;;
  kylin-v10:arm64) archive_name="kicad-symbol-toolkit-0.1.0-kylin-v10-arm64.tar.gz" ;;
  *) printf 'error: unsupported release target\n' >&2; exit 1 ;;
esac
archive_path="$dist_dir/$archive_name"
sidecar_path="$archive_path.sha256"
cli_path="$build_dir/kicad-symbol-toolkit"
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
  grep -F '"schemaVersion":"1.0"' "$stdout_file" >/dev/null || {
    printf 'error: CLI stdout schemaVersion mismatch\n' >&2
    return 1
  }
  grep -F "\"exitCode\":$expected_exit" "$stdout_file" >/dev/null || {
    printf 'error: CLI stdout exitCode mismatch\n' >&2
    return 1
  }
}

cmake_args=(
  --fresh -S "$repo_root/cpp" -B "$build_dir"
  -DCMAKE_BUILD_TYPE=Release
  -DBUILD_SHARED_LIBS=OFF
  -DKICAD_INTEROP_CPP_BUILD_TESTS=ON
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
)
$fetch_deps && cmake_args+=(-DKICAD_INTEROP_CPP_FETCH_DEPS=ON)
cmake "${cmake_args[@]}"
cmake --build "$build_dir" --parallel
ctest --test-dir "$build_dir" --output-on-failure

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
grep -F '"os":"linux"' "$tmp_root/cli-stdout" >/dev/null
grep -F "\"arch\":\"$target_arch\"" "$tmp_root/cli-stdout" >/dev/null
run_cli "$cli_path" 0 inspect --input "$repo_root/tlp250.kicad_sym"

conversion_output="$tmp_root/tlp250.symbol-ir.json"
run_cli "$cli_path" 0 convert --input "$repo_root/tlp250.kicad_sym" --format symbol-ir-json --output "$conversion_output"
[[ -s $conversion_output ]] || { printf 'error: representative conversion output is empty\n' >&2; exit 1; }
run_cli "$cli_path" 1 convert --input "$repo_root/MY-STM32/MY-STM32.kicad_sch" --format symbol-ir-json
run_cli "$cli_path" 2 --bad-option
run_cli "$cli_path" 3 inspect --input "$repo_root/does-not-exist.kicad_sym"

mkdir -p "$dist_dir"
package_dir="$tmp_root/package"
mkdir "$package_dir"
install -m 0755 "$cli_path" "$package_dir/kicad-symbol-toolkit"
install -m 0644 "$repo_root/cpp/THIRD-PARTY-NOTICES.txt" "$package_dir/THIRD-PARTY-NOTICES.txt"
(
  cd "$package_dir"
  sha256sum kicad-symbol-toolkit THIRD-PARTY-NOTICES.txt >SHA256SUMS
)
rm -f "$archive_path" "$sidecar_path"
tar -C "$package_dir" -czf "$archive_path" .
(
  cd "$dist_dir"
  sha256sum "$archive_name" >"$(basename "$sidecar_path")"
)
archive_hash=$(sha256sum "$archive_path" | awk '{print $1}')

unpack_dir="$tmp_root/unpacked"
mkdir "$unpack_dir"
tar -C "$unpack_dir" -xzf "$archive_path"
actual_files=$(find "$unpack_dir" -mindepth 1 -maxdepth 1 -type f -printf '%f\n' | sort)
expected_files=$'SHA256SUMS\nTHIRD-PARTY-NOTICES.txt\nkicad-symbol-toolkit'
[[ $actual_files == "$expected_files" ]] || { printf 'error: archive content differs from fixed contract\n' >&2; exit 1; }
(
  cd "$unpack_dir"
  sha256sum -c SHA256SUMS
)
run_cli "$unpack_dir/kicad-symbol-toolkit" 0 --version
grep -F '"os":"linux"' "$tmp_root/cli-stdout" >/dev/null
grep -F "\"arch\":\"$target_arch\"" "$tmp_root/cli-stdout" >/dev/null
run_cli "$unpack_dir/kicad-symbol-toolkit" 0 inspect --input "$repo_root/tlp250.kicad_sym"

mkdir -p "$(dirname "$report")"
generated_at=$(date -u +'%Y-%m-%dT%H:%M:%SZ')
printf '{\n' >"$report"
printf '  "schemaVersion": "1.0",\n' >>"$report"
printf '  "status": "pass",\n' >>"$report"
printf '  "platform": {"os": "linux", "distro": "%s", "arch": "%s"},\n' "$distro" "$target_arch" >>"$report"
printf '  "archive": "%s",\n' "$archive_name" >>"$report"
printf '  "archiveSha256": "%s",\n' "$archive_hash" >>"$report"
printf '  "generatedAtUtc": "%s"\n' "$generated_at" >>"$report"
printf '}\n' >>"$report"

printf '%s %s release gate passed: %s\n' "$distro" "$target_arch" "$archive_path"
printf 'Report: %s\n' "$report"
