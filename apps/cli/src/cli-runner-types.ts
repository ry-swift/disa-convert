import type {
  KicadSdkArtifactFormatId,
  KicadSdkDiagnostic,
  KicadSdkDocument,
  KicadSdkInputFormatId,
  KicadSdkMetrics
} from '@kicad-interop/sdk';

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

export interface ParsedCliOptions {
  readonly command: KicadCliCommand;
  readonly input?: string;
  readonly output?: string;
  readonly inputFormat?: KicadSdkInputFormatId;
  readonly artifactFormats: readonly KicadSdkArtifactFormatId[];
  readonly compareSource?: string;
  readonly filename?: string;
  readonly maxBytes: number;
  readonly space?: number;
}

export interface CommanderCliOptions {
  readonly input?: string;
  readonly output?: string;
  readonly inputFormat?: KicadSdkInputFormatId;
  readonly format?: readonly KicadSdkArtifactFormatId[];
  readonly compareSource?: string;
  readonly filename?: string;
  readonly maxBytes: number;
  readonly space?: number;
}

export interface CliInput {
  readonly source: string;
  readonly fileName?: string;
  readonly sourceBytes: number;
  readonly batchFormat?: Extract<KicadSdkInputFormatId, 'disa-json-dsym' | 'disa-xml-dsym'>;
  readonly directoryName?: string;
  readonly files?: readonly CliInputFile[];
}

export interface CliInputFile {
  readonly fileName: string;
  readonly path: string;
  readonly source: string;
  readonly sourceBytes: number;
}

export class CliUsageError extends Error {}

export class CliIoError extends Error {}
