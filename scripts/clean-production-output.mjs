import { rmSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const rootDir = resolve(fileURLToPath(new URL('..', import.meta.url)));
const ALLOWED_OUTPUT_DIRS = new Set(['dist', 'dist-api', 'dist-cjs', 'dist-web', 'dist-web-modules']);

const targets = process.argv.slice(2);
if (targets.length === 0) {
  throw new Error('请指定要清理的生产输出目录：dist、dist-api、dist-cjs、dist-web 或 dist-web-modules。');
}

for (const target of targets) {
  if (!ALLOWED_OUTPUT_DIRS.has(target)) {
    throw new Error(`拒绝清理非生产输出目录：${target}`);
  }

  // 只允许删除仓库根目录下的白名单构建产物，避免误删源码、测试夹具或用户本地资产。
  rmSync(resolve(rootDir, target), { recursive: true, force: true });
  console.log(`Cleaned ${target}`);
}
