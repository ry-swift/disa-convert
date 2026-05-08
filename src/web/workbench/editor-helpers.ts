import type {
  GraphicItemIR,
  KicadAt,
  KicadGraphicItemAst,
  KicadPoint
} from '../../kicad/index.js';

export type SchematicAxis = 'x' | 'y';

export type TextGraphicIR = GraphicItemIR & {
  readonly kind: 'text';
  readonly ast: Extract<KicadGraphicItemAst, { readonly kind: 'text' }>;
};

/**
 * 从原生表单事件中安全读取字符串值。
 */
export function formValue(event: Event): string {
  const target = event.target;
  if (target instanceof HTMLInputElement || target instanceof HTMLSelectElement || target instanceof HTMLTextAreaElement) {
    return target.value;
  }
  return '';
}

/**
 * 从原生输入事件中读取有限数值。
 */
export function numericFormValue(event: Event): number | undefined {
  const value = Number(formValue(event));
  return Number.isFinite(value) ? value : undefined;
}

/**
 * 从原生 checkbox 事件中安全读取 checked 状态。
 */
export function checkedValue(event: Event): boolean {
  const target = event.target;
  return target instanceof HTMLInputElement ? target.checked : false;
}

/**
 * 更新二维点某一坐标轴。
 */
export function updatePointAxis(point: KicadPoint, axis: SchematicAxis, value: number): KicadPoint {
  return axis === 'x'
    ? { ...point, x: value }
    : { ...point, y: value };
}

/**
 * 更新 KiCad at 某一坐标轴，旋转角保持原值。
 */
export function updateAtAxis(at: KicadAt, axis: SchematicAxis, value: number): KicadAt {
  return {
    ...at,
    ...updatePointAxis(at, axis, value)
  };
}

/**
 * 将 KiCad property key 映射为界面中文标签。
 */
export function displayPropertyKey(key: string): string {
  switch (key) {
    case 'Reference':
      return '位号';
    case 'Value':
      return '器件值';
    case 'Footprint':
      return '封装';
    case 'Datasheet':
      return '数据手册';
    case 'Description':
      return '描述';
    case 'ki_keywords':
      return '关键词';
    case 'ki_fp_filters':
      return '封装过滤';
    default:
      return key;
  }
}

/**
 * 将 KiCad 图元 kind 映射为界面中文标签。
 */
export function displayGraphicKind(kind: string): string {
  switch (kind) {
    case 'rectangle':
      return '矩形';
    case 'polyline':
      return '折线';
    case 'circle':
      return '圆';
    case 'arc':
      return '圆弧';
    case 'bezier':
      return '贝塞尔曲线';
    case 'text':
      return '文本';
    default:
      return kind;
  }
}

/**
 * 判断当前图元是否为文本图元，并收窄其 AST 类型。
 */
export function isTextGraphicIR(graphic: GraphicItemIR | undefined): graphic is TextGraphicIR {
  return graphic?.kind === 'text' && graphic.ast.kind === 'text';
}
