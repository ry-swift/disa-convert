# DISA Converter C++ CLI

生产树只执行 XML DSYM→GSYM 与 XML DFOO→GFTP。XML 格式只读，GSYM/GFTP 格式只写；`auto` 不接受 GSYM/GFTP 输入。

DSYM单行文字允许有限非负LineSpace，按实际文字、属性值和引脚标签逐个判断，非零行距多行继续阻断；不把1当作默认行距。DFOO来源字体DEFAULT按比例字重生成线粗并告警替代，保留原有其他字体合同及数值/精度门禁。私有Footprint/props仅兼容PACKAGE_HEIGHT_MAX字符串，原值写入同名业务property并告警，不换单位或生成高度几何；其它扩展继续拒绝。详见[实际语料兼容与交付](../docs/实际语料兼容与交付.md)。

Pin.ElectricalType、Location、PinLength、Rotation为本轮明确要求的必需字段；活动及未引用Pin均检查，缺失报MISSING_REQUIRED_DISA_FIELD，不补造Power或零值。直接解析、CLI和独立回读采用同一合同；显式零长度兼容保持，其他字段不因此全面收紧。

DSYM引脚名称、编号按PinName/PinNumber引用写入对应原生pin的name/number，不另发独立text或字形面；说明文字、业务属性及引脚附加属性保持各自角色。同类标签全隐藏时使用全局hide，混合显隐统一原生显示并告警；布局及内嵌字体替代分别报告PIN_LABEL_POSITION_APPROXIMATED、PIN_LABEL_FONT_APPROXIMATED，混合显隐报告PIN_LABEL_VISIBILITY_APPROXIMATED。保留电气值和可表达样式，不承诺自由标签位置或逐引脚显隐无损；旧GSYM须从原XML重转，Genesis显示未验收。

DFOO属性仅键可见时（KeyVisible=true、ValueVisible=false），关联Text2D必须提供非空显示文字。原文字及位置、字体、旋转、镜像以user文字或匹配内嵌字形保留；RefDes等显示别名不替换为Key。选中的Designator/Name/value真实值分别保存为隐藏reference/value，重复属性的每份标签保持。可见键名仍受字号与目标精度门禁约束。键值同时显示、缺少源显示文字及DSYM键名显示继续明确拒绝，Genesis显示另行验收。

DFOO未提供标准角色属性时，自动补齐的reference/value默认隐藏，避免在原点凭空显示REF**或封装名；真实来源属性仍按各自显隐、内容和样式输出。Footprint业务属性不改成Name/value角色。

