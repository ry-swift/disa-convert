import type {
  KicadAt,
  KicadPoint,
  SchematicBusEntryIR,
  SchematicBusIR,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelIR,
  SchematicIR,
  SchematicJunctionIR,
  SchematicLabelIR,
  SchematicNoConnectIR,
  SchematicSheetIR,
  SchematicWireIR,
  SymbolIR,
  SymbolUnitIR
} from '@kicad-interop/sdk';

export interface SchematicBounds {
  readonly minX: number;
  readonly minY: number;
  readonly maxX: number;
  readonly maxY: number;
}

export interface SchematicSymbolLayoutItem {
  readonly id: string;
  readonly instance: SchematicIR['symbols'][number];
  readonly symbol: SymbolIR | undefined;
  readonly units: readonly SymbolUnitIR[];
}

export interface SchematicPolylineLayoutItem {
  readonly id: string;
  readonly points: readonly KicadPoint[];
  readonly item: SchematicWireIR | SchematicBusIR;
}

export interface SchematicNodeLayoutItem {
  readonly id: string;
  readonly at: KicadAt | undefined;
  readonly item: SchematicBusEntryIR | SchematicJunctionIR | SchematicNoConnectIR;
}

export interface SchematicLabelLayoutItem {
  readonly id: string;
  readonly at: KicadAt | undefined;
  readonly text: string;
  readonly item: SchematicLabelIR | SchematicGlobalLabelIR | SchematicHierarchicalLabelIR;
}

export interface SchematicSheetLayoutItem {
  readonly id: string;
  readonly at: KicadAt | undefined;
  readonly size: KicadPoint | undefined;
  readonly item: SchematicSheetIR;
}

export interface SchematicPageLayout {
  readonly name: string;
  readonly width: number;
  readonly height: number;
}

export interface SchematicRenderLayout {
  readonly ir: SchematicIR;
  readonly page: SchematicPageLayout | undefined;
  readonly symbols: readonly SchematicSymbolLayoutItem[];
  readonly wires: readonly SchematicPolylineLayoutItem[];
  readonly buses: readonly SchematicPolylineLayoutItem[];
  readonly busEntries: readonly SchematicNodeLayoutItem[];
  readonly junctions: readonly SchematicNodeLayoutItem[];
  readonly noConnects: readonly SchematicNodeLayoutItem[];
  readonly labels: readonly SchematicLabelLayoutItem[];
  readonly globalLabels: readonly SchematicLabelLayoutItem[];
  readonly hierarchicalLabels: readonly SchematicLabelLayoutItem[];
  readonly sheets: readonly SchematicSheetLayoutItem[];
  readonly sheetInstances: SchematicIR['sheetInstances'];
  readonly bounds: SchematicBounds;
}

export interface SchematicViewport {
  readonly minX: number;
  readonly minY: number;
  readonly width: number;
  readonly height: number;
  readonly scale: number;
  readonly offsetX: number;
  readonly offsetY: number;
}

export interface SchematicViewportOptions {
  readonly paddingMm?: number;
  readonly widthPx?: number;
  readonly heightPx?: number;
  readonly scale?: number;
  readonly offsetX?: number;
  readonly offsetY?: number;
}
