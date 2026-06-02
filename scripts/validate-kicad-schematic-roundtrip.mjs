import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, dirname, isAbsolute, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const defaultInput = 'MY-STM32/MY-STM32.kicad_sch';
const defaultReport = '.planning/validation/schematic-roundtrip-report.json';
const macosKiCadCli = '/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli';

const {
  appendSchematicValidationStage,
  createKicadSchematicRoundTripReport
} = await import('../packages/kicad-schematic/dist/schematic-validation.js');
const { renderSchematicToSvg } = await import('../dist-web-modules/web/renderers/svg-schematic-renderer.js');

const args = parseArgs(process.argv.slice(2));
const fixturePaths = args.inputs.length > 0 ? args.inputs : [defaultInput];
const kicadCli = resolveKiCadCli(args.kicadCli);
const cppCliPath = resolveProjectPath(args.cppCli ?? 'cpp/build/kicad-symbol-toolkit');
const fixtureReports = fixturePaths.map((inputPath) => validateFixture(inputPath, kicadCli, cppCliPath, args.requireKiCadCli));
const report = {
  schemaVersion: '1.0',
  status: fixtureReports.some((fixture) => fixture.status === 'fail') ? 'fail' : 'pass',
  kicadCli: kicadCli ? {
    path: kicadCli.path,
    version: kicadCli.version
  } : undefined,
  fixtures: fixtureReports
};
const reportPath = resolveProjectPath(args.report ?? defaultReport);

mkdirSync(dirname(reportPath), { recursive: true });
writeFileSync(reportPath, `${JSON.stringify(stripUndefined(report), null, 2)}\n`, 'utf8');
console.log(`Schematic validation report written: ${reportPath}`);

if (report.status === 'fail') {
  process.exitCode = 1;
}

function validateFixture(inputPath, kicadCliInfo, cppCliPath, requireKiCadCli) {
  const absoluteInputPath = resolveProjectPath(inputPath);
  const source = readFileSync(absoluteInputPath, 'utf8');
  const baseReport = createKicadSchematicRoundTripReport(source, {
    fixtureName: basename(absoluteInputPath),
    renderSvg: (ir) => renderSchematicToSvg(ir, {
      fileName: basename(absoluteInputPath),
      kicadVersion: kicadCliInfo?.version
    })
  });

  const withOriginalKiCad = appendSchematicValidationStage(
    baseReport,
    createKiCadCliStage(absoluteInputPath, kicadCliInfo, requireKiCadCli)
  );
  return appendSchematicValidationStage(
    withOriginalKiCad,
    createCppSchematicExportStage(absoluteInputPath, cppCliPath, kicadCliInfo, requireKiCadCli)
  );
}

function createKiCadCliStage(inputPath, kicadCliInfo, requireKiCadCli) {
  if (!kicadCliInfo) {
    return {
      name: 'kicad-cli',
      status: requireKiCadCli ? 'fail' : 'skipped',
      ...(requireKiCadCli ? { failureDomain: 'kicad-cli' } : {}),
      message: requireKiCadCli
        ? 'KiCad CLI is required but was not found.'
        : 'KiCad CLI was not found; external SVG export skipped.'
    };
  }

  const tempDir = mkdtempSync(join(tmpdir(), 'kicad-roundtrip-'));
  try {
    execFileSync(kicadCliInfo.path, [
      'sch',
      'export',
      'svg',
      '--no-background-color',
      '--output',
      tempDir,
      inputPath
    ], {
      cwd: projectRoot,
      encoding: 'utf8',
      timeout: 30000
    });

    const svgFiles = readdirSync(tempDir).filter((fileName) => fileName.endsWith('.svg')).sort();
    if (svgFiles.length === 0) {
      return {
        name: 'kicad-cli',
        status: 'fail',
        failureDomain: 'kicad-cli',
        message: 'KiCad CLI completed but did not create an SVG file.',
        details: {
          cliPath: kicadCliInfo.path,
          cliVersion: kicadCliInfo.version
        }
      };
    }

    return {
      name: 'kicad-cli',
      status: 'pass',
      message: 'KiCad CLI exported schematic SVG successfully.',
      details: {
        cliPath: kicadCliInfo.path,
        cliVersion: kicadCliInfo.version,
        outputFiles: svgFiles
      }
    };
  } catch (error) {
    return {
      name: 'kicad-cli',
      status: 'fail',
      failureDomain: 'kicad-cli',
      message: error instanceof Error ? error.message : String(error),
      details: {
        cliPath: kicadCliInfo.path,
        cliVersion: kicadCliInfo.version
      }
    };
  } finally {
    rmSync(tempDir, { recursive: true, force: true });
  }
}

