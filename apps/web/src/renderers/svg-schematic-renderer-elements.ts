import type {
  KicadAt,
  KicadPoint,
  SchematicGlobalLabelIR,
  SchematicHierarchicalLabelIR,
  SchematicIR,
  SchematicLabelIR,
  SchematicSheetIR,
  SchematicSheetPinIR,
  StrokeStyle
} from "@kicad-interop/sdk";
import { createSchematicLayout, schematicPointToSvgPoint, transformSchematicLocalPoint, type SchematicViewport } from "./schematic-layout.js";
import { visibleSchematicPropertyValue } from "./schematic-symbol-display.js";
import { renderSymbolToSvgElements, type SvgSymbolElementRenderOptions } from "./svg-symbol-renderer.js";
import { formatNumber, formatPoint, indentLines, svgElement, svgOpen } from "./svg-utils.js";
import type { NormalizedSchematicOptions } from "./svg-schematic-renderer-types.js";
import {
  colorFromKiCad,
  DEFAULT_BUS_WIDTH_MM,
  DEFAULT_JUNCTION_DIAMETER_MM,
  DEFAULT_MARKER_SIZE_MM,
  DEFAULT_WIRE_WIDTH_MM,
  fillAttrs,
  renderProperty,
  renderText,
  strokeAttrs,
  strokeWidthMm
} from "./svg-schematic-renderer-style.js";

