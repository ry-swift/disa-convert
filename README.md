# DISA Converter

面向 PC 团队交付的 C++20 XML DISA 单向转换 CLI。

## 内部 C++ 团队从这里开始

**先读 [C++ 项目图解](docs/C++项目图解.md)**：用六张图理解项目范围、模块职责、函数调用、数据转换、批处理与错误边界，再跟随真实样例阅读源码。

需要构建和运行 CLI 时，参阅 [PC 端使用指南](docs/pc端使用指南.md)。

## 支持范围

| 输入 | 输出 |
| --- | --- |
| XML DSYM (`.xml.dsym` / `.dsym`) | GSYM (`gsch-symbol-lib`) |
| XML DFOO (`.xml.dfoo` / `.dfoo`) | GFTP (`gftp-footprint`) |

`auto` 只解析以上两条前向路线；GSYM/GFTP 不能作为输入。普通 `.xml` 与 stdin 必须显式指定 `disa-xml-dsym` 或 `disa-xml-dfoo`，JSON 仍不支持。

成功表示：输入通过当前校验，目标节点已生成且没有忽略已声明、不可表达的活动语义。允许有误差界的绘图近似，以及四角等半径常规圆角焊盘在总误差不超过0.005mm时近似为原生长圆形或圆形，并报告`FOOTPRINT_PAD_APPROXIMATED`；电气、连接、区域及其它焊盘和钻孔制造语义不能告警后丢弃。非法输入、目标表达缺口、安全或资源超限均阻断，失败不发布产物。输出不携带完整源模型或自定义语义块。

## 构建

```bash
cd cpp
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

生成的可执行文件为 `cpp/build/disa-converter`（Windows 为 `.exe`）。

## 调用

```bash
disa-converter convert --input standard-symbol.dsym --format auto \
  --output standard-symbol.gsym

disa-converter convert --input standard-smd.dfoo --format gftp-footprint \
  --output standard-smd.gftp
```

同类型 DSYM 目录合并为一个 GSYM，源文件作用域隔离；DFOO 按封装输出，单文件多封装命名为 `<源名>__fp_<序号>.gftp`。每份 GFTP 只包含当前封装的目标节点。stdout 始终输出唯一 schemaVersion 2.0 JSON document；退出码为 `0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。

## 2026-10-30 标准覆盖与保真边界

