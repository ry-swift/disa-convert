import type { SExprList } from '@kicad-interop/sexpr';

// KiCad 文档级共享 AST 基础类型，供 symbol library 与 schematic parser 共同复用。
export interface UnknownKiCadEntry {
  readonly head: string;
  readonly source: SExprList;
}

export interface KicadPoint {
  readonly x: number;
  readonly y: number;
}

export interface KicadAt extends KicadPoint {
  readonly rotation: number;
}

export interface TextEffects {
  readonly font?: {
    readonly size?: KicadPoint;
    readonly bold?: boolean;
    readonly italic?: boolean;
    readonly face?: string;
  };
  readonly justify?: readonly string[];
  readonly hidden?: boolean;
  readonly unknownEntries: readonly UnknownKiCadEntry[];
}

export interface StrokeStyle {
  readonly width?: number;
  readonly type?: string;
  readonly color?: readonly number[];
  readonly unknownEntries: readonly UnknownKiCadEntry[];
}

export interface FillStyle {
  readonly type?: string;
  readonly color?: readonly number[];
  readonly unknownEntries: readonly UnknownKiCadEntry[];
}
