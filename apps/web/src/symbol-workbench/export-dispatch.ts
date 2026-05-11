import type { ExportTarget } from '../shared-ui/options.js';
import { getSymbolExportFormat, type SymbolExportTarget } from './symbol-format-registry.js';

export type WorkbenchExportActions = {
  readonly [Target in ExportTarget]: () => void;
};

/**
 * 根据导出目标生成按钮文案，保持 App 模板只关注当前状态。
 */
export function exportButtonLabelForTarget(target: ExportTarget): string {
  if (target.startsWith('symbol-')) {
    return getSymbolExportFormat(target as SymbolExportTarget).buttonLabel;
  }
  return target.endsWith('svg') ? '导出 SVG' : '导出';
}

/**
 * 分派当前导出目标；缺少 action 时抛错，避免新增目标后静默无响应。
 */
export function dispatchWorkbenchExport(target: ExportTarget, actions: WorkbenchExportActions): void {
  actions[target]();
}