依据用户提供的 DISA 4001.1、4001.11、4001.21、4001.22、4001.23—2025 核对。识别基线为211字段、13组枚举、21个DSYM与24个DFOO根声明；这不代表全部可转换。[逐对象与字段组矩阵](docs/C++项目图解.md#9-disa-2025-标准覆盖基线)分别列出已实现、有界近似、本仓库未完成和目标表达待证明项。

已支持模式/同质性、引脚附加属性及NoneElectric/Mechanical用途的文件语义保留；匹配FontSubsetting的普通文字、属性及引脚标签可输出真实字形面，支持镜像、旋转、多面/洞及正负扩展反相。六种图案填充按标准允许的工具间距裁剪实际面；圆弧Stroke支持半周内开放圆弧和带内洞的整周子集。源原文、精确参数及对象归属保留，生产投影与独立回读算法分开。属性键显示尚无可证排版，KeyVisible=true明确阻断。仍有合法标准功能缺口，见[标准覆盖说明](docs/DISA标准覆盖与缺口.md)及[211字段清单](docs/DISA逐字段覆盖清单.md)。

焊盘支持圆、矩形、直线Stroke胶囊原生oval及四角等距直线切角；圆角支持严格circle/oval归约，以及上文限定的0.005mm有界近似。单圆孔、精确长圆槽孔及直角矩形孔分别输出drill type 0/1/3，非圆孔原生栈为slot。非圆层与孔共轴时支持各层及孔中心不同，按真实孔中心或首个正铜形状重基准，以已有offsetX/offsetY保存局部偏移，并按共同局部角处理90°换轴；位置、偏移、角度和尺寸量化合计误差仍不超过0.001mm。Fill保留原有五层静态zone；PinSolderingLayer、DocumentLayer、ComponentBodyLayer、MultipleLayer、TopSolderMaskLayer、BottomSolderMaskLayer使用保留源层名的实心fp_poly及带洞分片，来源归属完整保留，不猜subclass编号。DFOO文字使用原生hide/mirror。原始栈类别、孔公差/符号、Keepin与额外区域规则沿用已有property保留精确值和真实对象归属，详见[语义属性合同](docs/C++项目图解.md#11-原生语义属性合同)。非共轴旋转、多孔、一般圆角或切角孔、异形孔、其它一般圆角焊盘与尚无映射的Fill层等仍明确阻断。

GSYM/GFTP坐标、半径及字体尺寸统一六位小数并去尾零，转换内部拓扑与分解面积使用同一量化规则；制造整数、角度四位和符号文字十分之一度编码保持。符号、Drawing与封装共用源闭环身份和计算端点误差检查；显式源锚点优先，精确接点不一致时拒绝，零长Line仅在严格同点及接点验证后省略。计算端点修正不得压塌真实非零边，非整周圆弧不能因计算或量化变成闭环，天然二维图形不得退化成线或点。

ComponentBodyLayer、ComponentOutlineLayer、ComponentCavityLayer、PinSolderingLayer上的FootprintLine必须闭合；仅当前实例的计算微隙可在机器误差界内规范化，并以FOOTPRINT_CLOSURE_NORMALIZED告警报告位移。每个移动端的界限为min(1e-7mm,64×epsilon×max(1,S))，S来自该端的计算尺度，位移计入原0.001mm总预算。普通开放图形保持开放保护；Polygon2D外/内环仍按标准自动补闭合边。源Tolerance声明不自动放宽闭合判据，资源门禁保持。Netport按库数据保留用途、引脚和图形，以告警说明目标层次连接行为未验证。

2026-10-29按用户确认的范围支持`Symbol.Purpose=Drawing`静态绘图导出：保留图形、文字、已支持属性及用途，设置`in_bom=no`、`on_board=no`，仅隐藏合成的Reference/Value。诊断`DRAWING_STATIC_EXPORT`明确提示目标软件原生模板行为未验证；用途以既有隐藏语义property保留，不新增格式或参数。

`Symbol.Purpose=Netflag`支持文件级无损语义保留：用途原值写入既有隐藏语义property并绑定当前符号根，保留源引脚名称、编号、电气类型、连接点及几何，排除BOM/上板并仅隐藏合成Reference/Value。不从符号名猜网络名或作用域，不将Input改为Power。`NETFLAG_SEMANTICS_PRESERVED`提示Genesis原生网络连接行为未验证；消费端需按语义property合同读取并应用网络标识用途。

显式PinLength允许零并给出兼容告警，保留点连接；负值和非有限值拒绝。Pin.Rotation须在[-2π,2π]内。独立回读对全部封装线核对图层、线宽、完整有向轨迹、开放/闭环身份及来源归属；区域扣除独立参考误差后验证连续覆盖差异，不能用离散抽样掩盖尖刺。

FootprintImage支持静态内嵌几何子集：多个Polygon2D、Donut及已支持Stroke Source按实际面并集合并，显式Mirror=false和KeepRatio=false，正尺寸且无旋转/活跃倒角的Rectangle Board，并要求Source全局轮廓与Board等框。复用面洞分解，不重复缩放，保留Depth、Layer和Target归属；一般变换和真实坏拓扑继续阻断。SymbolAttachment内容及布局参数已通过既有property保存并绑定占位框，缺失附件仍阻断；占位显示不代表附件内容丢失。

离线工具`scripts/repair_disa_corpus.py`保留原件并生成可审查的DISA副本，只执行有证据的等价规范化，输出原件/副本摘要、逐对象修改及未决清单；它不是生产CLI的XML输出功能。特殊连接Purpose、一般圆角焊盘等仍有缺口，不能宣称全量兼容；Genesis实际消费验收需要目标环境。

2026-10-29起，生产链默认兼容矩形曲线引用、完全隐藏属性零字号、非活跃占位倒角、正宽零长笔画及严格覆盖的反向回走，无需离线改写源文件。多子件属性保留各自文字、位置、可见性和语义property。适用边界和逐文件交付命令见[实际语料兼容与交付](docs/实际语料兼容与交付.md)。原离线副本工具仍可用于历史审查。

stdout 2.0、退出码和多封装命名保留，成功语义收紧。输入预算默认32 MiB并贯通核心与XML；新增 `--max-curve-segments`，默认4096、范围1..1048576，Bezier每次采样另有8M工作预算，总输出仍为256 MiB。`LineVisible=false` 不再被非透明线色覆盖。

上面的示例对应 `cpp/tests/fixtures/standard-symbol.dsym` 和 `standard-smd.dfoo`，请先复制到示例目录。真实源文件保持原样。GFTP 沿用现有 S 表达式封装语法及本项目原生差异；生成、独立回读与目标编辑器验收分别记录。语义 property 需集成方读取并应用。

本次修复前审计基线为963/1058份转换及回读成功（91 DSYM、872 DFOO），95份拒绝。最新构建、门禁、全量结果及与基线逐文件对照见[修复摘要](.planning/quick/261028-due-disa/261028-due-SUMMARY.md)。严格源校验导致的新增拒绝单独记录；正确拒绝仍不计为兼容。Genesis／嘉立创实际导入未纳入本次验收。
