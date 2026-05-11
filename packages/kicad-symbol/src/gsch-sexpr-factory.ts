import type { SExprAtom, SExprList, SExprNode, SourceSpan } from '@kicad-interop/sexpr';

const SYNTHETIC_SPAN: SourceSpan = {
  start: { offset: 0, line: 1, column: 1 },
  end: { offset: 0, line: 1, column: 1 }
};

export function cloneListWithoutSourceText(list: SExprList): SExprList {
  return {
    kind: 'list',
    items: list.items.map(cloneNodeWithoutSourceText),
    span: list.span
  };
}

export function cloneNodeWithoutSourceText(node: SExprNode): SExprNode {
  if (node.kind === 'atom') {
    return { ...node };
  }
  return cloneListWithoutSourceText(node);
}

export function createList(items: SExprNode[], span: SourceSpan = SYNTHETIC_SPAN): SExprList {
  return { kind: 'list', items, span };
}

export function createSymbolAtom(value: string, previous?: SExprNode): SExprAtom {
  return {
    kind: 'atom',
    atomType: 'symbol',
    value,
    raw: value,
    span: previous?.span ?? SYNTHETIC_SPAN
  };
}

export function createStringAtom(value: string): SExprAtom {
  return {
    kind: 'atom',
    atomType: 'string',
    value,
    raw: value,
    span: SYNTHETIC_SPAN
  };
}

export function createNumberAtom(value: number): SExprAtom {
  const raw = formatCoordinate(value);
  return {
    kind: 'atom',
    atomType: 'number',
    value: raw,
    raw,
    span: SYNTHETIC_SPAN
  };
}

export function createBooleanAtom(value: boolean): SExprAtom {
  return createSymbolAtom(value ? 'yes' : 'no');
}

function formatCoordinate(value: number): string {
  if (!Number.isFinite(value)) {
    return '0';
  }
  const rounded = Math.round(value * 10000) / 10000;
  return Object.is(rounded, -0) ? '0' : String(rounded);
}
