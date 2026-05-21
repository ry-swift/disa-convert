import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';
import {
  diffSymbolLibrarySemantics,
  exportKicadSdkArtifacts,
  parseKicadSdkDocument,
  type KicadSdkArtifactFormatId,
  type KicadSdkDocument,
  type KicadSdkSourceFormatId,
  type SymbolLibraryIR
} from '@kicad-interop/sdk';

const __dirname = dirname(fileURLToPath(import.meta.url));
const projectRoot = resolve(__dirname, '..');
const sourcePath = resolve(projectRoot, '4xxx.kicad_sym');
const source = readFileSync(sourcePath, 'utf8');
const disaFormats = ['disa-json-dsym', 'disa-xml-dsym'] as const;
const targetFormats = ['kicad-symbol-lib', 'gsch-symbol-lib'] as const;

describe('4xxx.kicad_sym DISA supported semantics through project DISA extension', () => {
  it('preserves supported SymbolLibraryIR semantics through DISA JSON/XML routes', () => {
    const routes = collectRoutes();
    const routeNames = routes.map((route) => route.name);

    expect(routeNames).toEqual([
      'disa-json-dsym -> kicad-symbol-lib',
      'disa-json-dsym -> gsch-symbol-lib',
      'disa-xml-dsym -> kicad-symbol-lib',
      'disa-xml-dsym -> gsch-symbol-lib'
    ]);

    for (const route of routes) {
      expect(route.targetExport.ok, route.name).toBe(true);
      expect(route.reparse.ok, route.name).toBe(true);
      expect(route.semanticDiff.changes, route.name).toEqual([]);
    }
  });
});

interface RoundTripRoute {
  readonly name: string;
  readonly targetExport: ReturnType<typeof exportKicadSdkArtifacts>;
  readonly reparse: ReturnType<typeof parseKicadSdkDocument>;
  readonly semanticDiff: ReturnType<typeof diffSymbolLibrarySemantics>;
}

function collectRoutes(): RoundTripRoute[] {
  const originalDocument = parseSymbolDocument(source, 'kicad-symbol-lib', '4xxx.kicad_sym');
  const disaExport = exportKicadSdkArtifacts(originalDocument, {
    formats: [...disaFormats],
    filename: '4xxx.kicad_sym',
    trailingNewline: true
  });

  expect(disaExport.ok).toBe(true);
  expect(disaExport.artifacts.length).toBe(originalDocument.ir.symbols.length * disaFormats.length);

  return disaFormats.flatMap((disaFormat) => {
    const disaArtifacts = disaExport.artifacts.filter((artifact) => artifact.formatId === disaFormat);
    const reparsedLibrary = reparseDisaArtifacts(originalDocument.ir, disaFormat, disaArtifacts);
    const semanticDiff = diffSymbolLibrarySemantics(originalDocument.ir, reparsedLibrary);
    const reparsedDocument = symbolDocumentFromIR(disaFormat, reparsedLibrary, originalDocument);

    return targetFormats.map((targetFormat) => {
      const targetExport = exportKicadSdkArtifacts(reparsedDocument, {
        formats: [targetFormat],
        filename: '4xxx.kicad_sym',
        trailingNewline: true
      });
      const targetArtifact = targetExport.artifacts[0];
      const reparse = targetArtifact
        ? parseKicadSdkDocument(targetArtifact.content, {
          format: targetFormat,
          fileName: targetArtifact.filename
        })
        : parseKicadSdkDocument('', { format: targetFormat });

      return {
        name: `${disaFormat} -> ${targetFormat}`,
        targetExport,
        reparse,
        semanticDiff
      };
    });
  });
}

function reparseDisaArtifacts(
  originalLibrary: SymbolLibraryIR,
  disaFormat: (typeof disaFormats)[number],
  artifacts: readonly ReturnType<typeof exportKicadSdkArtifacts>['artifacts'][number][]
): SymbolLibraryIR {
  const symbols = artifacts.flatMap((artifact) =>
    parseSymbolDocument(artifact.content, disaFormat, artifact.filename).ir.symbols
  );

  return {
    ...originalLibrary,
    symbols
  };
}

function parseSymbolDocument(
  content: string,
  format: KicadSdkSourceFormatId,
  fileName: string
): Extract<KicadSdkDocument, { readonly kind: 'symbol-library' }> {
  const parsed = parseKicadSdkDocument(content, { format, fileName });
  expect(parsed.ok, `${format} parse failed`).toBe(true);
  if (!parsed.ok || parsed.document.kind !== 'symbol-library') {
    throw new Error(`Expected ${format} to parse as symbol library`);
  }
  return parsed.document;
}

function symbolDocumentFromIR(
  formatId: KicadSdkSourceFormatId,
  ir: SymbolLibraryIR,
  sourceDocument: Extract<KicadSdkDocument, { readonly kind: 'symbol-library' }>
): Extract<KicadSdkDocument, { readonly kind: 'symbol-library' }> {
  return {
    kind: 'symbol-library',
    formatId: formatId as Extract<KicadSdkArtifactFormatId, KicadSdkSourceFormatId>,
    ir,
    metrics: {
      ...sourceDocument.metrics,
      sourceBytes: 0,
      symbolDefinitionCount: ir.symbols.length,
      diagnosticCount: 0,
      blockingDiagnosticCount: 0
    },
    diagnostics: []
  };
}
