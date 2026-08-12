#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)
build_dir="$repo_root/cpp/build-windows-x86_64-cross"
dist_dir="$repo_root/dist-cpp"
archive_name="kicad-symbol-toolkit-0.1.0-windows-x86_64-cross-build.zip"
archive_path="$dist_dir/$archive_name"
sidecar_path="$archive_path.sha256"
compiler=x86_64-w64-mingw32-g++
objdump=x86_64-w64-mingw32-objdump

for command in bsdtar cmake file "$compiler" "$objdump" shasum; do
  command -v "$command" >/dev/null || {
    printf 'error: required command not found: %s\n' "$command" >&2
    printf 'macOS: brew install mingw-w64\n' >&2
    exit 1
  }
done

cmake --fresh -S "$repo_root/cpp" -B "$build_dir" \
  -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
  -DCMAKE_CXX_COMPILER="$compiler" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_EXE_LINKER_FLAGS=-static \
  -DBUILD_SHARED_LIBS=OFF \
  -DKICAD_INTEROP_CPP_BUILD_TESTS=OFF \
  -DKICAD_INTEROP_CPP_FETCH_DEPS=ON
cmake --build "$build_dir" --target kicad-symbol-toolkit --parallel

exe="$build_dir/kicad-symbol-toolkit.exe"
test -s "$exe"
file "$exe" | grep -Eq 'PE32\+ executable.*x86-64'
"$objdump" -p "$exe" >"$build_dir/pe-dependencies.txt"
if grep -Eiq 'DLL Name: (libstdc\+\+|libgcc|libwinpthread|pugixml).*\.dll' "$build_dir/pe-dependencies.txt"; then
  printf 'error: cross-built EXE has a forbidden runtime dependency\n' >&2
  exit 1
fi

package="$build_dir/package"
mkdir -p "$package/bin" "$package/contracts" "$package/docs" "$dist_dir"
install -m 0755 "$exe" "$package/bin/kicad-symbol-toolkit.exe"
install -m 0644 "$repo_root/cpp/contracts/pc-stdout.schema.json" "$package/contracts/pc-stdout.schema.json"
install -m 0644 "$repo_root/docs/pc端使用指南.md" "$package/docs/客户接入指南.md"
install -m 0644 "$repo_root/examples/customer-java/ProcessBuilderExample.java" "$package/docs/ProcessBuilderExample.java"
install -m 0644 "$repo_root/cpp/THIRD-PARTY-NOTICES.txt" "$package/THIRD-PARTY-NOTICES.txt"
printf '%s\n' \
  'This Windows x86_64 PE was cross-built with MinGW-w64.' \
  'It passed static PE, dependency, archive, and checksum validation only.' \
  'Run scripts/windows-cpp-release-smoke.ps1 on a real Windows x64 host before production release.' \
  >"$package/CROSS-BUILD-NOTICE.txt"

(
  cd "$package"
  shasum -a 256 \
    bin/kicad-symbol-toolkit.exe \
    contracts/pc-stdout.schema.json \
    docs/客户接入指南.md \
    docs/ProcessBuilderExample.java \
    THIRD-PARTY-NOTICES.txt \
    CROSS-BUILD-NOTICE.txt >SHA256SUMS
  bsdtar -a -cf "$archive_path" \
    bin contracts docs THIRD-PARTY-NOTICES.txt CROSS-BUILD-NOTICE.txt SHA256SUMS
)
(
  cd "$dist_dir"
  shasum -a 256 "$archive_name" >"$archive_name.sha256"
)

expected_files=$(printf '%s\n' \
  CROSS-BUILD-NOTICE.txt \
  SHA256SUMS \
  THIRD-PARTY-NOTICES.txt \
  bin/kicad-symbol-toolkit.exe \
  contracts/pc-stdout.schema.json \
  docs/ProcessBuilderExample.java \
  docs/客户接入指南.md | LC_ALL=C sort)
actual_files=$(bsdtar -tf "$archive_path" | LC_ALL=C sed '/\/$/d' | LC_ALL=C sort)
[[ $actual_files == "$expected_files" ]] || { printf 'error: archive content differs from contract\n' >&2; exit 1; }

printf 'EXE: %s\n' "$exe"
printf 'ZIP: %s\n' "$archive_path"
printf 'SHA256: %s\n' "$sidecar_path"
printf 'status: cross-built; Windows x64 smoke pending\n'