CLI成功表示输入通过校验且已支持的原生目标节点已生成。GSYM 前四项父级属性按 `Reference`、`Value`、`Footprint`、`Datasheet` 排列，编号 0–3。`Value` 取当前符号按部件及 Shapes 顺序的首个非空 `SymbolName`，否则取 `Symbol/Name`。取名时跳过引脚标签及引脚附加属性。如果可见 Value 的旧内嵌字形与新值不同，使用原位置、字号和颜色的原生文字，并报告 `GSYM_VALUE_FONT_APPROXIMATED`。其他可见属性值在所属部件中按原样式输出静态文字，隐藏的额外属性和内部数据留在原 XML。`GSYM_METADATA_NOT_EXPORTED`按源符号汇总省略字段的类别和数量。GFTP沿用既有语义属性合同。未知扩展、未完成投影、关键目标表达缺口、非法输入及安全或资源限制均阻断。允许有界绘图近似及下述5μm常规圆角焊盘近似，网络用途的属性保留与目标端实际接网分别验收。stdout仍为2.0，产物不携带完整源XML或自定义容器。全部45根声明及字段组状态见[兼容矩阵](../docs/C++项目图解.md#9-disa-2025-标准覆盖基线)。

Drawing继续静态图形、文字和属性投影，NoneElectric继续非器件输出。两者排除BOM和上板，仅隐藏合成的Reference/Value。

`Netflag` 和 `Netport` 默认在所属符号追加隐藏的 `Purpose`（编号 4），值取自 `Symbol.Purpose`。两类符号均排除 BOM 和上板，沿用原引脚映射和连接点，不猜测网络名或作用域。每个符号报告一次 `GSYM_NETWORK_CONNECTION_UNVERIFIED`，提示核对 Genesis 接网、跨页连接和 ERC。已输出的用途不计入 `GSYM_METADATA_NOT_EXPORTED`。

多子件Reference仅保留编号0的父级原生属性，按源部件及Shapes顺序取首个原值、位置、样式和显隐；不生成Reference静态text，不推导前缀或后缀。每符号一次`SUBPART_REFERENCE_NATIVE`说明其它部件独立位号、布局及显隐未分别保留，目标端多part显示和自动编号待验。各部件源 Value 等价且字体、显隐一致时共用首部件的字段布局。缺失Reference为空隐藏字段，不补U；显式空值、所有字号及上划线编码不变。SymbolAttachment输出Board占位图形，附件Source及布局元数据留在原XML。非空`blob:`引用按兼容扩展接受，每个Source告警一次`ATTACHMENT_SOURCE_UNRESOLVED` warning；空引用、非法Data URL及资源/几何限制仍阻断，不读取外部附件。旧产物从原XML重转，具体见[实际语料兼容与交付](../docs/实际语料兼容与交付.md)。

未声明的字段和XML属性逐项报告`UNSUPPORTED_DISA_FIELD`，未知对象报告`UNSUPPORTED_DISA_OBJECT_TYPE`；消息包含所属类型、原始名称、可取得的对象ID和XML路径，属性路径以`/@属性名`结尾。例如：`标准未声明字段 FontDefinition/lineSpace（对象 ID=f1）；请核对名称及源文件所用标准版本。 ($.FontDefinition[0].lineSpace[0])`。扩展明细按源顺序排列，未知子树只报告入口，其内部XML安全检查仍完整执行；已知标量上的属性同样检查，命名空间声明不算扩展。每个源文件仍保留一条`DISA_EXTENSION_UNSUPPORTED`汇总。stdout 2.0的`severity/code/message/category`四字段不变，分类仍为`parser`；诊断条数及计数指标可能增加，调用方应按诊断码识别问题，不依赖固定条数或数组位置。扩展消息在复制长ID前执行256 MiB诊断预算预检，批量源诊断共用该预算；超限以`RESOURCE_LIMIT_EXCEEDED`拒绝，不截断标识后继续生成产物。

DSYM椭圆等半径输出圆，否则按AxisX输出闭合折线；支持EllipticArc2D、NGON及标准曲线组成的Polycurve。Polycurve和Stroke的标准Curve引用限于Curve2D；Polycurve中的历史矩形另按既有轮廓兼容规则处理。DFOO额外兼容仅一个Circle2D且至少有一个、全部为FootprintLine.Shape消费者的Polycurve，报告DISA_CIRCLE_CURVE_REFERENCE；多段混合、其它消费者及DSYM单圆包装仍拒绝。DFOO的椭圆、Bezier、椭圆弧、NGON轮廓复用共用几何；圆、矩形及直线/共线Stroke胶囊焊盘输出原生circle/rectangle/oval，按共同局部基准与角度投影，实例源旋转只应用一次。HoleShape仍引用Circle2D或Rectangle：圆孔、直角矩形孔及四角Elliptic且ChamferX=ChamferY=min(Width,Height)/2的精确长圆槽孔分别输出drill type 0/3/1；等宽高的精确圆角孔归约圆孔。孔中心取真实几何中心加唯一DrillArray位置，局部旋转参与共同基准与90°换轴，保留孔尺寸及金属化；圆孔原生栈为through-pin，非圆孔为slot。原PadStackType、HoleTolerance与DrillFigure用既有property保留，钻孔符号宽高不作为制造孔尺寸，不宣称盲埋孔制造行为。

FootprintAttribute的非标准FillColor仅兼容不透明黑色000000FF（十六进制大小写均可），原RGBA值以大写保存于既有逐对象语义property并保持Target绑定。FOOTPRINT_ATTRIBUTE_COLOR_PRESERVED明确说明显示采用目标图层颜色，Genesis颜色未验；不写原生font/color。其它颜色、非法值、重复字段、标量子对象、未知字段及XML属性继续阻断，不改变正式标准字段表。

历史Arc保留原始有符号扫角，越界角仅两端整体平移整数周并给出兼容告警；标准正向角不改写，非法或精度不可靠输入仍阻断。正负整椭圆至少四段并验证量化闭环，拓扑检查保留8M工作预算。独立回读核对方向、完整轨迹和全部来源分段，包含微小弧线及额外线段篡改。

DFOO区域保留顶铜、顶锡膏、顶装配及顶底丝印五层Fill原生zone；PinSolderingLayer、DocumentLayer、ComponentBodyLayer、MultipleLayer、TopSolderMaskLayer、BottomSolderMaskLayer沿用现有 GFTP 语法生成保留源层名的实心fp_poly，不猜subclass编号。顶/底/全层Keepout保持。Polygon2D内洞和Donut区域分解为真实简单面，复核内外环拓扑及量化网格面积。Keepin保留全部中性边界，八种禁止选项及区域原类型/层用property保存。DFOO文本镜像仍使用fp_text直属mirror 1，GSYM镜像边界不变。曲线总误差不超过0.001mm（含舍入）；本轮不做工具软件消费验收。

FootprintImage仅投影已取证的静态内嵌几何：多个Polygon2D、Donut及已支持Stroke Source的真实面并集、显式KeepRatio=false和Mirror=false，Rectangle Board须正尺寸、无旋转和活跃倒角，Source全局轮廓须与Board等框。复用区域分解与真实面洞，以源坐标输出，不再次按Board拟合；Depth、Layer及各分片Target归属保留。非等框、一般变换或不支持的Source仍阻断。

坐标、半径与字体尺寸共用六位量化并去尾零，打印、边界拓扑、孔关系及分解面积一致；角度仍四位，制造整数与符号文字十分之一度编码不变。符号、Drawing与封装共用源端点身份和计算来源；精确锚点优先，冲突拒绝，源零长Line及嵌套链不抹去锚点。计算接缝仅在各移动端自己的min(1e-7mm,64×epsilon×max(1,S))界内修正，位移计入原0.001mm总预算；固定1e-9不能作为吞掉精确接点或非零短边的依据。四个标准闭合层ComponentBodyLayer、ComponentOutlineLayer、ComponentCavityLayer、PinSolderingLayer的FootprintLine执行实例级闭合要求，界内微隙规范化报告FOOTPRINT_CLOSURE_NORMALIZED；普通开放图形、非整周圆弧身份及真实短边保护保持。椭圆、正宽高矩形和正多边形须保留二维拓扑，一般笔画仍可自交。Polygon2D外/内环按标准自动补边，源Tolerance字段不另行解释为吸附许可。六位网格面积保留整数溢出保护，不使用宽松面积误差掩盖丢孔。

Rectangle未声明角类型时保持直角，倒角尺寸缺省0；图形、封装线及区域共用逐角直线/椭圆轮廓。原生焊盘支持四角等距chamferedrect，全部圆角严格等价circle/oval时优先精确归约。常规焊盘的四角均为Elliptic且ChamferX=ChamferY时，额外允许近似为同框circle/oval，形状偏差与位置、尺寸、角度量化合计不超过0.005mm，报告FOOTPRINT_PAD_APPROXIMATED；钻孔、热焊及隔离形状不启用近似。该数值是用户选定的工程容差，DISA标准未规定统一转换误差，源Tolerance原值保留。共轴形状允许各层及孔中心不同，使用已有offsetX/offsetY保存相对基准的局部偏移，实例放置旋转只应用一次；未近似对象仍共用0.001mm总预算，原共心输出路径保留。

历史矩形焊盘自动兼容仅限无钻孔、空栈名、BlindBuriedVia、无热焊/隔离形状，且所有层共用同一个未旋转直角矩形、Position=(Width/2,-Height/2)的组合特征。匹配只容许浮点舍入误差，命中时仅将常规层局部中心恢复原点，保持Pad.Location/Rotation及各层尺寸，每源栈报告一次FOOTPRINT_LEGACY_PAD_ORIGIN_NORMALIZED；原XML不改。不匹配的真实偏心、钻孔及其它几何继续按标准投影。旧偏移产物需从原XML重新转换，文件级回读不代替目标软件导入验收。

历史SMD另支持严格的三层独立阻焊写法：空名、BlindBuriedVia、无孔及负片，原始顶铜/顶阻焊/顶锡膏恰好各一次；铜与锡膏共用同一未旋转直角矩形，铜Position=(Width/2,-Height/2)。阻焊使用独立的未旋转直角矩形，宽高比铜各增加同一正值d，Position=铜Position-(d,d)，全部匹配仅容许机器舍入误差。按铜中心共同平移三层，保留尺寸、形状与层间偏移，沿用每栈一次原点规范化告警；不将阻焊单独归零、不恢复未声明的长圆形，也不按文件名识别。与这些组合特征完全相同的刻意偏心无法自动区分。截图SOIC-8的阻焊offsetX/offsetY仍为-12700/38100，源圆点与辅助层图形保持。

历史通孔另按用户确认的严格特征兼容：在上述空名、类型、共用矩形、原点与无负片条件外，原始LayerPadShape必须恰好声明顶铜、内铜、底铜、顶底阻焊和顶底锡膏七层且各一次。唯一金属化圆孔的Circle2D圆心与DrillArray必须分别为零，正有限孔径小于铜面最小边长；矩形四角未声明且无局部旋转。只接受倒角尺寸双零的矩形，或宽高相等且ChamferX=ChamferY=Width/2的历史圆形，数值匹配仍只容许机器舍入。正常投影校验后恢复常规层中心，后者同时恢复circle并按源栈增加FOOTPRINT_LEGACY_PAD_SHAPE_NORMALIZED告警；孔、实例旋转和原始语义属性保持。与特征完全相同的故意偏心无法自动区分，此规则是有告警的历史兼容，不改变通用矩形的缺省角含义。回归直接核对各层铜孔几何并拒绝旧偏移及圆形改方形，不能仅以pad/at或源回读成功作为位置正确的依据。

热焊盘按用户授权兼容多个无洞直线/圆弧负片：保留每个独立闭环及片间连接桥，以custom零宽边界输出并告警Genesis未验。仅计算圆弧接点允许每端0.0001mm修正，局部保守误差0.00035mm，含最终放置量化共用0.001mm预算；片间净距、拓扑和工作预算继续校验。同层分条声明的互补角色合并，同角色异引用及全层/显式层冲突拒绝；纯负片内层以regularpad none告警保留，不补造正铜。

常规单闭环焊盘新增一般圆角、逐角倒角、曲边Polygon及已支持的无洞Stroke轮廓，使用已有custom/gr_line并保留完整边界；不符合既有0.005mm圆角近似的形状改走真实轮廓，采样、放置、旋转和制造整数舍入合计不得超过0.001mm。常规非共轴层烘焙到共同栈坐标，孔和负片仍独立定轴，不改变原始物理孔。

常规多Shape/带洞/多岛焊盘、多孔阵列、一般圆角或切角孔，以及孔/负片的非共轴角度冲突仍明确失败；直角矩形孔与长圆槽孔使用各自已取证的原生孔型，不用property几何描述替代实际对象。CLI生成结果与独立回读、工具软件验收分开记录，不把兼容转换成功标成Genesis消费已验证。

`scripts/repair_disa_corpus.py`是独立的离线副本修复工具，不进入C++生产转换链。它保留原件及一一对应的摘要清单，仅精确展开满足条件的直角矩形曲线引用，或将零尺寸且四角缺省时未参与几何的负倒角规范化为0；不猜补零长度引脚、字号或真实坏拓扑。用法和审核产物见[PC端指南](../docs/pc端使用指南.md#9-离线源副本修复)。

`scripts/repair_disa_geometric_copies.py`继续在独立副本中规范化两类可证明的绘图：按Stroke距离集定义，将严格同点、正宽的顶丝印笔画写成半径为线宽一半的同ID Fill圆盘；对窄规则的精确互逆重复回走，只有边界点集、有向净链不变且剩余简单闭环通过CLI和独立回读时才写入。它不修改原曲线对象、层或Depth，不推广DSYM点、引脚、一般自交或微隙闭合；生产入口的原始零长线守卫保持。

大面关系检查使用保守环边包围盒索引排除严格分离的边，可能接触、共线或相交的候选仍交给原谓词；索引构建、查询和后续验证继续计入同一8M工作预算。生成、独立回读和Genesis实际消费分别验收。

默认输入32 MiB，--max-bytes经ConversionRequest贯通XML；--max-curve-segments默认4096，可调1..1048576，Bezier每次采样另有8M工作预算。封装轮廓、区域分片和Keepin逐边身份/绑定复制共用跨封装128 MiB预检；总输出256 MiB，GFTP回读按实际输出预算。资源不足使用RESOURCE_LIMIT_EXCEEDED，量化损拓扑或整数网格面积无法精确核对使用TARGET_PRECISION_LIMIT；独立原parser的5 MiB默认不再成为生产链二次限制。

历史百分比圆角仅在无孔、空名BlindBuriedVia、无负片、原始顶铜/顶阻焊/顶锡膏三层各一次且共用单一矩形时恢复；矩形须无旋转、四角类型缺省且Position=(Width/2,-Height/2)。ChamferX=ChamferY必须大于短边半长且不超过100，按半径=min(Width,Height)×ChamferX/200恢复居中圆角轮廓，输出已有custom/gr_line。采样上界0.0009mm与实例放置、角度及制造整数舍入合计不得超过0.001mm；不把一般圆角焊盘或孔纳入此规则，不扩大0.005mm的circle/oval近似合同。每源栈报告一次FOOTPRINT_LEGACY_PAD_SHAPE_NORMALIZED和FOOTPRINT_PAD_APPROXIMATED，原始记录与语义属性保持。与组合特征完全相同的刻意非圆角写法无法自动区分，因此必须告警。独立回读按解析圆角与完整凸轮廓核对，旧直角产物须重新转换；Genesis导入显示仍待验收。

## 构建

严格标准样本位于`cpp/tests/fixtures/disa-2025/`，五份PDF摘要及测试XSD固定来源；现有最小夹具继续作为兼容回归。`scripts/test-standard-conformance.py <CLI> --report <临时JSON>`分别记录源合规、转换和独立回读，字段见证不等于业务支持。追加`--require-complete`时，已知合法缺口或Genesis待验均令完整门禁失败，不能据普通CTest通过宣称全标准已实现。

需要 CMake 3.24+ 和支持 C++17 的编译器；核心、CLI 和测试统一使用 C++17 模式并关闭语言扩展。

```bash
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

本地已安装 `nlohmann_json 3.12.0` 和 `pugixml 1.15` 时可省略 fetch 开关。严格 warning 门禁：

```bash
cmake --fresh -S . -B build-strict \
  -DDISA_CONVERTER_CPP_FETCH_DEPS=ON \
  -DDISA_CONVERTER_CPP_WARNINGS_AS_ERRORS=ON
cmake --build build-strict
ctest --test-dir build-strict --output-on-failure
```

内部 core 只服务 CLI 和 CTest，不承诺稳定 SDK/ABI。发布前必须运行对应 Windows、UOS 或银河麒麟真实目标机 smoke。

测试环境需要 Python 3 和 `lxml`，分别用于独立回读与保留官方命名空间的XSD校验；同时启用 CLI 和测试时，缺少任一依赖都会使 CMake 配置失败。两者不进入生产依赖。严格合规样本、已知未完成项和Genesis最终门禁见[符合性验收](../docs/DISA符合性验收.md)。单独执行独立回读：`python ../scripts/test-disa-semantics.py <CLI路径>`。

性能验收使用优化前后同条件的 Release 程序，在仓库根执行：

```bash
python scripts/benchmark_disa.py --baseline <旧CLI> --candidate <新CLI> --output-dir <空临时目录>
```

脚本包含真实LOGO、TQFP、160引脚语料和合成边界；三个真实文件在当前合同下是明确拒绝回归，不纳入成功转换耗时。可保真的合成样本默认每轮预热3次、实测10次，共2轮。脚本比较产物、stdout/stderr、诊断和指标，独立回读在计时外执行；Windows采集PeakWorkingSetSize。5 MiB容量样本显式指定5 MiB预算。报告只写临时目录，输入/源码/程序漂移时失败；字节上限不保证恒定内存。

显式PinLength允许零并告警，负值或非有限值仍拒绝；Pin.Rotation限于正负2π。CLI源校验与独立回读分别执行。圆弧闭环必须有严格原角度证明，近整周不能以epsilon吞掉开口。全部封装线均执行轨迹、层、宽、数量、开放/闭合和对象归属回读；区域以0.001mm减去独立参考误差为验收预算，并验证整个差异条带。

旧合同曾成功的真实样本可能被严格源校验拒绝，需查看兼容矩阵和精确诊断。最新fresh构建、CTest、stdout schema、smoke、1058份语料及14 DSYM/BUSPCI结果见[本次摘要](../.planning/quick/261028-due-disa/261028-due-SUMMARY.md)。所有真实产物仅写临时目录，源样本保持原样；外部编辑器与制造行为未验收。
