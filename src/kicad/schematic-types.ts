import type { SExprList } from '../sexpr/index.js';
import type { UnknownKiCadEntry } from './document-types.js';

export interface KicadSchematic {
  readonly version?: number;
  readonly generator?: string;
  readonly generatorVersion?: string;
  readonly uuid?: string;
  readonly paper?: string;
  readonly embeddedFonts?: boolean;
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

export interface SchematicMetadataIR {
  readonly version?: number;
  readonly generator?: string;
  readonly generatorVersion?: string;
  readonly uuid?: string;
  readonly paper?: string;
  readonly embeddedFonts?: boolean;
}

export interface SchematicIR extends SchematicMetadataIR {}
