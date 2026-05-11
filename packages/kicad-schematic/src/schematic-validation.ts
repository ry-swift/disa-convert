import { withOptional } from '@kicad-interop/core';
import {
  createSchematicNetGraphSnapshot,
  deriveSchematicNetGraph,
  isBlockingSchematicNetGraphDiagnostic,
  type SchematicNetGraph,
  type SchematicNetGraphDiagnostic,
  type SchematicNetGraphLabelRef,
  type SchematicNetGraphNet,
  type SchematicNetGraphPinRef,
  type SchematicNetGraphSheetPinRef
} from './schematic-netgraph.js';
import { toSchematicIR } from './schematic-ir.js';
import { parseKicadSchematic } from './schematic-parser.js';
import { serializeKicadSchematic } from './schematic-serializer.js';
import type { KicadSchematic, SchematicIR, SchematicSymbolInstanceIR } from './schematic-types.js';
import type { PropertyIR } from '@kicad-interop/symbol';
import type { SExprParseOptions } from '@kicad-interop/sexpr';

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

interface ValidationState {
  readonly stages: SchematicValidationStage[];
  readonly metrics: MutableValidationMetrics;
  schematic?: KicadSchematic;
  reparsed?: KicadSchematic;
  ir?: SchematicIR;
  graph?: SchematicNetGraph;
  analysis?: SchematicEquivalentAnalysis;
}

interface MutableValidationMetrics {
  sourceBytes: number;
  serializedBytes?: number;
  symbolCount?: number;
  wireCount?: number;
  netCount?: number;
  blockingDiagnosticCount?: number;
}

interface FinalizeState {
  readonly stages: readonly SchematicValidationStage[];
  readonly metrics: SchematicRoundTripValidationMetrics;
  readonly analysis?: SchematicEquivalentAnalysis;
}

/**
 * 针对 `.kicad_sch` 文本创建可 CI 消费的 round-trip 验证报告。
 *
 * 核心模块只使用 TypeScript parser/serializer、可选 renderer 回调和 NetGraph；
 * KiCad CLI 等 Node-only 外部进程由脚本层附加为独立阶段。
 */
export function createKicadSchematicRoundTripReport(
  source: string,
  options: SchematicRoundTripValidationOptions = {}
): SchematicRoundTripValidationReport {
  const state: ValidationState = {
    stages: [],
    metrics: {
      sourceBytes: encodedSize(source)
    }
  };

  runParserStage(source, state, options);
  if (!state.schematic) {
    return finalizeReport(options.fixtureName, state);
  }

  runSerializerStage(state, options);
  if (!state.ir) {
    return finalizeReport(options.fixtureName, state);
  }

  runRendererStage(state.ir, options.renderSvg, state);
  runNetGraphStage(state);
  runAnalyzerStage(state);

  return finalizeReport(options.fixtureName, state);
}

/**
 * 从 SchematicIR 和 NetGraph 提取 kicad-happy 等价语义摘要。
 */
export function extractSchematicEquivalentAnalysis(
  ir: SchematicIR,
  graph: SchematicNetGraph
): SchematicEquivalentAnalysis {
  return {
    source: 'typescript-netgraph-equivalent',
    components: ir.symbols.map(componentFromSymbol).sort((left, right) => componentSortKey(left).localeCompare(componentSortKey(right))),
    nets: graph.nets.map(netFromGraph).sort((left, right) => left.id.localeCompare(right.id)),
    diagnostics: [...graph.diagnostics].sort(compareDiagnostics)
  };
}

/**
 * 给现有报告追加外部阶段，并重新计算整体状态。
 */
export function appendSchematicValidationStage(
  report: SchematicRoundTripValidationReport,
  stage: SchematicValidationStage
): SchematicRoundTripValidationReport {
  const state = withOptional({
    stages: [...report.stages, stage],
    metrics: report.metrics,
    analysis: report.analysis
  });
  return finalizeReport(report.fixtureName, state);
}

/**
 * 序列化验证报告，固定两空格缩进和尾随换行，便于 CI artifact diff。
 */
export function serializeSchematicValidationReport(report: SchematicRoundTripValidationReport): string {
  return `${JSON.stringify(report, null, 2)}\n`;
}

function runParserStage(source: string, state: ValidationState, options: SchematicRoundTripValidationOptions = {}): void {
  try {
    const schematic = parseKicadSchematic(source, options.parseOptions);
    state.schematic = schematic;
    state.metrics.symbolCount = schematic.symbols.length;
    state.metrics.wireCount = schematic.wires.length;
    state.stages.push(passStage('parser', 'TypeScript parser accepted schematic source.', {
      ...schematicCounts(schematic),
      version: schematic.version,
      generator: schematic.generator
    }));
  } catch (error) {
    state.stages.push(failStage('parser', errorToMessage(error)));
  }
}

