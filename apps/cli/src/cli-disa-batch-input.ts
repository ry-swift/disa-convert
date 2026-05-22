import { readFile, readdir, stat } from 'node:fs/promises';
import { basename, resolve } from 'node:path';
import type { KicadSdkInputFormatId } from '@kicad-interop/sdk';
import {
  CliIoError,
  CliUsageError,
  type CliInput,
  type CliInputFile,
  type ParsedCliOptions
} from './cli-runner-types.js';

type DisaBatchFormat = Extract<KicadSdkInputFormatId, 'disa-json-dsym' | 'disa-xml-dsym'>;

export async function readDisaBatchDirectoryInput(
  inputPath: string,
  options: ParsedCliOptions,
  cwd: string
): Promise<CliInput | undefined> {
  const directoryPath = resolve(cwd, inputPath);
  const inputStat = await statIfExists(directoryPath);
  if (!inputStat?.isDirectory()) {
    return undefined;
  }

  if (options.command !== 'convert') {
    throw new CliUsageError('Directory input is only supported for convert.');
  }

  const fileNames = await readDirectoryFileNames(directoryPath);
  const batchFormat = resolveDisaBatchFormat(inputPath, options.inputFormat, fileNames);
  const extension = batchFormat === 'disa-json-dsym' ? '.json.dsym' : '.xml.dsym';
  const selectedFileNames = fileNames.filter((fileName) => fileName.toLowerCase().endsWith(extension));
  const files: CliInputFile[] = [];
  let totalBytes = 0;

  for (const fileName of selectedFileNames) {
    const path = resolve(directoryPath, fileName);
    const source = await readBatchTextFile(path);
    const sourceBytes = byteLength(source);
    totalBytes += sourceBytes;
    if (totalBytes > options.maxBytes) {
      throw new CliIoError(`Input exceeds ${options.maxBytes} bytes: ${totalBytes} bytes received.`);
    }
    files.push({ fileName, path, source, sourceBytes });
  }

  return {
    source: '',
    fileName: inputPath,
    sourceBytes: totalBytes,
    batchFormat,
    directoryName: basename(directoryPath),
    files
  };
}

function resolveDisaBatchFormat(
  inputPath: string,
  inputFormat: KicadSdkInputFormatId | undefined,
  fileNames: readonly string[]
): DisaBatchFormat {
  const jsonCount = countFilesWithExtension(fileNames, '.json.dsym');
  const xmlCount = countFilesWithExtension(fileNames, '.xml.dsym');

  if (inputFormat === 'disa-json-dsym') {
    return requireDisaFiles(inputPath, inputFormat, jsonCount, '.json.dsym');
  }
  if (inputFormat === 'disa-xml-dsym') {
    return requireDisaFiles(inputPath, inputFormat, xmlCount, '.xml.dsym');
  }
  if (inputFormat !== undefined && inputFormat !== 'auto') {
    throw new CliUsageError('Directory input only supports DISA JSON/XML DSYM input formats.');
  }
  if (jsonCount > 0 && xmlCount > 0) {
    throw new CliUsageError('Directory input contains both .json.dsym and .xml.dsym files; pass --input-format explicitly.');
  }
  if (jsonCount > 0) {
    return 'disa-json-dsym';
  }
  if (xmlCount > 0) {
    return 'disa-xml-dsym';
  }
  throw new CliUsageError(`No DISA DSYM files found in directory "${inputPath}".`);
}

function requireDisaFiles(
  inputPath: string,
  inputFormat: DisaBatchFormat,
  count: number,
  extension: string
): DisaBatchFormat {
  if (count === 0) {
    throw new CliUsageError(`No ${extension} files found in directory "${inputPath}".`);
  }
  return inputFormat;
}

async function statIfExists(path: string): Promise<Awaited<ReturnType<typeof stat>> | undefined> {
  try {
    return await stat(path);
  } catch (error) {
    if (isFileNotFoundError(error)) {
      return undefined;
    }
    throw new CliIoError(`Failed to inspect input path "${path}": ${errorMessage(error)}`);
  }
}

async function readDirectoryFileNames(path: string): Promise<readonly string[]> {
  try {
    const entries = await readdir(path, { withFileTypes: true });
    return entries
      .filter((entry) => entry.isFile())
      .map((entry) => entry.name)
      .sort();
  } catch (error) {
    throw new CliIoError(`Failed to read input directory "${path}": ${errorMessage(error)}`);
  }
}

async function readBatchTextFile(path: string): Promise<string> {
  try {
    return await readFile(path, 'utf8');
  } catch (error) {
    throw new CliIoError(`Failed to read input file "${path}": ${errorMessage(error)}`);
  }
}

function countFilesWithExtension(fileNames: readonly string[], extension: string): number {
  return fileNames.filter((fileName) => fileName.toLowerCase().endsWith(extension)).length;
}

function isFileNotFoundError(error: unknown): boolean {
  return error instanceof Error && 'code' in error && error.code === 'ENOENT';
}

function errorMessage(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function byteLength(content: string): number {
  return new TextEncoder().encode(content).byteLength;
}
