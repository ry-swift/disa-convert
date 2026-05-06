import type { SExprList } from '../sexpr/index.js';
import type { KicadAt, UnknownKiCadEntry } from './document-types.js';
import type { KicadPropertyAst, KicadSymbolAst, PropertyIR, SymbolIR } from './types.js';

export interface KicadSchematic {
  readonly version?: number;
  readonly generator?: string;
  readonly generatorVersion?: string;
  readonly uuid?: string;
  readonly paper?: string;
  readonly embeddedFonts?: boolean;
  readonly libSymbols: SchematicLibrarySymbolsAst;
  readonly symbols: readonly SchematicSymbolInstanceAst[];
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

export interface SchematicIR extends SchematicMetadataIR {
  readonly libSymbols: readonly SymbolIR[];
  readonly symbols: readonly SchematicSymbolInstanceIR[];
}

export interface SchematicLibrarySymbolsAst {
  readonly symbols: readonly KicadSymbolAst[];
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source?: SExprList;
}

export interface SchematicSymbolInstanceAst {
  readonly libId: string;
  readonly at?: KicadAt;
  readonly unit?: number;
  readonly bodyStyle?: number;
  readonly excludeFromSim?: boolean;
  readonly inBom?: boolean;
  readonly onBoard?: boolean;
  readonly inPosFiles?: boolean;
  readonly dnp?: boolean;
  readonly fieldsAutoplaced?: boolean;
  readonly uuid?: string;
  readonly properties: readonly KicadPropertyAst[];
  readonly pins: readonly SchematicSymbolPinAst[];
  readonly instances?: SchematicInstancesAst;
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

export interface SchematicSymbolPinAst {
  readonly number: string;
  readonly uuid?: string;
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

export interface SchematicInstancesAst {
  readonly projects: readonly SchematicProjectInstanceAst[];
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

export interface SchematicProjectInstanceAst {
  readonly name: string;
  readonly paths: readonly SchematicPathInstanceAst[];
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

export interface SchematicPathInstanceAst {
  readonly path: string;
  readonly reference?: string;
  readonly unit?: number;
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

export interface SchematicSymbolInstanceIR {
  readonly id: string;
  readonly libId: string;
  readonly at?: KicadAt;
  readonly unit?: number;
  readonly bodyStyle?: number;
  readonly uuid?: string;
  readonly properties: readonly PropertyIR[];
  readonly pins: readonly SchematicSymbolPinIR[];
  readonly instances?: SchematicInstancesIR;
}

export interface SchematicSymbolPinIR {
  readonly number: string;
  readonly uuid?: string;
}

export interface SchematicInstancesIR {
  readonly projects: readonly SchematicProjectInstanceIR[];
}

export interface SchematicProjectInstanceIR {
  readonly name: string;
  readonly paths: readonly SchematicPathInstanceIR[];
}

export interface SchematicPathInstanceIR {
  readonly path: string;
  readonly reference?: string;
  readonly unit?: number;
}
