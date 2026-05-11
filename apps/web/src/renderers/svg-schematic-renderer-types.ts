export interface SvgSchematicTheme {
  readonly background: string;
  readonly wire: string;
  readonly bus: string;
  readonly grid: string;
  readonly label: string;
  readonly pageBorder: string;
  readonly sheetStroke: string;
  readonly sheetFill: string;
  readonly missingSymbol: string;
}

export interface SvgSchematicRenderOptions {
  readonly paddingMm?: number;
  readonly includeHiddenProperties?: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly fileName?: string;
  readonly kicadVersion?: string;
  readonly sheetPath?: string;
  readonly theme?: Partial<SvgSchematicTheme>;
}

export interface NormalizedSchematicOptions {
  readonly paddingMm: number;
  readonly includeHiddenProperties: boolean;
  readonly showPinNames?: boolean;
  readonly showPinNumbers?: boolean;
  readonly fileName: string;
  readonly kicadVersion: string | undefined;
  readonly sheetPath: string;
  readonly theme: SvgSchematicTheme;
}
