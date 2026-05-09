import { readonly, ref, type DeepReadonly, type Ref } from 'vue';
import type { KicadSchematic, KicadSymbolLibrary, SchematicIR, SymbolLibraryIR } from '../../kicad/index.js';
import type {
  DisaSymbolBundleExportOptions,
  DisaSymbolBundleExportPayload,
  DisaSymbolJsonExportOptions,
  DisaSymbolJsonExportPayload,
  DisaSymbolXmlExportOptions,
  DisaSymbolXmlExportPayload,
  GschSymbolExportOptions,
  GschSymbolExportPayload,
  KicadSymbolJsonExportOptions,
  KicadSymbolExportOptions,
  KicadSymbolExportPayload,
  KicadSymbolSvgExportOptions
} from '../export/kicad-symbol-export.js';
import type {
  KicadSchematicExportOptions,
  KicadSchematicExportPayload,
  KicadSchematicJsonExportOptions,
  KicadSchematicSvgExportOptions
} from '../export/kicad-schematic-export.js';

export interface UseKicadSymbolExportResult {
  readonly exportStatus: DeepReadonly<Ref<string>>;
  // 导出 KiCad 官方 `.kicad_sym` 文件，输入是物化后的 KiCad AST/library。
  readonly exportLibrary: (
    library: KicadSymbolLibrary,
    options?: KicadSymbolExportOptions
  ) => Promise<KicadSymbolExportPayload | undefined>;
  // 导出 Web 编辑态 IR JSON 快照，输入必须保持为当前 SymbolLibraryIR。
  readonly exportJson: (
    library: SymbolLibraryIR,
    options?: KicadSymbolJsonExportOptions
  ) => Promise<KicadSymbolExportPayload | undefined>;
  // 导出 `gsch_symbol_lib` 方言文本，下载 metadata 由 SDK/dialect registry 提供。
  readonly exportGschLibrary: (
    library: SymbolLibraryIR,
    options?: GschSymbolExportOptions
  ) => Promise<GschSymbolExportPayload | undefined>;
  // 导出 DISA SymbolPackage 双格式文件；一次操作同时生成 XML 与 JSON。
  readonly exportDisaBundle: (
    library: SymbolLibraryIR,
    options?: DisaSymbolBundleExportOptions
  ) => Promise<readonly DisaSymbolBundleExportPayload[] | undefined>;
  // 导出 DISA SymbolPackage `.json.dsym`，每个 symbol 独立生成一个文件。
  readonly exportDisaJson: (
    library: SymbolLibraryIR,
    options?: DisaSymbolJsonExportOptions
  ) => Promise<readonly DisaSymbolJsonExportPayload[] | undefined>;
  // 导出 DISA SymbolPackage `.xml.dsym`，作为对外互操作主格式。
  readonly exportDisaXml: (
    library: SymbolLibraryIR,
    options?: DisaSymbolXmlExportOptions
  ) => Promise<readonly DisaSymbolXmlExportPayload[] | undefined>;
  // 导出当前编辑态 IR 的确定性 SVG 投影，用于 Phase 2 的 Web 端渲染回归。
  readonly exportSvg: (
    library: SymbolLibraryIR,
    options?: KicadSymbolSvgExportOptions
  ) => Promise<KicadSymbolExportPayload | undefined>;
  // 导出 KiCad 官方 `.kicad_sch` 文件，当前阶段保持源文件 round-trip 安全。
  readonly exportSchematic: (
    schematic: KicadSchematic,
    options?: KicadSchematicExportOptions
  ) => Promise<KicadSchematicExportPayload | undefined>;
  // 导出当前 Schematic IR JSON 快照，供 Web 端调试、存档和后续互操作使用。
  readonly exportSchematicJson: (
    ir: SchematicIR,
    options?: KicadSchematicJsonExportOptions
  ) => Promise<KicadSchematicExportPayload | undefined>;
  // 导出当前 Schematic IR 的 SVG 投影，和页面预览共用同一个 renderer。
  readonly exportSchematicSvg: (
    ir: SchematicIR,
    options?: KicadSchematicSvgExportOptions
  ) => Promise<KicadSchematicExportPayload | undefined>;
}

