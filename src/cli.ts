#!/usr/bin/env node
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { dirname, resolve } from 'node:path';
import process from 'node:process';
import { pathToFileURL } from 'node:url';
import {
  exportKicadSdkArtifacts,
  inspectKicadSdkSource,
  parseKicadSdkDocument,
  type KicadSdkArtifact,
  type KicadSdkArtifactFormatId,
  type KicadSdkDiagnostic,
  type KicadSdkDocument,
  type KicadSdkInputFormatId,
  type KicadSdkMetrics
} from './sdk.js';

export const KICAD_CLI_SCHEMA_VERSION = '1.0';
export const KICAD_CLI_DEFAULT_MAX_SOURCE_BYTES = 10 * 1024 * 1024;

export type KicadCliCommand = 'inspect' | 'import' | 'export' | 'convert' | 'validate';

export interface KicadCliIo {
  readonly cwd?: string;
  readonly readStdin?: () => Promise<string>;
  readonly writeStdout?: (text: string) => void | Promise<void>;
  readonly writeStderr?: (text: string) => void | Promise<void>;
}

export interface KicadCliArtifactResult {
  readonly formatId: KicadSdkArtifactFormatId;
  readonly filename: string;
  readonly contentType: string;
  readonly sizeBytes: number;
  readonly diagnostics: readonly KicadSdkDiagnostic[];
  readonly content?: string;
}

export interface KicadCliOutputFile {
  readonly path: string;
  readonly filename: string;
  readonly formatId: KicadSdkArtifactFormatId;
  readonly sizeBytes: number;
}

export interface KicadCliJsonResult {
  readonly schemaVersion: typeof KICAD_CLI_SCHEMA_VERSION;
  readonly command: KicadCliCommand | 'help' | 'unknown';
  readonly ok: boolean;
  readonly exitCode: 0 | 1 | 2 | 3;
  readonly formatId?: KicadSdkInputFormatId;
  readonly kind?: KicadSdkDocument['kind'];
  readonly metrics?: KicadSdkMetrics;
  readonly diagnostics: readonly KicadSdkDiagnostic[];
  readonly document?: {
    readonly kind: KicadSdkDocument['kind'];
    readonly formatId: KicadSdkDocument['formatId'];
    readonly ir: KicadSdkDocument['ir'];
  };
  readonly artifacts?: readonly KicadCliArtifactResult[];
  readonly outputFiles?: readonly KicadCliOutputFile[];
}

interface ParsedCliOptions {
  readonly command: KicadCliCommand;
  readonly input?: string;
  readonly output?: string;
  readonly inputFormat?: KicadSdkInputFormatId;
  readonly artifactFormats: readonly KicadSdkArtifactFormatId[];
  readonly filename?: string;
  readonly maxBytes: number;
  readonly space?: number;
}

interface CliInput {
  readonly source: string;
  readonly fileName?: string;
  readonly sourceBytes: number;
}

const INPUT_FORMATS = new Set<KicadSdkInputFormatId>([
  'auto',
  'kicad-symbol-lib',
  'gsch-symbol-lib',
  'kicad-schematic',
  'disa-xml-dsym'
]);

const ARTIFACT_FORMATS = new Set<KicadSdkArtifactFormatId>([
  'kicad-symbol-lib',
  'gsch-symbol-lib',
  'kicad-schematic',
  'symbol-ir-json',
  'schematic-ir-json',
  'disa-json-dsym',
  'disa-xml-dsym'
]);

/**
 * 执行 CLI 并返回进程退出码；测试可注入 stdin/stdout/stderr，真实 bin 使用 process IO。
 */
export async function runKicadCli(argv = process.argv.slice(2), io: KicadCliIo = {}): Promise<number> {
  try {
    const options = parseCliArgs(argv);
    const input = await readCliInput(options, io);
    const result = await executeCliCommand(options, input, io);
    await writeJson(io, result);
    if (!result.ok) {
      await writeError(io, firstDiagnosticMessage(result.diagnostics, 'KiCad CLI command failed.'));
    }
    return result.exitCode;
  } catch (error) {
    const diagnostic = diagnosticFromCliError(error);
    const exitCode = error instanceof CliIoError ? 3 : 2;
    const result: KicadCliJsonResult = {
      schemaVersion: KICAD_CLI_SCHEMA_VERSION,
      command: 'unknown',
      ok: false,
      exitCode,
      diagnostics: [diagnostic]
    };
    await writeJson(io, result);
    await writeError(io, diagnostic.message);
    return exitCode;
  }
}

