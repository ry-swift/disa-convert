import { Container, Graphics } from 'pixi.js';
import type { KicadPoint } from '@kicad-interop/sdk';
import {
  createSchematicViewport,
  schematicPointToScreenPoint,
  type SchematicRenderLayout
} from '../renderers/schematic-layout.js';
import type { SchematicViewportState } from './schematic-viewport.js';
import { drawStrokeText } from './newstroke-font.js';
import { createRoundedStrokeStyle as strokeStyle } from './pixi-drawing-utils.js';
import {
  DEFAULT_WORKSHEET_STROKE_WIDTH_MM,
  SYMBOL_COLOR,
  WORKSHEET_TEXT_FONT_SCALE
} from './schematic-canvas-types.js';
import { kicadTextPx, strokeTextWidth, strokeWidth } from './schematic-canvas-style.js';

export interface PageRenderOptions {
  readonly fileName: string;
  readonly kicadVersion: string;
  readonly sheetPath: string;
}

export function drawPage(
  stage: Container,
  layout: SchematicRenderLayout,
  viewport: ReturnType<typeof createSchematicViewport>,
  options: PageRenderOptions
): void {
  if (!layout.page) {
    return;
  }
  drawPageWorksheet(stage, layout.page, viewport, options);
}

function drawPageWorksheet(
  stage: Container,
  page: NonNullable<SchematicRenderLayout['page']>,
  viewport: ReturnType<typeof createSchematicViewport>,
  options: PageRenderOptions
): void {
  const margin = 10;
  const left = margin;
  const top = margin;
  const right = page.width - margin;
  const bottom = page.height - margin;
  const lineWidth = DEFAULT_WORKSHEET_STROKE_WIDTH_MM * viewport.scale;
  const worksheet = new Graphics();

  drawPageRect(worksheet, viewport, left, top, right - left, bottom - top, lineWidth);
  drawPageRect(worksheet, viewport, left + 2, top + 2, right - left - 4, bottom - top - 4, lineWidth);

  const innerLeft = left + 2;
  const innerRight = right - 2;
  const innerTop = top + 2;
  const innerBottom = bottom - 2;
  const zoneSize = 50;
  const columnCount = Math.max(1, Math.ceil((right - left) / zoneSize));
  const rowCount = Math.max(1, Math.ceil((bottom - top) / zoneSize));
  for (let index = 1; index < columnCount; index += 1) {
    const x = left + zoneSize * index;
    drawPageLine(worksheet, viewport, { x, y: top }, { x, y: innerTop }, lineWidth);
    drawPageLine(worksheet, viewport, { x, y: innerBottom }, { x, y: bottom }, lineWidth);
  }
  for (let index = 1; index < rowCount; index += 1) {
    const y = top + zoneSize * index;
    drawPageLine(worksheet, viewport, { x: left, y }, { x: innerLeft, y }, lineWidth);
    drawPageLine(worksheet, viewport, { x: innerRight, y }, { x: right, y }, lineWidth);
  }
  stage.addChild(worksheet);

  for (let index = 0; index < columnCount; index += 1) {
    const x = index === columnCount - 1 ? right - 2 : left + 25 + zoneSize * index;
    drawWorksheetText(stage, String(index + 1), { x, y: top + 1.65 }, viewport, 1.7333, { x: 0, y: 0 });
    drawWorksheetText(stage, String(index + 1), { x, y: bottom - 0.35 }, viewport, 1.7333, { x: 0, y: 0 });
  }
  for (let index = 0; index < rowCount; index += 1) {
    const y = top + 25 + zoneSize * index + 0.65;
    const label = String.fromCharCode(65 + index);
    drawWorksheetText(stage, label, { x: left + 1, y }, viewport, 1.7333);
    drawWorksheetText(stage, label, { x: right - 1, y }, viewport, 1.7333);
  }
  drawTitleBlock(stage, page, viewport, options, lineWidth);
}

function drawTitleBlock(
  stage: Container,
  page: NonNullable<SchematicRenderLayout['page']>,
  viewport: ReturnType<typeof createSchematicViewport>,
  options: PageRenderOptions,
  lineWidth: number
): void {
  const right = page.width - 12;
  const bottom = page.height - 12;
  const left = page.width - 120;
  const top = bottom - 32;
  const sheetY = top + 17.75;
  const fileY = top + 20.45;
  const titleY = top + 24.3;
  const metaY = bottom - 4.15;
  const footerY = bottom - 1.35;
  const block = new Graphics();

  drawPageRect(block, viewport, left, top, right - left, bottom - top, lineWidth);
  for (const y of [top + 15.5, top + 21.5, top + 25.5, top + 28.5]) {
    drawPageLine(block, viewport, { x: left, y }, { x: right, y }, lineWidth);
  }
  drawPageLine(block, viewport, { x: left + 20, y: bottom - 6.5 }, { x: left + 20, y: bottom - 3.5 }, lineWidth);
  drawPageLine(block, viewport, { x: right - 24, y: bottom - 6.5 }, { x: right - 24, y: bottom }, lineWidth);
  stage.addChild(block);

  drawWorksheetText(stage, `Sheet: ${options.sheetPath}`, { x: left + 1, y: sheetY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, `File: ${options.fileName}`, { x: left + 1, y: fileY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, 'Title: ', { x: left + 1, y: titleY }, viewport, 2.6666, { x: 0, y: 0 }, 0.4);
  drawWorksheetText(stage, `Size: ${page.name}`, { x: left + 1, y: metaY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, 'Date: ', { x: left + 23, y: metaY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, 'Rev: ', { x: right - 22, y: metaY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, `KiCad E.D.A. ${options.kicadVersion}`.trim(), { x: left + 1, y: footerY }, viewport, 2, { x: 0, y: 1 });
  drawWorksheetText(stage, 'Id: 1/1', { x: right - 22, y: footerY }, viewport, 2, { x: 0, y: 1 });
}

function drawPageRect(
  graphic: Graphics,
  viewport: ReturnType<typeof createSchematicViewport>,
  x: number,
  y: number,
  width: number,
  height: number,
  lineWidth: number
): void {
  const topLeft = schematicPointToScreenPoint({ x, y }, viewport);
  graphic.rect(topLeft.x, topLeft.y, width * viewport.scale, height * viewport.scale).stroke(strokeStyle(SYMBOL_COLOR, lineWidth));
}

function drawPageLine(
  graphic: Graphics,
  viewport: ReturnType<typeof createSchematicViewport>,
  start: KicadPoint,
  end: KicadPoint,
  lineWidth: number
): void {
  const screenStart = schematicPointToScreenPoint(start, viewport);
  const screenEnd = schematicPointToScreenPoint(end, viewport);
  graphic.moveTo(screenStart.x, screenStart.y).lineTo(screenEnd.x, screenEnd.y).stroke(strokeStyle(SYMBOL_COLOR, lineWidth));
}

function drawWorksheetText(
  stage: Container,
  text: string,
  at: KicadPoint,
  viewport: ReturnType<typeof createSchematicViewport>,
  sizeMm: number,
  anchor: { readonly x: number; readonly y: number } = { x: 0.5, y: 0 },
  lineWidthMm = 0.1524
): void {
  const point = schematicPointToScreenPoint(at, viewport);
  const size = sizeMm * viewport.scale * WORKSHEET_TEXT_FONT_SCALE;
  drawStrokeText(stage, {
    text,
    x: point.x,
    y: point.y,
    size,
    color: SYMBOL_COLOR,
    anchor,
    verticalAlign: 'baseline',
    lineWidth: lineWidthMm * viewport.scale
  });
}
