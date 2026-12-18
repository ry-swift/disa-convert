# disa-converter PC 端使用指南

内部 C++ 开发者请先阅读 [C++ 项目图解](C++项目图解.md)，了解模块职责、数据流与源码阅读顺序。本页说明现有 CLI 的操作与进程调用合同。

`disa-converter` 是 C++17 命令行程序，只执行 XML DSYM→GSYM 和 XML DFOO→GFTP 两条前向转换。客户程序通过外部进程调用它；内部 core 不是进程内 SDK，也不承诺稳定 ABI。

## 1. 准备可执行文件

优先使用交付包中与目标系统和 CPU 架构匹配的程序：

- Windows：`bin\disa-converter.exe`
- UOS/银河麒麟：`bin/disa-converter`

解压后先查看版本：

```powershell
.\bin\disa-converter.exe --version
```

Linux 上只是可执行文件名和执行权限不同：

```bash
chmod +x ./bin/disa-converter
./bin/disa-converter --version
```

需从源码构建时，需要 CMake 3.24+ 和支持 C++17 的编译器。项目明确使用 C++17 模式并关闭编译器语言扩展；此次迁移不新增旧版编译器支持承诺。以下命令使用已锁定的 `nlohmann_json 3.12.0` 和 `pugixml 1.15`：

