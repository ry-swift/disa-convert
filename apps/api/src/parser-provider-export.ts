import { randomUUID } from 'node:crypto';
import {
  GSCH_SYMBOL_LIBRARY_CONTENT_TYPE,
  KICAD_SYMBOL_LIBRARY_CONTENT_TYPE,
  materializeKicadSchematicFromIR,
  materializeKicadSymbolLibraryFromIR,
  parseGschSymbolLibrary,
  parseKicadSchematic,
  parseKicadSymbolLibrary,
  serializeGschSymbolLibraryFromIR,
  serializeKicadSymbolLibraryFromIR,
  serializeKicadSchematic,
  serializeKicadSymbolLibrary,
  serializeSchematicJson,
  serializeSymbolLibraryJson,
  type KicadApiTargetFormat,
  type KicadArtifactDto,
  type KicadExportRequestDto,
  type SchematicIR,
  type SymbolLibraryIR
} from '@kicad-interop/sdk';

const JSON_CONTENT_TYPE = 'application/json;charset=utf-8';
const KICAD_SCHEMATIC_CONTENT_TYPE = 'application/x-kicad-schematic;charset=utf-8';

export function createExportArtifact(request: KicadExportRequestDto): KicadArtifactDto {
  switch (request.targetFormat) {
    case 'symbol-ir-json':
      assertKind(request.kind, 'symbol-library', request.targetFormat);
      return artifactFromContent(request.targetFormat, jsonFilename(request.fileName, 'symbol-library'), JSON_CONTENT_TYPE, serializeSymbolLibraryJson(request.ir as SymbolLibraryIR));
    case 'schematic-ir-json':
      assertKind(request.kind, 'schematic', request.targetFormat);
      return artifactFromContent(request.targetFormat, jsonFilename(request.fileName, 'schematic'), JSON_CONTENT_TYPE, serializeSchematicJson(request.ir as SchematicIR));
    case 'gsch-symbol-lib':
      assertKind(request.kind, 'symbol-library', request.targetFormat);
      return gschArtifact(request.ir as SymbolLibraryIR, request.fileName);
    case 'kicad-symbol-lib':
      assertKind(request.kind, 'symbol-library', request.targetFormat);
      return kicadSymbolArtifact(request);
    case 'kicad-schematic':
      assertKind(request.kind, 'schematic', request.targetFormat);
      return kicadSchematicArtifact(request);
  }
}

function gschArtifact(ir: SymbolLibraryIR, fileName?: string): KicadArtifactDto {
  const content = serializeGschSymbolLibraryFromIR(ir, { trailingNewline: true });
  parseGschSymbolLibrary(content);
  return artifactFromContent('gsch-symbol-lib', `${baseName(fileName ?? ir.symbols[0]?.name ?? 'symbol-library', ['.gsch_symbol_lib', '.kicad_sym'])}.gsch_symbol_lib`, GSCH_SYMBOL_LIBRARY_CONTENT_TYPE, content);
}

function kicadSymbolArtifact(request: KicadExportRequestDto): KicadArtifactDto {
  if (request.sourceText === undefined) {
    const ir = request.ir as SymbolLibraryIR;
    const content = serializeKicadSymbolLibraryFromIR(ir, { trailingNewline: true });
    parseKicadSymbolLibrary(content);
    return artifactFromContent('kicad-symbol-lib', `${baseName(request.fileName ?? ir.symbols[0]?.name ?? 'symbol-library', ['.kicad_sym'])}.kicad_sym`, KICAD_SYMBOL_LIBRARY_CONTENT_TYPE, content);
  }
  const baseLibrary = parseKicadSymbolLibrary(request.sourceText);
  const materialized = materializeKicadSymbolLibraryFromIR(baseLibrary, request.ir as SymbolLibraryIR);
  const content = serializeKicadSymbolLibrary(materialized, {
    trailingNewline: true,
    ...(request.preserveSourceText === undefined ? {} : { preserveSourceText: request.preserveSourceText })
  });
  parseKicadSymbolLibrary(content);
  return artifactFromContent('kicad-symbol-lib', `${baseName(request.fileName ?? materialized.symbols[0]?.name ?? 'symbol-library', ['.kicad_sym'])}.kicad_sym`, KICAD_SYMBOL_LIBRARY_CONTENT_TYPE, content);
}

function kicadSchematicArtifact(request: KicadExportRequestDto): KicadArtifactDto {
  if (request.sourceText === undefined) {
    throw unsupportedNativeExport('kicad-schematic');
  }
  const baseSchematic = parseKicadSchematic(request.sourceText);
  const materialized = materializeKicadSchematicFromIR(baseSchematic, request.ir as SchematicIR);
  const content = serializeKicadSchematic(materialized, {
    trailingNewline: true,
    ...(request.preserveSourceText === undefined ? {} : { preserveSourceText: request.preserveSourceText })
  });
  parseKicadSchematic(content);
  return artifactFromContent('kicad-schematic', `${baseName(request.fileName ?? 'schematic', ['.kicad_sch'])}.kicad_sch`, KICAD_SCHEMATIC_CONTENT_TYPE, content);
}

function artifactFromContent(
  targetFormat: KicadApiTargetFormat,
  fileName: string,
  contentType: string,
  content: string
): KicadArtifactDto {
  return {
    id: `${targetFormat}-${randomUUID()}`,
    kind: 'export',
    fileName,
    contentType,
    sizeBytes: byteLength(content),
    createdAt: new Date().toISOString(),
    content
  };
}

function assertKind(actual: string, expected: string, targetFormat: KicadApiTargetFormat): void {
  if (actual !== expected) {
    const error = new Error(`${targetFormat} export requires ${expected}, received ${actual}.`);
    error.name = 'KicadApiUnsupportedExportError';
    throw error;
  }
}

function unsupportedNativeExport(targetFormat: KicadApiTargetFormat): Error {
  const error = new Error(`${targetFormat} export requires sourceText so unknown KiCad nodes can be preserved.`);
  error.name = 'KicadApiUnsupportedExportError';
  return error;
}

function byteLength(content: string): number {
  return new TextEncoder().encode(content).byteLength;
}

function jsonFilename(fileName: string | undefined, fallback: string): string {
  return `${baseName(fileName ?? fallback, ['.json', '.kicad_sym', '.kicad_sch'])}.json`;
}

function baseName(input: string, extensionsToStrip: readonly string[]): string {
  const lastPathSegment = input.trim().split(/[\\/]/).filter(Boolean).at(-1) ?? '';
  const lower = lastPathSegment.toLowerCase();
  const matchedExtension = extensionsToStrip.find((extension) => lower.endsWith(extension));
  const withoutExtension = matchedExtension ? lastPathSegment.slice(0, -matchedExtension.length) : lastPathSegment;
  const cleaned = withoutExtension
    .normalize('NFKC')
    .replace(/[<>:"|?*\u0000-\u001f]/g, '-')
    .replace(/\s+/g, '_')
    .replace(/_+/g, '_')
    .replace(/-+/g, '-')
    .replace(/^[._-]+|[._-]+$/g, '');

  return cleaned || 'artifact';
}
