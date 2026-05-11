import { existsSync, readFileSync, readdirSync, statSync, writeFileSync } from 'node:fs';
import { extname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { minify } from 'terser';

const rootDir = resolve(fileURLToPath(new URL('..', import.meta.url)));
const outputDirs = process.argv.slice(2);
if (outputDirs.length === 0) {
  outputDirs.push('dist', 'dist-cjs');
}

const jsFiles = outputDirs
  .map((dir) => resolve(rootDir, dir))
  .filter((dir) => existsSync(dir))
  .flatMap(listFiles)
  .filter((file) => extname(file) === '.js');

if (jsFiles.length === 0) {
  throw new Error(`没有找到可压缩的 JS 产物：${outputDirs.join(', ')}。请先运行对应 build。`);
}

let originalBytes = 0;
let minifiedBytes = 0;

for (const file of jsFiles) {
  const source = readFileSync(file, 'utf8');
  const result = await minify(source, createTerserOptions(file));
  if (typeof result.code !== 'string' || result.code.length === 0) {
    throw new Error(`Terser 未生成有效输出：${relativeOutputPath(file)}`);
  }

  originalBytes += Buffer.byteLength(source);
  minifiedBytes += Buffer.byteLength(result.code);
  writeFileSync(file, result.code, 'utf8');
}

console.log(`Minified ${jsFiles.length} JS files in ${outputDirs.join(', ')}: ${formatKb(originalBytes)}KB -> ${formatKb(minifiedBytes)}KB`);

function createTerserOptions(file) {
  const isCommonJsOutput = file.startsWith(resolve(rootDir, 'dist-cjs') + '/');
  return {
    ecma: 2022,
    module: !isCommonJsOutput,
    toplevel: true,
    sourceMap: false,
    compress: {
      passes: 2
    },
    mangle: true,
    format: {
      comments: false
    }
  };
}

function listFiles(dir) {
  return readdirSync(dir).flatMap((entry) => {
    const path = join(dir, entry);
    const stat = statSync(path);
    return stat.isDirectory() ? listFiles(path) : [path];
  });
}

function formatKb(bytes) {
  return Math.round((bytes / 1024) * 1000) / 1000;
}

function relativeOutputPath(path) {
  return path.slice(rootDir.length + 1);
}
