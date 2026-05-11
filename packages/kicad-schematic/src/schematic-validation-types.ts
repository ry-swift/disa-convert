import type { SExprParseOptions } from '@kicad-interop/sexpr';
import type {
  SchematicNetGraphDiagnostic,
  SchematicNetGraphLabelRef,
  SchematicNetGraphSheetPinRef
} from './schematic-netgraph.js';
import type { SchematicIR } from './schematic-types.js';

export type SchematicValidationStageName =
  | 'parser'
  | 'serializer'
  | 'renderer'
  | 'netgraph'
  | 'analyzer'
  | 'kicad-cli';

export type SchematicValidationStageStatus = 'pass' | 'fail' | 'skipped';
export type SchematicValidationFailureDomain = SchematicValidationStageName;
export type SchematicEquivalentAnalysisSource = 'typescript-netgraph-equivalent';

export interface SchematicValidationStage {
  readonly name: SchematicValidationStageName;
  readonly status: SchematicValidationStageStatus;
  readonly message: string;
  readonly failureDomain?: SchematicValidationFailureDomain;
  readonly details?: Record<string, unknown>;
}

export interface SchematicRoundTripValidationMetrics {
  readonly sourceBytes: number;
  readonly serializedBytes?: number;
  readonly symbolCount?: number;
  readonly wireCount?: number;
  readonly netCount?: number;
  readonly blockingDiagnosticCount?: number;
}

export interface SchematicEquivalentComponent {
  readonly id: string;
  readonly libId: string;
  readonly reference?: string;
  readonly value?: string;
  readonly footprint?: string;
  readonly uuid?: string;
  readonly unit?: number;
  readonly bodyStyle?: number;
}

export interface SchematicEquivalentNetPin {
  readonly instanceId: string;
  readonly instanceUuid?: string;
  readonly libId: string;
  readonly unit?: number;
  readonly bodyStyle?: number;
  readonly pinNumber?: string;
  readonly pinUuid?: string;
  readonly symbolPinId: string;
}

export interface SchematicEquivalentNet {
  readonly id: string;
  readonly name?: string;
  readonly nodeCount: number;
  readonly coordinateKeys: readonly string[];
  readonly pins: readonly SchematicEquivalentNetPin[];
  readonly labels: readonly SchematicNetGraphLabelRef[];
  readonly sheetPins: readonly SchematicNetGraphSheetPinRef[];
  readonly noConnectCount: number;
}

export interface SchematicEquivalentAnalysis {
  readonly source: SchematicEquivalentAnalysisSource;
  readonly components: readonly SchematicEquivalentComponent[];
  readonly nets: readonly SchematicEquivalentNet[];
  readonly diagnostics: readonly SchematicNetGraphDiagnostic[];
}

export interface SchematicRoundTripValidationReport {
  readonly schemaVersion: '1.0';
  readonly fixtureName: string;
  readonly status: Extract<SchematicValidationStageStatus, 'pass' | 'fail'>;
  readonly failureDomain?: SchematicValidationFailureDomain;
  readonly stages: readonly SchematicValidationStage[];
  readonly metrics: SchematicRoundTripValidationMetrics;
  readonly analysis?: SchematicEquivalentAnalysis;
}

export interface SchematicRoundTripValidationOptions {
  readonly fixtureName?: string;
  readonly parseOptions?: SExprParseOptions;
  readonly renderSvg?: (ir: SchematicIR) => string;
}
