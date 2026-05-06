---
phase: 10-schematic-rendering-pipeline
type: fidelity-fix
completed: 2026-05-06
requirements: [SRND-01, SRND-02, SRND-03, SRND-04]
result: PASS
---

# Phase 10 Fidelity Fix: KiCad 原理图高保真还原

## 问题根因

- 原理图页面坐标被误按符号坐标翻转 Y 轴处理，导致 `.kicad_sch` 的页面元素在 Web 端出现上下镜像错觉。
- PixiJS 原理图画布只绘制了符号实例占位框，没有复用 embedded `SymbolIR` 的真实图元、引脚和属性。
- 旋转器件的实例属性文字只使用属性自身角度，没有叠加器件实例角度后按 KiCad 的可读方向归正，导致 R1、R2、D1 等 Reference/Value 文本竖排。
- 原理图页面层缺少 KiCad 编辑器视图中的 A4 图框、分区标号、标题栏和网格点，视觉上无法与 KiCad 截图对齐。
- PixiJS 选择覆盖层吞掉 `pointerdown`，从符号或覆盖层上起拖时不能稳定平移画布；滚轮缩放也只绑定 canvas 元素，命中范围不足。
- PixiJS 没有读取符号级 `pin_names` / `pin_numbers` 显示配置，导致 R、C、D_Zener 和 TLP250 多画了 KiCad 静态视图中被隐藏的 pin 名称或编号。
- 标题栏文字把 KiCad CLI SVG 的文字 `y` 当作中心点使用，实际 KiCad 的 `y` 是 NewStroke 基线；Web 端因此出现文字压线。
- D1、R3 等旋转器件的属性文本没有按实例旋转后的 left/right 对齐方向修正，导致属性信息贴近或覆盖器件本体。
- SVG 原理图复用符号库 renderer 时把库符号默认属性也画进了 schematic instance，导致 `R`、`U`、`D` 等库级占位属性与实例 Reference/Value 重叠。
- SVG 原理图文字使用浏览器系统字体，未按 KiCad CLI 的 NewStroke 路径字体输出，字号、基线和文本宽度会随浏览器字体实现偏移。
- PixiJS 原理图可见图元混用了“KiCad 毫米尺寸 * viewport scale”和“屏幕像素最小/最大值”两套尺寸规则；放大后标题栏文字高度被钳制但笔画线宽继续增长，导致 `Title:` 等 NewStroke 文字糊成块，缩小时部分线宽也会显得过粗。

## 修复内容