function createCppSchematicExportStage(inputPath, cppCliPath, kicadCliInfo, requireKiCadCli) {
  if (!existsSync(cppCliPath)) {
    return {
      name: 'cpp-schematic-export',
      status: requireKiCadCli ? 'fail' : 'skipped',
      ...(requireKiCadCli ? { failureDomain: 'cpp-cli' } : {}),
      message: requireKiCadCli
        ? `C++ CLI is required but was not found: ${cppCliPath}`
        : `C++ CLI was not found; C++ schematic export skipped: ${cppCliPath}`
    };
  }

  const outputDir = resolve(projectRoot, 'cpp/build/phase29-validate');
  const outputPath = join(outputDir, 'phase29-MY-STM32.kicad_sch');
  rmSync(outputDir, { recursive: true, force: true });
  mkdirSync(outputDir, { recursive: true });

  try {
    const stdout = execFileSync(cppCliPath, [
      'convert',
      '--input',
      inputPath,
      '--format',
      'kicad-schematic',
      '--filename',
      'phase29-MY-STM32',
      '--output',
      outputDir
    ], {
      cwd: projectRoot,
      encoding: 'utf8',
      timeout: 30000,
      maxBuffer: 64 * 1024 * 1024
    });

    const parsed = JSON.parse(stdout);
    if (!parsed.ok || !existsSync(outputPath)) {
      return {
        name: 'cpp-schematic-export',
        status: 'fail',
        failureDomain: 'cpp-cli',
        message: 'C++ CLI did not produce phase29-MY-STM32.kicad_sch.',
        details: {
          cppCliPath,
          outputPath,
          exitCode: parsed.exitCode,
          diagnostics: parsed.diagnostics
        }
      };
    }

    const kicadStage = createKiCadCliStage(outputPath, kicadCliInfo, requireKiCadCli);
    return {
      name: 'cpp-schematic-export',
      status: kicadStage.status,
      ...(kicadStage.status === 'fail' ? { failureDomain: kicadStage.failureDomain ?? 'kicad-cli' } : {}),
      message: kicadStage.status === 'pass'
        ? 'C++ exported schematic and KiCad CLI read it successfully.'
        : kicadStage.message,
      details: {
        cppCliPath,
        outputPath,
        artifactFormats: (parsed.artifacts ?? []).map((artifact) => artifact.formatId),
        kicadCli: kicadStage.details
      }
    };
  } catch (error) {
    return {
      name: 'cpp-schematic-export',
      status: 'fail',
      failureDomain: 'cpp-cli',
      message: error instanceof Error ? error.message : String(error),
      details: {
        cppCliPath,
        outputPath
      }
    };
  }
}

function resolveKiCadCli(explicitPath) {
  const candidates = [
    explicitPath,
    process.env.KICAD_CLI,
    findCliOnPath(),
    macosKiCadCli
  ].filter((candidate, index, all) =>
    typeof candidate === 'string' && candidate.length > 0 && all.indexOf(candidate) === index
  );

  for (const candidate of candidates) {
    const cliPath = resolveProjectPath(candidate);
    if (!existsSync(cliPath)) {
      continue;
    }

    try {
      const version = execFileSync(cliPath, ['version'], {
        cwd: projectRoot,
        encoding: 'utf8',
        timeout: 10000
      }).trim();
      return {
        path: cliPath,
        version: version || 'unknown'
      };
    } catch {
      // 候选路径存在但不可执行时继续尝试下一个路径。
    }
  }

  return undefined;
}

function findCliOnPath() {
  try {
    return execFileSync('which', ['kicad-cli'], {
      cwd: projectRoot,
      encoding: 'utf8',
      timeout: 5000
    }).trim();
  } catch {
    return undefined;
  }
}

function parseArgs(rawArgs) {
  const parsed = {
    inputs: [],
    report: undefined,
    kicadCli: undefined,
    cppCli: undefined,
    requireKiCadCli: false
  };

  for (let index = 0; index < rawArgs.length; index += 1) {
    const arg = rawArgs[index];
    switch (arg) {
      case '--':
        break;
      case '--report':
        parsed.report = requireNext(rawArgs, index, arg);
        index += 1;
        break;
      case '--kicad-cli':
        parsed.kicadCli = requireNext(rawArgs, index, arg);
        index += 1;
        break;
      case '--cpp-cli':
        parsed.cppCli = requireNext(rawArgs, index, arg);
        index += 1;
        break;
      case '--require-kicad-cli':
        parsed.requireKiCadCli = true;
        break;
      case '--no-require-kicad-cli':
        parsed.requireKiCadCli = false;
        break;
      case '--help':
      case '-h':
        printHelp();
        process.exit(0);
        break;
      default:
        if (arg?.startsWith('--')) {
          throw new Error(`Unknown option: ${arg}`);
        }
        if (arg) {
          parsed.inputs.push(arg);
        }
    }
  }

  return parsed;
}

function requireNext(rawArgs, index, option) {
  const value = rawArgs[index + 1];
  if (!value || value.startsWith('--')) {
    throw new Error(`${option} requires a value`);
  }
  return value;
}

function resolveProjectPath(pathValue) {
  return isAbsolute(pathValue) ? pathValue : resolve(projectRoot, pathValue);
}

function stripUndefined(value) {
  if (Array.isArray(value)) {
    return value.map(stripUndefined);
  }
  if (!value || typeof value !== 'object') {
    return value;
  }
  return Object.fromEntries(
    Object.entries(value)
      .filter(([, entryValue]) => entryValue !== undefined)
      .map(([key, entryValue]) => [key, stripUndefined(entryValue)])
  );
}

function printHelp() {
  console.log(`Usage: npm run validate:schematic -- [options] [fixtures...]

Options:
  --report <path>          JSON report path. Default: ${defaultReport}
  --kicad-cli <path>       Explicit KiCad CLI executable path.
  --cpp-cli <path>         C++ CLI executable path. Default: cpp/build/kicad-symbol-toolkit.
  --require-kicad-cli      Fail when KiCad CLI is unavailable.
  --no-require-kicad-cli   Skip KiCad CLI when unavailable. Default.
`);
}