export function renderSymbols(
  layout: ReturnType<typeof createSchematicLayout>,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string[] {
  return layout.symbols.map((item) => {
    const at = item.instance.at;
    const symbolOptions: SvgSymbolElementRenderOptions = {
      includeHiddenProperties: options.includeHiddenProperties,
      ...(options.showPinNames !== undefined ? { showPinNames: options.showPinNames } : {}),
      ...(options.showPinNumbers !== undefined ? { showPinNumbers: options.showPinNumbers } : {}),
      includeProperties: false,
      units: item.units,
      transform: (point: KicadPoint) => schematicPointToSvgPoint(transformSchematicLocalPoint(point, at), viewport)
    };
    const body = item.symbol
      ? renderSymbolToSvgElements(item.symbol, symbolOptions).join('\n')
      : renderMissingSymbol(at, viewport, options);
    const instanceRotation = at?.rotation ?? 0;
    const properties = item.instance.properties
      .map((property) => renderProperty(
        property,
        viewport,
        options,
        instanceRotation,
        visibleSchematicPropertyValue(property, item.instance, item.symbol)
      ))
      .filter(Boolean)
      .join('\n');

    return [
      svgOpen('g', [
        ['data-kicad-kind', 'symbol-instance'],
        ['data-kicad-id', item.id],
        ['data-lib-id', item.instance.libId]
      ]),
      indentLines([body, properties].filter(Boolean), 2),
      '</g>'
    ].join('\n');
  });
}

/**
 * 当 lib_id 找不到对应库符号时渲染可见占位框。
 */
export function renderMissingSymbol(at: KicadAt | undefined, viewport: SchematicViewport, options: NormalizedSchematicOptions): string {
  if (!at) {
    return '';
  }
  const point = schematicPointToSvgPoint(at, viewport);
  const size = 2.54;
  return svgElement('rect', [
    ['data-kicad-kind', 'missing-symbol'],
    ['x', formatNumber(point.x - size / 2)],
    ['y', formatNumber(point.y - size / 2)],
    ['width', formatNumber(size)],
    ['height', formatNumber(size)],
    ['stroke', options.theme.missingSymbol],
    ['stroke-width', formatNumber(DEFAULT_WIRE_WIDTH_MM)],
    ['fill', 'none']
  ]);
}

/**
 * 渲染 wire 或 bus polyline，点坐标沿用 schematic 页面坐标。
 */
export function renderPolyline(
  kind: 'wire' | 'bus',
  id: string,
  points: readonly KicadPoint[],
  stroke: StrokeStyle | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (points.length < 2) {
    return '';
  }
  return svgElement('polyline', [
    ['data-kicad-kind', kind],
    ['data-kicad-id', id],
    ['points', points.map((point) => formatPoint(schematicPointToSvgPoint(point, viewport))).join(' ')],
    ['stroke', colorFromKiCad(stroke?.color, kind === 'bus' ? options.theme.bus : options.theme.wire).color],
    ['stroke-width', formatNumber(strokeWidthMm(stroke?.width, kind === 'bus' ? DEFAULT_BUS_WIDTH_MM : DEFAULT_WIRE_WIDTH_MM))],
    ['fill', 'none'],
    ['stroke-linecap', 'round'],
    ['stroke-linejoin', 'round']
  ]);
}

/**
 * 渲染 bus entry，KiCad 以 at + size 表达短斜线。
 */
export function renderBusEntry(
  id: string,
  at: KicadAt | undefined,
  size: KicadPoint | undefined,
  stroke: StrokeStyle | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (!at || !size) {
    return '';
  }
  return renderPolyline('bus', id, [at, { x: at.x + size.x, y: at.y + size.y }], stroke, viewport, options);
}

/**
 * 渲染 junction 圆点，缺失直径时使用项目默认值。
 */
export function renderJunction(
  id: string,
  at: KicadAt | undefined,
  diameter: number | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (!at) {
    return '';
  }
  const point = schematicPointToSvgPoint(at, viewport);
  return svgElement('circle', [
    ['data-kicad-kind', 'junction'],
    ['data-kicad-id', id],
    ['cx', formatNumber(point.x)],
    ['cy', formatNumber(point.y)],
    ['r', formatNumber(Math.max((diameter ?? DEFAULT_JUNCTION_DIAMETER_MM) / 2, DEFAULT_JUNCTION_DIAMETER_MM / 2))],
    ['fill', options.theme.wire]
  ]);
}

/**
 * 渲染 no-connect 叉号标记。
 */
export function renderNoConnect(
  id: string,
  at: KicadAt | undefined,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (!at) {
    return '';
  }
  const point = schematicPointToSvgPoint(at, viewport);
  const size = DEFAULT_MARKER_SIZE_MM / 2;
  return svgElement('path', [
    ['data-kicad-kind', 'no-connect'],
    ['data-kicad-id', id],
    ['d', [
      `M ${formatNumber(point.x - size)} ${formatNumber(point.y - size)}`,
      `L ${formatNumber(point.x + size)} ${formatNumber(point.y + size)}`,
      `M ${formatNumber(point.x + size)} ${formatNumber(point.y - size)}`,
      `L ${formatNumber(point.x - size)} ${formatNumber(point.y + size)}`
    ].join(' ')],
    ['stroke', options.theme.wire],
    ['stroke-width', formatNumber(DEFAULT_WIRE_WIDTH_MM)],
    ['fill', 'none']
  ]);
}

/**
 * 渲染普通、全局和层级 label 的共享文本外观。
 */
export function renderLabel(
  kind: 'label' | 'global-label' | 'hierarchical-label',
  label: SchematicLabelIR | SchematicGlobalLabelIR | SchematicHierarchicalLabelIR,
  viewport: SchematicViewport,
  options: NormalizedSchematicOptions
): string {
  if (!label.at) {
    return '';
  }
  return renderText(label.text, label.at, label.effects, viewport, options, [
    ['data-kicad-kind', kind],
    ['data-kicad-id', label.id],
    ['fill', options.theme.label]
  ]);
}

/**
 * 渲染 hierarchical sheet 的矩形、属性和 sheet pin。
 */
export function renderSheet(sheet: SchematicSheetIR, viewport: SchematicViewport, options: NormalizedSchematicOptions): string[] {
  if (!sheet.at || !sheet.size) {
    return [];
  }
  const start = schematicPointToSvgPoint(sheet.at, viewport);
  const body = svgElement('rect', [
    ['data-kicad-kind', 'sheet'],
    ['data-kicad-id', sheet.id],
    ['x', formatNumber(start.x)],
    ['y', formatNumber(start.y)],
    ['width', formatNumber(Math.max(sheet.size.x, 0))],
    ['height', formatNumber(Math.max(sheet.size.y, 0))],
    ...strokeAttrs(sheet.stroke, options.theme.sheetStroke),
    ...fillAttrs(sheet.fill, options.theme.sheetFill)
  ]);
  return [
    body,
    ...sheet.properties.map((property) => renderProperty(property, viewport, options)).filter(Boolean),
    ...sheet.pins.flatMap((pin) => renderSheetPin(pin, viewport, options))
  ];
}

/**
 * 渲染 sheet pin 的短线和名称文本。
 */
export function renderSheetPin(pin: SchematicSheetPinIR, viewport: SchematicViewport, options: NormalizedSchematicOptions): string[] {
  if (!pin.at) {
    return [];
  }
  const point = schematicPointToSvgPoint(pin.at, viewport);
  const text = renderText(pin.name, pin.at, pin.effects, viewport, options, [
    ['data-kicad-kind', 'sheet-pin'],
    ['data-kicad-id', pin.id],
    ['data-pin-type', pin.electricalType],
    ['fill', options.theme.label]
  ]);
  return [
    svgElement('line', [
      ['data-kicad-kind', 'sheet-pin-line'],
      ['data-kicad-id', pin.id],
      ['x1', formatNumber(point.x - 1.27)],
      ['y1', formatNumber(point.y)],
      ['x2', formatNumber(point.x + 1.27)],
      ['y2', formatNumber(point.y)],
      ['stroke', options.theme.sheetStroke],
      ['stroke-width', formatNumber(DEFAULT_WIRE_WIDTH_MM)]
    ]),
    text
  ].filter(Boolean);
}

/**
 * 渲染 schematic property，默认跳过隐藏属性。
 */
