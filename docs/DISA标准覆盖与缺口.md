# DISA 五份标准覆盖与剩余缺口

2026-11-03补齐本批XML的受限兼容：依据4001.11—2025表20/图15，DSYM单行有限非负LineSpace不产生行间几何；非零行距多行仍属目标表达缺口。DFOO来源DEFAULT按比例线粗投影并告警，常见比例0～0.2不作为硬上限。Footprint/props/PACKAGE_HEIGHT_MAX是来源私有字段，只原值映射业务property并告警，不纳入正式XSD字段清单，不伪造标准FootprintAttribute或高度几何。转换和原XML独立回读不等于Genesis显示验收。

核对日期：2026-11-03。适用范围仅为 XML DSYM→GSYM、DFOO→GFTP。**目前仍有未完成项，不能宣称这五份标准在当前转换范围内已完整支持。** 已支持六种填充、属性及引脚附加属性字形、圆弧Stroke、静态多面图片，以及下述封装键名显示子集；引脚名称/编号仍采用目标原生标签。合法功能被明确拒绝仍属于未完成，不计入支持率。

GSYM 属性表前四项为 `Reference`、`Value`、`Footprint`、`Datasheet`。只有 `Netflag` 和 `Netport` 追加第五项隐藏属性 `Purpose`。`Value` 取首个非空 `SymbolName`，否则取 `Symbol/Name`。可见额外属性值在所属部件中输出为静态文字。`GSYM_METADATA_NOT_EXPORTED`按源符号汇总省略的字段类别和数量。附件Source、源字体参数副本和对象引用等从原XML查询。旧GSYM须从原DSYM重新转换，GFTP继续沿用既有语义属性合同。严格XSD样本、覆盖矩阵与完成门槛见[符合性验收](DISA符合性验收.md)。

## 标准清单与判定方法

| 标准 | 本项目适用要求 | 范围边界 |
| --- | --- | --- |
| T/DISA 4001.1—2025 | 对象关系、可交换模型、单位和表达原则 | 附录中的参考实现不扩展为新的输入或输出路线 |
| T/DISA 4001.11—2025 | §4 基础类型与几何；§5 字体、文字；附录 XSD | 几何是否可用取决于业务角色，不能以可画轮廓推定可制造焊盘或孔 |
| T/DISA 4001.21—2025 | 输入实际携带的分类与属性 | 不补造器件数据库、Part/MPN 平台或源中不存在的关联 |
| T/DISA 4001.22—2025 | 符号、子件、引脚、属性、图形、文字和附件 | 连接类型必须等价，不能改为近似的电气类型 |
| T/DISA 4001.23—2025 | 封装、焊盘栈、孔、区域、图片与图形 | 规则和用途可由 property 保存，真实铜面、孔和连接不能由 property 代替 |

正式 PDF 位于本机资料目录 `disa官方文档/电子元器件数据模型/`；五份文件摘要和测试用XSD由 `cpp/tests/fixtures/disa-2025/sources.json` 固定。本轮从 4001.11/.22/.23 正式 PDF 重新提取 XSD，对照运行时目录：**211 个字段、13 组枚举、45 个根声明（DSYM 21、DFOO 24）**；字段名、类型和最大次数一致。识别目录相同不等于语义全部实现。

[逐字段覆盖清单](DISA逐字段覆盖清单.md)记录每个字段的标准来源、类型/枚举、最小与最大次数、XSD default、实现条件及验证入口。它由人工审查的状态规则和 XSD 共同生成，不能用字段命中自动推定支持。生成器 `scripts/audit-disa-standard-coverage.py <PDF文本目录> --check` 可核对文档漂移；未显式声明的 default 记为“未声明”。XSD 缺省 minOccurs=1 与历史兼容行为分别记录，不机械增加必填门禁。