async function executeCliCommand(
  options: ParsedCliOptions,
  input: CliInput,
  io: KicadCliIo
): Promise<KicadCliJsonResult> {
  switch (options.command) {
    case 'inspect':
      return inspectCommand(options, input);
    case 'import':
      return importCommand(options, input);
    case 'validate':
      return validateCommand(options, input);
    case 'export':
      return exportOrConvertCommand(options, input, io, false);
    case 'convert':
      return exportOrConvertCommand(options, input, io, true);
  }
}

function inspectCommand(options: ParsedCliOptions, input: CliInput): KicadCliJsonResult {
  const result = inspectKicadSdkSource(input.source, parseOptions(options, input));
  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: 'inspect',
    ok: result.ok,
    exitCode: result.ok ? 0 : 1,
    ...(result.formatId === undefined ? {} : { formatId: result.formatId }),
    ...(result.kind === undefined ? {} : { kind: result.kind }),
    ...(result.metrics === undefined ? {} : { metrics: result.metrics }),
    diagnostics: result.diagnostics
  };
}

function importCommand(options: ParsedCliOptions, input: CliInput): KicadCliJsonResult {
  const result = parseKicadSdkDocument(input.source, parseOptions(options, input));
  if (!result.ok) {
    return failedSdkResult('import', result.diagnostics, result.metrics);
  }

  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: 'import',
    ok: true,
    exitCode: 0,
    formatId: result.document.formatId,
    kind: result.document.kind,
    metrics: result.metrics,
    diagnostics: result.diagnostics,
    document: {
      kind: result.document.kind,
      formatId: result.document.formatId,
      ir: result.document.ir
    }
  };
}

function validateCommand(options: ParsedCliOptions, input: CliInput): KicadCliJsonResult {
  const result = parseKicadSdkDocument(input.source, parseOptions(options, input));
  if (!result.ok) {
    return failedSdkResult('validate', result.diagnostics, result.metrics);
  }

  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: 'validate',
    ok: true,
    exitCode: 0,
    formatId: result.document.formatId,
    kind: result.document.kind,
    metrics: result.metrics,
    diagnostics: result.diagnostics
  };
}

async function exportOrConvertCommand(
  options: ParsedCliOptions,
  input: CliInput,
  io: KicadCliIo,
  requireExplicitFormat: boolean
): Promise<KicadCliJsonResult> {
  if (requireExplicitFormat && options.artifactFormats.length === 0) {
    throw new CliUsageError('convert requires at least one --format value.');
  }

  const parsed = parseKicadSdkDocument(input.source, parseOptions(options, input));
  if (!parsed.ok) {
    return failedSdkResult(requireExplicitFormat ? 'convert' : 'export', parsed.diagnostics, parsed.metrics);
  }

  const formats = options.artifactFormats.length > 0 ? options.artifactFormats : undefined;
  const exported = exportKicadSdkArtifacts(parsed.document, {
    ...(formats === undefined ? {} : { formats }),
    ...(options.filename === undefined ? {} : { filename: options.filename }),
    ...(options.space === undefined ? {} : { space: options.space }),
    trailingNewline: true
  });
  const outputFiles = await writeCliArtifacts(exported.artifacts, options, io);
  const includeContent = options.output === undefined || options.output === '-';
  const artifacts = exported.artifacts.map((artifact) => artifactToCliArtifact(artifact, includeContent));
  const diagnostics = exported.diagnostics;
  const ok = exported.ok;
  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command: requireExplicitFormat ? 'convert' : 'export',
    ok,
    exitCode: ok ? 0 : 1,
    formatId: parsed.document.formatId,
    kind: parsed.document.kind,
    metrics: parsed.metrics,
    diagnostics,
    artifacts,
    ...(outputFiles.length === 0 ? {} : { outputFiles })
  };
}

async function writeCliArtifacts(
  artifacts: readonly KicadSdkArtifact[],
  options: ParsedCliOptions,
  io: KicadCliIo
): Promise<readonly KicadCliOutputFile[]> {
  if (options.output === undefined || options.output === '-') {
    return [];
  }

  const cwd = io.cwd ?? process.cwd();
  if (artifacts.length === 1) {
    const artifact = artifacts[0]!;
    const outputPath = resolve(cwd, options.output);
    await writeTextFile(outputPath, artifact.content);
    return [{
      path: outputPath,
      filename: artifact.filename,
      formatId: artifact.formatId,
      sizeBytes: artifact.sizeBytes
    }];
  }

  const outputDirectory = resolve(cwd, options.output);
  await mkdir(outputDirectory, { recursive: true });
  const outputFiles: KicadCliOutputFile[] = [];
  for (const artifact of artifacts) {
    const outputPath = resolve(outputDirectory, artifact.filename);
    await writeTextFile(outputPath, artifact.content);
    outputFiles.push({
      path: outputPath,
      filename: artifact.filename,
      formatId: artifact.formatId,
      sizeBytes: artifact.sizeBytes
    });
  }
  return outputFiles;
}

