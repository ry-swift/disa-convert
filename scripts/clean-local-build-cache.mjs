import { existsSync, lstatSync, readdirSync, rmSync } from 'node:fs';
import { isAbsolute, join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const DEFAULT_ROOT_DIR = resolve(fileURLToPath(new URL('..', import.meta.url)));
const ROOT_CACHE_TARGETS = ['dist', 'dist-api', 'dist-web', 'dist-web-modules', 'dist-exe', '.cache', '.vite', '.vitest', '.turbo'];
const WORKSPACE_PARENT_DIRS = ['packages', 'apps'];
const WORKSPACE_CACHE_TARGETS = ['dist', 'dist-cjs', '.cache', '.vite', '.vitest'];
const RECURSIVE_SKIP_DIRS = new Set(['.git', 'node_modules', '.pnpm-store', '.npm', '.yarn']);

export function cleanLocalBuildCache(rootDir = DEFAULT_ROOT_DIR, options = {}) {
  const root = resolve(rootDir);
  const dryRun = options.dryRun === true;

  assertDirectory(root, '项目根目录');

  const deleted = [];

  for (const target of ROOT_CACHE_TARGETS) {
    removePath(root, target, deleted, dryRun);
  }

  for (const parentDir of WORKSPACE_PARENT_DIRS) {
    removeWorkspaceTargets(root, parentDir, deleted, dryRun);
  }

  removeTsBuildInfoFiles(root, root, deleted, dryRun);

  return deleted;
}

function removeWorkspaceTargets(root, parentDirName, deleted, dryRun) {
  const parentDir = join(root, parentDirName);
  if (!existsSync(parentDir)) {
    return;
  }

  assertDirectory(parentDir, `${parentDirName} 工作区目录`);

  for (const entry of readdirSync(parentDir, { withFileTypes: true })) {
    if (!entry.isDirectory() || entry.isSymbolicLink()) {
      continue;
    }

    for (const target of WORKSPACE_CACHE_TARGETS) {
      removePath(root, join(parentDirName, entry.name, target), deleted, dryRun);
    }
  }
}

function removeTsBuildInfoFiles(root, currentDir, deleted, dryRun) {
  for (const entry of readdirSync(currentDir, { withFileTypes: true })) {
    const entryPath = join(currentDir, entry.name);

    if (entry.isSymbolicLink()) {
      if (entry.name.endsWith('.tsbuildinfo')) {
        removePath(root, relative(root, entryPath), deleted, dryRun);
      }
      continue;
    }

    if (entry.isDirectory()) {
      if (RECURSIVE_SKIP_DIRS.has(entry.name)) {
        continue;
      }
      removeTsBuildInfoFiles(root, entryPath, deleted, dryRun);
      continue;
    }

    if (entry.isFile() && entry.name.endsWith('.tsbuildinfo')) {
      removePath(root, relative(root, entryPath), deleted, dryRun);
    }
  }
}

function removePath(root, relativePath, deleted, dryRun) {
  const target = resolve(root, relativePath);
  assertInsideRoot(root, target);

  if (!existsSync(target)) {
    return;
  }

  const displayPath = toProjectPath(root, target);
  if (!dryRun) {
    rmSync(target, { recursive: true, force: true });
  }
  deleted.push(displayPath);
}

function assertDirectory(path, label) {
  if (!existsSync(path) || !lstatSync(path).isDirectory()) {
    throw new Error(`${label}不存在或不是目录：${path}`);
  }
}

function assertInsideRoot(root, target) {
  const relativePath = relative(root, target);
  if (relativePath.startsWith('..') || isAbsolute(relativePath)) {
    throw new Error(`拒绝清理项目外路径：${target}`);
  }
}

function toProjectPath(root, target) {
  return relative(root, target).split('\\').join('/');
}

function parseCliArgs(args) {
  const dryRun = args.includes('--dry-run');
  const unexpectedArgs = args.filter((arg) => arg !== '--dry-run');
  if (unexpectedArgs.length > 0) {
    throw new Error('clean-local-build-cache 不接受路径参数，只会清理当前仓库内置白名单。');
  }
  return { dryRun };
}

function printResult(deleted, dryRun) {
  if (deleted.length === 0) {
    console.log('No local build cache entries found.');
    return;
  }

  const action = dryRun ? 'Would clean' : 'Cleaned';
  console.log(`${action} ${deleted.length} local build cache entr${deleted.length === 1 ? 'y' : 'ies'}:`);
  for (const path of deleted) {
    console.log(`- ${path}`);
  }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  try {
    const { dryRun } = parseCliArgs(process.argv.slice(2));
    printResult(cleanLocalBuildCache(DEFAULT_ROOT_DIR, { dryRun }), dryRun);
  } catch (error) {
    console.error(error instanceof Error ? error.message : String(error));
    process.exitCode = 1;
  }
}
