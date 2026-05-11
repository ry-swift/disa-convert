import type { KicadPoint, SymbolUnitIR } from '@kicad-interop/sdk';

export interface SvgSymbolTheme {
  readonly symbolStroke: string;
  readonly bodyFill: string;
  readonly propertyText: string;
  readonly pinText: string;
  readonly hidden: string;
  readonly background: string;
}

export interface SvgSymbolRenderOptions {
  readonly paddingMm?: number;
  readonly includeHiddenPins?: boolean;
  readonly includeHiddenProperties?: boolean;
  readonly includeHiddenText?: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly theme?: Partial<SvgSymbolTheme>;
}

export interface NormalizedSvgOptions {
  readonly paddingMm: number;
  readonly includeHiddenPins: boolean;
  readonly includeHiddenProperties: boolean;
  readonly includeHiddenText: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly theme: SvgSymbolTheme;
}

export interface SvgPoint {
  readonly x: number;
  readonly y: number;
}

export type SvgPointTransform = (point: KicadPoint) => SvgPoint;

export interface SvgSymbolElementRenderOptions extends SvgSymbolRenderOptions {
  readonly idPrefix?: string;
  readonly transform?: SvgPointTransform;
  readonly includeProperties?: boolean;
  readonly units?: readonly SymbolUnitIR[];
}

export interface SvgViewport {
  readonly minX: number;
  readonly minY: number;
  readonly width: number;
  readonly height: number;
  readonly transform: (point: KicadPoint) => SvgPoint;
}