状态采用原生支持、有界近似、属性保留、告警省略、未完成、范围不适用。属性保留指GFTP承载的源信息，实际编辑、电气及制造行为需单独验收。一个对象有成功子集但仍存在合法组合缺口时，仍列未完成。验证入口代表查证位置，不表示该文件里的每个字段组合均有成功证据。

2026-11-02起，按4001.22 §4.2.8表11和本轮确认的输入合同，所有Pin（含未引用对象）必须显式提供ElectricalType、Location、PinLength、Rotation。缺失以MISSING_REQUIRED_DISA_FIELD阻断，直接解析、CLI及独立回读均不补造关键值；空值、非法值和重复仍按原错误类别处理。显式零长度及其告警保留为已授权兼容，不以该例外允许省略长度，也不将本轮收紧推广为全XSD必填校验。

## 引用与组合约束

| 源字段或组合 | 必须保持的约束与当前处理 |
| --- | --- |
| ID、IDREF | 归一外围 XML 空白；重复 ID、断链、错类型、循环和未知扩展拒绝，包括非活动对象中的错误引用 |
| Polycurve2D.Curve、Stroke.Curve | 引用 Curve2D；Rectangle 作为曲线的既有历史兼容与正式规则分开测试；有序连接、源端点及闭合身份不可丢弃 |
| Polygon2D.Outline/Hole | 轮廓与洞角色独立；验证连续性、闭合、绕向、自交、洞包含和接触；不得填洞 |
| Circle2D.Radius | 4001.11 附录 A.3.3.4 表 A.11 明确大于 0；零/负半径按非法源处理，不能与合法零尺寸矩形的目标点表达缺口混淆 |
| Text2D.FontDefinition | 指向字体定义；普通文字按支持子集投影，非默认高级参数不得静默丢弃 |
| DFOO数字FontDefinition | 默认字体替代并告警；正比例字重小于1，字宽/字距/行距按实际字号写原生文字块；非零行距多行仍阻断，目标字体与显示未验收 |
| FontSubsetting.FontDefinition/FontShape | 字体与原文联合匹配；FontShape 引用 Face2D；单位字号、BottomLeft 基准，完整排版已在字形中，不重复应用字体样式 |
| Text2D.InvertedExpansion | 省略或完整四项，顺序为上、右、下、左；矩形与字形集合异或，负扩展不能误作简单挖洞 |
| Symbol.SubPart.Shapes | 指向符号角色对象；保持顺序与原生子件归属，Name+Mode 唯一性检查保留；Mode元数据及归属由隐藏property保留 |
| Pin.PinName/PinNumber/Attribute | 各自引用 SymbolAttribute；附加属性不能冒充名称或编号，也不能提升为其它子件的父属性 |
| SymbolShape.Shape | 遵守 4001.22 的图形引用类型；Face2D 字形成功不意味着 Polygon2D 可直接用于 SymbolShape |
| Pad.PadStack、LayerPadShape 三角色 | 同源层的分条声明合并互补角色，同角色异引用拒绝；保持Regular/Thermal/Anti独立归属，不补造正铜；纯负片层及分片热焊按用户授权兼容并告警 |
| Drill.HoleShape/DrillArray | 孔轮廓、每个位置及金属化必须等价；当前仅已取证单孔子集，合法多孔继续阻断 |
| FootprintRegion.Shape/Layer | 保留面、洞、原始层名和禁止项。Keepout 的 KEEPOUT 层按[项目兼容规则](实际语料兼容与交付.md#默认兼容规则)映射至全层并告警，其他未映射的 Fill/Keepout 层仍阻断 |
| FootprintImage.Source/Board | Source 为 Face2D，Board 为 Rectangle；静态多源并集的等框子集已实现，一般比例/镜像变换仍未完成 |

组合门禁覆盖源标量、枚举、引用和目标精度；资源超限另行分类。既有闭环微隙、点笔画、矩形历史别名等兼容规则及告警保持，不放宽为任意无效源修复。

## 本轮实现与独立证据

| 内容 | 解析 → 内部记录/IR → 导出 → 独立回读 | 验证 |
| --- | --- | --- |
| SubPart.Mode、IsHomogeneous | 保留输入解析、唯一性校验及原生子件归属，告警省略模式和同质声明的内部属性副本 | `test-standard-structure.py` 验证原生结构，SYMBOL_STRUCTURE_STATIC说明静态导出边界 |
| Pin.Attribute | 引用解析 → PinIR 附加属性 → 所属引脚的静态文字 | `test-standard-structure.py` 验证原生归属，目标编辑器的附加属性交互仍未实现 |
| Pin.PinName/PinNumber | 按SymbolAttribute引用写入原生name/number，不生成独立标签text/字形；全隐藏保留，混合显隐统一显示 | 采用目标布局、混合显隐和内嵌字体替代分别告警；属于目标兼容降级，非标准无损表达 |
| NoneElectric、Mechanical | NoneElectric保留非器件标记，仅隐藏合成标签。Mechanical继续由GFTP property保留 | SYMBOL_NON_ELECTRIC_STATIC与原DISA_PURPOSE_PRESERVED分别说明边界 |
| SymbolAttribute | 四个父级标准字段、可见额外属性的静态文字及引脚标签按各自源角色投影 | 结构篡改回读，重复键及键的可视排版仍有缺口 |
| FontSubsetting | `disa_font_geometry` 按 Text+FontDefinition 匹配并采样，`disa_font_boolean` 处理多面并集与反相；不可变共享字形进入 TextEffects | `test-embedded-fonts.py`，DSYM/DFOO 双路线 |
| 字形目标表达 | 原文为隐藏原生文字，实际面写为 GSYM 实心 polyline 或已有 Fill 层的 GFTP 区域 | `verify_embedded_fonts.py` 从源独立构造参考边界并用条带覆盖作比较 |

内嵌字形投影适用于 **SymbolText、FootprintText、独立SymbolAttribute、FootprintAttribute及引脚附加属性**。SymbolAttribute.Value须与匹配Text2D.Text一致，不能用另一字符串的字形替代。已覆盖九种对齐、大小字号、镜像后旋转、洞、直线、圆弧、Bezier及椭圆弧Stroke、Donut、多面重叠、正负扩展异或、透明颜色、完全抵消、重复引用与跨子件复用。引脚名称和编号仅保留原生标签：内嵌字形改为默认字体，保留电气值、字号和属性色并以PIN_LABEL_FONT_APPROXIMATED告警，不输出第二套字形；共享同一Text2D的独立说明或属性仍按自身角色输出。反相矩形需保持有限正尺寸；退化或反向组合仍作为目标表达缺口阻断。其它文字支持非默认字距/行距、装饰线、完整合法字重等参数的前提是存在匹配的最终字形，不重复排版。GSYM和GFTP保留原文与实际字形面，回读依据源XML核对投影。GFTP另保留源参数及Target。

4001.22 §4.2.4 明确允许工具决定图案网格大小及间距。本项目六种样式使用世界原点对齐、间距 `max(1 mm, 4×FillLineWidth)`，与源闭合面求交；交叉条带先并集，分片不重叠，轮廓仅绘制一次。线宽、颜色、隐藏状态、样式原值及对象使用次数独立验收。

Stroke按Curve2D的真实距离集投影：圆弧支持开放大弧、端帽交叠/相切和内偏移半径非正时的实心面，整周内孔按实际半径保留；Bezier及椭圆弧采用分别计费的中心线与边界采样，合计不超过0.001mm。共线回走保持轨迹集合的胶囊，不制造重复微边。仅解析得到的Stroke面允许外环与内洞共用精确相切点，普通Polygon2D接触仍拒绝。Polycurve2D不是合法Stroke.Curve引用，不为扩大覆盖而放宽类型。图片Source允许多个Polygon2D、Donut及已支持Stroke，按真实面并集合并、保留洞；只支持显式Mirror=false、KeepRatio=false和无旋转/倒角的等框Board。

曲线在字号缩放后采样，保留 0.001 mm 绘图误差界、段数和共享 8M 工作预算；分片共享交点后再变换，避免旋转量化产生接缝。字形共享数据及投影复制另有内存预算，GSYM原生节点与GFTP节点/语义属性均计入既有输出预算。**既有 0.005 mm 例外仅用于常规四角等半径圆角焊盘，未推广到孔、热焊或其它形状。**

原有子件文字、Phantom以及直边无洞多边形焊盘保持原生投影。SymbolAttachment输出Board占位框，并从源XML独立核对其几何。Source、Mirror、KeepRatio等内部属性副本省略。2026-11-02起，非空`blob:`引用按用户确认的兼容扩展接受，以`ATTACHMENT_SOURCE_UNRESOLVED` warning明确内容缺失；空引用、非法内嵌数据及其它安全/几何限制继续阻断。4001.11规范性附录B.2规定data前缀及base64编码，4001.22 §4.2.7建议不支持的附件提供默认显示并允许另存；本兼容不宣称blob符合标准BLOB或完成附件原生支持。下文缺失附件阻断数量保留为历史批次结果。

## 尚未完成的合法功能

| 类别 | 具体缺口 | 继续工作的依据 |
| --- | --- | --- |
| 文字 | 无匹配内嵌字形的高级排版、一般字重、GSYM镜像/反相；属性值与字形不匹配；未映射的字形填充层；退化或反向反相矩形 | 缺乏确定的字形、布局或目标填充表达，不能用近似系统字体替代 |
| 符号连接 | Netflag 和 Netport 的原生连接行为、其他特殊用途及部分引脚类型 | Netflag 和 Netport 保存用途并报告 GSYM_NETWORK_CONNECTION_UNVERIFIED。普通元件可见 Ground 按 power_in 兼容并报告 GSYM_GROUND_MAPPED_TO_POWER_IN。实际接网和 ERC 待验。DifferentialPairs、OffPageConnector、Short、Block、隐藏或特殊用途 Ground 和活动 Terminator 仍阻断 |
| 显示与属性 | SymbolShape.Mirror；符号属性键显示、封装键值同时显示或缺少显示文字、重复符号属性键归属 | 这些合法组合仍阻断；引脚标签独立定位、混合显隐和内嵌字体则已按目标布局有损投影并告警，不能混记为拒绝，也不能记为显示保真 |
| 几何与焊盘 | 零宽点图元、常规多Shape、带洞/多岛焊盘及孔/负片的非共轴冲突；一般Curve2D笔画、曲边、逐角轮廓与常规非共轴层已支持有界面投影，普通焊盘限单闭环custom | 热焊的无洞分离直线/圆弧轮廓另有兼容路径，保留所有片与连接桥；复杂负片和目标导入仍待验证 |
| 钻孔与栈 | 多孔阵列、一般圆角/切角矩形孔、全栈无正铜的纯机械孔/纯负片栈、内洞/交叠热焊和复杂Anti形状及部分层映射 | 单层无正铜已告警兼容但不补铜；4001.23表16孔仍限Circle2D、Rectangle；不删孔、不以外接框替代 |
| 区域与图片 | 未映射层Fill/Keepout；FootprintImage Mirror、KeepRatio及一般Board变换 | 层行为和图片变换约定尚未证明，不重复或猜测变换 |

`FootprintAttribute.KeyVisible=true`仅在`ValueVisible=false`且关联`Text2D.Text`非空时支持：按源显示文字（包括`RefDes`别名）及其坐标、样式输出`user`文字或已有内嵌字形。选中的`Designator`、`Name`或`value`将真实属性值保留在隐藏的`reference`/`value`节点；可见键名不享受隐藏字体的零尺寸或精度豁免。键值同时显示、缺少明确显示文字仍报`TARGET_SEMANTICS_UNCONFIRMED`；DSYM键显示规则保持。下方历史验收中的键显示阻断数量仅代表当时结果，不作为本次修复结果。目标编辑器实际消费须单独验收。

本轮检查本地 `video` 目录下 77 个 GPAD 原生产物：regularpad 样例为 circle/square/oval/rectangle，热焊和隔离为这些类型及 none，钻孔只有已知 type 0/1。该子集未提供多孔、任意异形孔或 regularpad none 的新证据；它不是“目标格式不支持”的证明，也不替代既有压缩归档证据。

## 2026-11-03 严格标准基线与本地阶段验收

本轮新增保留正式命名空间的三份 XSD、五份 PDF 摘要、40 份重建的严格历史缺口源及可重复生成的角色/组合矩阵。
旧夹具继续用于历史兼容；严格样本先验证源结构，再转换、独立回读和篡改检出。

- fresh C++17 Release/Werror 构建、**111/111 CTest**、stdout schema 2.0、前向 smoke、14 份真实 DSYM/BUSPCI、标准清单、全活动交付树禁用词和 diff 检查通过。
- 严格矩阵 **393 场景：332 生成并独立回读通过、61 已知未完成、0 意外失败**；211 字段、93 合法枚举与45根声明均有实际源见证。另有470项XSD结构/词法反例和11项运行时安全反例；其它安全边界由完整CTest验收。
- 新几何专项：一般Stroke **30成功/30篡改/6拒绝**；圆弧Stroke **57成功/57篡改/3资源拒绝**，包括端帽交叠、精确相切、近整周、内孔消失和共线回走。普通焊盘专项94成功/5拒绝/6篡改，包含81种逐角组合。引脚显示、模式编辑、复杂负片等未取证能力没有放开。
- 全部冻结的本地真实XML按文件路径去重共 **7,154 份**，其中 **6,714 份生成并独立回读通过，生成后回读失败为0**。440份拒绝按文件分为433份目标连接语义缺口、7份非法源；不从分母剔除。
- 其中主语料7,089份：6,650通过，310个Netflag和122个Netport拒绝，另7份非法几何；反馈XML48/48通过。同目录12份JSON仍拒绝且不计XML分母，ZIP未解包。全部冻结XML及58项非XML保护文件摘要未变，`sys.dsym`未修改。
- 最终CLI为 `/tmp/disa-standard-oie-final/disa-converter`，SHA256为 `4a1ab572785283a891ed517143683947232dba7ed7cc8a5cac654c9f856c73cc`。构建、CTest、严格门禁及smoke证据位于 `/tmp/disa-standard-oie-final/`；逐源证据分别位于 `/tmp/disa-standard-oie-corpus-final/`、`/tmp/disa-standard-oie-feedback-final/`、`/tmp/disa-standard-oie-root-verified/`。

严格完整门禁仍为 `complete=false`：61个未完成场景、标准解释未决项和Genesis实际消费证据均不能由本地测试替代。
**本轮完成的是有依据的实现与本地验收，不是五份标准的完整支持。** 口径和复现入口见[符合性验收](DISA符合性验收.md)。
源码和运行测试在最终验证期间未漂移；仅覆盖说明生成器同步了已通过的能力。未暂存、提交或推送。
AOCI工具及项目配置入口不可用，未发起正式索引写入或CAS；既有Recovery状态未核验，维护待办不阻塞本地业务交付。

## 2026-10-30 继续补齐的最终验收（GSYM清理前历史记录）

证据目录：`C:/Users/86177/AppData/Local/Temp/disa-standard-gaps-20261030/`。从全新CMake/Ninja Release目录构建，最终CLI SHA256为`d7db300eacb2b0738a5a08c04fe7a2dfe80875213ea41fc9253488dddc6573bc`，未新增生产依赖。

- 最终完整CTest **85/85通过**，stdout schema 2.0和前向smoke通过。初轮的网格、多Source、Donut和丝印接缝旧拒绝预期已依据实际新能力修正，失败日志保留。
- 本轮新合成正例：填充48、属性/引脚字形23、圆弧Stroke18、图片9；对应篡改检出36、110、18、36。后两项属性组合及原生标签绑定检查在完整CTest后另行定向通过；不将未执行组合计入覆盖。
- 圆弧Stroke的9个边界拒绝、图片6个未确定变换拒绝，以及`test-standard-blockers.py`的39个残余合法功能样例均未发布产物。非法源与合法缺口分开断言；后者不得报`INVALID_*`或缺失引用。
- 13组枚举93个合法值中87个成功并回读，6个合法值继续阻断（4种用途、2种引脚电气类型）；另13个非法枚举拒绝。
- 14个真实DSYM的临时只读内容副本、BUSPCI和两个标准夹具通过，清单位于`real14-sources.json`；该14份为此次从已验证原始语料选取的回归集合，不冒称与历史14份逐一相同。`sys.dsym`未变。
- **全量7,085份：7,035份生成并独立回读通过，零生成后回读失败。** DSYM 2,971/3,010；DFOO 4,064/4,075。源集合、SHA256及CLI SHA256在运行前后均未变。
- 50份阻断按文件去重：39份缺失附件、5份非法圆半径、2份面拓扑问题、4份`KeyVisible=true`合法显示缺口。对应6条目标语义诊断不能算成6份文件。没有资源/目标精度阻断文件；原`sot_23_5.xml.dfoo`已成功生成和独立回读。
- `corpus/summary.json`、`manifest.jsonl`和`unresolved.json`保留逐文件证据。现有源无FontSubsetting，新字体功能以合成标准样例验收。
- 211字段覆盖生成器`--check`与`git diff --check`通过。新增手写文件均少于400行。本次变更的大小写不敏感禁用词扫描无命中；全交付树扫描仍命中未改动的`docs/C++项目图解.md:427`历史格式依据说明，不能宣称该扫描全绿。

没有修改真实输入、提交或推送。目标编辑器和制造行为未验收；AOCI工具入口缺失，维护待办保留，未启动正式索引写入或取得当前CAS/Recovery状态。

## 前次标准补齐的验收记录（保留历史，不作为当前结果）

本轮验收目录：`C:/Users/86177/AppData/Local/Temp/disa-standard-261030-k9x/`。构建从该目录的全新 CMake/Ninja Release 配置开始，使用本机已有编译器与静态 pugixml；没有新增生产依赖。最终代码完成增量重建后执行全部门禁。

- CTest：80/80 通过。新增结构用例最终 12 成功、171 处篡改检出、1 个长属性重复引用资源拒绝；字形用例最终 64 成功、60 处篡改检出、14 拒绝。新增小孔见证点检查防止 0.001 mm 轮廓误差容限吞掉整个小孔。
- 13 组枚举共 93 个合法值逐一构造：81 个成功并回读，12 个合法值仍明确阻断（6 种填充、4 种特殊用途、2 种引脚类型）；另 13 个非法枚举均拒绝且不发布文件。
- 14 个真实 DSYM、BUSPCI 及两个标准夹具全部通过，保护源摘要与 `sys.dsym` 不变；stdout 2.0 及前向 smoke 通过。
- 全量原始语料 7,085 份：**7,038 份生成并独立回读通过，零生成后回读失败**；其中 DSYM 2,971/3,010、DFOO 4,067/4,075。未排除任何源文件，集合与 SHA256 未变，程序 SHA256 未变。

最终语料证据位于 `corpus-acceptance/summary.json`、`manifest.jsonl`、`unresolved.json`；最终 CLI SHA256 为 `8021871ce6c49eff68529a8e61194ab50988a0880145b33b5068b1518d330b60`。47 份阻断按文件去重：39 份缺失附件，5 份非法圆半径，2 份面自交/洞包含问题，1 份目标精度限制；没有资源超限文件。`INVALID_DISA_GEOMETRY` 的7条诊断来自5个文件，不能误报为7个文件。

全量源中未发现 FontSubsetting，故新字形功能由合成标准样例与篡改测试验收，不能用真实语料通过率代替其覆盖证明。最后新增的小孔检查只在内嵌字形回读分支执行，该分支另行通过最终64/60/14验证。现有语料未出现其它已列合法功能缺口，不代表这些功能已支持。

初次历史验收暴露了回读器把完全隐藏图形当作实际输出单元的错误，已修正并新增合成回归，最终全量重新通过；初次 smoke 因 Bash 未带运行库路径失败，显式配置本机路径后通过。中间批次因程序修正停止，最终以 corpus-acceptance 为准。保留失败记录，不将其误记为转换源失败。

非法源数据、缺失附件、资源/精度限制、合法功能缺口和生成后回读失败必须分别统计，未转换文件不从分母排除。所有输出只在临时目录，未修改真实源语料。新增手写模块均小于 400 行；已有大解析/投影文件仅作局部接入，避免无关拆分改变稳定调用链。

目标编辑器显示、原生模式切换、规则执行和制造行为不在本轮验收中。AOCI 工具入口未提供，维护待办保留；未取得当前 CAS/Recovery 状态，不宣称索引已对齐。

## 2026-10-30 单文件精度修复

后续按用户要求，仅修复并验证 `DISA_XML/DISA_XML/3D外壳设计/footprints/sot_23_5.xml.dfoo`。上述 7,085 份结果保留为修复前的全量记录，本次未重跑全量，不能把单文件结果写成新的全量验收。

该源 g19 为 0.127 mm 宽的顶层丝印，g18 的圆弧计算起点与末条直线显式终点相差约 `2.2887833992611187e-16 mm`。依据 DISA 4001.23 §4.1.2.3 的封装线笔画区域定义，两端的有宽笔画已重叠；现仅对顶/底丝印（含既有 F.SilkS/B.SilkS 层别名）的 Polycurve 同网格微隙规范化计算端。必须恰有一个计算端和一个显式锚点，间隙小于半线宽且在原机器误差界内，不得压塌邻边。显式端点、铜面、孔及通用开放曲线保护不变；不利用源 Tolerance 放宽限制，也不扩大 0.005 mm 焊盘例外。

新诊断 `FOOTPRINT_STROKE_SEAM_NORMALIZED` 记录原间隙、总位移和误差界；本例误差界约 `2.2321202446248515e-14 mm`，继续满足原 0.001 mm 绘图预算。属于有界绘图投影，不宣称中心线精确闭合，也不推导制造或电气等价。

验证目录为 `C:/Users/86177/AppData/Local/Temp/disa-sot23-precision-20261030/`：全新 CMake/Ninja Release 配置并仅构建 CLI，通过该文件转换及独立回读，5 个焊盘、轮廓、图层、线宽和来源归属通过检查。`scripts/test-sot23-precision.py <源文件> <GFTP>` 另覆盖同一文件的 8 项内存边界检查与 4 项产物篡改拒绝；原始 DFOO SHA256 保持 `dc96bbc7e771bb2f08652032ca5465969ae8ab7e371d091b34c7264c5ea55997`。

新 CLI SHA256 为 `1fb6362d5a5eb12ddb47fae4553b012855386e3c34ef274d3b305ec79b12885d`，GFTP SHA256 为 `faa2d06431a9196f210aaf740f945c7add94c91111a14f922e6c4fc6c7742475`。保留原有两条 BlindBuriedVia 兼容诊断及绘图离散告警；没有阻断诊断。按本次指定范围未运行 CTest、全量 smoke、14 文件或全语料验收，未验证目标编辑器和制造行为。