// 组合式导出状态管理：组件只消费状态和动作，具体 Blob 下载与错误收敛放在 composable 中。
/**
 * 提供符号库和原理图导出的 Vue composable。
 *
 * @returns 只读导出状态与一组安全下载动作；错误会收敛到中文状态文本。
 */
export function useKicadSymbolExport(): UseKicadSymbolExportResult {
  const exportStatus = ref('');
  const loadSymbolExportModule = () => import('../export/kicad-symbol-export.js');
  const loadSchematicExportModule = () => import('../export/kicad-schematic-export.js');

  /**
   * 执行单个导出动作，统一处理动态 import、状态栏成功文案和异常收敛。
   */
  const runExport = async <TModule, TPayload>(
    consoleScope: string,
    loadModule: () => Promise<TModule>,
    createPayload: (module: TModule) => TPayload,
    successMessage: (payload: TPayload) => string
  ): Promise<TPayload | undefined> => {
    try {
      const module = await loadModule();
      const payload = createPayload(module);
      exportStatus.value = successMessage(payload);
      return payload;
    } catch (error) {
      const message = error instanceof Error ? error.message : '未知错误';
      exportStatus.value = `导出失败：${message}`;
      console.error(`[${consoleScope}] failed`, error);
      return undefined;
    }
  };

  /**
   * 导出 `.kicad_sym`，失败时更新 UI 状态并吞掉异常以免中断页面交互。
   */
  const exportLibrary = async (
    library: KicadSymbolLibrary,
    options: KicadSymbolExportOptions = {}
  ): Promise<KicadSymbolExportPayload | undefined> => {
    return runExport(
      'KiCad Symbol Export',
      loadSymbolExportModule,
      ({ downloadKicadSymbolLibrary }) => downloadKicadSymbolLibrary(library, options),
      (payload) => `${payload.filename} 已生成`
    );
  };

  /**
   * 导出 Symbol IR JSON 快照，并把下载结果同步到状态栏。
   */
  const exportJson = async (
    library: SymbolLibraryIR,
    options: KicadSymbolJsonExportOptions = {}
  ): Promise<KicadSymbolExportPayload | undefined> => {
    return runExport(
      'KiCad Symbol JSON Export',
      loadSymbolExportModule,
      ({ downloadKicadSymbolJson }) => downloadKicadSymbolJson(library, options),
      (payload) => `${payload.filename} 已生成`
    );
  };

  /**
   * 导出 GSch symbol library，复用 SDK artifact contract 生成下载内容和 metadata。
   */
  const exportGschLibrary = async (
    library: SymbolLibraryIR,
    options: GschSymbolExportOptions = {}
  ): Promise<GschSymbolExportPayload | undefined> => {
    return runExport(
      'GSch Symbol Export',
      loadSymbolExportModule,
      ({ downloadGschSymbolLibrary }) => downloadGschSymbolLibrary(library, options),
      (payload) => `${payload.filename} 已生成`
    );
  };

  /**
   * 导出 DISA SymbolPackage XML + JSON，先构造全部 payload，避免其中一种格式失败时出现半套文件。
   */
  const exportDisaBundle = async (
    library: SymbolLibraryIR,
    options: DisaSymbolBundleExportOptions = {}
  ): Promise<readonly DisaSymbolBundleExportPayload[] | undefined> => {
    return runExport(
      'DISA SymbolPackage Bundle Export',
      loadSymbolExportModule,
      ({ downloadDisaSymbolBundle }) => downloadDisaSymbolBundle(library, options),
      (payloads) => payloads.length === 2
        ? 'DISA XML + JSON 已生成'
        : `${payloads.length} 个 DISA XML/JSON 文件已生成`
    );
  };

  /**
   * 导出 DISA SymbolPackage JSON DSYM，并把多文件下载结果同步到状态栏。
   */
  const exportDisaJson = async (
    library: SymbolLibraryIR,
    options: DisaSymbolJsonExportOptions = {}
  ): Promise<readonly DisaSymbolJsonExportPayload[] | undefined> => {
    return runExport(
      'DISA SymbolPackage JSON Export',
      loadSymbolExportModule,
      ({ downloadDisaSymbolJson }) => downloadDisaSymbolJson(library, options),
      (payloads) => payloads.length === 1
        ? `${payloads[0]?.filename ?? '.json.dsym'} 已生成`
        : `${payloads.length} 个 .json.dsym 已生成`
    );
  };

  /**
   * 导出 DISA SymbolPackage XML DSYM，并把多文件下载结果同步到状态栏。
   */
  const exportDisaXml = async (
    library: SymbolLibraryIR,
    options: DisaSymbolXmlExportOptions = {}
  ): Promise<readonly DisaSymbolXmlExportPayload[] | undefined> => {
    return runExport(
      'DISA SymbolPackage XML Export',
      loadSymbolExportModule,
      ({ downloadDisaSymbolXml }) => downloadDisaSymbolXml(library, options),
      (payloads) => payloads.length === 1
        ? `${payloads[0]?.filename ?? '.xml.dsym'} 已生成`
        : `${payloads.length} 个 .xml.dsym 已生成`
    );
  };

  /**
   * 导出 Symbol IR SVG 投影，保持与页面 SVG 预览同源。
   */
  const exportSvg = async (
    library: SymbolLibraryIR,
    options: KicadSymbolSvgExportOptions = {}
  ): Promise<KicadSymbolExportPayload | undefined> => {
    return runExport(
      'KiCad Symbol SVG Export',
      loadSymbolExportModule,
      ({ downloadKicadSymbolSvg }) => downloadKicadSymbolSvg(library, options),
      (payload) => `${payload.filename} 已生成`
    );
  };

  /**
   * 导出 `.kicad_sch`，当前阶段保持导入源文件的 round-trip 安全。
   */
  const exportSchematic = async (
    schematic: KicadSchematic,
    options: KicadSchematicExportOptions = {}
  ): Promise<KicadSchematicExportPayload | undefined> => {
    return runExport(
      'KiCad Schematic Export',
      loadSchematicExportModule,
      ({ downloadKicadSchematic }) => downloadKicadSchematic(schematic, options),
      (payload) => `${payload.filename} 已生成`
    );
  };

  /**
   * 导出 Schematic IR JSON 快照，供调试和互操作使用。
   */
  const exportSchematicJson = async (
    ir: SchematicIR,
    options: KicadSchematicJsonExportOptions = {}
  ): Promise<KicadSchematicExportPayload | undefined> => {
    return runExport(
      'KiCad Schematic JSON Export',
      loadSchematicExportModule,
      ({ downloadKicadSchematicJson }) => downloadKicadSchematicJson(ir, options),
      (payload) => `${payload.filename} 已生成`
    );
  };

  /**
   * 导出 Schematic IR SVG 投影，使用与预览一致的 renderer 选项。
   */
  const exportSchematicSvg = async (
    ir: SchematicIR,
    options: KicadSchematicSvgExportOptions = {}
  ): Promise<KicadSchematicExportPayload | undefined> => {
    return runExport(
      'KiCad Schematic SVG Export',
      loadSchematicExportModule,
      ({ downloadKicadSchematicSvg }) => downloadKicadSchematicSvg(ir, options),
      (payload) => `${payload.filename} 已生成`
    );
  };

  return {
    exportStatus: readonly(exportStatus),
    exportLibrary,
    exportJson,
    exportGschLibrary,
    exportDisaBundle,
    exportDisaJson,
    exportDisaXml,
    exportSvg,
    exportSchematic,
    exportSchematicJson,
    exportSchematicSvg
  };
}
