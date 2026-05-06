import { readonly, ref, type DeepReadonly, type Ref } from 'vue';
import type { KicadSchematic, KicadSymbolLibrary, SchematicIR, SymbolLibraryIR } from '../../kicad/index.js';
import {
  downloadKicadSymbolJson,
  downloadKicadSymbolLibrary,
  downloadKicadSymbolSvg,
  type KicadSymbolJsonExportOptions,
  type KicadSymbolExportOptions,
  type KicadSymbolExportPayload,
  type KicadSymbolSvgExportOptions
} from '../export/kicad-symbol-export.js';
import {
  downloadKicadSchematic,
  downloadKicadSchematicJson,
  downloadKicadSchematicSvg,
  type KicadSchematicExportOptions,
  type KicadSchematicExportPayload,
  type KicadSchematicJsonExportOptions,
  type KicadSchematicSvgExportOptions
} from '../export/kicad-schematic-export.js';

export interface UseKicadSymbolExportResult {
  readonly exportStatus: DeepReadonly<Ref<string>>;
  // 导出 KiCad 官方 `.kicad_sym` 文件，输入是物化后的 KiCad AST/library。
  readonly exportLibrary: (
    library: KicadSymbolLibrary,
    options?: KicadSymbolExportOptions
  ) => KicadSymbolExportPayload | undefined;
  // 导出 Web 编辑态 IR JSON 快照，输入必须保持为当前 SymbolLibraryIR。
  readonly exportJson: (
    library: SymbolLibraryIR,
    options?: KicadSymbolJsonExportOptions
  ) => KicadSymbolExportPayload | undefined;
  // 导出当前编辑态 IR 的确定性 SVG 投影，用于 Phase 2 的 Web 端渲染回归。
  readonly exportSvg: (
    library: SymbolLibraryIR,
    options?: KicadSymbolSvgExportOptions
  ) => KicadSymbolExportPayload | undefined;
  // 导出 KiCad 官方 `.kicad_sch` 文件，当前阶段保持源文件 round-trip 安全。
  readonly exportSchematic: (
    schematic: KicadSchematic,
    options?: KicadSchematicExportOptions
  ) => KicadSchematicExportPayload | undefined;
  // 导出当前 Schematic IR JSON 快照，供 Web 端调试、存档和后续互操作使用。
  readonly exportSchematicJson: (
    ir: SchematicIR,
    options?: KicadSchematicJsonExportOptions
  ) => KicadSchematicExportPayload | undefined;
  // 导出当前 Schematic IR 的 SVG 投影，和页面预览共用同一个 renderer。
  readonly exportSchematicSvg: (
    ir: SchematicIR,
    options?: KicadSchematicSvgExportOptions
  ) => KicadSchematicExportPayload | undefined;
}

// 组合式导出状态管理：组件只消费状态和动作，具体 Blob 下载与错误收敛放在 composable 中。
export function useKicadSymbolExport(): UseKicadSymbolExportResult {
  const exportStatus = ref('');

  const exportLibrary = (
    library: KicadSymbolLibrary,
    options: KicadSymbolExportOptions = {}
  ): KicadSymbolExportPayload | undefined => {
    try {
      const payload = downloadKicadSymbolLibrary(library, options);
      exportStatus.value = `${payload.filename} 已生成`;
      return payload;
    } catch (error) {
      const message = error instanceof Error ? error.message : '未知错误';
      exportStatus.value = `导出失败：${message}`;
      console.error('[KiCad Symbol Export] failed', error);
      return undefined;
    }
  };

  const exportJson = (
    library: SymbolLibraryIR,
    options: KicadSymbolJsonExportOptions = {}
  ): KicadSymbolExportPayload | undefined => {
    try {
      const payload = downloadKicadSymbolJson(library, options);
      exportStatus.value = `${payload.filename} 已生成`;
      return payload;
    } catch (error) {
      const message = error instanceof Error ? error.message : '未知错误';
      exportStatus.value = `导出失败：${message}`;
      console.error('[KiCad Symbol JSON Export] failed', error);
      return undefined;
    }
  };

  const exportSvg = (
    library: SymbolLibraryIR,
    options: KicadSymbolSvgExportOptions = {}
  ): KicadSymbolExportPayload | undefined => {
    try {
      const payload = downloadKicadSymbolSvg(library, options);
      exportStatus.value = `${payload.filename} 已生成`;
      return payload;
    } catch (error) {
      const message = error instanceof Error ? error.message : '未知错误';
      exportStatus.value = `导出失败：${message}`;
      console.error('[KiCad Symbol SVG Export] failed', error);
      return undefined;
    }
  };

  const exportSchematic = (
    schematic: KicadSchematic,
    options: KicadSchematicExportOptions = {}
  ): KicadSchematicExportPayload | undefined => {
    try {
      const payload = downloadKicadSchematic(schematic, options);
      exportStatus.value = `${payload.filename} 已生成`;
      return payload;
    } catch (error) {
      const message = error instanceof Error ? error.message : '未知错误';
      exportStatus.value = `导出失败：${message}`;
      console.error('[KiCad Schematic Export] failed', error);
      return undefined;
    }
  };

  const exportSchematicJson = (
    ir: SchematicIR,
    options: KicadSchematicJsonExportOptions = {}
  ): KicadSchematicExportPayload | undefined => {
    try {
      const payload = downloadKicadSchematicJson(ir, options);
      exportStatus.value = `${payload.filename} 已生成`;
      return payload;
    } catch (error) {
      const message = error instanceof Error ? error.message : '未知错误';
      exportStatus.value = `导出失败：${message}`;
      console.error('[KiCad Schematic JSON Export] failed', error);
      return undefined;
    }
  };

  const exportSchematicSvg = (
    ir: SchematicIR,
    options: KicadSchematicSvgExportOptions = {}
  ): KicadSchematicExportPayload | undefined => {
    try {
      const payload = downloadKicadSchematicSvg(ir, options);
      exportStatus.value = `${payload.filename} 已生成`;
      return payload;
    } catch (error) {
      const message = error instanceof Error ? error.message : '未知错误';
      exportStatus.value = `导出失败：${message}`;
      console.error('[KiCad Schematic SVG Export] failed', error);
      return undefined;
    }
  };

  return {
    exportStatus: readonly(exportStatus),
    exportLibrary,
    exportJson,
    exportSvg,
    exportSchematic,
    exportSchematicJson,
    exportSchematicSvg
  };
}
