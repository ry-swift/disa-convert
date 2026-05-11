import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';

const MAX_LINES = 400;
const SOURCE_EXTENSIONS = new Set(['.ts', '.vue', '.scss', '.mjs', '.cjs', '.js']);
const IGNORED_PATH_PARTS = new Set([
  'dist',
  'dist-api',
  'dist-cjs',
  'dist-web',
  'dist-web-modules',
  'node_modules'
]);

function sourceFilesInWorktree() {
  return execFileSync('git', ['ls-files', '--cached', '--others', '--exclude-standard'], { encoding: 'utf8' })
    .split('\n')
    .map((path) => path.trim())
    .filter(Boolean);
}

function sourceExtension(path) {
  const dot = path.lastIndexOf('.');
  return dot === -1 ? '' : path.slice(dot);
}

function isIgnoredBuildPath(path) {
  return path.split('/').some((part) => IGNORED_PATH_PARTS.has(part));
}

function isTrackedSource(path) {
  return SOURCE_EXTENSIONS.has(sourceExtension(path)) && !isIgnoredBuildPath(path);
}

function lineCount(path) {
  const content = readFileSync(path, 'utf8');
  if (content.length === 0) {
    return 0;
  }
  return content.endsWith('\n')
    ? content.split('\n').length - 1
    : content.split('\n').length;
}

const violations = sourceFilesInWorktree()
  .filter(isTrackedSource)
  .map((path) => ({ path, lines: lineCount(path) }))
  .filter(({ lines }) => lines > MAX_LINES)
  .sort((left, right) => right.lines - left.lines || left.path.localeCompare(right.path));

if (violations.length > 0) {
  console.error(`Source line-count limit exceeded (${MAX_LINES} lines max):`);
  for (const violation of violations) {
    console.error(`${String(violation.lines).padStart(5, ' ')}  ${violation.path}`);
  }
  process.exit(1);
}

console.log(`Source line-count limit passed (${MAX_LINES} lines max).`);
