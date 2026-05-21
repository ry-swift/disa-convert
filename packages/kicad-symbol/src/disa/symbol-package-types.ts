export interface DisaPoint2D {
  readonly X: number;
  readonly Y: number;
}

export interface DisaLineSegment2D {
  readonly ID: string;
  readonly EndPoint: DisaPoint2D;
  readonly StartPoint: DisaPoint2D;
}

export interface DisaArc2D {
  readonly ID: string;
  readonly CenterPoint: DisaPoint2D;
  readonly EndAngle: number;
  readonly Radius: number;
  readonly StartAngle: number;
}

export interface DisaPolycurve2D {
  readonly ID: string;
  readonly Curve: readonly string[];
}

export interface DisaRectangle {
  readonly ID: string;
  readonly Height: number;
  readonly Position: DisaPoint2D;
  readonly Rotation: number;
  readonly Width: number;
}

export interface DisaCircle2D {
  readonly ID: string;
  readonly CenterPoint: DisaPoint2D;
  readonly Radius: number;
}

export type DisaFontAlign =
  | 'BottomCenter'
  | 'BottomLeft'
  | 'Center'
  | 'CenterLeft'
  | 'CenterRight'
  | 'TopCenter';

export interface DisaFontDefinition {
  readonly ID: string;
  readonly Align: DisaFontAlign;
  readonly CharSpace: number;
  readonly FontFamily: string;
  readonly Italic: boolean;
  readonly LineSpace: number;
  readonly Overline: boolean;
  readonly Strikenout: boolean;
  readonly Underline: boolean;
  readonly Width: number;
  readonly Weight: number;
}

export interface DisaText2D {
  readonly ID: string;
  readonly FontDefinition: string;
  readonly FontSize: number;
  readonly Mirror: boolean;
  readonly OriginPoint: DisaPoint2D;
  readonly Rotation: number;
  readonly Text: string;
}

export interface DisaSymbolTolerance {
  readonly IsZero: boolean;
  readonly LimitsValue: number;
  readonly ToleranceType: 'DistanceTolerance';
}

export interface DisaSymbolSubPart {
  readonly Name: string;
  readonly Shapes: readonly string[];
}

export interface DisaSymbol {
  readonly ID: string;
  readonly IsHomogeneous: boolean;
  readonly KicadSymbolIr?: string;
  readonly Name: string;
  readonly Purpose: 'Component' | 'Drawing' | 'Netflag' | 'Netport';
  readonly SubPart: readonly DisaSymbolSubPart[];
  readonly Tolerance: readonly DisaSymbolTolerance[];
}

export interface DisaSymbolAttribute {
  readonly ID: string;
  readonly Depth: number;
  readonly FillColor: string;
  readonly Key: string;
  readonly KeyVisible: boolean;
  readonly Text: string;
  readonly Value: string;
  readonly ValueVisible: boolean;
}

export interface DisaSymbolShape {
  readonly ID: string;
  readonly Depth: number;
  readonly FillColor: string;
  readonly FillLineWidth: number;
  readonly FillStyle: 'None' | 'Solid';
  readonly FillVisible: boolean;
  readonly LineColor: string;
  readonly LineStyle: 'Solid';
  readonly LineVisible: boolean;
  readonly LineWidth: number;
  readonly Mirror: boolean;
  readonly Shape: string;
}

export interface DisaSymbolText {
  readonly ID: string;
  readonly Depth: number;
  readonly FillColor: string;
  readonly Text: string;
}

export type DisaElectricalType =
  | 'Input'
  | 'Output'
  | 'Bidirectional'
  | 'ThreeState'
  | 'Passive'
  | 'Power'
  | 'OpenCollector'
  | 'Undefined';

export interface DisaPin {
  readonly ID: string;
  readonly Attribute: readonly string[];
  readonly Depth: number;
  readonly ElectricalType: DisaElectricalType;
  readonly Location: DisaPoint2D;
  readonly PinColor: string;
  readonly PinLength: number;
  readonly PinName: string;
  readonly PinNumber: string;
  readonly PinShape?: string;
  readonly PinVisible: boolean;
  readonly Rotation: number;
}

export interface DisaSymbolPackageJson {
  readonly LineSegment2D?: readonly DisaLineSegment2D[];
  readonly Arc2D?: readonly DisaArc2D[];
  readonly Polycurve2D?: readonly DisaPolycurve2D[];
  readonly Rectangle?: readonly DisaRectangle[];
  readonly Circle2D?: readonly DisaCircle2D[];
  readonly FontDefinition?: readonly DisaFontDefinition[];
  readonly Text2D?: readonly DisaText2D[];
  readonly Symbol?: readonly DisaSymbol[];
  readonly SymbolAttribute?: readonly DisaSymbolAttribute[];
  readonly SymbolShape?: readonly DisaSymbolShape[];
  readonly SymbolText?: readonly DisaSymbolText[];
  readonly Pin?: readonly DisaPin[];
}

export interface DisaSymbolPackageWarning {
  readonly code: 'BEZIER_FLATTENED' | 'INVALID_ARC_FLATTENED';
  readonly elementId: string;
  readonly message: string;
}

export type DisaSymbolPackageDiagnosticSeverity = 'blocking' | 'warning';

export type DisaSymbolPackageDiagnosticCode =
  | 'UNKNOWN_ROOT'
  | 'UNKNOWN_OBJECT'
  | 'DUPLICATE_ID'
  | 'DANGLING_REF'
  | 'INVALID_NUMBER'
  | 'MISSING_FIELD'
  | 'UNSUPPORTED_OBJECT'
  | 'UNSUPPORTED_GEOMETRY'
  | 'XML_NAMESPACE_MISMATCH'
  | 'XML_PARSE_ERROR'
  | 'XML_UNSAFE_CONSTRUCT'
  | 'INVALID_JSON'
  | 'LOSSY_CONVERSION'
  | DisaSymbolPackageWarning['code'];

export interface DisaSymbolPackageDiagnostic {
  readonly severity: DisaSymbolPackageDiagnosticSeverity;
  readonly code: DisaSymbolPackageDiagnosticCode;
  readonly message: string;
  readonly path?: string;
  readonly elementId?: string;
}

export interface DisaSymbolPackageParseResult {
  readonly packageJson: DisaSymbolPackageJson;
  readonly diagnostics: readonly DisaSymbolPackageDiagnostic[];
}

export interface DisaSymbolPackageJsonOptions {
  readonly bezierToleranceMm?: number;
  readonly onWarning?: (warning: DisaSymbolPackageWarning) => void;
}

export interface DisaSymbolPackageSerializeOptions extends DisaSymbolPackageJsonOptions {
  readonly space?: number;
  readonly trailingNewline?: boolean;
}
