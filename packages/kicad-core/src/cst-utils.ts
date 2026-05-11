import type { SExprAtom, SExprList, SExprNode } from '@kicad-interop/sexpr';
import type {
  FillStyle,
  KicadAt,
  KicadPoint,
  StrokeStyle,
  TextEffects,
  UnknownKiCadEntry
} from './document-types.js';

/**
 * 判断节点是否为 S-expression 列表，常用于 KiCad 字段节点分派。
 */
export function isList(node: SExprNode | undefined): node is SExprList {
  return node?.kind === 'list';
}

/**
 * 判断节点是否为 atom，并在类型层收窄为可读取 value/raw 的节点。
 */
export function isAtom(node: SExprNode | undefined): node is SExprAtom {
  return node?.kind === 'atom';
}

/**
 * 读取列表头部 atom，KiCad 字段名都依赖该值识别。
 */
export function listHead(list: SExprList): string | undefined {
  const head = list.items[0];
  return isAtom(head) ? head.value : undefined;
}

/**
 * 读取 atom 的语义值；非 atom 或缺失节点返回 undefined。
 */
export function atomValue(node: SExprNode | undefined): string | undefined {
  return isAtom(node) ? node.value : undefined;
}

/**
 * 将 atom 值解析为有限数值，解析失败时不抛错而交由上层字段校验处理。
 */
export function numberValue(node: SExprNode | undefined): number | undefined {
  const raw = atomValue(node);
  if (raw === undefined) {
    return undefined;
  }
  const parsed = Number(raw);
  return Number.isFinite(parsed) ? parsed : undefined;
}

/**
 * 解析 KiCad 常用的 `yes`/`no` 布尔 atom。
 */
export function booleanAtomValue(node: SExprNode | undefined): boolean | undefined {
  const raw = atomValue(node);
  if (raw === 'yes') {
    return true;
  }
  if (raw === 'no') {
    return false;
  }
  return undefined;
}

/**
 * 从形如 `(hide yes)` 的列表第二项读取布尔值。
 */
export function booleanListValue(list: SExprList): boolean | undefined {
  return booleanAtomValue(list.items[1]);
}

/**
 * 返回排除列表头之后的所有子列表，避免把字段名 atom 当成业务子节点。
 */
export function childLists(list: SExprList): SExprList[] {
  return list.items.slice(1).filter(isList);
}

/**
 * 按列表头筛选直属 KiCad 子字段。
 */
export function directChildLists(list: SExprList, head: string): SExprList[] {
  return childLists(list).filter((child) => listHead(child) === head);
}

/**
 * 获取第一个匹配的直属子列表，适用于 KiCad 中只出现一次的字段。
 */
export function firstChildList(list: SExprList, head: string): SExprList | undefined {
  return directChildLists(list, head)[0];
}

/**
 * 读取可选布尔子字段，字段缺失或不是 KiCad 布尔 atom 时返回 undefined。
 */
export function optionalBooleanChild(list: SExprList, head: string): boolean | undefined {
  const child = firstChildList(list, head);
  return child ? booleanListValue(child) : undefined;
}

/**
 * 兼容 KiCad/GSch 中既可写成 `(hide yes)` 也可写成裸 `hide` atom 的标志字段。
 */
export function optionalBooleanOrFlagChild(list: SExprList, head: string): boolean | undefined {
  const explicit = optionalBooleanChild(list, head);
  if (explicit !== undefined) {
    return explicit;
  }
  return list.items.slice(1).some((item) => isAtom(item) && item.value === head) ? true : undefined;
}

/**
 * 收集当前解析器暂未理解的 KiCad 子列表，保证 round-trip 回写不静默丢字段。
 */
export function collectUnknownEntries(list: SExprList, knownHeads: ReadonlySet<string>): UnknownKiCadEntry[] {
  return childLists(list)
    .filter((child) => {
      const head = listHead(child);
      return head !== undefined && !knownHeads.has(head);
    })
    .map((source) => ({ head: listHead(source) ?? '<unknown>', source }));
}

/**
 * 解析 KiCad `(at x y [rotation])` 字段，旋转缺失时默认按 0 度处理。
 */
export function parseAt(list: SExprList): KicadAt | undefined {
  return parsePointLike(list, 0);
}

/**
 * 解析包含 x/y/可选旋转的点状列表，并允许调用方指定默认旋转角。
 */
export function parsePointLike(list: SExprList, defaultRotation = 0): KicadAt | undefined {
  const x = numberValue(list.items[1]);
  const y = numberValue(list.items[2]);
  if (x === undefined || y === undefined) {
    return undefined;
  }
  return {
    x,
    y,
    rotation: numberValue(list.items[3]) ?? defaultRotation
  };
}

/**
 * 解析 KiCad `(xy x y)`、`(start x y)` 等二维点字段。
 */
export function parsePoint(list: SExprList): KicadPoint | undefined {
  const x = numberValue(list.items[1]);
  const y = numberValue(list.items[2]);
  if (x === undefined || y === undefined) {
    return undefined;
  }
  return { x, y };
}

/**
 * 解析 KiCad `(pts (xy ...) ...)` 点列表，忽略不完整点以保持 parser 容错。
 */
