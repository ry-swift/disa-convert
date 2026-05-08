import type { SegmentedControlOption } from './options.js';

export const ACTIVE_SEGMENTED_OPTION_CLASS = 'segmented-option-active';

/**
 * 为当前激活的 segmented option 注入稳定 class，规避 AntD 滑块动画期间选中态短暂缺失。
 */
export function activeSegmentedOptions<TValue extends string>(
  options: readonly SegmentedControlOption<TValue>[],
  activeValue: TValue
): SegmentedControlOption<TValue>[] {
  return options.map((option) => option.value === activeValue
    ? {
        ...option,
        className: ACTIVE_SEGMENTED_OPTION_CLASS
      }
    : option);
}

/**
 * 从 Ant Design Segmented 鼠标事件反推被点击的本地 option。
 */
export function segmentedEventOption<TValue extends string>(
  event: MouseEvent | PointerEvent,
  options: readonly SegmentedControlOption<TValue>[]
): SegmentedControlOption<TValue> | undefined {
  if (!(event.currentTarget instanceof HTMLElement) || !(event.target instanceof Element)) {
    return undefined;
  }
  const item = event.target.closest<HTMLElement>('.ant-segmented-item');
  if (!item || !event.currentTarget.contains(item)) {
    return undefined;
  }
  const items = Array.from(event.currentTarget.querySelectorAll<HTMLElement>('.ant-segmented-item'));
  const index = items.indexOf(item);
  return index >= 0 ? options[index] : undefined;
}

/**
 * 仅允许主指针左键提前切换 segmented 状态，避免右键和非主触点误触发。
 */
export function isPrimarySegmentPointer(event: PointerEvent): boolean {
  return event.isPrimary && event.button === 0;
}