async function readCliInput(options: ParsedCliOptions, io: KicadCliIo): Promise<CliInput> {
  const inputPath = options.input;
  const source = inputPath === undefined || inputPath === '-'
    ? await readStdin(io)
    : await readTextFile(resolve(io.cwd ?? process.cwd(), inputPath));
  const sourceBytes = byteLength(source);
  if (sourceBytes > options.maxBytes) {
    throw new CliIoError(`Input exceeds ${options.maxBytes} bytes: ${sourceBytes} bytes received.`);
  }

  return {
    source,
    sourceBytes,
    ...(inputPath === undefined || inputPath === '-' ? {} : { fileName: inputPath })
  };
}

function parseCliArgs(argv: readonly string[]): ParsedCliOptions {
  const [commandValue, ...rest] = argv;
  if (!commandValue || commandValue === '--help' || commandValue === '-h') {
    throw new CliUsageError(usageText());
  }
  if (!isCliCommand(commandValue)) {
    throw new CliUsageError(`Unsupported command "${commandValue}".\n${usageText()}`);
  }

  let input: string | undefined;
  let output: string | undefined;
  let inputFormat: KicadSdkInputFormatId | undefined;
  let filename: string | undefined;
  let maxBytes = KICAD_CLI_DEFAULT_MAX_SOURCE_BYTES;
  let space: number | undefined;
  const artifactFormats: KicadSdkArtifactFormatId[] = [];

  for (let index = 0; index < rest.length; index += 1) {
    const arg = rest[index]!;
    switch (arg) {
      case '--input':
      case '-i':
        input = readOptionValue(rest, ++index, arg);
        break;
      case '--output':
      case '-o':
        output = readOptionValue(rest, ++index, arg);
        break;
      case '--input-format':
        inputFormat = parseInputFormat(readOptionValue(rest, ++index, arg));
        break;
      case '--format':
      case '-f':
        artifactFormats.push(...parseArtifactFormats(readOptionValue(rest, ++index, arg)));
        break;
      case '--filename':
        filename = readOptionValue(rest, ++index, arg);
        break;
      case '--max-bytes':
        maxBytes = parsePositiveInteger(readOptionValue(rest, ++index, arg), arg);
        break;
      case '--space':
        space = parsePositiveInteger(readOptionValue(rest, ++index, arg), arg);
        break;
      default:
        throw new CliUsageError(`Unsupported option "${arg}".\n${usageText()}`);
    }
  }

  return {
    command: commandValue,
    ...(input === undefined ? {} : { input }),
    ...(output === undefined ? {} : { output }),
    ...(inputFormat === undefined ? {} : { inputFormat }),
    artifactFormats,
    ...(filename === undefined ? {} : { filename }),
    maxBytes,
    ...(space === undefined ? {} : { space })
  };
}

function parseOptions(options: ParsedCliOptions, input: CliInput): {
  readonly format?: KicadSdkInputFormatId;
  readonly fileName?: string;
} {
  return {
    ...(options.inputFormat === undefined ? {} : { format: options.inputFormat }),
    ...(input.fileName === undefined ? {} : { fileName: input.fileName })
  };
}

function failedSdkResult(
  command: KicadCliCommand,
  diagnostics: readonly KicadSdkDiagnostic[],
  metrics: KicadSdkMetrics | undefined
): KicadCliJsonResult {
  return {
    schemaVersion: KICAD_CLI_SCHEMA_VERSION,
    command,
    ok: false,
    exitCode: 1,
    ...(metrics === undefined ? {} : { metrics }),
    diagnostics
  };
}

function artifactToCliArtifact(artifact: KicadSdkArtifact, includeContent: boolean): KicadCliArtifactResult {
  return {
    formatId: artifact.formatId,
    filename: artifact.filename,
    contentType: artifact.contentType,
    sizeBytes: artifact.sizeBytes,
    diagnostics: artifact.diagnostics,
    ...(includeContent ? { content: artifact.content } : {})
  };
}

async function readTextFile(path: string): Promise<string> {
  try {
    return await readFile(path, 'utf8');
  } catch (error) {
    throw new CliIoError(`Failed to read input file "${path}": ${errorMessage(error)}`);
  }
}