```bash
cd cpp
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

本机已安装上述依赖时可省略 fetch 开关。单配置构建的程序位于 `cpp/build/disa-converter`（Windows 后缀为 `.exe`）；Windows 多配置生成器通常会放在 `cpp\build\<配置>\disa-converter.exe`。

## 2. 支持范围

| XML 输入 | `--input-format` | 输出 | `--format` |
| --- | --- | --- | --- |
| `.xml.dsym` / `.dsym` | `disa-xml-dsym` | `.gsym` | `gsch-symbol-lib` |
| `.xml.dfoo` / `.dfoo` | `disa-xml-dfoo` | `.gftp` | `gftp-footprint` |

`--input-format auto` 可通过上述后缀识别 XML 输入，`--format auto` 会选择对应的唯一输出格式。普通 `.xml` 文件和 stdin 没有可用后缀，必须显式传入 `--input-format disa-xml-dsym` 或 `disa-xml-dfoo`。

JSON、GSYM 和 GFTP 均不能作为输入。不支持反向 XML、原理图或其他格式路线。单个DFOO多个Footprint按源顺序拆成 `<源名>__fp_1.gftp`、`<源名>__fp_2.gftp` 等，每份只包含当前封装的原生目标节点，不含完整源模型或源XML载荷。

符号`LineStyle=Phantom`按双点划线`dash_dot_dot`输出，保留几何、线宽、颜色和可见性。转换成功时仍会报告`PHANTOM_LINE_STYLE_UNVERIFIED`：Genesis导入和显示尚未验证，目标软件可能拒绝或忽略该线型。Solid、Dot、Dash、DotDash映射保持不变，非法线型继续拒绝。

DSYM引脚名兼容历史成对波浪号上划线约定：`~A1~/CS`输出为`~{A1}/CS`，`A5/~RST~`输出为`A5/~{RST}`，原生名称与定位标签保持一致。支持非空单字符、多字符和多段区间，报告`PIN_NAME_OVERLINE_COMPATIBILITY`；已有合法`~{…}`保持原样。不成对、空区间或混合/歧义语法整串保留并报告`PIN_NAME_OVERLINE_UNPARSED`，不会部分改写。该兼容规则不属于DISA标准字体属性，不用于编号、普通文字、属性或封装文本；`Overline=true`仍明确拒绝。源字符串保持，Genesis实际显示尚未验证，调用方应保留并检查告警。

GSYM 属性表的前四行依次为 `Reference`、`Value`、`Footprint`、`Datasheet`。仅网络标识和层次端口增加第五行 `Purpose`。`Value` 取 `SymbolName`，缺失或为空时取符号名称。比如 GPU123 的 `Value` 为 `GPU123`，源 Designator 的 `K?` 在原位置输出一次，源颜色的 alpha 值为 0（全透明）。引脚标签进入引脚对象，多子件Reference仅输出父级原生属性，保留首个源值、位置、样式和显隐。其它可见属性值按所属部件绘为静态文字，隐藏的额外属性请查原 XML。缺失Reference为空隐藏字段，显式源空值与所有字号保持。每个有省略项的符号产生一条`GSYM_METADATA_NOT_EXPORTED`，汇总省略字段的类别和数量。

普通元件的可见Ground引脚按`power_in`导出，每个受影响符号报告一次`GSYM_GROUND_MAPPED_TO_POWER_IN`。原类型可查源XML。

Pin的ElectricalType、Location、PinLength、Rotation必须显式提供，包括未被符号引用的Pin。缺失时报MISSING_REQUIRED_DISA_FIELD，退出码为1，且不创建或覆盖输出；请修正源文件，不能依赖旧版补造的Power、原点、零长度或零旋转。显式零长度仍按已授权兼容保留并告警。附件占位框不包含原始附件内容，SYMBOL_ATTACHMENT_PLACEHOLDER不表示载荷已保存。

SymbolAttachment.Source仅有非空`blob:`引用时，无需修改源文件或增加参数：工具报告`ATTACHMENT_SOURCE_UNRESOLVED` warning，继续转换图框、文字和附件占位框；没有其它阻断时退出码为0。该告警不再表示整份转换失败，请按severity判断。工具不读取外部附件，也不能从引用还原图片；空引用、非法Data URL、错误Board及资源限制仍阻断，失败时不创建或覆盖产物。

`Netflag` 和 `Netport` 使用原命令转换。第五行 `Purpose` 的编号为 4，默认在画布上隐藏。以 `TinyTapeout_VBUS.xml.dsym` 为例，`Value` 为 `TinyTapeout_VBUS`，`Purpose` 为 `Netflag`，引脚名为 `VBUS`。成功时退出码为 0，调用方应显示每个网络符号的 `GSYM_NETWORK_CONNECTION_UNVERIFIED` 告警，并在 Genesis 核对实际接网、跨页连接和 ERC。

这两类符号与 `Drawing`、`NoneElectric` 均排除 BOM 和上板，合成的 Reference 和 Value 默认隐藏。显式零长引脚保留 0 并告警，负值或非有限值拒绝。

DFOO线、文字和属性支持非空自定义层名，例如 `MECHANICAL13`、`MECHANICAL15`、`mechanical` 和 `Part RefDes/Silkscreen_Top`。既有标准层及内部兼容别名继续映射，其余保留大小写、空格及 `/`，不猜层用途。空白层和未知焊盘制造层阻断。区域规则尚无完整映射，不能因为其层名可编码就降级为轮廓成功。Genesis自定义层创建、显示和保存未验收。

DFOO 禁布区同时写明 `RegionType=Keepout` 和 `Layer=KEEPOUT` 时，原命令会按 `Route Keepout / All` 导出，并对每个源区域报告一次 `FOOTPRINT_KEEPOUT_LAYER_COMPATIBILITY`。规则按源文件逐项设置，至少要有走线、过孔、焊盘或铺铜中的一项。例如只声明 `Route` 时只禁走线，单独声明 `Region` 时转换仍会失败。

请按告警里的区域 ID 在 Genesis 上板核对信号层、独立平面层和实际禁布效果。原层名和全部选项保存在属性中，`Region`、`Text`、`Outline`、`Image` 没有对应的独立原生开关。此兼容规则按字段精确匹配，其他来源使用同样写法也会命中。

## 3. 调用示例

唯一业务命令是 `convert`；另有 `--help`/`-h` 和 `--version`。带有标准后缀的文件或只含一种 DISA 文件的目录会自动识别输入、输出格式，常规调用只需 `-i` 和 `-o`。路径必须作为独立参数传入并对含空格的路径加引号，不要拼接成 shell 命令字符串。

Windows 单文件 DSYM：

```powershell
.\bin\disa-converter.exe convert -i "C:\work\standard-symbol.dsym" -o "C:\work\standard-symbol.gsym"
```

Windows 单文件 DFOO：

```powershell
.\bin\disa-converter.exe convert -i "C:\work\standard-smd.dfoo" -o "C:\work\standard-smd.gftp"
```

Windows DSYM 目录会合并为一个 GSYM：

```powershell
.\bin\disa-converter.exe convert -i "C:\work\dsym-input" -o "C:\work\all-symbols.gsym"
```

DFOO 按源文件及其 Footprint 根顺序生成 GFTP；一份源含多个根时，文件名使用 `<源名>__fp_<序号>.gftp`。先创建输出目录，即使当前只有一个产物也能明确进入目录写盘模式：

```powershell
New-Item -ItemType Directory -Force "C:\work\gftp-output" | Out-Null
.\bin\disa-converter.exe convert -i "C:\work\dfoo-input" -o "C:\work\gftp-output"
```

Linux 上的调用参数不变：

```bash
./bin/disa-converter convert -i "/data/standard-symbol.dsym" -o "/data/standard-symbol.gsym"
```

## 4. 参数与输入规则

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| `--input` / `-i` | `-` | XML DSYM/DFOO 文件、目录或 stdin |
| `--output` / `-o` | 未指定 | 目标文件、目录或 `-` |
| `--input-format` | `auto` | `auto`、`disa-xml-dsym` 或 `disa-xml-dfoo` |
| `--format` / `-f` | `auto` | `auto`、`gsch-symbol-lib` 或 `gftp-footprint` |
| `--max-bytes` | `33554432` | 非负整数字节预算，贯通CLI、核心及XML；默认32 MiB |
| `--max-curve-segments` | `4096` | 正整数1..1048576，单曲线及组合轮廓段数预算 |

不传 `--input` 等价于 `--input -`，必须显式指定输入格式。--max-bytes限制单文件/stdin，目录同时限制每文件及所选输入总量；生产链不再额外固定5 MiB。XML深度128、节点/属性各100万和总输出256 MiB仍有独立边界；Bezier每次采样有8M工作预算。超曲线/工作预算报告RESOURCE_LIMIT_EXCEEDED，非法段数参数退出2，不降低精度重试。

需要更大预算时显式传参，例如 `--max-bytes 67108864 --max-curve-segments 8192`；增加曲线预算不会放宽0.001 mm精度、安全或目标表达门禁。

目录输入按文件名稳定排序，并且：

- `auto` 下只有 DSYM 或只有 DFOO 时自动选择；两个家族同时存在时返回参数错误。
- 显式 `--input-format` 时只选择对应家族的后缀文件，其他普通文件（包括另一家族）不会被读取。
- DSYM 目录合并为一个 GSYM；DFOO 目录中每个 Footprint 根生成一个 GFTP。

## 5. 文件写盘与 stdout artifact

输出模式由 `--output` 决定：

- 提供非 `-` 的 `--output` 时写盘。只有一个 artifact 且目标不是已存在目录时，直接写入该文件路径。
- 有多个 artifact，或目标已是目录时，创建/使用该目录，并按每个 `artifacts[].filename` 写入。
- 省略 `--output` 或传入 `--output -` 时不写文件；完整产物位于 stdout JSON 的 `artifacts[].content`，`outputFiles` 为空数组。
- 写盘成功后，`artifacts[].content` 为空字符串，实际路径列在 `outputFiles`。

解析、投影或导出出现 blocking 诊断时，转换在写盘前失败，批处理也不会发布部分 artifact。所有输出名称和输入同文件检查通过后才写盘；同路径、硬链接及已解析的路径别名会被拒绝。读取按实际字节计数，写入、flush 和显式关闭失败返回 IO 错误。

CLI 直接写入目标，不承诺所有 IO 失败下的整批原子发布；需要保护最终文件时，按第 7 节使用调用方的临时输出流程。

## 6. stdout 2.0 与成功判定

stdout 始终是唯一一个 `schemaVersion: "2.0"` JSON document，完整 schema 在交付包 `contracts/pc-stdout.schema.json`。不要将 stderr 合并到 stdout 后再解析 JSON。

| 进程退出码 | 含义 |
| --- | --- |
| `0` | 成功 |
| `1` | 解析、投影或导出失败 |
| `2` | 命令或参数错误 |
| `3` | IO、路径或 CLI 读取上限错误 |

调用方必须同时满足：

1. 进程退出码为 `0`。
2. stdout 只能完整解析为一个 JSON document，其 `schemaVersion` 为 `"2.0"`。
3. JSON 中 `ok=true` 且 `exitCode=0`，并且 `exitCode` 与进程退出码一致。
4. 写盘模式下，`outputFiles` 中的每个目标都存在且非空；stdout artifact 模式下，则校验 `artifacts[].content` 非空。

成功表示输入通过校验且已支持的原生节点完成目标输出。GSYM允许省略已明确告警的内部元数据，包括模式/同质声明、Depth、容差、源字体参数及附件载荷；保留已有原生投影，不承诺这些信息可从产物恢复。网络用途按第 2 节的属性规则导出。其他阻断诊断仍阻止整批产物发布。GFTP保持原有语义属性合同。保留完整diagnostics，不能只看stderr；新增告警使用现有severity/code/message/category结构，stdout仍为2.0。区域、复合面焊盘、附件原生显示、内嵌字形等仍有缺口。FootprintImage静态子集及其它边界见[兼容矩阵与合同](C++项目图解.md#9-disa-2025-标准覆盖基线)。

2026-12-08恢复清理全部GSYM内部属性。使用旧版隐藏属性的调用方应从原DSYM获取这些信息，旧GSYM从原DSYM重新转换。2026-11-03起多子件Reference仅保留首个源属性对应的原生字段，不裁剪D?A/D?B，不另生成Reference静态text。`SUBPART_REFERENCE_NATIVE`说明其它部件独立位号与布局未分别保留，Genesis多part显示及自动编号待验；独立同文注释与引脚附加属性不受影响。Value的公共字段策略保持。零长引脚及几何等默认兼容规则、全量交付与独立回读见[实际语料兼容与交付](实际语料兼容与交付.md)。

2026-11-02起，引脚名称和编号只保留对应pin的name/number，不再附加独立标签text或字形。PIN_LABEL_POSITION_APPROXIMATED说明使用目标默认布局；PIN_LABEL_VISIBILITY_APPROXIMATED说明混合显隐统一显示，源中个别隐藏标签可能显示；PIN_LABEL_FONT_APPROXIMATED说明内嵌字体替换为默认字体。全隐藏标签保留全局隐藏，普通说明文字不删除，电气类型及连接信息保持。需要用更新后的程序从原XML重新生成；这些显示差异为目标兼容降级，Genesis实际效果另行验收。

## 7. 调用方的进程处理流程

客户程序调用外置 CLI 时，按以下顺序处理。当前仓库没有附带独立 Java 示例文件：

1. 检查 CLI、输入的绝对路径和执行权限，准备最终输出同一父目录下的临时输出位置。
2. 用参数数组启动进程，将临时位置作为 `--output`；不拼接 shell 字符串。
3. 并发读取 stdout 和 stderr，不合并两个流；设置超时和捕获上限，超限后终止并回收进程。
4. 按第 6 节校验唯一 JSON、版本、退出码和产物。进程崩溃、输出截断或 JSON 无效均按失败处理。
5. 校验成功后才将临时产物发布到最终路径，优先使用文件系统支持的原子替换；不支持时，由调用方明确替换失败的恢复策略。
6. 在成功或失败路径上均清理本次创建的临时文件。

目录批处理先创建独立临时输出目录，逐一校验 `outputFiles` 中的所有文件再发布；多个文件逐个移动不等于整批原子发布。

## 8. 目标机验证边界

开发机上的构建、CTest、schema 和转换验收只证明通用合同，不能替代目标机 release 证据。正式发布前必须在对应的真实 Windows 10/11、UOS V20 桌面版或银河麒麟 V10 桌面版主机上运行仓库提供的 release smoke，并确认操作系统、CPU 架构和解压后交付包均匹配。

## 9. 离线源副本修复

从仓库根目录运行以下独立工具，四个参数依次为原件目录、副本目录、逐文件失败报告和审核目录：

```bash
python scripts/repair_disa_corpus.py "<原件目录>" "<临时副本目录>" "<failures.json>" "<审核目录>"
```

原件与副本目录不得重叠，审核目录也不能位于原件内；建议使用新临时目录。工具复制全部DSYM/DFOO，只精确展开满足条件的直角矩形曲线引用，或将零尺寸且四角缺省时未参与几何的负倒角规范化为0。它不会猜补引脚长度、字号或删除坏拓扑；无法证明等价的项目保留在未决清单中。

审核产物为`copy-manifest.json`、`repairs.json`和`pending-source-repairs.json`，记录原件/副本摘要、对象ID、旧新值及依据。用副本再执行常规CLI转换和独立回读；这不是生产CLI新增XML输出或新的成功标准。Genesis运行环境、特殊用途原生样例和未匹配BLOB仍需补齐，不能仅凭修复副本数量宣称100%可用。

如需继续规范化有依据的笔画面积及重复回走，以前一步副本为输入，另建第二份副本；四个位置参数依次为输入副本目录、下一阶段副本目录、对应输入全集的`results.json`和审核目录：

```bash
python scripts/repair_disa_geometric_copies.py "<输入副本目录>" "<下一阶段副本目录>" "<results.json>" "<几何审核目录>" \
  --cli "<disa-converter可执行文件>"
