import { existsSync, mkdirSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const projectRoot = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const outDirs = [
  ...workspacePackageDirs('packages'),
  ...workspacePackageDirs('apps')
].map((dir) => join(dir, 'dist-cjs'));

for (const outDir of outDirs) {
  if (!existsSync(outDir)) {
    continue;
  }
  mkdirSync(outDir, { recursive: true });
  writeFileSync(join(outDir, 'package.json'), `${JSON.stringify({ type: 'commonjs' }, null, 2)}\n`, 'utf8');
}

function workspacePackageDirs(rootName) {
  const root = join(projectRoot, rootName);
  if (!existsSync(root)) {
    return [];
  }
  return readdirSync(root, { withFileTypes: true })
    .filter((entry) => entry.isDirectory())
    .map((entry) => join(root, entry.name))
    .filter((dir) => existsSync(join(dir, 'package.json')));
}