function runSerializerStage(state: ValidationState, options: SchematicRoundTripValidationOptions = {}): void {
  if (!state.schematic) {
    return;
  }

  try {
    const serialized = serializeKicadSchematic(state.schematic, { trailingNewline: true });
    const reparsed = parseKicadSchematic(serialized, options.parseOptions);
    const beforeCounts = schematicCounts(state.schematic);
    const afterCounts = schematicCounts(reparsed);
    state.reparsed = reparsed;
    state.ir = toSchematicIR(reparsed);
    state.metrics.serializedBytes = encodedSize(serialized);

    if (!countsMatch(beforeCounts, afterCounts)) {
      state.stages.push(failStage('serializer', 'Serialized schematic reparsed with changed structural counts.', {
        before: beforeCounts,
        after: afterCounts
      }));
      return;
    }

    state.stages.push(passStage('serializer', 'Serialized schematic reparsed with stable structural counts.', {
      serializedBytes: state.metrics.serializedBytes,
      counts: afterCounts
    }));
  } catch (error) {
    state.stages.push(failStage('serializer', errorToMessage(error)));
  }
}

function runRendererStage(
  ir: SchematicIR,
  renderSvg: ((ir: SchematicIR) => string) | undefined,
  state: ValidationState
): void {
  if (!renderSvg) {
    state.stages.push(skippedStage('renderer', 'No renderer callback supplied.'));
    return;
  }

  try {
    const svg = renderSvg(ir);
    if (!svg.includes('<svg') || !svg.includes('</svg>')) {
      state.stages.push(failStage('renderer', 'Renderer callback did not return a complete SVG document.'));
      return;
    }
    state.stages.push(passStage('renderer', 'Renderer callback produced SVG output.', {
      svgBytes: encodedSize(svg)
    }));
  } catch (error) {
    state.stages.push(failStage('renderer', errorToMessage(error)));
  }
}

function runNetGraphStage(state: ValidationState): void {
  if (!state.ir) {
    return;
  }

  try {
    const graph = deriveSchematicNetGraph(state.ir);
    const snapshot = createSchematicNetGraphSnapshot(graph);
    const blockingDiagnostics = graph.diagnostics.filter(isBlockingSchematicNetGraphDiagnostic);
    state.graph = graph;
    state.metrics.netCount = graph.nets.length;
    state.metrics.blockingDiagnosticCount = blockingDiagnostics.length;

    if (blockingDiagnostics.length > 0) {
      state.stages.push(failStage('netgraph', 'NetGraph reported blocking diagnostics.', {
        netCount: graph.nets.length,
        blockingDiagnostics
      }));
      return;
    }

    state.stages.push(passStage('netgraph', 'NetGraph derived schematic connectivity without blocking diagnostics.', {
      netCount: graph.nets.length,
      diagnosticCount: graph.diagnostics.length,
      snapshotNodeCount: snapshot.nodes.length
    }));
  } catch (error) {
    state.stages.push(failStage('netgraph', errorToMessage(error)));
  }
}

function runAnalyzerStage(state: ValidationState): void {
  if (!state.ir || !state.graph) {
    state.stages.push(skippedStage('analyzer', 'Analyzer requires successful IR and NetGraph stages.'));
    return;
  }

  try {
    const analysis = extractSchematicEquivalentAnalysis(state.ir, state.graph);
    state.analysis = analysis;
    state.stages.push(passStage('analyzer', 'Equivalent analyzer extracted components and nets.', {
      componentCount: analysis.components.length,
      netCount: analysis.nets.length,
      diagnosticCount: analysis.diagnostics.length
    }));
  } catch (error) {
    state.stages.push(failStage('analyzer', errorToMessage(error)));
  }
}

function finalizeReport(
  fixtureName: string | undefined,
  state: FinalizeState
): SchematicRoundTripValidationReport {
  const failingStage = state.stages.find((stage) => stage.status === 'fail');
  return withOptional({
    schemaVersion: '1.0' as const,
    fixtureName: fixtureName ?? 'schematic',
    status: failingStage ? 'fail' as const : 'pass' as const,
    failureDomain: failingStage?.failureDomain,
    stages: state.stages,
    metrics: compactMetrics(state.metrics),
    analysis: state.analysis
  });
}

