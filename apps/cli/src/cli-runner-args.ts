import { Command, CommanderError } from 'commander';
import type { KicadSdkArtifactFormatId, KicadSdkInputFormatId } from '@kicad-interop/sdk';
import {
  CliUsageError,
  KICAD_CLI_DEFAULT_MAX_SOURCE_BYTES,
  type CommanderCliOptions,
  type KicadCliCommand,
  type ParsedCliOptions
} from './cli-runner-types.js';

const INPUT_FORMATS = new Set<KicadSdkInputFormatId>([
  'auto',
  'kicad-symbol-lib',
  'gsch-symbol-lib',
  'kicad-schematic',
  'disa-json-dsym',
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

export function parseCliArgs(argv: readonly string[]): ParsedCliOptions {
  const program = createCliProgram();
  try {
    program.parse(['node', 'kicad-symbol-toolkit', ...argv], { from: 'node' });
  } catch (error) {
    throw usageErrorFromCommander(error);
  }

  const [commandValue] = program.args;
  if (!commandValue) {
    throw new CliUsageError(usageText());
  }
  if (!isCliCommand(commandValue)) {
    throw new CliUsageError(`Unsupported command "${commandValue}".\n${usageText()}`);
  }

  const parsed = program.opts<CommanderCliOptions>();
  const artifactFormats = parsed.format ?? [];

  return {
    command: commandValue,
    ...(parsed.input === undefined ? {} : { input: parsed.input }),
    ...(parsed.output === undefined ? {} : { output: parsed.output }),
    ...(parsed.inputFormat === undefined ? {} : { inputFormat: parsed.inputFormat }),
    artifactFormats,
    ...(parsed.compareSource === undefined ? {} : { compareSource: parsed.compareSource }),
    ...(parsed.filename === undefined ? {} : { filename: parsed.filename }),
    maxBytes: parsed.maxBytes,
    ...(parsed.space === undefined ? {} : { space: parsed.space })
  };
}

export function usageText(): string {
  return createCliProgram().helpInformation().trimEnd();
}

function createCliProgram(): Command {
  return new Command()
    .name('kicad-symbol-toolkit')
    .usage('<inspect|import|export|convert|validate> [options]')
    .description('KiCad symbol/schematic inspection, import, export and validation toolkit.')
    .argument('[command]', 'inspect, import, export, convert, or validate')
    .helpOption('-h, --help', 'Show CLI usage.')
    .exitOverride()
    .configureOutput({
      writeOut: () => undefined,
      writeErr: () => undefined,
      outputError: () => undefined
    })
    .option('-i, --input <path|->', 'Read UTF-8 source from a file or stdin. Defaults to stdin.')
    .option('-o, --output <path|->', 'Write artifacts to a file/directory, or include content in JSON stdout.')
    .option('--input-format <format>', 'auto, kicad-symbol-lib, gsch-symbol-lib, kicad-schematic, disa-json-dsym, disa-xml-dsym.', parseInputFormat)
    .option('-f, --format <format>', 'Artifact format; repeat or comma-separate for multiple formats.', collectArtifactFormats, [])
    .option('--compare-source <path>', 'Original KiCad .kicad_sym source used to block DISA directory rebuilds with semantic differences.')
    .option('--filename <name>', 'Preferred artifact base filename.')
    .option('--max-bytes <bytes>', `Input size limit. Defaults to ${KICAD_CLI_DEFAULT_MAX_SOURCE_BYTES}.`, parseNonNegativeIntegerOption('--max-bytes'), KICAD_CLI_DEFAULT_MAX_SOURCE_BYTES)
    .option('--space <n>', 'JSON artifact indentation for SDK serializers.', parseNonNegativeIntegerOption('--space'));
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

function collectArtifactFormats(value: string, previous: readonly KicadSdkArtifactFormatId[] = []): readonly KicadSdkArtifactFormatId[] {
  return [...previous, ...parseArtifactFormats(value)];
}

function parseNonNegativeIntegerOption(option: string): (value: string) => number {
  return (value: string) => parseNonNegativeInteger(value, option);
}

function parseNonNegativeInteger(value: string, option: string): number {
  const parsed = Number(value);
  if (!Number.isSafeInteger(parsed) || parsed < 0) {
    throw new CliUsageError(`${option} requires a non-negative integer.`);
  }
  return parsed;
}

function isCliCommand(value: string): value is KicadCliCommand {
  return value === 'inspect'
    || value === 'import'
    || value === 'export'
    || value === 'convert'
    || value === 'validate';
}

function usageErrorFromCommander(error: unknown): Error {
  if (error instanceof CliUsageError) {
    return error;
  }

  if (error instanceof CommanderError) {
    if (error.code === 'commander.helpDisplayed') {
      return new CliUsageError(usageText());
    }
    return new CliUsageError(`${error.message}\n${usageText()}`);
  }

  return error instanceof Error ? error : new CliUsageError(String(error));
}
