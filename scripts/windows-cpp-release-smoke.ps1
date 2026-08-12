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

$osInfo = Get-CimInstance -ClassName Win32_OperatingSystem
$osVersion = [version]$osInfo.Version
if ([int]$osInfo.ProductType -ne 1 -or [string]$osInfo.Caption -match "(?i)server") {
  throw "Windows Server is not eligible; a Windows client workstation is required."
}
if ($osVersion.Major -ne 10) {
  throw "Unsupported Windows client version $($osInfo.Version); require Windows 10 or Windows 11."
}
$clientRelease = if ($osVersion.Build -ge 22000) { "Windows 11" } else { "Windows 10" }
if ($Arch -eq "ARM64" -and $clientRelease -ne "Windows 11") {
  throw "Windows ARM64 release evidence requires Windows 11; detected $clientRelease."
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
$javaProcessBuilderGate = [ordered]@{
  required = $Arch -eq "x64"
  status = "not-required"
  compiler = ""
}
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
  [void](Invoke-Cli "representative validate" $builtExe @("validate", "--input", "tlp250.kicad_sym") 0)

  $smokeOutput = Join-Path $BuildDir "smoke-output/tlp250.symbol-ir.json"
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $smokeOutput) | Out-Null
  [void](Invoke-Cli "representative conversion" $builtExe @(
      "convert", "--input", "tlp250.kicad_sym", "--format", "symbol-ir-json", "--output", $smokeOutput
    ) 0)
  if (-not (Test-Path -Path $smokeOutput -PathType Leaf) -or (Get-Item $smokeOutput).Length -eq 0) {
    throw "Representative conversion did not publish a non-empty output file."
  }

  $dsymOutput = Join-Path $BuildDir "smoke-output/video_schlib_VCC.gsym"
  [void](Invoke-Cli "DSYM to GSYM" $builtExe @(
      "convert", "--input", "video_schlib_VCC.json.dsym", "--input-format", "disa-json-dsym",
      "--format", "gsch-symbol-lib", "--output", $dsymOutput
    ) 0)
  if (-not (Test-Path -Path $dsymOutput -PathType Leaf) -or (Get-Item $dsymOutput).Length -eq 0) {
    throw "DSYM to GSYM did not publish a non-empty output file."
  }

  $dfooOutput = Join-Path $BuildDir "smoke-output/BUSPCI.gftp"
  [void](Invoke-Cli "DFOO to GFTP" $builtExe @(
      "convert", "--input", "BUSPCI.xml.dfoo", "--input-format", "disa-xml-dfoo",
      "--format", "gftp-footprint", "--output", $dfooOutput
    ) 0)
  if (-not (Test-Path -Path $dfooOutput -PathType Leaf) -or (Get-Item $dfooOutput).Length -eq 0) {
    throw "DFOO to GFTP did not publish a non-empty output file."
  }

  $utf8InputDir = Join-Path $BuildDir "中文 输入"
  $utf8OutputDir = Join-Path $BuildDir "中文 输出"
  New-Item -ItemType Directory -Force -Path $utf8InputDir, $utf8OutputDir | Out-Null
  $utf8Input = Join-Path $utf8InputDir "tlp250 示例.kicad_sym"
  $utf8Output = Join-Path $utf8OutputDir "tlp250 输出.json"
  Copy-Item -Force -Path "tlp250.kicad_sym" -Destination $utf8Input
  [void](Invoke-Cli "UTF-8 path conversion" $builtExe @(
      "convert", "--input", $utf8Input, "--format", "symbol-ir-json", "--output", $utf8Output
    ) 0)
  if (-not (Test-Path -Path $utf8Output -PathType Leaf) -or (Get-Item $utf8Output).Length -eq 0) {
    throw "UTF-8 path conversion did not publish a non-empty output file."
  }

  $protectedOutput = Join-Path $utf8OutputDir "失败不得覆盖.json"
  [System.IO.File]::WriteAllText($protectedOutput, "KEEP-EXISTING-OUTPUT`n", (New-Object System.Text.UTF8Encoding($false)))
  [void](Invoke-Cli "exit code 1 without overwrite" $builtExe @(
      "convert", "--input", "MY-STM32/MY-STM32.kicad_sch", "--format", "symbol-ir-json",
      "--output", $protectedOutput
    ) 1)
  if ([System.IO.File]::ReadAllText($protectedOutput) -ne "KEEP-EXISTING-OUTPUT`n") {
    throw "Failed conversion overwrote an existing output."
  }
  [void](Invoke-Cli "exit code 2" $builtExe @("--bad-option") 2)
  [void](Invoke-Cli "exit code 3" $builtExe @("inspect", "--input", "does-not-exist.kicad_sym") 3)
  [void](Invoke-Cli "max-bytes exit code 3" $builtExe @(
      "inspect", "--input", "tlp250.kicad_sym", "--max-bytes", "1"
    ) 3)

  New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
  Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $packageDir
  Remove-Item -Force -ErrorAction SilentlyContinue $archivePath, $sidecarPath
  New-Item -ItemType Directory -Path $packageDir | Out-Null
  New-Item -ItemType Directory -Path (Join-Path $packageDir "bin"), (Join-Path $packageDir "contracts"), (Join-Path $packageDir "docs") | Out-Null
  Copy-Item -Path $builtExe -Destination (Join-Path $packageDir "bin/kicad-symbol-toolkit.exe")
  Copy-Item -Path "cpp/contracts/pc-stdout.schema.json" -Destination (Join-Path $packageDir "contracts/pc-stdout.schema.json")
  Copy-Item -Path "docs/pc端使用指南.md" -Destination (Join-Path $packageDir "docs/客户接入指南.md")
  Copy-Item -Path "examples/customer-java/ProcessBuilderExample.java" -Destination (Join-Path $packageDir "docs/ProcessBuilderExample.java")
  Copy-Item -Path "cpp/THIRD-PARTY-NOTICES.txt" -Destination $packageDir

  $checksumPaths = @(
    "bin/kicad-symbol-toolkit.exe",
    "contracts/pc-stdout.schema.json",
    "docs/客户接入指南.md",
    "docs/ProcessBuilderExample.java",
    "THIRD-PARTY-NOTICES.txt"
  )
  $checksumLines = $checksumPaths | ForEach-Object {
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
  $actualFiles = @(Get-ChildItem -File -Recurse -Path $unpackDir | ForEach-Object {
      $_.FullName.Substring($unpackDir.Length + 1).Replace("\", "/")
    } | Sort-Object)
  $expectedFiles = @(
    "SHA256SUMS",
    "THIRD-PARTY-NOTICES.txt",
    "bin/kicad-symbol-toolkit.exe",
    "contracts/pc-stdout.schema.json",
    "docs/ProcessBuilderExample.java",
    "docs/客户接入指南.md"
  ) | Sort-Object
  if (($actualFiles -join "`n") -ne ($expectedFiles -join "`n")) {
    throw "Archive content differs from the fixed package contract."
  }
  foreach ($line in Get-Content -Path (Join-Path $unpackDir "SHA256SUMS")) {
    if ($line -notmatch "^([0-9a-f]{64})  (.+)$") {
      throw "Invalid SHA256SUMS entry: $line"
    }
    if ($checksumPaths -notcontains $Matches[2]) { throw "Unexpected SHA256SUMS path: $($Matches[2])." }
    $relativePath = $Matches[2].Replace("/", [System.IO.Path]::DirectorySeparatorChar)
    $actualHash = (Get-FileHash -Algorithm SHA256 -Path (Join-Path $unpackDir $relativePath)).Hash.ToLowerInvariant()
    if ($actualHash -ne $Matches[1]) { throw "Package checksum mismatch for $($Matches[2])." }
  }
  $unpackedExe = Join-Path $unpackDir "bin/kicad-symbol-toolkit.exe"
  [void](Invoke-Cli "unpacked version" $unpackedExe @("--version") 0 "windows" $targetArch)
  [void](Invoke-Cli "unpacked representative inspect" $unpackedExe @(
      "inspect", "--input", (Resolve-Path "tlp250.kicad_sym").Path
    ) 0)

  if ($Arch -eq "x64") {
    if (-not (Get-Command javac -ErrorAction SilentlyContinue) -or
        -not (Get-Command java -ErrorAction SilentlyContinue)) {
      throw "Windows x86_64 release gate requires JDK 8+ java and javac on PATH."
    }
    $javacVersion = (& javac -version 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $javacVersion -notmatch '^javac\s+(?:1\.)?(\d+)') {
      throw "Windows x86_64 release gate requires JDK 8+ javac on PATH."
    }
    $javacMajor = [int]$Matches[1]
    if ($javacMajor -lt 8) {
      throw "Windows x86_64 release gate requires JDK 8+; detected $javacVersion."
    }
    $javaSmokeDir = Join-Path $BuildDir "java-smoke"
    $javaClassesDir = Join-Path $javaSmokeDir "classes"
    $javaOutput = Join-Path $javaSmokeDir "tlp250.java.symbol-ir.json"
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $javaSmokeDir
    New-Item -ItemType Directory -Force -Path $javaClassesDir | Out-Null
    $javacArgs = if ($javacMajor -eq 8) {
      @("-encoding", "UTF-8", "-source", "8", "-target", "8", "-d", $javaClassesDir,
        (Join-Path $unpackDir "docs/ProcessBuilderExample.java"))
    } else {
      @("-encoding", "UTF-8", "--release", "8", "-d", $javaClassesDir,
        (Join-Path $unpackDir "docs/ProcessBuilderExample.java"))
    }
    Invoke-Checked "Java 8 example compile" "javac" $javacArgs
    Invoke-Checked "Java ProcessBuilder unpacked CLI smoke" "java" @(
      "-cp", $javaClassesDir, "ProcessBuilderExample", $unpackedExe,
      (Resolve-Path "tlp250.kicad_sym").Path, $javaOutput
    )
    if (-not (Test-Path -Path $javaOutput -PathType Leaf) -or (Get-Item $javaOutput).Length -eq 0) {
      throw "Java ProcessBuilder smoke did not publish a non-empty output file."
    }
    $javaProcessBuilderGate.status = "pass"
    $javaProcessBuilderGate.compiler = $javacVersion
  }

  $reportDir = Split-Path -Parent $Report
  if ($reportDir) { New-Item -ItemType Directory -Force -Path $reportDir | Out-Null }
  [ordered]@{
    schemaVersion = "1.0"
    status = "pass"
    platform = [ordered]@{
      os = "windows"
      arch = $targetArch
      hostArch = $hostArch
      clientRelease = $clientRelease
      version = $osInfo.Version
      buildNumber = $osInfo.BuildNumber
      caption = $osInfo.Caption
      productType = [int]$osInfo.ProductType
    }
    archive = $archiveName
    archiveSha256 = $archiveHash
    javaProcessBuilderGate = $javaProcessBuilderGate
    completedStages = $completedStages
    generatedAtUtc = [DateTime]::UtcNow.ToString("o")
  } | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 -Path $Report
  Write-Host "Windows $targetArch release gate passed: $archivePath"
  Write-Host "Report: $Report"
} catch {
  Write-Error "Windows $targetArch release gate failed after $($completedStages.Count) stages: $($_.Exception.Message)"
  exit 1
}
