param(
  [Parameter(Mandatory = $true)]
  [string]$ExePath,
  [string]$OutputDir = "dist-java",
  [string]$Report = ".planning/validation/windows-java-sdk-smoke-report.json",
  [switch]$AllowSkip
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
if (Test-Path Variable:PSNativeCommandUseErrorActionPreference) {
  $PSNativeCommandUseErrorActionPreference = $false
}

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$sdkName = "kicad-toolkit-java-sdk-1.0.0"
$jarPath = Join-Path $repoRoot "java/target/kicad-toolkit-client-1.0.0.jar"
$schemaPath = Join-Path $repoRoot "cpp/contracts/pc-stdout.schema.json"
$readmePath = Join-Path $repoRoot "java/README.md"
$noticesPath = Join-Path $repoRoot "java/THIRD-PARTY-NOTICES.txt"
$outputRoot = Join-Path $repoRoot $OutputDir
$sdkRoot = Join-Path $outputRoot $sdkName
$zipPath = Join-Path $outputRoot "$sdkName.zip"

function Write-Report([string]$Status, [string]$Message) {
  $reportPath = Join-Path $repoRoot $Report
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $reportPath) | Out-Null
  @{
    schemaVersion = "1.0"
    status = $Status
    message = $Message
    platform = [System.Runtime.InteropServices.RuntimeInformation]::OSDescription
    architecture = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
    exePath = $ExePath
    jarPath = $jarPath
    sdkZip = $zipPath
  } | ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 -Path $reportPath
}

if ($env:OS -ne "Windows_NT") {
  if (-not $AllowSkip) { throw "Java SDK smoke 必须在 Windows_NT x64 主机运行。" }
  Write-Report "skipped" "Java SDK smoke requires Windows_NT x64."
  Write-Host "skipped: Java SDK smoke requires Windows_NT x64"
  exit 0
}
if ([System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString() -ne "X64") {
  throw "Java SDK smoke 要求 Windows x64。"
}

$ExePath = (Resolve-Path -Path $ExePath).Path
& java -version 2>&1 | Out-String | Tee-Object -Variable javaVersion | Out-Null
if ($LASTEXITCODE -ne 0 -or $javaVersion -notmatch 'version "17[.]') {
  throw "需要 JDK 17；实际输出: $javaVersion"
}
& mvn -version | Out-String | Tee-Object -Variable mavenVersion | Out-Null
if ($LASTEXITCODE -ne 0 -or $mavenVersion -notmatch 'Apache Maven ([0-9]+)[.]([0-9]+)') {
  throw "无法读取 Maven 版本；需要 3.9+，实际输出: $mavenVersion"
}
$mavenMajor = [int]$Matches[1]
$mavenMinor = [int]$Matches[2]
if ($mavenMajor -lt 3 -or ($mavenMajor -eq 3 -and $mavenMinor -lt 9)) {
  throw "需要 Maven 3.9+；实际输出: $mavenVersion"
}

Push-Location $repoRoot
try {
  & mvn -f java/pom.xml clean verify "-Dtoolkit.exe=$ExePath" "-Dtoolkit.fixtures=$repoRoot"
  if ($LASTEXITCODE -ne 0) { throw "mvn clean verify 失败。" }

  $entries = & jar tf $jarPath
  if ($LASTEXITCODE -ne 0) { throw "jar tf 失败。" }
  if ($entries -match '[.]exe$') { throw "JAR 不得包含 EXE。" }
  if ($entries -match '^(tools/jackson|com/fasterxml/jackson)/') { throw "发现未重定位的 Jackson class。" }
  if (@($entries | Where-Object { $_ -match '^com/xpeedic/kicad/toolkit/internal/jackson/' }).Count -eq 0) {
    throw "JAR 缺少重定位的 Jackson class。"
  }

  $missingDependencies = & jdeps --multi-release base --missing-deps $jarPath 2>&1
  if ($LASTEXITCODE -ne 0 -or $missingDependencies) {
    throw "jdeps 发现未解析依赖: $missingDependencies"
  }
  & jdeps --multi-release base --ignore-missing-deps -summary $jarPath
  if ($LASTEXITCODE -ne 0) { throw "jdeps summary 失败。" }

  if (Test-Path $sdkRoot) { Remove-Item -Recurse -Force $sdkRoot }
  if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
  New-Item -ItemType Directory -Force -Path (Join-Path $sdkRoot "lib"), (Join-Path $sdkRoot "bin"), (Join-Path $sdkRoot "contract") | Out-Null
  Copy-Item $jarPath (Join-Path $sdkRoot "lib/kicad-toolkit-client-1.0.0.jar")
  Copy-Item $ExePath (Join-Path $sdkRoot "bin/kicad-symbol-toolkit-win-x64.exe")
  Copy-Item $schemaPath (Join-Path $sdkRoot "contract/pc-stdout.schema.json")
  Copy-Item $readmePath (Join-Path $sdkRoot "README.md")
  Copy-Item $noticesPath (Join-Path $sdkRoot "THIRD-PARTY-NOTICES.txt")

  $clientSource = Join-Path $outputRoot "SdkSmoke.java"
  @'
import com.xpeedic.kicad.toolkit.*;
import java.nio.file.Path;
public class SdkSmoke {
  public static void main(String[] args) throws Exception {
    ToolkitResult result = new KiCadToolkitClient(ToolkitConfig.defaults(Path.of(args[0]))).version();
    if (!result.ok() || !"1.0".equals(result.schemaVersion())) throw new IllegalStateException("version failed");
  }
}
'@ | Set-Content -Encoding UTF8 -Path $clientSource
  & javac -encoding UTF-8 -cp $jarPath -d $outputRoot $clientSource
  if ($LASTEXITCODE -ne 0) { throw "客户样例 javac 失败。" }
  & java -cp "$jarPath;$outputRoot" SdkSmoke $ExePath
  if ($LASTEXITCODE -ne 0) { throw "客户样例运行失败。" }
  Remove-Item -Force $clientSource, (Join-Path $outputRoot "SdkSmoke.class")

  Compress-Archive -Path (Join-Path $sdkRoot "*") -DestinationPath $zipPath
  Write-Report "pass" "Java 17 JAR、真实 Windows x64 EXE、jdeps、客户样例与 SDK ZIP smoke passed."
  Write-Host "Windows Java SDK smoke passed: $zipPath"
} catch {
  Write-Report "fail" $_.Exception.Message
  throw
} finally {
  Pop-Location
}
