import type { KicadGraphicItemAst, PropertyIR } from '@kicad-interop/sdk';
import { kicadStrokeTextSizeMm } from './newstroke-font.js';
import { colorFromKiCad, createKiCadFillStyle, kicadStrokeWidthPx } from './pixi-drawing-utils.js';
import { BODY_FILL, KICAD_RED, type RenderOptions } from './symbol-canvas-types.js';

export function strokeWidth(width: number | undefined, scale: number): number {
  return kicadStrokeWidthPx(width, scale, 0.1524, 1.2);
}

export function fillStyle(type: string | undefined, color: readonly number[] | undefined) {
  return createKiCadFillStyle(type, color, {
    transparentFallback: BODY_FILL,
    outlineFallback: KICAD_RED,
    fillFallback: BODY_FILL
  });
}

export function strokeColor(graphic: KicadGraphicItemAst): number {
  return colorFromKiCad(graphic.stroke?.color, KICAD_RED);
}

export function electricalTypeLabel(type: string): string {
  switch (type) {
    case 'input':
      return '输入';
    case 'bidirectional':
      return '双向';
    case 'tri_state':
      return '三态';
    case 'passive':
      return '无源';
    case 'power_in':
      return '电源输入';
    case 'power_out':
      return '电源输出';
    case 'output':
      return '输出';
    case 'open_collector':
      return '开集电极';
    case 'open_emitter':
      return '开射极';
    case 'no_connect':
      return '未连接';
    case 'unspecified':
      return '未指定';
    case 'free':
      return '自由';
    default:
      return type;
  }
}

export function textSize(property: PropertyIR, scale: number): number {
  const base = property.effects?.font?.size?.y ?? 1.27;
  return kicadTextPx(base, scale);
}

export function kicadTextPx(sizeMm: number | undefined, scale: number): number {
  return kicadStrokeTextSizeMm(sizeMm, 1.27) * scale;
}

export function strokeTextWidth(fontSize: number, scale: number): number {
  return Math.max(strokeWidth(0, scale), fontSize * 0.13);
}

export function propertyText(property: PropertyIR, options: RenderOptions): string {
  if (options.referenceSuffix && property.key === 'Reference' && property.value && !property.value.endsWith('?')) {
    return `${property.value}?`;
  }
  return property.value;
}