export function parsePts(list: SExprList): KicadPoint[] {
  return childLists(list)
    .filter((child) => listHead(child) === 'xy')
    .map(parsePoint)
    .filter((point): point is KicadPoint => Boolean(point));
}

/**
 * 从当前列表或其 `uuid` 子列表读取 UUID 字符串。
 */
export function parseUuid(list: SExprList): string | undefined {
  const uuidList = listHead(list) === 'uuid' ? list : firstChildList(list, 'uuid');
  return atomValue(uuidList?.items[1]);
}

/**
 * 解析 KiCad `color` 字段中的 RGBA 数组，颜色语义由渲染层再解释。
 */
export function parseColor(list: SExprList): number[] | undefined {
  const colorList = listHead(list) === 'color' ? list : firstChildList(list, 'color');
  if (!colorList) {
    return undefined;
  }
  return colorList.items.slice(1).map(numberValue).filter((value): value is number => value !== undefined);
}

/**
 * 解析图元线宽、线型和颜色，并保留未识别的 stroke 子字段。
 */
export function parseStroke(list: SExprList): StrokeStyle {
  let width: number | undefined;
  let type: string | undefined;
  let color: number[] | undefined;
  const known = new Set(['width', 'type', 'color']);

  for (const child of childLists(list)) {
    switch (listHead(child)) {
      case 'width':
        width = numberValue(child.items[1]);
        break;
      case 'type':
        type = atomValue(child.items[1]);
        break;
      case 'color':
        color = parseColor(child);
        break;
    }
  }

  return withOptional({
    width,
    type,
    color,
    unknownEntries: collectUnknownEntries(list, known)
  });
}

/**
 * 解析 KiCad 填充样式，缺失字段会被省略以兼容 exactOptionalPropertyTypes。
 */
export function parseFill(list: SExprList): FillStyle {
  let type: string | undefined;
  let color: number[] | undefined;
  const known = new Set(['type', 'color']);

  for (const child of childLists(list)) {
    switch (listHead(child)) {
      case 'type':
        type = atomValue(child.items[1]);
        break;
      case 'color':
        color = parseColor(child);
        break;
    }
  }

  return withOptional({
    type,
    color,
    unknownEntries: collectUnknownEntries(list, known)
  });
}

/**
 * 解析文本效果，包括字体、对齐和隐藏标记；文本实际排版由 renderer 决定。
 */
export function parseTextEffects(list: SExprList): TextEffects {
  let font: TextEffects['font'];
  let justify: string[] | undefined;
  let hidden = optionalBooleanOrFlagChild(list, 'hide');
  const known = new Set(['font', 'justify', 'hide']);

  for (const child of childLists(list)) {
    switch (listHead(child)) {
      case 'font':
        font = parseFont(child);
        break;
      case 'justify':
        justify = child.items.slice(1).map(atomValue).filter((value): value is string => value !== undefined);
        break;
      case 'hide':
        hidden = booleanListValue(child) ?? hidden;
        break;
    }
  }

  return withOptional({
    font,
    justify,
    hidden,
    unknownEntries: collectUnknownEntries(list, known)
  });
}

/**
 * 解析 symbol 级 pin name/number 显示策略。
 */
export function parsePinDisplayOptions(list: SExprList): { hidden?: boolean; offset?: number; unknownEntries: UnknownKiCadEntry[] } {
  let hidden = optionalBooleanOrFlagChild(list, 'hide');
  let offset: number | undefined;
  const known = new Set(['hide', 'offset']);

  for (const child of childLists(list)) {
    switch (listHead(child)) {
      case 'hide':
        hidden = booleanListValue(child) ?? hidden;
        break;
      case 'offset':
        offset = numberValue(child.items[1]);
        break;
    }
  }

  return withOptional({
    hidden,
    offset,
    unknownEntries: collectUnknownEntries(list, known)
  });
}

/**
 * 解析字体尺寸、粗斜体和字体名，保留 KiCad 的 mm 尺寸语义。
 */
function parseFont(list: SExprList): NonNullable<TextEffects['font']> {
  let size: KicadPoint | undefined;
  let bold: boolean | undefined;
  let italic: boolean | undefined;
  let face: string | undefined;

  for (const child of childLists(list)) {
    switch (listHead(child)) {
      case 'size':
        size = parsePoint(child);
        break;
      case 'bold':
        bold = booleanListValue(child);
        break;
      case 'italic':
        italic = booleanListValue(child);
        break;
      case 'face':
        face = atomValue(child.items[1]);
        break;
    }
  }

  return withOptional({ size, bold, italic, face });
}

// exactOptionalPropertyTypes 下不能把 undefined 显式写入可选字段。
/**
 * 移除对象中值为 undefined 的字段，避免可选属性被显式写入 undefined。
 */
export function withOptional<T extends Record<string, unknown>>(input: T): { [K in keyof T]: Exclude<T[K], undefined> } {
  return Object.fromEntries(Object.entries(input).filter(([, value]) => value !== undefined)) as {
    [K in keyof T]: Exclude<T[K], undefined>;
  };
}
