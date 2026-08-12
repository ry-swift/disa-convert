param(
  [string]$BuildDir = "cpp/build-win",
  [string]$DistDir = "dist-cpp",
  [string]$Report = "",
  [string]$Generator = "Visual Studio 17 2022",
  [ValidateSet("x64", "ARM64")]
  [string]$Arch = "x64",
  [switch]$FetchDeps
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
if (Test-Path Variable:PSNativeCommandUseErrorActionPreference) {
  $PSNativeCommandUseErrorActionPreference = $false
}

$repoRoot = Split-Path -Parent $PSScriptRoot
Set-Location $repoRoot

function Resolve-RepoPath {
  param([string]$Path)
  if ([System.IO.Path]::IsPathRooted($Path)) { return $Path }
  return Join-Path $repoRoot $Path
}

function Invoke-Checked {
  param([string]$Name, [string]$FilePath, [string[]]$Arguments)
  & $FilePath @Arguments
  if ($LASTEXITCODE -ne 0) {
    throw "$Name failed with exit code $LASTEXITCODE."
  }
  $script:completedStages += $Name
}

function Invoke-Cli {
  param(
    [string]$Name,
    [string]$CliPath,
    [string[]]$Arguments,
    [int]$ExpectedExitCode,
    [string]$ExpectedOs = "",
    [string]$ExpectedArch = ""
  )

  $stdoutFile = New-TemporaryFile
  $stderrFile = New-TemporaryFile
  try {
    & $CliPath @Arguments > $stdoutFile 2> $stderrFile
    $actualExitCode = if ($null -eq $LASTEXITCODE) { 0 } else { $LASTEXITCODE }
    $stdout = Get-Content -Raw -Path $stdoutFile
    if ($actualExitCode -ne $ExpectedExitCode) {
      throw "$Name expected exit $ExpectedExitCode but got $actualExitCode."
    }
    try {
      $json = $stdout | ConvertFrom-Json
    } catch {
      throw "$Name stdout is not valid JSON: $($_.Exception.Message)"
    }
    if ($json.schemaVersion -ne "1.0" -or $json.exitCode -ne $ExpectedExitCode) {
      throw "$Name returned an incompatible stdout contract."
    }
    if ($ExpectedOs -and $json.document.os -ne $ExpectedOs) {
      throw "$Name expected document.os=$ExpectedOs but got $($json.document.os)."
    }
    if ($ExpectedArch -and $json.document.arch -ne $ExpectedArch) {
      throw "$Name expected document.arch=$ExpectedArch but got $($json.document.arch)."
    }
    $script:completedStages += $Name
    return $json
  } finally {
    Remove-Item -Force -ErrorAction SilentlyContinue $stdoutFile, $stderrFile
  }
}

if ($env:OS -ne "Windows_NT") {
  throw "Windows release smoke must run on a real Windows_NT host."
}

$hostArch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString().ToLowerInvariant()
$expectedHostArch = if ($Arch -eq "x64") { "x64" } else { "arm64" }
$targetArch = if ($Arch -eq "x64") { "x86_64" } else { "arm64" }
if ($hostArch -ne $expectedHostArch) {
  throw "Requested $Arch build requires a matching $expectedHostArch host; current host is $hostArch."
}

$BuildDir = Resolve-RepoPath $BuildDir
$DistDir = Resolve-RepoPath $DistDir
if (-not $Report) {
  $Report = ".planning/validation/windows-$targetArch-cpp-smoke-report.json"
}
$Report = Resolve-RepoPath $Report
$archiveName = if ($Arch -eq "x64") {
  "kicad-symbol-toolkit-0.1.0-windows-x86_64.zip"
} else {
  "kicad-symbol-toolkit-0.1.0-windows-arm64.zip"
}
$archivePath = Join-Path $DistDir $archiveName
$sidecarPath = "$archivePath.sha256"
$packageDir = Join-Path $BuildDir "package-windows-$targetArch"
$builtExe = Join-Path $BuildDir "Release/kicad-symbol-toolkit.exe"
$completedStages = @()
Remove-Item -Force -ErrorAction SilentlyContinue $Report

try {
  $configureArgs = @(
    "--fresh", "-S", "cpp", "-B", $BuildDir,
    "-G", $Generator, "-A", $Arch,
    "-DCMAKE_BUILD_TYPE=Release",
    "-DBUILD_SHARED_LIBS=OFF",
    "-DKICAD_INTEROP_CPP_BUILD_TESTS=ON",
    "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"
  )
  if ($FetchDeps) { $configureArgs += "-DKICAD_INTEROP_CPP_FETCH_DEPS=ON" }
  Invoke-Checked "cmake configure" "cmake" $configureArgs
  Invoke-Checked "cmake Release build" "cmake" @("--build", $BuildDir, "--config", "Release", "--parallel")
  Invoke-Checked "CTest Release" "ctest" @("--test-dir", $BuildDir, "-C", "Release", "--output-on-failure")

  if (-not (Test-Path -Path $builtExe -PathType Leaf)) {
    throw "Built CLI not found: $builtExe"
  }

  $headers = (& dumpbin /headers $builtExe 2>&1 | Out-String)
  if ($LASTEXITCODE -ne 0) { throw "dumpbin architecture audit failed." }
  $machinePattern = if ($Arch -eq "x64") { "8664 machine \(x64\)" } else { "AA64 machine \(ARM64\)" }
  if ($headers -notmatch $machinePattern) {
    throw "PE architecture does not match requested $Arch target."
  }
  $completedStages += "PE architecture audit"

  $dependents = (& dumpbin /dependents $builtExe 2>&1 | Out-String)
  if ($LASTEXITCODE -ne 0) { throw "dumpbin dependency audit failed." }
  if ($dependents -match "(?i)(vcruntime|msvcp|pugixml).*\.dll") {
    throw "Release CLI still depends on a forbidden C++ runtime or pugixml DLL."
  }
  $completedStages += "PE dependency audit"

  [void](Invoke-Cli "version" $builtExe @("--version") 0 "windows" $targetArch)
  [void](Invoke-Cli "representative inspect" $builtExe @("inspect", "--input", "tlp250.kicad_sym") 0)

  $smokeOutput = Join-Path $BuildDir "smoke-output/tlp250.symbol-ir.json"
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $smokeOutput) | Out-Null
  [void](Invoke-Cli "representative conversion" $builtExe @(
      "convert", "--input", "tlp250.kicad_sym", "--format", "symbol-ir-json", "--output", $smokeOutput
    ) 0)
  if (-not (Test-Path -Path $smokeOutput -PathType Leaf) -or (Get-Item $smokeOutput).Length -eq 0) {
    throw "Representative conversion did not publish a non-empty output file."
  }
  [void](Invoke-Cli "exit code 1" $builtExe @(
      "convert", "--input", "MY-STM32/MY-STM32.kicad_sch", "--format", "symbol-ir-json"
    ) 1)
  [void](Invoke-Cli "exit code 2" $builtExe @("--bad-option") 2)
  [void](Invoke-Cli "exit code 3" $builtExe @("inspect", "--input", "does-not-exist.kicad_sym") 3)

  New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
  Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $packageDir
  Remove-Item -Force -ErrorAction SilentlyContinue $archivePath, $sidecarPath
  New-Item -ItemType Directory -Path $packageDir | Out-Null
  Copy-Item -Path $builtExe -Destination (Join-Path $packageDir "kicad-symbol-toolkit.exe")
  Copy-Item -Path "cpp/THIRD-PARTY-NOTICES.txt" -Destination $packageDir

  $checksumLines = @("kicad-symbol-toolkit.exe", "THIRD-PARTY-NOTICES.txt") | ForEach-Object {
    $hash = (Get-FileHash -Algorithm SHA256 -Path (Join-Path $packageDir $_)).Hash.ToLowerInvariant()
    "$hash  $_"
  }
  $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
  [System.IO.File]::WriteAllLines((Join-Path $packageDir "SHA256SUMS"), $checksumLines, $utf8NoBom)
  Compress-Archive -Path (Join-Path $packageDir "*") -DestinationPath $archivePath

  $archiveHash = (Get-FileHash -Algorithm SHA256 -Path $archivePath).Hash.ToLowerInvariant()
  [System.IO.File]::WriteAllText($sidecarPath, "$archiveHash  $archiveName`n", $utf8NoBom)
  $completedStages += "package and SHA-256"

  $unpackDir = Join-Path $BuildDir "unpacked-windows-$targetArch"
  Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $unpackDir
  Expand-Archive -Path $archivePath -DestinationPath $unpackDir
  $actualFiles = @((Get-ChildItem -File -Path $unpackDir | Sort-Object Name).Name)
  $expectedFiles = @("kicad-symbol-toolkit.exe", "SHA256SUMS", "THIRD-PARTY-NOTICES.txt") | Sort-Object
  if (($actualFiles -join "`n") -ne ($expectedFiles -join "`n")) {
    throw "Archive content differs from the fixed package contract."
  }
  foreach ($line in Get-Content -Path (Join-Path $unpackDir "SHA256SUMS")) {
    if ($line -notmatch "^([0-9a-f]{64})  (kicad-symbol-toolkit\.exe|THIRD-PARTY-NOTICES\.txt)$") {
      throw "Invalid SHA256SUMS entry: $line"
    }
    $actualHash = (Get-FileHash -Algorithm SHA256 -Path (Join-Path $unpackDir $Matches[2])).Hash.ToLowerInvariant()
    if ($actualHash -ne $Matches[1]) { throw "Package checksum mismatch for $($Matches[2])." }
  }
  $unpackedExe = Join-Path $unpackDir "kicad-symbol-toolkit.exe"
  [void](Invoke-Cli "unpacked version" $unpackedExe @("--version") 0 "windows" $targetArch)
  [void](Invoke-Cli "unpacked representative inspect" $unpackedExe @(
      "inspect", "--input", (Resolve-Path "tlp250.kicad_sym").Path
    ) 0)

  $reportDir = Split-Path -Parent $Report
  if ($reportDir) { New-Item -ItemType Directory -Force -Path $reportDir | Out-Null }
  [ordered]@{
    schemaVersion = "1.0"
    status = "pass"
    platform = [ordered]@{ os = "windows"; arch = $targetArch; hostArch = $hostArch }
    archive = $archiveName
    archiveSha256 = $archiveHash
    completedStages = $completedStages
    generatedAtUtc = [DateTime]::UtcNow.ToString("o")
  } | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 -Path $Report
  Write-Host "Windows $targetArch release gate passed: $archivePath"
  Write-Host "Report: $Report"
} catch {
  Write-Error "Windows $targetArch release gate failed after $($completedStages.Count) stages: $($_.Exception.Message)"
  exit 1
}
