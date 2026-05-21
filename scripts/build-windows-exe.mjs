import { execFileSync, spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { basename, resolve } from 'node:path';
import process from 'node:process';
import { fileURLToPath } from 'node:url';
import { build } from 'esbuild';

const projectRoot = resolve(fileURLToPath(new URL('..', import.meta.url)));
const outDir = resolve(projectRoot, 'dist-exe');
const bundlePath = resolve(outDir, 'sea-main.cjs');
const seaConfigPath = resolve(outDir, 'sea-config.json');
const seaBlobPath = resolve(outDir, 'sea-prep.blob');
const exePath = resolve(outDir, 'kicad-symbol-toolkit-win-x64.exe');
const postjectCliPath = resolve(projectRoot, 'node_modules/postject/dist/cli.js');
const nodeSeaFuse = 'NODE_SEA_FUSE_fce680ab2cc467b6e072b8b5df1996b2';

const args = parseArgs(process.argv.slice(2));

if (args.help) {
  printHelp();
  process.exit(0);
}

rmSync(outDir, { recursive: true, force: true });
mkdirSync(outDir, { recursive: true });

await bundleSeaEntrypoint();
writeSeaConfig();
generateSeaBlob();

if (args.prepOnly) {
  console.log(`Prepared SEA bundle and blob in ${relativeProjectPath(outDir)}.`);
  process.exit(0);
}

const windowsNodeExe = resolveWindowsNodeExe(args.nodeExe);
copyFileSync(windowsNodeExe, exePath);
removeWindowsSignatureIfAvailable(exePath);
injectSeaBlob(exePath);

console.log(`Built Windows x64 exe: ${relativeProjectPath(exePath)}`);

async function bundleSeaEntrypoint() {
  await build({
    entryPoints: [resolve(projectRoot, 'apps/cli/src/cli-exe.ts')],
    outfile: bundlePath,
    bundle: true,
    platform: 'node',
    format: 'cjs',
    target: ['node22'],
    sourcemap: false,
    minify: true,
    legalComments: 'none',
    logLevel: 'info',
    plugins: [workspaceCjsEntrypointsPlugin()]
  });
}

function workspaceCjsEntrypointsPlugin() {
  const aliases = new Map([
    ['@kicad-interop/sdk', resolve(projectRoot, 'packages/sdk/dist-cjs/index.js')],
    ['@kicad-interop/schematic', resolve(projectRoot, 'packages/kicad-schematic/dist-cjs/index.js')],
    ['@kicad-interop/symbol/disa', resolve(projectRoot, 'packages/kicad-symbol/dist-cjs/disa/index.js')],
    ['@kicad-interop/symbol', resolve(projectRoot, 'packages/kicad-symbol/dist-cjs/index.js')],
    ['@kicad-interop/core', resolve(projectRoot, 'packages/kicad-core/dist-cjs/index.js')],
    ['@kicad-interop/sexpr', resolve(projectRoot, 'packages/sexpr/dist-cjs/index.js')]
  ]);

  return {
    name: 'workspace-cjs-entrypoints',
    setup(buildContext) {
      for (const [specifier, path] of aliases) {
        buildContext.onResolve({ filter: exactSpecifierPattern(specifier) }, () => ({ path }));
      }
    }
  };
}

function exactSpecifierPattern(specifier) {
  return new RegExp(`^${specifier.replace(/[.*+?^${}()|[\]\\]/gu, '\\$&')}$`, 'u');
}

function writeSeaConfig() {
  writeFileSync(seaConfigPath, `${JSON.stringify({
    main: bundlePath,
    output: seaBlobPath,
    disableExperimentalSEAWarning: true,
    useSnapshot: false,
    useCodeCache: false
  }, null, 2)}\n`, 'utf8');
}

function generateSeaBlob() {
  execFileSync(process.execPath, ['--experimental-sea-config', seaConfigPath], {
    cwd: projectRoot,
    stdio: 'inherit'
  });
}

function resolveWindowsNodeExe(nodeExeArg) {
  const configuredPath = nodeExeArg ?? process.env.KICAD_WINDOWS_NODE_EXE;
  if (configuredPath) {
    const absolutePath = resolve(projectRoot, configuredPath);
    assertReadableFile(absolutePath, 'Windows Node executable');
    if (basename(absolutePath).toLowerCase() !== 'node.exe') {
      console.warn(`Warning: custom Windows Node executable is not named node.exe: ${absolutePath}`);
    }
    console.warn(`Warning: ensure the custom node.exe version matches the blob generator: ${process.version}.`);
    return absolutePath;
  }

  if (process.platform !== 'win32' || process.arch !== 'x64') {
    throw new Error([
      'Windows exe build requires a Windows x64 Node runtime.',
      'Run npm run package:pc:exe on Windows x64, or pass --node-exe <path-to-node.exe>',
      'or set KICAD_WINDOWS_NODE_EXE to a Windows x64 node.exe.'
    ].join(' '));
  }

  assertReadableFile(process.execPath, 'current Node executable');
  return process.execPath;
}

function removeWindowsSignatureIfAvailable(targetExePath) {
  const result = spawnSync('signtool', ['remove', '/s', targetExePath], {
    cwd: projectRoot,
    encoding: 'utf8',
    stdio: 'pipe'
  });

  if (result.error) {
    if (result.error.code === 'ENOENT') {
      console.warn('Warning: signtool is not available; continuing without signature removal.');
      return;
    }
    console.warn(`Warning: signtool could not run: ${result.error.message}`);
    return;
  }

  if (result.status !== 0) {
    const detail = [result.stderr, result.stdout].filter(Boolean).join('\n').trim();
    console.warn(`Warning: signtool remove /s did not complete successfully; continuing unsigned.${detail ? `\n${detail}` : ''}`);
    return;
  }

  console.log('Removed existing Windows signature from copied node.exe.');
}

function injectSeaBlob(targetExePath) {
  assertReadableFile(postjectCliPath, 'postject CLI');
  execFileSync(process.execPath, [
    postjectCliPath,
    targetExePath,
    'NODE_SEA_BLOB',
    seaBlobPath,
    '--sentinel-fuse',
    nodeSeaFuse
  ], {
    cwd: projectRoot,
    stdio: 'inherit'
  });
}

function assertReadableFile(path, label) {
  if (!existsSync(path) || !statSync(path).isFile()) {
    throw new Error(`${label} not found: ${path}`);
  }
}

function parseArgs(argv) {
  const parsed = {
    help: false,
    prepOnly: false,
    nodeExe: undefined
  };

  for (let index = 0; index < argv.length; index += 1) {
    const arg = argv[index];
    switch (arg) {
      case '--':
        break;
      case '--help':
      case '-h':
        parsed.help = true;
        break;
      case '--prep-only':
        parsed.prepOnly = true;
        break;
      case '--node-exe':
        parsed.nodeExe = readValue(argv, ++index, arg);
        break;
      default:
        throw new Error(`Unsupported option: ${arg}`);
    }
  }

  return parsed;
}

function readValue(argv, index, option) {
  const value = argv[index];
  if (!value || value.startsWith('--')) {
    throw new Error(`${option} requires a value.`);
  }
  return value;
}

function printHelp() {
  console.log([
    'Usage: node scripts/build-windows-exe.mjs [--node-exe <path>] [--prep-only]',
    '',
    'Builds dist-exe/kicad-symbol-toolkit-win-x64.exe using Node SEA.',
    'The Node version that generates sea-prep.blob should match the copied node.exe.',
    '',
    'Options:',
    '  --node-exe <path>  Windows x64 node.exe to copy before postject injection.',
    '  --prep-only        Bundle and generate sea-prep.blob without copying/injecting node.exe.'
  ].join('\n'));
}

function relativeProjectPath(path) {
  return path.startsWith(projectRoot) ? path.slice(projectRoot.length + 1) : path;
}