```

这里必须提供全量逐文件结果，不能只传`failures.json`。工具保持基线成功输入字节不变，只对失败项检查窄规则：严格同点、正线宽且满足字段及引用条件的顶丝印`FootprintLine`，按规范Stroke面积改为同ID的实心圆盘区域，保留Layer、Depth和原曲线对象；精确互逆回走只在边界点集及有向净链不变、仍保留覆盖边且剩余简单闭环通过`--cli`和完整独立回读时消去。不传`--cli`时不写入回走修复。

几何审核产物为`copy-manifest.json`、`repairs.json`和`pending-geometric-repairs.json`。原件、输入副本、输出副本和审核目录须满足工具的隔离检查；已有不安全链接或不同内容的审核文件不会被覆盖。修复后仍须执行常规转换和全量独立回读，不把副本修复数量等同成功数；DSYM点、引脚、近零线段、一般自交及开放微隙不按此规则修复。

## 2026-10-27 标准覆盖与兼容变化（历史记录）

依据4001.1、11、21、22、23五份2025规范核对，211字段/13枚举/45根声明是识别基线。全部对象及字段组的实现、代码缺口、目标证据和源约束见[标准覆盖清单](C++项目图解.md#9-disa-2025-标准覆盖基线)。

stdout 2.0、退出码分类和产物命名保留，输入默认32MiB、总输出256MiB。圆/矩形/直线Stroke及四角等距切角焊盘使用共同角度基准；单圆孔、精确长圆槽孔、直角矩形孔分别使用原生drill type 0/1/3，非圆孔栈为slot。共轴时各层与孔可有独立中心，使用原有offsetX/offsetY输出，并按共同局部角处理90°换轴，量化后全局位置、方向和尺寸合计误差不超过0.001mm。Fill保留原五层zone，PinSolderingLayer、DocumentLayer、ComponentBodyLayer、MultipleLayer及顶底阻焊层使用源层名实心fp_poly与面洞分片。GSYM/GFTP坐标、半径和字体尺寸统一六位小数并去尾零；角度四位、制造整数和符号文字编码不变。

符号、Drawing和封装统一检查源闭环身份与计算接缝，保留精确源锚点和非零短边。四个标准轮廓层ComponentBodyLayer、ComponentOutlineLayer、ComponentCavityLayer、PinSolderingLayer的线条必须闭合；机器误差界内的实例级规范化产生FOOTPRINT_CLOSURE_NORMALIZED告警，源文件保持。普通开放图形、非整周圆弧和二维图形退化继续阻断，Polygon2D外/内环仍按标准自动补边。真正非共轴旋转、多孔、一般圆角或切角孔、异形孔仍明确失败。DFOO文字及原生property合同保持；转换生成、独立回读与目标软件消费效果分别验收。

LineVisible=false不再被非透明线色覆盖；关闭或全透明填充使用不带颜色的type none，全隐藏图形先校验再省略。Fill曲面允许总轮廓误差不超过0.001mm并验证孔洞和连通性；Keepin输出中性边界与完整规则property，不生成相反禁布或实心填充。真实源原样验收，保留精确诊断及源哈希，不清洗输入或把拒绝计作转换成功。

历史Arc2D/EllipticArc2D按原始有符号扫角兼容，负扫角保留顺时针轨迹；越界角仅两端整体平移整数周，不能分别取模或补终角。兼容通过DISA_LEGACY_COMPATIBILITY及源路径提示，原始XML和记录角值不改写；零扫角、多周、非有限或精度不可靠输入继续阻断。此兼容不表示历史方言符合规范正文，不增加参数或改变stdout 2.0。

独立回读入口仍为 `python scripts/verify_disa_semantics.py <输出文件> <源文件...>`，读取代码已同步新节点，但本轮按用户确认不执行。上一轮Arc程序的53/53 CTest、smoke及259/1058回读成功只作为历史基线；本轮只构建CLI和执行1058份全库批量生成，不运行测试、回读、smoke或编辑器验收。生成数量和剩余问题见[任务摘要](../.planning/quick/261027-quj-fill-cli/261027-quj-SUMMARY.md)，生成成功不表示目标软件已验收。

本轮生成923/1058份（91 DSYM、832 DFOO），相对基线新增664份，原259份仍全部生成成功；余135份明确失败。产物、逐文件日志及汇总位于`C:/Users/86177/AppData/Local/Temp/disa-generated-5f9_59n7/`。新CLI位于`cpp/build-fill-offset-20261027/disa-converter.exe`，未执行目标回读或工具验收。
