param(
  [string]$BuildDir = "cpp/build-win",
  [string]$DistDir = "dist-cpp",
  [string]$ExePath = "",
  [string]$Report = ".planning/validation/windows-cpp-smoke-report.json",
  [string]$Generator = "Visual Studio 17 2022",
  [string]$Arch = "x64",
  [switch]$FetchDeps,
  [switch]$SkipBuild,
  [switch]$AllowSkip
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
if (Test-Path Variable:PSNativeCommandUseErrorActionPreference) {
  $PSNativeCommandUseErrorActionPreference = $false
}

$plannedStages = @(
  "cmake configure",
  "cmake build",
  "copy release exe",
  "ctest release",
  "version",
  "help",
  "tlp250 inspect",
  "4xxx inspect",
  "74xGxx inspect",
  "DISA JSON inspect",
  "DISA XML inspect",
  "MY-STM32 schematic inspect",
  "tlp250 symbol json",
  "4xxx kicad export",
  "DISA JSON to KiCad symbol",
  "DFOO XML to GFTP footprint",
  "unsupported export exits 1",
  "unknown argument exits 2",
  "missing input exits 3"
)

function Get-PlatformInfo {
  return [ordered]@{
    os = if ($env:OS -eq "Windows_NT") { "windows" } else { "non-windows" }
    arch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
    psVersion = $PSVersionTable.PSVersion.ToString()
  }
}

function Write-SmokeReport {
  param([object]$Payload)
  $reportDir = Split-Path -Parent $Report
  if ($reportDir) {
    New-Item -ItemType Directory -Force -Path $reportDir | Out-Null
  }
  $Payload | ConvertTo-Json -Depth 8 | Set-Content -Encoding UTF8 -Path $Report
}

function Invoke-Stage {
  param(
    [string]$Name,
    [string]$FilePath,
    [string[]]$Arguments,
    [int]$ExpectedExitCode = 0,
    [switch]$RequireJson
  )

  $stdoutFile = New-TemporaryFile
  $stderrFile = New-TemporaryFile
  try {
    & $FilePath @Arguments > $stdoutFile 2> $stderrFile
    $actualExitCode = if ($null -eq $LASTEXITCODE) { 0 } else { $LASTEXITCODE }
    $stdout = Get-Content -Raw -Path $stdoutFile
    $stderr = Get-Content -Raw -Path $stderrFile
    $failures = @()
    $jsonExitCode = $null
    $ok = $null
    $schemaVersion = $null

    if ($actualExitCode -ne $ExpectedExitCode) {
      $failures += "expected exit $ExpectedExitCode but got $actualExitCode"
    }
    if ($RequireJson) {
      try {
        $json = $stdout | ConvertFrom-Json
        $jsonExitCode = $json.exitCode
        $ok = $json.ok
        $schemaVersion = $json.schemaVersion
        if ($schemaVersion -ne "1.0") { $failures += "schemaVersion is not 1.0" }
        if ($jsonExitCode -ne $ExpectedExitCode) { $failures += "json exitCode does not match expected exit" }
      } catch {
        $failures += "stdout is not valid JSON: $($_.Exception.Message)"
      }
    }

    return [ordered]@{
      name = $Name
      command = @($FilePath) + $Arguments
      expectedExitCode = $ExpectedExitCode
      actualExitCode = $actualExitCode
      jsonExitCode = $jsonExitCode
      ok = $ok
      schemaVersion = $schemaVersion
      status = if ($failures.Count -eq 0) { "pass" } else { "fail" }
      stdout = $stdout.Trim()
      stderr = $stderr.Trim()
      failures = $failures
    }
  } finally {
    Remove-Item -Force -ErrorAction SilentlyContinue $stdoutFile, $stderrFile
  }
}

function Complete-WithReport {
  param([array]$Stages, [string]$Message)
  $failedStages = @($Stages | Where-Object { $_.status -ne "pass" })
  $payload = @{
    schemaVersion = "1.0"
    status = if ($failedStages.Count -eq 0) { "pass" } else { "fail" }
    message = $Message
    platform = $platform
    exePath = (Resolve-Path -Path $ExePath -ErrorAction SilentlyContinue).Path
    plannedStageCount = $plannedStages.Count
    plannedStages = $plannedStages
    stageCount = $Stages.Count
    passedCount = @($Stages | Where-Object { $_.status -eq "pass" }).Count
    stages = $Stages
  }
  Write-SmokeReport $payload
  return $failedStages.Count
}

$platform = Get-PlatformInfo
if ($env:OS -ne "Windows_NT") {
  if (-not $AllowSkip) {
    throw "Windows x64 smoke must run on Windows_NT. Pass -AllowSkip only to write a skipped report on non-Windows hosts."
  }
  if ([string]::IsNullOrWhiteSpace($ExePath)) {
    $ExePath = Join-Path $DistDir "kicad-symbol-toolkit-win-x64.exe"
  }
  Write-SmokeReport @{
    schemaVersion = "1.0"
    status = "skipped"
    message = "Windows x64 smoke requires Windows_NT; current host is $($platform.os)/$($platform.arch)."
    platform = $platform
    exePath = (Resolve-Path -Path $ExePath -ErrorAction SilentlyContinue).Path
    plannedStageCount = $plannedStages.Count
    plannedStages = $plannedStages
    stageCount = 0
    passedCount = 0
    stages = @()
  }
  Write-Host "skipped: Windows x64 smoke requires Windows_NT"
  exit 0
}

if ([string]::IsNullOrWhiteSpace($ExePath)) {
  $ExePath = Join-Path $DistDir "kicad-symbol-toolkit-win-x64.exe"
}

$stages = @()

if (-not $SkipBuild) {
  $configureArgs = @("-S", "cpp", "-B", $BuildDir, "-G", $Generator, "-A", $Arch, "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON")
  if ($FetchDeps) {
    $configureArgs += "-DKICAD_INTEROP_CPP_FETCH_DEPS=ON"
  }
  $configureStage = Invoke-Stage -Name "cmake configure" -FilePath "cmake" -Arguments $configureArgs
  $stages += $configureStage
  if ($configureStage.status -ne "pass") {
    [void](Complete-WithReport -Stages $stages -Message "Windows x64 smoke failed during configure.")
    Write-Error "Windows x64 smoke failed during configure; see $Report"
    exit 1
  }
  $buildStage = Invoke-Stage -Name "cmake build" -FilePath "cmake" -Arguments @("--build", $BuildDir, "--config", "Release", "--target", "kicad-symbol-toolkit")
  $stages += $buildStage
  if ($buildStage.status -ne "pass") {
    [void](Complete-WithReport -Stages $stages -Message "Windows x64 smoke failed during build.")
    Write-Error "Windows x64 smoke failed during build; see $Report"
    exit 1
  }
  New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
  $builtExe = Join-Path $BuildDir "Release/kicad-symbol-toolkit.exe"
  $copyFailures = @()
  if (-not (Test-Path -Path $builtExe)) {
    $copyFailures += "built exe not found: $builtExe"
  } else {
    Copy-Item -Force -Path $builtExe -Destination $ExePath
  }
  $copyStage = [ordered]@{
    name = "copy release exe"
    command = @("Copy-Item", $builtExe, $ExePath)
    expectedExitCode = 0
    actualExitCode = if ($copyFailures.Count -eq 0) { 0 } else { 1 }
    jsonExitCode = $null
    ok = $null
    schemaVersion = $null
    status = if ($copyFailures.Count -eq 0) { "pass" } else { "fail" }
    stdout = ""
    stderr = ""
    failures = $copyFailures
  }
  $stages += $copyStage
  if ($copyStage.status -ne "pass") {
    [void](Complete-WithReport -Stages $stages -Message "Windows x64 smoke failed while copying the release exe.")
    Write-Error "Windows x64 smoke failed while copying the release exe; see $Report"
    exit 1
  }
}

$stages += Invoke-Stage -Name "ctest release" -FilePath "ctest" -Arguments @("--test-dir", $BuildDir, "-C", "Release", "--output-on-failure")

$smokeOutputDir = Join-Path $BuildDir "smoke-output"
New-Item -ItemType Directory -Force -Path $smokeOutputDir | Out-Null
$dfooGftpOutput = Join-Path $smokeOutputDir "BUSPCI.gftp"

$successCases = @(
  @("version", @("--version")),
  @("help", @("--help")),
  @("tlp250 inspect", @("inspect", "--input", "tlp250.kicad_sym")),
  @("4xxx inspect", @("inspect", "--input", "4xxx")),
  @("74xGxx inspect", @("inspect", "--input", "74xGxx")),
  @("DISA JSON inspect", @("inspect", "--input", "video_schlib_VCC.json.dsym", "--input-format", "disa-json-dsym")),
  @("DISA XML inspect", @("inspect", "--input", "video_schlib_VCC.xml.dsym", "--input-format", "disa-xml-dsym")),
  @("MY-STM32 schematic inspect", @("inspect", "--input", "MY-STM32/MY-STM32.kicad_sch")),
  @("tlp250 symbol json", @("convert", "--input", "tlp250.kicad_sym", "--format", "symbol-ir-json")),
  @("4xxx kicad export", @("convert", "--input", "4xxx", "--format", "kicad-symbol-lib")),
  @("DISA JSON to KiCad symbol", @("convert", "--input", "video_schlib_VCC.json.dsym", "--input-format", "disa-json-dsym", "--format", "kicad-symbol-lib")),
  @("DFOO XML to GFTP footprint", @("convert", "--input", "BUSPCI.xml.dfoo", "--input-format", "disa-xml-dfoo", "--format", "gftp-footprint", "--output", $dfooGftpOutput))
)
foreach ($case in $successCases) {
  $stages += Invoke-Stage -Name $case[0] -FilePath $ExePath -Arguments $case[1] -ExpectedExitCode 0 -RequireJson
}

$failureCases = @(
  @("unsupported export exits 1", @("convert", "--input", "MY-STM32/MY-STM32.kicad_sch", "--format", "symbol-ir-json"), 1),
  @("unknown argument exits 2", @("--bad-option"), 2),
  @("missing input exits 3", @("inspect", "--input", "does-not-exist.kicad_sym"), 3)
)
foreach ($case in $failureCases) {
  $stages += Invoke-Stage -Name $case[0] -FilePath $ExePath -Arguments $case[1] -ExpectedExitCode $case[2] -RequireJson
}

$failedCount = Complete-WithReport -Stages $stages -Message "Windows x64 smoke completed."
if ($failedCount -gt 0) {
  Write-Error "Windows x64 smoke failed; see $Report"
  exit 1
}

Write-Host "Windows x64 smoke passed; report: $Report"
