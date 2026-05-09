import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const rootDir = resolve(fileURLToPath(new URL('..', import.meta.url)));
const packageJson = JSON.parse(readFileSync(resolve(rootDir, 'package.json'), 'utf8'));
const MAX_ENTRY_COUNT = 140;
const MAX_PACKED_BYTES = 180 * 1024;
const MAX_UNPACKED_BYTES = 900 * 1024;
const MAX_MINIFIED_JS_LINES = 20;
const forbiddenEntries = [
  'dist/web/',
  'dist-web/',
  'dist-web-modules/',
  'src/',
  'tests/',
  '.planning/',
  'docs/'
];

const packResult = runNpmPackDryRun();
const packedFiles = new Set(packResult.files.map((file) => normalizePackagePath(file.path)));
const failures = [
  ...validatePackageSize(packResult),
  ...validateForbiddenEntries(packedFiles),
  ...validatePublicEntrypoints(packedFiles),
  ...validateRuntimeJsMinified(packResult.files)
];

printPackSummary(packResult);

if (failures.length > 0) {
  throw new Error(`npm pack dry-run 边界校验失败：\n${failures.map((failure) => `- ${failure}`).join('\n')}`);
}

function runNpmPackDryRun() {
  const output = execFileSync('npm', ['--cache', './.cache/npm-pack', 'pack', '--dry-run', '--json'], {
    cwd: rootDir,
    encoding: 'utf8',
    timeout: 30000
  });
  const parsed = JSON.parse(output);
  const firstPackage = Array.isArray(parsed) ? parsed[0] : undefined;

  if (!firstPackage || !Array.isArray(firstPackage.files)) {
    throw new Error('npm pack --dry-run --json 没有返回可识别的 files 列表。');
  }

  return firstPackage;
}

function validatePackageSize(packResult) {
  const failures = [];
  if (packResult.entryCount > MAX_ENTRY_COUNT) {
    failures.push(`条目数 ${packResult.entryCount} 超过预算 ${MAX_ENTRY_COUNT}`);
  }
  if (packResult.size > MAX_PACKED_BYTES) {
    failures.push(`压缩包体积 ${formatKb(packResult.size)}KB 超过预算 ${formatKb(MAX_PACKED_BYTES)}KB`);
  }
  if (packResult.unpackedSize > MAX_UNPACKED_BYTES) {
    failures.push(`解压体积 ${formatKb(packResult.unpackedSize)}KB 超过预算 ${formatKb(MAX_UNPACKED_BYTES)}KB`);
  }
  return failures;
}

function validateForbiddenEntries(packedFiles) {
  return [...packedFiles]
    .filter((filePath) => forbiddenEntries.some((entry) => filePath === entry.slice(0, -1) || filePath.startsWith(entry)))
    .map((filePath) => `压缩包包含禁止发布路径：${filePath}`);
}

function validatePublicEntrypoints(packedFiles) {
  const requiredEntrypoints = new Set([
    packageJson.main,
    packageJson.module,
    packageJson.types,
    ...Object.values(packageJson.bin ?? {}),
    ...collectExportTargets(packageJson.exports)
  ].filter((entry) => typeof entry === 'string' && entry.length > 0));

  return [...requiredEntrypoints]
    .map(normalizePackagePath)
    .filter((entry) => !packedFiles.has(entry))
    .map((entry) => `公开入口未进入压缩包：${entry}`);
}

function validateRuntimeJsMinified(files) {
  return files
    .map((file) => normalizePackagePath(file.path))
    .filter((filePath) => filePath.endsWith('.js'))
    .flatMap((filePath) => {
      const absolutePath = resolve(rootDir, filePath);
      if (!existsSync(absolutePath)) {
        return [`JS 入口不存在，无法校验压缩状态：${filePath}`];
      }

      const content = readFileSync(absolutePath, 'utf8');
      const lineCount = content.split('\n').filter((line) => line.trim() !== '').length;
      const failures = [];
      if (lineCount > MAX_MINIFIED_JS_LINES) {
        failures.push(`JS 产物未压缩或仍可读：${filePath} (${lineCount} 行)`);
      }
      if (content.includes('sourceMappingURL')) {
        failures.push(`JS 产物包含 sourceMappingURL：${filePath}`);
      }
      return failures;
    });
}

function collectExportTargets(exportsField) {
  if (!exportsField || typeof exportsField !== 'object') {
    return [];
  }

  return Object.values(exportsField).flatMap((entry) => {
    if (typeof entry === 'string') {
      return [entry];
    }
    if (!entry || typeof entry !== 'object') {
      return [];
    }
    return Object.values(entry).filter((value) => typeof value === 'string');
  });
}

function printPackSummary(packResult) {
  console.log('\nNPM package dry-run gate');
  console.table([{
    name: packResult.name,
    version: packResult.version,
    entries: packResult.entryCount,
    packedKb: formatKb(packResult.size),
    unpackedKb: formatKb(packResult.unpackedSize)
  }]);
}

function normalizePackagePath(entry) {
  return entry.replace(/^\.\//u, '').replace(/^package\//u, '');
}

function formatKb(bytes) {
  return Math.round((Number(bytes) / 1024) * 1000) / 1000;
}
