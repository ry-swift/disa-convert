import type { SExprList } from '@kicad-interop/sexpr';
import type { FillStyle, KicadAt, KicadPoint, StrokeStyle, TextEffects, UnknownKiCadEntry } from '@kicad-interop/core';
import type { KicadPropertyAst, KicadSymbolAst, PropertyIR, SymbolIR } from '@kicad-interop/symbol';

export interface KicadSchematic {
  readonly version?: number;
  readonly generator?: string;
  readonly generatorVersion?: string;
  readonly uuid?: string;
  readonly paper?: string;
  readonly embeddedFonts?: boolean;
  readonly libSymbols: SchematicLibrarySymbolsAst;
  readonly symbols: readonly SchematicSymbolInstanceAst[];
  readonly wires: readonly SchematicWireAst[];
  readonly buses: readonly SchematicBusAst[];
  readonly busEntries: readonly SchematicBusEntryAst[];
  readonly junctions: readonly SchematicJunctionAst[];
  readonly noConnects: readonly SchematicNoConnectAst[];
  readonly labels: readonly SchematicLabelAst[];
  readonly globalLabels: readonly SchematicGlobalLabelAst[];
  readonly hierarchicalLabels: readonly SchematicHierarchicalLabelAst[];
  readonly sheets: readonly SchematicSheetAst[];
  readonly sheetInstances: SchematicSheetInstancesAst;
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
  readonly wires: readonly SchematicWireIR[];
  readonly buses: readonly SchematicBusIR[];
  readonly busEntries: readonly SchematicBusEntryIR[];
  readonly junctions: readonly SchematicJunctionIR[];
  readonly noConnects: readonly SchematicNoConnectIR[];
  readonly labels: readonly SchematicLabelIR[];
  readonly globalLabels: readonly SchematicGlobalLabelIR[];
  readonly hierarchicalLabels: readonly SchematicHierarchicalLabelIR[];
  readonly sheets: readonly SchematicSheetIR[];
  readonly sheetInstances: SchematicSheetInstancesIR;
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

interface BaseConnectivityAst {
  readonly uuid?: string;
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

interface BasePolylineAst extends BaseConnectivityAst {
  readonly points: readonly KicadPoint[];
  readonly stroke?: StrokeStyle;
}

export interface SchematicWireAst extends BasePolylineAst {}

export interface SchematicBusAst extends BasePolylineAst {}

export interface SchematicBusEntryAst extends BaseConnectivityAst {
  readonly at?: KicadAt;
  readonly size?: KicadPoint;
  readonly stroke?: StrokeStyle;
}

export interface SchematicJunctionAst extends BaseConnectivityAst {
  readonly at?: KicadAt;
  readonly diameter?: number;
  readonly color?: readonly number[];
}

export interface SchematicNoConnectAst extends BaseConnectivityAst {
  readonly at?: KicadAt;
}

interface BaseLabelAst extends BaseConnectivityAst {
  readonly text: string;
  readonly at?: KicadAt;
  readonly fieldsAutoplaced?: boolean;
  readonly effects?: TextEffects;
  readonly properties: readonly KicadPropertyAst[];
}

export interface SchematicLabelAst extends BaseLabelAst {}

export interface SchematicGlobalLabelAst extends BaseLabelAst {
  readonly shape?: string;
}

export interface SchematicHierarchicalLabelAst extends BaseLabelAst {
  readonly shape?: string;
}

export interface SchematicSheetAst extends BaseConnectivityAst {
  readonly at?: KicadAt;
  readonly size?: KicadPoint;
  readonly fieldsAutoplaced?: boolean;
  readonly stroke?: StrokeStyle;
  readonly fill?: FillStyle;
  readonly properties: readonly KicadPropertyAst[];
  readonly pins: readonly SchematicSheetPinAst[];
  readonly instances?: SchematicSheetInstancesAst;
}

export interface SchematicSheetPinAst extends BaseConnectivityAst {
  readonly name: string;
  readonly electricalType: string;
  readonly at?: KicadAt;
  readonly effects?: TextEffects;
}

export interface SchematicSheetInstancesAst {
  readonly paths: readonly SchematicSheetPathInstanceAst[];
  readonly projects: readonly SchematicSheetProjectInstanceAst[];
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source?: SExprList;
}

export interface SchematicSheetProjectInstanceAst {
  readonly name: string;
  readonly paths: readonly SchematicSheetPathInstanceAst[];
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

export interface SchematicSheetPathInstanceAst {
  readonly path: string;
  readonly page?: string;
  readonly unknownEntries: readonly UnknownKiCadEntry[];
  readonly source: SExprList;
}

interface BaseNodeIR {
  readonly id: string;
  readonly uuid?: string;
}

interface BasePolylineIR extends BaseNodeIR {
  readonly points: readonly KicadPoint[];
  readonly stroke?: StrokeStyle;
}

export interface SchematicWireIR extends BasePolylineIR {}

export interface SchematicBusIR extends BasePolylineIR {}

export interface SchematicBusEntryIR extends BaseNodeIR {
  readonly at?: KicadAt;
  readonly size?: KicadPoint;
  readonly stroke?: StrokeStyle;
}

export interface SchematicJunctionIR extends BaseNodeIR {
  readonly at?: KicadAt;
  readonly diameter?: number;
  readonly color?: readonly number[];
}

export interface SchematicNoConnectIR extends BaseNodeIR {
  readonly at?: KicadAt;
}

interface BaseLabelIR extends BaseNodeIR {
  readonly text: string;
  readonly at?: KicadAt;
  readonly fieldsAutoplaced?: boolean;
  readonly effects?: TextEffects;
  readonly properties: readonly PropertyIR[];
}

export interface SchematicLabelIR extends BaseLabelIR {}

export interface SchematicGlobalLabelIR extends BaseLabelIR {
  readonly shape?: string;
}

export interface SchematicHierarchicalLabelIR extends BaseLabelIR {
  readonly shape?: string;
}

export interface SchematicSheetIR extends BaseNodeIR {
  readonly at?: KicadAt;
  readonly size?: KicadPoint;
  readonly fieldsAutoplaced?: boolean;
  readonly stroke?: StrokeStyle;
  readonly fill?: FillStyle;
  readonly properties: readonly PropertyIR[];
  readonly pins: readonly SchematicSheetPinIR[];
  readonly instances?: SchematicSheetInstancesIR;
}

export interface SchematicSheetPinIR extends BaseNodeIR {
  readonly name: string;
  readonly electricalType: string;
  readonly at?: KicadAt;
  readonly effects?: TextEffects;
}

export interface SchematicSheetInstancesIR {
  readonly paths: readonly SchematicSheetPathInstanceIR[];
  readonly projects: readonly SchematicSheetProjectInstanceIR[];
}

export interface SchematicSheetProjectInstanceIR {
  readonly name: string;
  readonly paths: readonly SchematicSheetPathInstanceIR[];
}

export interface SchematicSheetPathInstanceIR {
  readonly id: string;
  readonly path: string;
  readonly page?: string;
}
