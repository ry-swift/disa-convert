# DISA Converter

面向 PC 团队交付的 C++17 XML DISA 单向转换 CLI。

## 内部 C++ 团队从这里开始

**先读 [C++ 项目图解](docs/C++项目图解.md)**：用六张图理解项目范围、模块职责、函数调用、数据转换、批处理与错误边界，再跟随真实样例阅读源码。

需要构建和运行 CLI 时，参阅 [PC 端使用指南](docs/pc端使用指南.md)。

## 支持范围

| 输入 | 输出 |
| --- | --- |
| XML DSYM (`.xml.dsym` / `.dsym`) | GSYM (`gsch-symbol-lib`) |
| XML DFOO (`.xml.dfoo` / `.dfoo`) | GFTP (`gftp-footprint`) |

`auto` 只解析以上两条前向路线；GSYM/GFTP 不能作为输入。普通 `.xml` 与 stdin 必须显式指定 `disa-xml-dsym` 或 `disa-xml-dfoo`，JSON 仍不支持。

成功表示输入通过当前校验、已支持的原生目标节点已生成。GSYM保留业务属性、图形、引脚及子件静态文字，并以隐藏语义property保存已承载的源信息、附件Source和对象绑定；`GSYM_METADATA_PRESERVED`明确说明信息保存不等于目标编辑、附件渲染或专用行为已实现。内部属性采用无冲突前缀，不覆盖真实同名业务属性。GFTP沿用原语义属性合同。允许有误差界的绘图近似，以及四角等半径常规圆角焊盘在总误差不超过0.005mm时近似为原生长圆形或圆形，并报告`FOOTPRINT_PAD_APPROXIMATED`；电气连接、区域规则及其它焊盘和钻孔制造语义不能告警后丢弃。非法输入、关键目标表达缺口、安全或资源超限均阻断，失败不发布产物。输出不携带完整源XML或自定义容器；语义信息使用既有property表达。

## 构建

```bash
cd cpp
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

生成的可执行文件为 `cpp/build/disa-converter`（Windows 为 `.exe`）。启用测试时需要 Python 3 和 `lxml`，正式XSD校验仅属于测试依赖；生产可执行文件不依赖Python。严格样本、覆盖口径及完整支持门禁见[符合性验收](docs/DISA符合性验收.md)。

## 调用

```bash
disa-converter convert --input standard-symbol.dsym --format auto \
  --output standard-symbol.gsym

disa-converter convert --input standard-smd.dfoo --format gftp-footprint \
  --output standard-smd.gftp
```

同类型 DSYM 目录合并为一个 GSYM，源文件作用域隔离；DFOO 按封装输出，单文件多封装命名为 `<源名>__fp_<序号>.gftp`。每份 GFTP 只包含当前封装的目标节点。stdout 始终输出唯一 schemaVersion 2.0 JSON document；退出码为 `0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。

## 2026-11-03 标准覆盖与保真边界

历史三层SMD百分比圆角写法经严格识别后恢复为居中的custom焊盘，总轮廓误差不超过0.001mm，并明确报告形状恢复及近似告警；识别条件见[C++兼容说明](cpp/README.md)。电位器旧直角产物需重新转换，普通缺省角类型仍按既有规则处理，Genesis显示待验。

GFTP自动补齐的reference/value默认隐藏，真实属性沿用源显隐；严格匹配历史三层独立阻焊写法时，以铜中心共同重基准并保留层间偏移，修复SOIC-8等样本的整体错位。识别边界见[C++兼容说明](cpp/README.md)，源图形和焊盘形状保持；旧产物须重新转换，Genesis显示另行验收。