function compactMetrics(metrics: SchematicRoundTripValidationMetrics): SchematicRoundTripValidationMetrics {
  return withOptional({ ...metrics });
}

function componentFromSymbol(symbol: SchematicSymbolInstanceIR): SchematicEquivalentComponent {
  return withOptional({
    id: symbol.id,
    libId: symbol.libId,
    reference: propertyValue(symbol.properties, 'Reference'),
    value: propertyValue(symbol.properties, 'Value'),
    footprint: propertyValue(symbol.properties, 'Footprint'),
    uuid: symbol.uuid,
    unit: symbol.unit,
    bodyStyle: symbol.bodyStyle
  });
}

function netFromGraph(net: SchematicNetGraphNet): SchematicEquivalentNet {
  return withOptional({
    id: net.id,
    name: net.name,
    nodeCount: net.nodeIds.length,
    coordinateKeys: [...net.coordinateKeys].sort(),
    pins: net.pins.map(netPinFromGraph).sort((left, right) => netPinSortKey(left).localeCompare(netPinSortKey(right))),
    labels: [...net.labels].sort((left, right) => labelSortKey(left).localeCompare(labelSortKey(right))),
    sheetPins: [...net.sheetPins].sort((left, right) => sheetPinSortKey(left).localeCompare(sheetPinSortKey(right))),
    noConnectCount: net.noConnectNodeIds.length
  });
}

function netPinFromGraph(pin: SchematicNetGraphPinRef): SchematicEquivalentNetPin {
  return withOptional({
    instanceId: pin.instanceId,
    instanceUuid: pin.instanceUuid,
    libId: pin.libId,
    unit: pin.unit,
    bodyStyle: pin.bodyStyle,
    pinNumber: pin.pinNumber,
    pinUuid: pin.pinUuid,
    symbolPinId: pin.symbolPinId
  });
}

function passStage(
  name: SchematicValidationStageName,
  message: string,
  details?: Record<string, unknown>
): SchematicValidationStage {
  return withOptional({ name, status: 'pass' as const, message, details });
}

function failStage(
  name: SchematicValidationStageName,
  message: string,
  details?: Record<string, unknown>
): SchematicValidationStage {
  return withOptional({ name, status: 'fail' as const, message, failureDomain: name, details });
}

function skippedStage(
  name: SchematicValidationStageName,
  message: string,
  details?: Record<string, unknown>
): SchematicValidationStage {
  return withOptional({ name, status: 'skipped' as const, message, details });
}

function schematicCounts(schematic: KicadSchematic): Record<string, number> {
  return {
    libSymbols: schematic.libSymbols.symbols.length,
    symbols: schematic.symbols.length,
    wires: schematic.wires.length,
    buses: schematic.buses.length,
    busEntries: schematic.busEntries.length,
    junctions: schematic.junctions.length,
    noConnects: schematic.noConnects.length,
    labels: schematic.labels.length,
    globalLabels: schematic.globalLabels.length,
    hierarchicalLabels: schematic.hierarchicalLabels.length,
    sheets: schematic.sheets.length
  };
}

function countsMatch(left: Record<string, number>, right: Record<string, number>): boolean {
  return Object.keys(left).every((key) => left[key] === right[key]);
}

function propertyValue(properties: readonly PropertyIR[], key: string): string | undefined {
  return properties.find((property) => property.key === key)?.value;
}

function encodedSize(value: string): number {
  return new TextEncoder().encode(value).byteLength;
}

function errorToMessage(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

function componentSortKey(component: SchematicEquivalentComponent): string {
  return `${component.reference ?? ''}:${component.libId}:${component.id}`;
}

function netPinSortKey(pin: SchematicEquivalentNetPin): string {
  return `${pin.instanceId}:${pin.pinNumber ?? ''}:${pin.symbolPinId}`;
}

function labelSortKey(label: SchematicNetGraphLabelRef): string {
  return `${label.scope}:${label.text}:${label.nodeId}`;
}

function sheetPinSortKey(pin: SchematicNetGraphSheetPinRef): string {
  return `${pin.sheetId}:${pin.pinName}:${pin.nodeId}`;
}

function compareDiagnostics(left: SchematicNetGraphDiagnostic, right: SchematicNetGraphDiagnostic): number {
  return diagnosticKey(left).localeCompare(diagnosticKey(right));
}

function diagnosticKey(diagnostic: SchematicNetGraphDiagnostic): string {
  return `${diagnostic.severity}:${diagnostic.code}:${diagnostic.sourceId ?? ''}:${diagnostic.message}`;
}
