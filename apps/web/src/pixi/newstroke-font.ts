import { Container, Graphics } from 'pixi.js';
import {
  canRenderStrokeText,
  kicadStrokeTextSizeMm,
  layoutStrokeText,
  measureStrokeText,
  type StrokeTextLayoutOptions
} from '../renderers/newstroke-text.js';

export { canRenderStrokeText, kicadStrokeTextSizeMm, measureStrokeText };

export interface StrokeTextOptions {
  readonly text: string;
  readonly x: number;
  readonly y: number;
  readonly size: number;
  readonly color: number;
  readonly alpha?: number;
  readonly anchor?: { x: number; y: number };
  readonly rotation?: number;
  readonly lineWidth?: number;
  readonly verticalAlign?: StrokeTextLayoutOptions['verticalAlign'];
}

/**
 * 在 PixiJS stage 上绘制 KiCad NewStroke 单线字体文本。
 *
 * @param stage 接收 Graphics/Container 的 Pixi 容器。
 * @param options 文本内容、屏幕坐标、字号、颜色和锚点配置。
 */
export function drawStrokeText(stage: Container, options: StrokeTextOptions): void {
  const layout = layoutStrokeText({
    text: options.text,
    size: options.size,
    ...(options.anchor ? { anchor: options.anchor } : {}),
    ...(options.verticalAlign ? { verticalAlign: options.verticalAlign } : {})
  });
  const layer = new Container();

  for (const stroke of layout.strokes) {
    const [first, ...rest] = stroke.points;
    if (!first) {
      continue;
    }

    const graphic = new Graphics().moveTo(first.x, first.y);
    for (const point of rest) {
      graphic.lineTo(point.x, point.y);
    }
    graphic.stroke({
      color: options.color,
      width: options.lineWidth ?? Math.max(1.2, options.size * 0.12),
      alpha: options.alpha ?? 1,
      cap: 'round',
      join: 'round'
    });
    layer.addChild(graphic);
  }

  layer.position.set(options.x, options.y);
  layer.rotation = options.rotation ?? 0;
  stage.addChild(layer);
}
