import type { SchematicRenderMode, WorkbenchMode } from './options.js';
import type { SymbolCanvasMode } from '../pixi/SymbolCanvas.js';

export interface WorkbenchRenderState {
  readonly workbenchMode: WorkbenchMode;
  readonly canvasMode: SymbolCanvasMode;
  readonly schematicRenderMode: SchematicRenderMode;
}

/**
 * 判断两份工作台渲染状态是否完全一致。
 */
export function isSameWorkbenchRenderState(left: WorkbenchRenderState, right: WorkbenchRenderState): boolean {
  return left.workbenchMode === right.workbenchMode
    && left.canvasMode === right.canvasMode
    && left.schematicRenderMode === right.schematicRenderMode;
}

/**
 * 将重型画布/SVG 提交推迟到下一轮视觉反馈之后，保证 segmented 选中态先完成绘制。
 */
export function scheduleDeferredWorkbenchCommit(commit: () => void): void {
  if (typeof window === 'undefined') {
    commit();
    return;
  }
  window.requestAnimationFrame(() => {
    window.requestAnimationFrame(() => {
      window.setTimeout(commit, 0);
    });
  });
}