async function writeTextFile(path: string, content: string): Promise<void> {
  try {
    await mkdir(dirname(path), { recursive: true });
    await writeFile(path, content, 'utf8');
  } catch (error) {
    throw new CliIoError(`Failed to write output file "${path}": ${errorMessage(error)}`);
  }
}

async function readStdin(io: KicadCliIo): Promise<string> {
  if (io.readStdin) {
    return io.readStdin();
  }

  const chunks: Buffer[] = [];
  for await (const chunk of process.stdin) {
    chunks.push(Buffer.isBuffer(chunk) ? chunk : Buffer.from(chunk));
  }
  return Buffer.concat(chunks).toString('utf8');
}

async function writeJson(io: KicadCliIo, result: KicadCliJsonResult): Promise<void> {
  await (io.writeStdout ?? ((text: string) => process.stdout.write(text)))(`${JSON.stringify(result, null, 2)}\n`);
}

async function writeError(io: KicadCliIo, message: string): Promise<void> {
  await (io.writeStderr ?? ((text: string) => process.stderr.write(text)))(`${message}\n`);
}

function parseInputFormat(value: string): KicadSdkInputFormatId {
  if (INPUT_FORMATS.has(value as KicadSdkInputFormatId)) {
    return value as KicadSdkInputFormatId;
  }
  throw new CliUsageError(`Unsupported input format "${value}".`);
}

function parseArtifactFormats(value: string): readonly KicadSdkArtifactFormatId[] {
  const formats = value.split(',').map((item) => item.trim()).filter(Boolean);
  if (formats.length === 0) {
    throw new CliUsageError('--format requires a non-empty value.');
  }

  return formats.map((format) => {
    if (!ARTIFACT_FORMATS.has(format as KicadSdkArtifactFormatId)) {
      throw new CliUsageError(`Unsupported artifact format "${format}".`);
    }
    return format as KicadSdkArtifactFormatId;
  });
}

function parsePositiveInteger(value: string, option: string): number {
  const parsed = Number(value);
  if (!Number.isSafeInteger(parsed) || parsed < 0) {
    throw new CliUsageError(`${option} requires a non-negative integer.`);
  }
  return parsed;
}

function readOptionValue(args: readonly string[], index: number, option: string): string {
  const value = args[index];
  if (value === undefined || value.startsWith('--')) {
    throw new CliUsageError(`${option} requires a value.`);
  }
  return value;
}

function isCliCommand(value: string): value is KicadCliCommand {
  return value === 'inspect'
    || value === 'import'
    || value === 'export'
    || value === 'convert'
    || value === 'validate';
}

function diagnosticFromCliError(error: unknown): KicadSdkDiagnostic {
  return {
    severity: 'blocking',
    code: error instanceof CliIoError ? 'CLI_IO_ERROR' : 'CLI_USAGE',
    message: errorMessage(error)
  };
}

function firstDiagnosticMessage(diagnostics: readonly KicadSdkDiagnostic[], fallback: string): string {
  return diagnostics.find((diagnostic) => diagnostic.severity === 'blocking')?.message
    ?? diagnostics[0]?.message
    ?? fallback;
}

function errorMessage(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function byteLength(content: string): number {
  return new TextEncoder().encode(content).byteLength;
}

function usageText(): string {
  return [
    'Usage: kicad-symbol-toolkit <inspect|import|export|convert|validate> [options]',
    'Options:',
    '  --input, -i <path|->       Read UTF-8 source from a file or stdin. Defaults to stdin.',
    '  --output, -o <path|->      Write artifacts to a file/directory, or include content in JSON stdout.',
    '  --input-format <format>    auto, kicad-symbol-lib, gsch-symbol-lib, kicad-schematic, disa-xml-dsym.',
    '  --format, -f <format>      Artifact format; repeat or comma-separate for multiple formats.',
    '  --filename <name>          Preferred artifact base filename.',
    '  --max-bytes <bytes>        Input size limit. Defaults to 10485760.',
    '  --space <n>                JSON artifact indentation for SDK serializers.'
  ].join('\n');
}

class CliUsageError extends Error {}

class CliIoError extends Error {}

function isMainModule(): boolean {
  const entry = process.argv[1];
  return entry !== undefined && import.meta.url === pathToFileURL(resolve(entry)).href;
}

if (isMainModule()) {
  runKicadCli().then((exitCode) => {
    process.exitCode = exitCode;
  }).catch((error: unknown) => {
    process.stderr.write(`${errorMessage(error)}\n`);
    process.exitCode = 3;
  });
}