依据用户提供的 DISA 4001.1、4001.11、4001.21、4001.22、4001.23—2025 核对。识别基线为211字段、13组枚举、21个DSYM与24个DFOO根声明；这不代表全部可转换。[逐对象与字段组矩阵](docs/C++项目图解.md#9-disa-2025-标准覆盖基线)分别列出已实现、有界近似、本仓库未完成和目标表达待证明项。

GSYM保留原生子件结构、引脚附加属性的静态文字及NoneElectric的非器件标记；Mode、IsHomogeneous、Depth、容差、源字体参数等信息由隐藏属性及Target保留；模式切换、同步和原生编辑行为仍未实现。GFTP的Mechanical用途及原有元数据保留不变。匹配FontSubsetting的普通文字、业务属性及引脚附加属性可输出真实字形面，支持镜像、旋转、多面/洞及正负扩展反相；六种图案填充按标准允许的工具间距裁剪实际面，Stroke支持圆弧端帽交叠/相切、内孔消失、Bezier和椭圆弧的有界距离集。GSYM保留原文及实际图形，独立回读按源子件、角色和原生对象核对，并验证Target与源归属一致，不能仅信任产物自报绑定。DFOO属性KeyVisible=true且ValueVisible=false时，按非空Text2D原文显示键名，保留坐标、样式及RefDes等别名，真实标准属性值继续隐藏；键值同时显示、缺少显示文字及DSYM键名显示仍阻断。仍有合法标准功能缺口，见[标准覆盖说明](docs/DISA标准覆盖与缺口.md)及[211字段清单](docs/DISA逐字段覆盖清单.md)。

引脚名称、编号按DISA的Pin→SymbolAttribute引用归属，仅写入对应原生pin的name/number，不再追加独立text或字形面；普通说明文字不按同文去重。标签使用目标原生布局并报告PIN_LABEL_POSITION_APPROXIMATED。同类标签全部隐藏时保留全局隐藏，混合显隐时统一显示并报告PIN_LABEL_VISIBILITY_APPROXIMATED；内嵌字体标签保留值、字号和颜色，改用默认字体并报告PIN_LABEL_FONT_APPROXIMATED。这是已授权的目标兼容降级，不代表DISA允许省略其位置、逐属性显隐或字体规则；Genesis实际显示仍需验收。

焊盘支持圆、矩形、直线Stroke胶囊原生oval及四角等距直线切角；圆角支持严格circle/oval归约，以及上文限定的0.005mm有界近似。单圆孔、精确长圆槽孔及直角矩形孔分别输出drill type 0/1/3，非圆孔原生栈为slot。非圆层与孔共轴时支持各层及孔中心不同，按真实孔中心或首个正铜形状重基准，以已有offsetX/offsetY保存局部偏移，并按共同局部角处理90°换轴；位置、偏移、角度和尺寸量化合计误差仍不超过0.001mm。Fill保留原有五层静态zone；PinSolderingLayer、DocumentLayer、ComponentBodyLayer、MultipleLayer、TopSolderMaskLayer、BottomSolderMaskLayer使用保留源层名的实心fp_poly及带洞分片，来源归属完整保留，不猜subclass编号。DFOO文字使用原生hide/mirror。原始栈类别、孔公差/符号、Keepin与额外区域规则沿用已有property保留精确值和真实对象归属，详见[语义属性合同](docs/C++项目图解.md#11-原生语义属性合同)。一般圆角、逐角倒角、曲边单闭环常规焊盘及其非共轴层采用custom真实轮廓，保持0.001mm总预算；孔与负片继续独立定轴。多孔、一般圆角或切角孔、带洞/多岛常规焊盘、孔/负片轴冲突与尚无映射的Fill层仍明确阻断。

GSYM/GFTP坐标、半径及字体尺寸统一六位小数并去尾零，转换内部拓扑与分解面积使用同一量化规则；制造整数、角度四位和符号文字十分之一度编码保持。符号、Drawing与封装共用源闭环身份和计算端点误差检查；显式源锚点优先，精确接点不一致时拒绝，零长Line仅在严格同点及接点验证后省略。计算端点修正不得压塌真实非零边，非整周圆弧不能因计算或量化变成闭环，天然二维图形不得退化成线或点。

ComponentBodyLayer、ComponentOutlineLayer、ComponentCavityLayer、PinSolderingLayer上的FootprintLine必须闭合；仅当前实例的计算微隙可在机器误差界内规范化，并以FOOTPRINT_CLOSURE_NORMALIZED告警报告位移。每个移动端的界限为min(1e-7mm,64×epsilon×max(1,S))，S来自该端的计算尺度，位移计入原0.001mm总预算。普通开放图形保持开放保护；Polygon2D外/内环仍按标准自动补闭合边。源Tolerance声明不自动放宽闭合判据，资源门禁保持。

`Symbol.Purpose=Drawing`继续静态绘图导出：保留图形、文字和已支持属性，设置`in_bom=no`、`on_board=no`，仅隐藏合成的Reference/Value。`DRAWING_STATIC_EXPORT`说明原生模板行为未验证；用途原值以隐藏语义property保存，但不代表原生模板行为已实现。

`Symbol.Purpose=Netflag/Netport`缺少已证实的原生用途表达，现以`TARGET_SEMANTICS_UNCONFIRMED`阻断且不发布产物；不能仅保存用途属性后降级成普通器件。不从符号名猜网络名或作用域，不将Input改为Power。旧版依赖内部属性的产物应从原XML重新转换；CLI参数与stdout schema 2.0不变。

所有Pin（包括未引用对象）必须显式提供ElectricalType、Location、PinLength、Rotation；缺失以MISSING_REQUIRED_DISA_FIELD阻断，诊断定位对象及字段，不补造电源类型、原点或方向。空值、非法值和重复字段仍按各自源错误拒绝，独立回读采用相同必需字段合同。显式PinLength允许零并给出兼容告警，保留点连接；负值和非有限值拒绝。Pin.Rotation须在[-2π,2π]内。独立回读对全部封装线核对图层、线宽、完整有向轨迹、开放/闭环身份及来源归属；区域扣除独立参考误差后验证连续覆盖差异，不能用离散抽样掩盖尖刺。

普通元件引用的可见 `Ground` 引脚（含历史空用途）按 `power_in` 导出，原类型由带引脚 Target 绑定的隐藏属性保留。每个受影响符号报告一次 `GSYM_GROUND_MAPPED_TO_POWER_IN`。隐藏或特殊用途的 `Ground` 与活动 `Terminator` 仍阻断。Genesis 实际接网和 ERC 待验。

FootprintImage支持静态内嵌几何子集：多个Polygon2D、Donut及已支持Stroke Source按实际面并集合并，显式Mirror=false和KeepRatio=false，正尺寸且无旋转/活跃倒角的Rectangle Board，并要求Source全局轮廓与Board等框。复用面洞分解，不重复缩放，保留Depth、Layer和Target归属；一般变换和真实坏拓扑继续阻断。SymbolAttachment沿用已有占位框投影；非空blob:引用缺失实际内容时以ATTACHMENT_SOURCE_UNRESOLVED告警继续，空引用及非法数据仍阻断。附件Source及布局元数据写入隐藏property并独立回读；占位框不代表目标已渲染附件，blob:仅有引用时仍无法恢复缺失内容。

离线工具`scripts/repair_disa_corpus.py`保留原件并生成可审查的DISA副本，只执行有证据的等价规范化，输出原件/副本摘要、逐对象修改及未决清单；它不是生产CLI的XML输出功能。特殊连接Purpose、多孔及带洞/多岛焊盘等仍有缺口，不能宣称全量兼容；Genesis实际消费验收需要目标环境。

2026-10-29起，生产链默认兼容矩形曲线引用、完全隐藏属性零字号、非活跃占位倒角、正宽零长笔画及严格覆盖的反向回走，无需离线改写源文件。多子件Reference仅输出编号0的父级原生属性，保留首个源值、位置、样式及显隐，不生成Reference静态text或裁剪D?A/D?B；SUBPART_REFERENCE_NATIVE说明其它部件独立值与布局未分别保留，目标端多part显示及自动编号待验。等价且字体、显隐一致的Value仍使用首部件的公共原生字段，其余属性沿用逐部件路径，源键值、布局和Target另由隐藏语义property保留。缺失Reference为空隐藏字段，不补U；所有字号保持。适用边界和逐文件交付命令见[实际语料兼容与交付](docs/实际语料兼容与交付.md)。原离线副本工具仍可用于历史审查。

stdout 2.0、退出码和多封装命名保留，成功语义收紧。输入预算默认32 MiB并贯通核心与XML；新增 `--max-curve-segments`，默认4096、范围1..1048576，Bezier每次采样另有8M工作预算，总输出仍为256 MiB。`LineVisible=false` 不再被非透明线色覆盖。

上面的示例对应 `cpp/tests/fixtures/standard-symbol.dsym` 和 `standard-smd.dfoo`，请先复制到示例目录。真实源文件保持原样。GFTP 沿用现有 S 表达式封装语法及本项目原生差异，其语义property仍需集成方读取并应用；生成、独立回读与目标编辑器验收分别记录。

历史审计基线为963/1058份转换及回读成功（91 DSYM、872 DFOO），95份拒绝；对应构建、门禁和逐文件对照见[历史修复摘要](.planning/quick/261028-due-disa/261028-due-SUMMARY.md)，不作为当前程序的验收结果。正确拒绝不计为兼容，目标编辑器实际导入另行验收。