- `createSchematicLayout` 增加 A 系列纸张尺寸推导，并将 A4 页面纳入默认 bounds，让视口按整张图纸适配。
- `.kicad_sch` 页面坐标保持 Y-down；embedded `.kicad_sym` 局部符号坐标在实例投影时单独转换为页面方向。
- SVG 和 PixiJS 共用页面级渲染：灰色网格点、红色 worksheet 双边框、1-6/A-D 分区标号、KiCad 默认标题栏。
- 标题栏几何按本机 KiCad CLI 10.0.1 导出的 `MY-STM32.svg` 对齐：右下角 108mm x 32mm，左上角约 `(177, 166)`。
- PixiJS 原理图渲染器改为绘制 embedded `SymbolIR` 的 rectangle、polyline、bezier、circle、arc、text、pin 和实例属性。
- 实例属性文字按 `property.at.rotation + symbol.at.rotation` 计算最终角度，再将 180 度归正为可读方向。
- PixiJS stage 在 resize 后刷新 hitArea，选择覆盖层不再阻断平移，滚轮缩放绑定到画布宿主容器。
- SVG 原理图预览去掉额外外框，避免将 Web 预览容器误认为 KiCad 图纸内容。
- PixiJS 符号 pin 文本遵守 `symbol.pinNames.hidden`、`symbol.pinNumbers.hidden` 和 pin text effects hidden，去掉 KiCad 不显示的 pin 名/号。
- PixiJS 原理图画布去掉蓝色 hover/selection 视觉框，只保留透明命中层，避免把交互辅助框混入高保真静态视图。
- SVG 标题栏文字改用 KiCad CLI 同款基线语义，不再使用 `dominant-baseline: central`；可视字号按 NewStroke 实际字高使用 0.75 系数。
- PixiJS 标题栏文字同样按 NewStroke 实际字高缩放，并以底部锚点对齐 KiCad CLI 的文字基线。
- 实例属性文字按 `property.at.rotation + symbol.at.rotation` 判断是否镜像，并同步调整 left/right anchor，使 D1、D_Zener、R3、15k 等文字远离器件本体。
- 抽出 renderer-neutral 的 NewStroke 字形布局，SVG 符号和 SVG 原理图都输出透明 `<text>` 加 `stroked-text` 路径，避免浏览器字体差异。
- 原理图内嵌符号渲染时只绘制符号图元和 pin，不再绘制库符号默认属性；实例属性仍由 `.kicad_sch` 的 symbol instance 统一绘制。
- SVG 原理图默认去掉额外 `paddingMm`，viewBox 与 KiCad CLI 图纸范围保持一致；worksheet 分区改为 KiCad 默认 50mm zone 规则。
- PixiJS 原理图可见图元统一采用 KiCad 毫米尺寸乘以 viewport scale：worksheet 线宽、文字字号/笔画、导线/总线线宽、网格点、junction、no-connect 标记、符号图元和实例属性都按同一比例缩放；仅透明选择命中层保留最小像素尺寸以保障交互。

## 对照结论

应补上的内容已补齐：

- A4 横向图纸、红色边框、分区标号、标题栏、灰色网格点。
- 绿色导线、红色符号图元、浅黄符号填充、青绿色属性文字。
- 旋转器件的 Reference/Value 文本可读方向。
- PixiJS 与 SVG 两条投影链路的原理图页面坐标一致性。
- PixiJS 画布拖拽和平滑缩放交互。
- PixiJS 器件区域不再显示额外蓝色选择框，不再多画被 KiCad 隐藏的 pin 名/号。
- 标题栏底部 `KiCad E.D.A. 10.0.1`、`Id: 1/1` 等文字不再与分隔线重叠。
- D1/D_Zener/R3/15k 的属性文字与 KiCad CLI 导出位置方向一致，不再覆盖符号图元。
- SVG 投影不再出现库符号默认属性与实例属性的双重绘制，U1/U2/R/C/D 的器件信息只保留 KiCad schematic instance 中的可见属性。

不应补的内容：

- KiCad 编辑器里的鼠标十字光标、滚动条、窗口装饰和临时选中态不是 `.kicad_sch` 数据内容，不进入 renderer。
- KiCad CLI 导出的 SVG 不包含编辑器网格；Web 端保留网格是为了匹配用户截图中的编辑器视图，而不是作为文件语义输出。

## 验证

- `npm run typecheck` - PASS
- `npm test` - PASS, 68 tests
- `npm run build:web` - PASS；仍保留既有 Sass legacy JS API deprecation 与 Vite 大 chunk warning。
- Computer Use 复查 `http://127.0.0.1:5173/`：
  - PixiJS 原理图模式渲染真实器件、图框、标题栏和网格。
  - SVG 投影渲染完整图纸内容，且外层预览边框已移除。
  - PixiJS 原理图画布可拖拽平移，可滚轮缩放。
  - PixiJS 器件区域无蓝色选择框残留，R/C/D 等器件不再显示隐藏 pin 编号。
  - SVG 投影标题栏无文字压线，D1/R3 附近属性文字不再覆盖器件，也不再显示库级默认属性重影。
  - PixiJS 放大到标题栏后，`Title:`、`Sheet/File/Size/Date/Rev/Id` 等文字不再糊成红色块，线宽和文字高度保持 KiCad 坐标等比缩放；拖拽平移后画面仍保持比例一致。
