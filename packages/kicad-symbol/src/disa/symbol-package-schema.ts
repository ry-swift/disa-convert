import { z } from 'zod';

const DISA_FONT_ALIGN_VALUES = [
  'BottomCenter',
  'BottomLeft',
  'Center',
  'CenterLeft',
  'CenterRight',
  'TopCenter'
] as const;
const DISA_SYMBOL_PURPOSE_VALUES = ['Component', 'Drawing', 'Netflag', 'Netport'] as const;
const DISA_TOLERANCE_TYPE_VALUES = ['DistanceTolerance'] as const;
const DISA_FILL_STYLE_VALUES = ['None', 'Solid'] as const;
const DISA_LINE_STYLE_VALUES = ['Solid'] as const;
const DISA_ELECTRICAL_TYPE_VALUES = [
  'Input',
  'Output',
  'Bidirectional',
  'ThreeState',
  'Passive',
  'Power',
  'OpenCollector',
  'Undefined'
] as const;

const disaFiniteNumberSchema = z.number().refine(Number.isFinite, '必须是有限数值');
const disaPointSchema = z.object({
  X: disaFiniteNumberSchema.optional(),
  Y: disaFiniteNumberSchema.optional()
}).passthrough();

// DISA canonical 对象池的运行时结构校验只负责字段类型与枚举合法性；
// ID 唯一性和引用完整性仍由 symbol-package.ts 中的领域诊断负责。
export const disaSymbolPackageJsonSchema = z.object({
  LineSegment2D: z.array(z.object({
    ID: z.string().optional(),
    EndPoint: disaPointSchema.optional(),
    StartPoint: disaPointSchema.optional()
  }).passthrough()).optional(),
  Arc2D: z.array(z.object({
    ID: z.string().optional(),
    CenterPoint: disaPointSchema.optional(),
    EndAngle: disaFiniteNumberSchema.optional(),
    Radius: disaFiniteNumberSchema.optional(),
    StartAngle: disaFiniteNumberSchema.optional()
  }).passthrough()).optional(),
  Polycurve2D: z.array(z.object({
    ID: z.string().optional(),
    Curve: z.array(z.string()).optional()
  }).passthrough()).optional(),
  Rectangle: z.array(z.object({
    ID: z.string().optional(),
    Height: disaFiniteNumberSchema.optional(),
    Position: disaPointSchema.optional(),
    Rotation: disaFiniteNumberSchema.optional(),
    Width: disaFiniteNumberSchema.optional()
  }).passthrough()).optional(),
  Circle2D: z.array(z.object({
    ID: z.string().optional(),
    CenterPoint: disaPointSchema.optional(),
    Radius: disaFiniteNumberSchema.optional()
  }).passthrough()).optional(),
  FontDefinition: z.array(z.object({
    ID: z.string().optional(),
    Align: z.enum(DISA_FONT_ALIGN_VALUES).optional(),
    CharSpace: disaFiniteNumberSchema.optional(),
    FontFamily: z.string().optional(),
    Italic: z.boolean().optional(),
    LineSpace: disaFiniteNumberSchema.optional(),
    Overline: z.boolean().optional(),
    Strikenout: z.boolean().optional(),
    Underline: z.boolean().optional(),
    Width: disaFiniteNumberSchema.optional(),
    Weight: disaFiniteNumberSchema.optional()
  }).passthrough()).optional(),
  Text2D: z.array(z.object({
    ID: z.string().optional(),
    FontDefinition: z.string().optional(),
    FontSize: disaFiniteNumberSchema.optional(),
    Mirror: z.boolean().optional(),
    OriginPoint: disaPointSchema.optional(),
    Rotation: disaFiniteNumberSchema.optional(),
    Text: z.string().optional()
  }).passthrough()).optional(),
  Symbol: z.array(z.object({
    ID: z.string().optional(),
    IsHomogeneous: z.boolean().optional(),
    Name: z.string().optional(),
    Purpose: z.enum(DISA_SYMBOL_PURPOSE_VALUES).optional(),
    SubPart: z.array(z.object({
      Name: z.string().optional(),
      Shapes: z.array(z.string()).optional()
    }).passthrough()).optional(),
    Tolerance: z.array(z.object({
      IsZero: z.boolean().optional(),
      LimitsValue: disaFiniteNumberSchema.optional(),
      ToleranceType: z.enum(DISA_TOLERANCE_TYPE_VALUES).optional()
    }).passthrough()).optional()
  }).passthrough()).optional(),
  SymbolAttribute: z.array(z.object({
    ID: z.string().optional(),
    Depth: disaFiniteNumberSchema.optional(),
    FillColor: z.string().optional(),
    Key: z.string().optional(),
    KeyVisible: z.boolean().optional(),
    Text: z.string().optional(),
    Value: z.string().optional(),
    ValueVisible: z.boolean().optional()
  }).passthrough()).optional(),
  SymbolShape: z.array(z.object({
    ID: z.string().optional(),
    Depth: disaFiniteNumberSchema.optional(),
    FillColor: z.string().optional(),
    FillLineWidth: disaFiniteNumberSchema.optional(),
    FillStyle: z.enum(DISA_FILL_STYLE_VALUES).optional(),
    FillVisible: z.boolean().optional(),
    LineColor: z.string().optional(),
    LineStyle: z.enum(DISA_LINE_STYLE_VALUES).optional(),
    LineVisible: z.boolean().optional(),
    LineWidth: disaFiniteNumberSchema.optional(),
    Mirror: z.boolean().optional(),
    Shape: z.string().optional()
  }).passthrough()).optional(),
  SymbolText: z.array(z.object({
    ID: z.string().optional(),
    Depth: disaFiniteNumberSchema.optional(),
    FillColor: z.string().optional(),
    Text: z.string().optional()
  }).passthrough()).optional(),
  Pin: z.array(z.object({
    ID: z.string().optional(),
    Attribute: z.array(z.string()).optional(),
    Depth: disaFiniteNumberSchema.optional(),
    ElectricalType: z.enum(DISA_ELECTRICAL_TYPE_VALUES).optional(),
    Location: disaPointSchema.optional(),
    PinColor: z.string().optional(),
    PinLength: disaFiniteNumberSchema.optional(),
    PinName: z.string().optional(),
    PinNumber: z.string().optional(),
    PinShape: z.string().optional(),
    PinVisible: z.boolean().optional(),
    Rotation: disaFiniteNumberSchema.optional()
  }).passthrough()).optional()
}).passthrough();

export type DisaRuntimeSchemaIssue = z.core.$ZodIssue;
