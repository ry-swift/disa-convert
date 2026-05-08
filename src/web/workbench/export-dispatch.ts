import type { ExportTarget } from './options.js';

export type WorkbenchExportActions = {
  readonly [Target in ExportTarget]: () => void;
};

/**
 * 根据导出目标生成按钮文案，保持 App 模板只关注当前状态。
 */
export function exportButtonLabelForTarget(target: ExportTarget): string {
  if (target === 'symbol-disa') {
    return '导出 XML+JSON';
  }
  return target.endsWith('svg') ? '导出 SVG' : '导出';
}

/**
 * 分派当前导出目标；缺少 action 时抛错，避免新增目标后静默无响应。
 */
export function dispatchWorkbenchExport(target: ExportTarget, actions: WorkbenchExportActions): void {
  actions[target]();
}
