---
gsd_state_version: 1.0
milestone: disa-converter
status: partial
last_updated: "2026-12-18"
---

# Project State

Last activity: 2026-12-18 - 261218-oh3 兼容 DFOO 的 KEEPOUT 禁布层写法，原附件两处禁布区通过独立回读。

## Current Position

- 2026-11-03：261103-oie按用户批准的保真优先方案完成本地阶段。393严格场景中332转换/回读通过、61已知未完成，211字段/45根声明/93合法枚举有执行见证；470个XSD反例和11个运行时安全反例通过。fresh Release/Werror、111/111 CTest、stdout/smoke、14DSYM/BUSPCI、48反馈XML及扫描/diff通过。去重7154真实XML中6714通过、433连接语义缺口、7非法源，生成后回读失败0；全部冻结输入摘要不变。GSYM恢复隐藏元数据和真实Target，但不承诺目标原生行为。Genesis/跨平台真机未验，AOCI入口不可用且未发起CAS/Recovery写入；未暂存/提交/推送。见quick/261103-oie-disa/261103-oie-SUMMARY.md。

- 2026-11-03：完成261103-fux，业务提交09b7f49。按用户最新确认，Reference只保留首个源属性对应的父级原生字段，恢复源显隐，不裁剪原值；仅移除属性生成的text，同文SymbolText与引脚附加属性保持。每symbol一次SUBPART_REFERENCE_NATIVE明确其它部件独立值/布局/显隐未分别保留，Genesis显示与自动编号待验；DISA非法引用仍拒绝。fresh Release/Werror、103/103 CTest、schema/smoke、14DSYM+BUSPCI及扫描/diff通过；Python44转换/39篡改/4IO通过。A0924严格AST只删除A/B静态位号并恢复父显隐；另15产物字节不变，19源/资产摘要一致，含用户未跟踪cpp/disa-convert.zip。AOCI收尾见quick/261103-fux-reference-text/261103-fux-SUMMARY.md，未推送。

- 2026-11-03：完成261103-eo4多部件Reference修复，业务提交9e37c3f；取消跨部件合并及D?A/D?B裁剪，父id0取首原值隐藏，各部件保留原文、坐标、样式及显隐，静态告警明确不随自动编号更新。Value、单部件、图形/引脚及字号保持。fresh Release/Werror、103/103 CTest、schema/smoke、14DSYM+BUSPCI及扫描/diff通过；Python36转换/38篡改/4IO通过。A0924严格AST仅修改Reference，另15份输出字节不变，18源摘要一致。Genesis/其它平台未验，动态编号另行实现；AOCI收尾证据见quick/261103-eo4-disa-reference/261103-eo4-SUMMARY.md，未推送。

- 2026-11-03：完成261102-sgd历史三层SMD百分比圆角修复，严格组合识别后以custom恢复约0.25mm圆角，采样与量化合计不超过0.001mm；独立回读按解析整周轮廓和凸性检查。fresh Release/Werror、103/103 CTest、schema/smoke、14DSYM+BUSPCI及扫描/diff通过。电位器最大轮廓误差0.000770755mm，仅两个栈变化；SIP9产物字节保持，18源摘要不变。期间外部提交4d4c08e已保留，本任务未暂存/提交/推送，后续测试修正留在工作区。Genesis/其它平台未验；AOCI无工具及项目配置入口，无正式写入/CAS、既有Recovery未知，待维护。见quick/261102-sgd-sip9/261102-sgd-SUMMARY.md。

- 2026-11-02：完成261102-r9v多part字段去重与空Reference，业务提交f5b0291。等价且字体/显隐一致的Reference/Value共用首部件字段，确认A/B等后缀后D?A/D?B还原D；缺字段、值/样式冲突及内嵌字形保留原路径和告警。缺省Reference为空隐藏字段，所有字号和上划线编码保持。fresh Release/Werror、102/102 CTest、schema/smoke、14DSYM+BUSPCI及扫描/diff通过。A0924严格AST只改获准公共字段，A/B各10引脚和普通U注释保持；14历史符号只改缺省Reference，BUSPCI字节不变，17源摘要未变。Genesis/其它平台未验；AOCI无工具及项目配置入口，本轮无正式写入/CAS，既有Recovery未核实，维护待办；未推送。见quick/261102-r9v-symbol-part-reference/261102-r9v-SUMMARY.md。

- 2026-11-02：完成SOIC-8显示修复：严格三层独立阻焊历史模式按铜中心共同平移，保留形状及层间差；合成reference/value默认隐藏，真实属性显隐保持。fresh Release/Werror、102/102 CTest、schema/smoke、14DSYM+BUSPCI及扫描/diff通过。截图8焊盘锚点误差0；冻结1060输入1040生成/回读、20原有拒绝，184封装1350焊盘及873封装881默认标签为唯一原生变化，94成功GSYM字节不变。语料运行中新增2份DSYM单列，原1060摘要未变；原始批量命令因目录集合变化退出1，冻结快照另行完整核验通过。Genesis/Windows未验，AOCI无入口待维护；未提交推送。见debug/resolved/soic8-genesis-display.md。

- 2026-11-02：完成261102-nup Pin关键字段与video全样本验收。ElectricalType/Location/PinLength/Rotation缺失明确拒绝，直接解析/CLI/独立回读一致，保留显式零长兼容；修正附件载荷省略告警。fresh Release/Werror、101/101 CTest、schema/smoke、原14DSYM+BUSPCI、211字段与diff通过。video 1060 XML中1040生成及回读通过、20原有Netflag/Netport拒绝，全部成功产物及扣除输出路径的stdout与基线一致；459原生参考语法/完整性通过。ZIP按用户要求排除，原业务资产摘要不变，新增1个系统元数据文件单列。Genesis及其他目标平台未验，AOCI待维护；无暂存提交推送。见quick/261102-nup-disa-video/261102-nup-SUMMARY.md。

- 2026-11-02：修复GSYM引脚标签归属，PinName/PinNumber按DISA引用仅输出原生name/number，移除独立text/字形；全隐藏保留，布局、混合显隐及内嵌字体按用户授权兼容并告警。fresh Release/Werror、99/99 CTest、schema/smoke、14 DSYM+BUSPCI、211字段与扫描/diff通过；新增归属11成功/44篡改，字形27成功/167篡改。标准NE555保留8引脚、额外text从16降0；15符号其它结构一致、14封装输出字节一致、29份受保护样本摘要未变。Genesis及其它目标平台未验；AOCI入口不可用待维护，无正式写入/CAS，既有Recovery未知；未暂存提交推送。见debug/resolved/gsym-pin-label-ownership.md。

- 2026-11-02：完成261102-fiy封装属性键名单独显示修复。KeyVisible=true/ValueVisible=false及非空源Text2D支持user文字或内嵌字形，保留RefDes等别名与原布局，真实标准值仍隐藏；DSYM/双显/缺少文字继续阻断。fresh Release/Werror、95/95 CTest、schema/smoke、14 DSYM+BUSPCI、211字段核对及扫描/diff通过；新增15成功/8拒绝/30篡改检出，5份真实键显示文件回读通过，29份旧行为输出字节不变，21份受保护源摘要不变。Genesis/Windows包装程序未验，需重编译更新旧exe；AOCI入口不可用待维护，未提交推送。见quick/261102-fiy-dfoo/261102-fiy-SUMMARY.md。

- 2026-11-02：完成261102-exm历史矩形焊盘定位回归修复，代码cbe2cac。仅无孔/空名/BlindBuriedVia/无负片/各层共用未旋转直角矩形且Position=(w/2,-h/2)的组合特征恢复原点，每源栈告警一次；标准偏心与孔保持。fresh Release/Werror、94/94 CTest、schema、smoke、14 DSYM+BUSPCI、扫描/diff通过；24定位边界用例和3篡改拒绝通过。三份真实样本50焊盘与原始坐标最大误差0，产物只改pad/at，19份受保护源摘要不变。Genesis未安装、导入未验；AOCI无工具且无项目配置，未进入正式写入/CAS，既有Recovery未确认，维护待办；未推送。见quick/261102-exm-legacy-pad-placement/261102-exm-SUMMARY.md。

- 2026-10-30：完成261030-qgh C++17迁移，代码fea019e；保留现有工具链/依赖及转换合同，生产与测试不依赖C++20扩展。fresh Release/Werror、87/87 CTest（C++20基线86/86）、schema、smoke、14份DSYM+BUSPCI及扫描/diff通过；132样本退出码/stdout/stderr/产物字节零差异，111成功/21保持拒绝，源及sys.dsym未改。92条自有编译命令均为C++17，新增兼容测试通过ASan/UBSan，文档示例严格编译通过。Windows/Linux原生未验，AOCI工具不可用待维护，未推送；见quick/261030-qgh-cli-c-17/261030-qgh-SUMMARY.md。

- 2026-10-30：完成261030-pun全部GSYM内部属性清理，现行合同覆盖下方历史GSYM语义保留约定。代码9e5ec9b；业务同名前缀保持，未承载元数据逐符号告警，Netflag/Netport明确拒绝，GFTP保持。fresh Release/Werror、86/86 CTest、stdout schema、前向smoke、14份DSYM+BUSPCI全部转换/回读、211字段覆盖核对及扫描/diff通过。A0924_1从436属性减到4，删除432内部字段后原生AST完全一致，A/B和20引脚保持；BUSPCI输出字节不变，源摘要不变。Genesis不可用，未做GUI/保存重开；AOCI收尾状态见quick/261030-pun-gsym/261030-pun-SUMMARY.md，未推送。

- 2026-10-30：五份DISA标准补齐结构语义、Pin.Attribute、NoneElectric/Mechanical与普通文字FontSubsetting（多面/洞、镜像、正负扩展XOR），新增211字段覆盖清单和完整缺口说明。fresh配置构建、80/80 CTest、schema、smoke、14 DSYM/BUSPCI、扫描/diff通过；全量7085中7038生成及独立回读成功，47阻断按39附件/5半径/2拓扑/1精度分列，源及CLI摘要未变。新结构12成功/171篡改/1资源拒绝，字形64成功/60篡改/14拒绝，枚举81成功/12合法阻断/13非法拒绝。完整支持尚未实现；目标编辑器/制造未验，AOCI入口缺失待维护，未提交推送。见quick/261030-k9x-disa/261030-k9x-SUMMARY.md及docs/DISA标准覆盖与缺口.md。

- 2026-10-30：按用户确认兼容引脚名成对局部上划线，原生名称和定位标签一致；歧义整串保留并告警，源记录/编号/普通文本保持，Overline=true仍拒绝。代码提交f687c73，fresh Release、77/77 CTest、schema、smoke、14 DSYM/BUSPCI及扫描/diff通过；新增31成功/1拒绝/10篡改检出，A0924_1回读通过且只改4处目标字符串。Genesis显示未验，AOCI入口缺失待维护，未推送。见quick/261030-jg6-pin-name-overline/261030-jg6-SUMMARY.md。

- 2026-10-30：按用户确认完成Phantom双点划线文件级支持，输出dash_dot_dot并附PHANTOM_LINE_STYLE_UNVERIFIED；普通符号和Drawing独立回读覆盖五种线型，保留几何及样式。fresh Release、75/75 CTest、schema、smoke、14 DSYM/BUSPCI、扫描及diff通过；新增35成功/5拒绝/38篡改检出。代码提交7eb8af6，未推送；Genesis和截图原文件未验，AOCI入口缺失待维护；外部暂存的Python缓存保持。见quick/261030-itu-phantom-line-style/261030-itu-SUMMARY.md。

- 2026-10-29：按用户批准补齐常规四角等半径圆角焊盘的5μm有界circle/oval近似；IR贯通解析偏差并与最终放置量化合并计费，孔/热焊/隔离维持精确规则，新增明确告警和原始圆角整周回读。真实SOP_8的8焊盘、24层轮廓通过，最大偏差0.00207106781186542mm，源未改；fresh Release、UTF-8环境最终74/74 CTest、schema、smoke、14 DSYM/BUSPCI及扫描/diff通过。初轮旧测试GBK解码失败及GCC16既有告警/内存重试见quick/261029-rounded-pad-approximation/SUMMARY.md；182项运行文件及CLI无漂移，Genesis未验，AOCI入口缺失待维护，未提交。

- 2026-10-29：完成单Shape、无内洞直线凸/凹多边形焊盘，原生custom/gr_line及完整边界独立回读贯通。27项合成验证、fresh构建、schema、smoke、14 DSYM/BUSPCI与扫描通过；最终全量CTest71/72，旧诊断预算用例间歇失败后单独复跑通过，未改该用例。真实多边形生产样本/Genesis未验，AOCI入口不可用待维护；保留并行修改，未提交。见quick/261029-polygon-pad/SUMMARY.md。
- 2026-10-29：完成本轮原始DISA兼容与全量文件验收，7085份中7007份生成及独立回读通过（2971 DSYM、4036 DFOO），剩78份逐项阻塞；相对6541基线新增466、零回退，源集合/SHA及最终CLI未变。默认兼容零长引脚、Rectangle引用、隐藏零字号、占位倒角、点笔画、窄规则回走及Netport/多子件属性。fresh构建、70/70 CTest、schema、smoke、14DSYM/BUSPCI、10组Genesis原生栈样本与扫描/diff通过。结果在`E:/ry/disa/DISA_converted/20261029-final`，详见quick/261029-mh5-disa/261029-mh5-SUMMARY.md；Genesis界面未验收，AOCI入口不可用待维护。外部流程已提交d33340e并暂存后续改动，保留其状态，不推送。
- 2026-10-29：按用户确认支持Drawing静态绘图导出，保留图形/文字/已支持属性和用途，排除BOM/上板，仅隐藏合成Reference/Value，并明确告警原生模板行为未验证。保留并行Netflag改动后重新fresh Release/Werror，64/64 CTest、schema、smoke、14 DSYM/BUSPCI及扫描通过；74份原始Drawing中39份转换及独立回读通过，35份因活动SymbolAttachment拒绝，0回读失败，源未改；两份真实图框通过。159项源码/CMake/测试/脚本路径及SHA前后0漂移，最终CLI SHA256为4d695416f8ec78b91711892d168d9e3b326e38ec88fd8164d2534b4e6b5a5c69。见quick/261029-jpr-disa-symbol-purpose-drawing-gsym/261029-jpr-SUMMARY.md；本任务代理未stage/commit/push，保留外部已暂存内容，Genesis行为未验证，AOCI维护因工具入口不可用待办。
- 2026-10-29：按用户“不使用Genesis、只要求文件级无损转换”的范围补齐Netflag：Purpose原值以隐藏原生property及根Target保留，原引脚与显式标签不猜改，排除BOM/上板，仅隐藏合成标签，明确警告原生网络连接未验证。fresh Release/Werror、64/64 CTest、schema、smoke、14DSYM/BUSPCI与扫描通过；310份Netflag定向95份转换及回读通过、215份含显式零长引脚而按几何约束拒绝，0回读失败/运行异常/源改动。截图Ground-GND_6成功，详见quick/261029-jzq-netflag/261029-jzq-SUMMARY.md。保留并发Drawing改动，未stage/commit/push；本会话无AOCI工具或项目.mcp.json，收尾维护待办，未启动正式索引写入。
- 2026-10-29：继续处理661份的本轮结果为6457/7082份新副本转换及独立回读通过、625份明确拒绝，新增36=35份有规范/代数依据的几何副本修复+1份最大图预算修复；原6421份成功基线无回退，回读失败/运行异常0，原件及前阶段副本未改。33份44个严格同点正宽顶丝印线规范化为实心圆盘，2份AC220V精确消去覆盖不变的互逆回走；C++环边索引和独立源边证明提示保留8M预算及全部几何判据。fresh Release/Werror、62/62 CTest、schema、smoke、14 DSYM/BUSPCI和扫描通过；最大图全量回读125.565秒通过、使用65536分段参数。全量兼容及Genesis行为仍partial，AOCI待收尾维护；见quick/261029-cx5-661/261029-cx5-SUMMARY.md。保留上轮31项已暂存内容，不stage/commit/push。
- 2026-10-29：全量保真推进保持partial。只修有依据的41份副本、128处，38份通过；新增静态几何图片及受8M预算约束的大面生成/独立回读，另2份大图通过。7082份副本最终6421通过、661明确拒绝，回读失败/运行异常0，原6381成功基线无回退；原件及成功基线副本字节未变。fresh Release/Werror、61/61 CTest、schema、smoke、14 DSYM/BUSPCI及扫描通过；1份成功大图使用65536分段参数，最大图仍真实8M拒绝。用户确认无Genesis环境，特殊用途/BLOB/一般圆角等证据边界及AOCI待维护状态见quick/261028-pk5-disa/261028-pk5-SUMMARY.md；未提交，不能宣称7082份原件或目标软件全部正常。
- 2026-10-28：依据用户Genesis内嵌数据补齐单圆孔、精确长圆槽孔和直角矩形孔，原生孔型0/1/3及through-pin/slot贯通IR、共同局部角、90°换轴、偏心与独立回读，误差预算0.001mm。fresh Release严格构建、58/58 CTest、stdout schema、smoke、14 DSYM/BUSPCI及两份真实矩形孔DFOO回读通过；本次未复跑video全库，AOCI收尾与外部软件未验收边界见quick/261028-nzm-disa-gftp/261028-nzm-SUMMARY.md；未提交。
- 2026-10-28：五份DISA 2025规范兼容整体仍为partial。本轮修复显式Pin长度/旋转源约束、完整封装线及区域回读、近整周/计算端碰撞误闭合，并修正过时测试。fresh Release串行构建、56/56 CTest、stdout schema、smoke和历史14 DSYM/BUSPCI均通过；video最终956/1058份转换及独立回读通过（84 DSYM、872 DFOO），102份明确拒绝、生成后回读失败0。最新记录见quick/261028-due-disa/261028-due-SUMMARY.md；外部编辑器行为未验收。
- 已落地请求级输入/曲线预算、必要源约束、有损字段阻断、符号椭圆弧/NGON/嵌套曲线及封装轮廓；增补内置字体比例线粗、封装左右对齐、Keepout四规则与顶/底/全层范围、无孔简单边界拓扑检查及独立篡改回读；支持hide、theramlpad/antipad等子集。
- Stroke/Donut/面洞/复合焊盘、FontSubsetting、附件/一般图像变换、用途/模式及部分电气/文本/制造语义仍有本仓库代码缺口；静态等框Polygon2D图片子集和共轴独立offset已输出，非共轴旋转、一般圆角/切角/异形孔及区域规则执行等仍有边界。不能将全部缺口标成外部阻塞，也不能把新增拒绝保护算作该转换功能已完成。
- 本轮补齐Depth、PinColor、FillLineWidth、完整Tolerance/ZeroDomain及封装属性原始键值/显示标记的IR与原生property，含逐对象Target绑定和独立篡改回读；普通文字颜色直接映射字体。符号/封装共用九种对齐、字宽比例、字体名、斜体和支持的字重；前置重复标准属性保留为独立user文字。ID/IDREF及布尔外围空白归一，保留业务字符串；资源预检防长ID×容差/分段内存放大。
- 修复前审计基线为963成功/95拒绝。本轮955份保持成功，HC-49US新增1份成功；7份旧成功因零长度Pin改为规范拒绝，LED_TH-3mm因计算吞掉微隙改为精度拒绝，纠正旧版错误成功。原95份仍有94份未兼容，不把正确拒绝计入通过。新CLI SHA256=6b7c227843f46f3e71ce3aacb514261419c86e01fd7a6b115b0e53d4dd1337c5，构建、报告和产物位于C:/Users/86177/AppData/Local/Temp/disa-repair-20261028-qv9co8ho。1532项保护输入未变；暂存区同期28项变化已留证并保留，未查明写入者，不能宣称暂存区不变。
- 上轮Arc程序的53/53 CTest、schema、smoke及259/1058独立回读结果保留为历史基线；不复用为新程序验证证据。

### 历史记录（对应当时程序与旧成功合同）

- 2026-10-14：复杂文件性能优化完成：单次 XML 解析、规范名视图、符号验证投影复用、焊盘栈及封装根索引、无 AST 语法自检与移动所有权；Windows 文件身份及流宿主保护、实际读取计数、完整写入/关闭检查通过。容量、精度、stdout 2.0 与退出码不变。fresh Release、27/27 CTest、smoke、14 DSYM/BUSPCI、1057 文件及10组目录独立回读通过；最终程序与优化前归档版本的1057份完整字节/诊断/metrics对照、28组边界对照和双轮性能门禁全部通过。
- 2026-10-09：按用户选择删除多部件 DISA.SubPart.* 额外隐藏字段与原点堆叠，只保留四个标准父属性；fresh Release、23/23 CTest、stdout schema、smoke、14 DSYM/BUSPCI 与 A0924 回读通过。A0924 仅减少 12 个额外字段，其余节点完全不变；标准隐藏父属性仍可能被 Genesis 显示，实际切换/重开未验收。
- 生产合同只保留 XML DSYM→GSYM 与 XML DFOO→GFTP；GSYM/GFTP 作为 auto 或显式输入均在写盘前拒绝。
- 当时输出已收敛为原生目标节点，无完整源模型载荷；现行保真门禁以2026-10-27记录为准。多Footprint按源顺序拆分。
- 2026-10-09：符号文本角度改按十分之一度编码；23项CTest、stdout schema、smoke、14 DSYM/BUSPCI 与 A0924 回读通过。以嘉立创截图为显示基准；Genesis 青色隐藏字段显示仍需其源码排查，目标切换/重开未验收。
- 2026-10-08：A/B 子件属性及引脚标签隔离修复完成；23项CTest、stdout schema、smoke、14 DSYM/BUSPCI、video 1057文件及10组目录回归通过。部件属性文本不随父属性编辑联动，Genesis 实际切换/重开未验收。
- 2026-09-21：Windows fresh Release build、22/22 CTest、stdout 2.0、前向 smoke、禁用词与 diff 检查通过。原14 DSYM/BUSPCI、113 DSYM+943 DFOO及10组目录批处理全部成功并独立回读一致；1056份历史关键几何/数量一致，客户源文件和sys.dsym未改动。
- 旧版本记录的211字段、13组枚举、45根声明是识别基线；旧176个CLI用例等数量仅对应旧版本。当前矩阵与独立回读范围见docs/C++项目图解.md第9/10/11节，外部编辑器验收按用户最新指示暂不纳入本轮。

## Public Contract

- Binary: `disa-converter`
- Command: `convert`
- Inputs: XML DSYM、XML DFOO
- Outputs: GSYM、GFTP
- stdout: schemaVersion 2.0 JSON
- Completeness: exit0 表示文件投影成功。GSYM 使用四项标准属性，仅 Netflag 和 Netport 追加隐藏 Purpose（编号 4），每符号一次 GSYM_NETWORK_CONNECTION_UNVERIFIED。GSYM_METADATA_NOT_EXPORTED 汇总省略项。实际接网、跨页连接及 ERC 仍需 Genesis 验收。
- Budgets: 输入默认32MiB，--max-bytes贯通核心/XML；--max-curve-segments默认4096、范围1..1048576；Bezier每次采样8M工作量；总输出256MiB
- Exit codes: 0/1/2/3

### 本次任务（未完成）

| 任务 | 日期 | 状态 | 记录 |
| --- | --- | --- | --- |
| 261103-oie 严格标准基线与有依据能力补齐 | 2026-11-03 | 本地阶段完成：111/111、7154真实XML中6714回读；61严格场景及Genesis仍待完成；AOCI待维护，未提交 | [计划](./quick/261103-oie-disa/261103-oie-PLAN.md)、[摘要](./quick/261103-oie-disa/261103-oie-SUMMARY.md) |
| 261029-cx5 继续处理661份 | 2026-10-29 | 6457/7082副本回读通过、原6421无回退；62/62及其他门禁通过；新增36、剩625；兼容/Genesis仍partial；AOCI待维护；未提交 | [计划](./quick/261029-cx5-661/261029-cx5-PLAN.md)、[摘要](./quick/261029-cx5-661/261029-cx5-SUMMARY.md) |
| 261028-pk5 全量DISA保真推进 | 2026-10-29 | 6421/7082副本回读通过、原6381无回退；61/61及其他门禁通过；全量兼容/Genesis仍partial；AOCI待维护；未提交 | [计划](./quick/261028-pk5-disa/261028-pk5-PLAN.md)、[摘要](./quick/261028-pk5-disa/261028-pk5-SUMMARY.md) |
| 261028-due 源校验、回读修复及全量复验 | 2026-10-28 | 门禁通过；兼容partial，原95仍有94未解；未提交 | [计划](./quick/261028-due-disa/261028-due-PLAN.md)、[摘要](./quick/261028-due-disa/261028-due-SUMMARY.md) |
| 261027-gui 五份规范保真补齐 | 2026-10-27 | partial；优先字段已落地；未提交 | [计划](./quick/261027-gui-disa2025/261027-gui-PLAN.md)、[摘要](./quick/261027-gui-disa2025/261027-gui-SUMMARY.md) |

### Quick Tasks Completed

| # | Description | Date | Commit | Status | Directory |
|---|-------------|------|--------|--------|-----------|
| 261218-oh3 | DFOO 带原生限制的 KEEPOUT 区域映射到全层并告警 | 2026-12-18 | 0bb68bd、b76b717 | 111 项 CTest、原附件、25 份既有禁布封装及 14 DSYM/BUSPCI 通过，Genesis 规则执行待验 | [兼容规则](../docs/实际语料兼容与交付.md#默认兼容规则) |
| 261217-m6p | Netflag、Netport 默认保存隐藏用途并提示核对接网 | 2026-12-17 | 9b38240 | 111 项 CTest、90 份 TinyTapeout、432 份网络符号及 14 DSYM/BUSPCI 通过，Genesis 与 Windows 实机待验 | [导出规则](../docs/pc端使用指南.md) |
| 261208-k3j | 恢复GSYM内部属性清理，保留可见Ground的power_in映射 | 2026-12-08 | 本地交付 | GPU123及A0924_1原生节点一致，BUSPCI逐字节一致，Genesis待验 | [261208-k3j-gsym](./quick/261208-k3j-gsym/) |
| 261202-j16 | 普通元件的可见Ground兼容为power_in并保留源引脚类型 | 2026-12-02 | 本地交付 | GPU123原件与三类篡改验证、14 DSYM/BUSPCI通过；Genesis和AOCI状态见摘要 | [261202-j16-ground-pin-compatibility](./quick/261202-j16-ground-pin-compatibility/) |
| 261103-fux | Reference仅保留首源原生属性并移除静态text | 2026-11-03 | 09b7f49 | 103/103及全部本地门禁通过；A0924严格AST、15产物字节及19源/资产摘要通过；Genesis待验，AOCI见摘要 | [261103-fux-reference-text](./quick/261103-fux-reference-text/) |
| 261103-eo4 | 按DISA源语义保留多部件Reference并明确静态告警 | 2026-11-03 | 9e37c3f | 103/103及全部本地门禁通过；A0924严格AST、15产物字节及18源摘要通过；Genesis待验，AOCI见摘要 | [261103-eo4-disa-reference](./quick/261103-eo4-disa-reference/) |
| 261102-sgd | 恢复历史电位器圆角并复验SIP9 | 2026-11-03 | 外部4d4c08e；本任务未提交 | 103/103及全部本地门禁通过；电位器误差0.000771mm，SIP9字节不变，18源摘要不变；Genesis/AOCI待验 | [261102-sgd-sip9](./quick/261102-sgd-sip9/) |
| 261102-r9v | 修复Symbol多part字段重复与空Reference，字号保持 | 2026-11-02 | f5b0291 | 102/102及全部本地门禁通过；A0924严格AST、17源摘要通过；Genesis未验、AOCI待维护 | [261102-r9v-symbol-part-reference](./quick/261102-r9v-symbol-part-reference/) |
| 261102-nup | Pin关键字段校验、附件诊断与video全样本验收 | 2026-11-02 | 未提交 | 101/101；1060 XML中1040回读通过、20原有拒绝、零回退；459原生参考通过；Genesis待验、AOCI待维护 | [261102-nup-disa-video](./quick/261102-nup-disa-video/) |
| 261102-fiy | 修复封装属性键名单独显示 | 2026-11-02 | 未提交 | fresh Release/Werror、95/95及本地门禁通过；5真实源成功，29份输出不变，源未改；Genesis/Windows未验、AOCI待维护 | [261102-fiy-dfoo](./quick/261102-fiy-dfoo/) |
| 261102-exm | 修复历史矩形焊盘整体偏移 | 2026-11-02 | cbe2cac | fresh Release/Werror、94/94及全部本地门禁通过；50焊盘位置误差0，源未改；Genesis未验、AOCI待维护 | [261102-exm-legacy-pad-placement](./quick/261102-exm-legacy-pad-placement/) |
| 261030-qgh | 核心、CLI及测试迁移至标准C++17 | 2026-10-30 | fea019e | fresh Release/Werror、87/87及全部本地门禁通过；132样本零差异，源未改；Windows/Linux原生未验、AOCI待维护 | [261030-qgh-cli-c-17](./quick/261030-qgh-cli-c-17/) |
| 261030-pun | 清理全部GSYM内部语义属性 | 2026-10-30 | 9e5ec9b | fresh Release/Werror、86/86及全部门禁通过；A0924删除432属性、原生AST相同；GFTP字节不变；Genesis未验，AOCI见摘要 | [261030-pun-gsym](./quick/261030-pun-gsym/) |
| 261030-jg6 | 引脚名局部上划线兼容 | 2026-10-30 | f687c73 | fresh Release、77/77 CTest及全部门禁通过；31成功/1拒绝/10篡改检出；A0924_1源未改；Genesis未验、AOCI待办 | [261030-jg6-pin-name-overline](./quick/261030-jg6-pin-name-overline/) |
| 261030-itu | Phantom双点划线文件级支持 | 2026-10-30 | 7eb8af6 | fresh Release、75/75 CTest及全部门禁通过；35成功/5拒绝/38篡改检出；Genesis未验、AOCI待办 | [261030-itu-phantom-line-style](./quick/261030-itu-phantom-line-style/) |
| 261029-nyh | 高、中优先级实际语料兼容修复 | 2026-10-29 | 外部3c9bee7；本任务未提交 | 独立快照70/70及全部门禁通过；7036/7085生成及回读，新增29、零回退；10非附件阻塞及39缺附件；尾部35中断重跑通过；Genesis未验、AOCI待办 | [261029-nyh-disa](./quick/261029-nyh-disa/) |
| 261029-mh5 | 实际DISA默认兼容及逐源交付 | 2026-10-29 | 外部d33340e及收尾改动 | 7007/7085生成及回读；78明确阻塞，零回退；70/70及其它门禁通过；Genesis未验、AOCI待办 | [261029-mh5-disa](./quick/261029-mh5-disa/) |
| 261029-jpr | Drawing静态绘图保真导出 | 2026-10-29 | 未提交 | 合并状态fresh Release/Werror、64/64 CTest、schema、smoke、14 DSYM/BUSPCI及扫描通过；Drawing39/74转换及回读通过、35活动附件拒绝、0回读失败；159项源码无漂移；Genesis未验、AOCI待办 | [261029-jpr-disa-symbol-purpose-drawing-gsym](./quick/261029-jpr-disa-symbol-purpose-drawing-gsym/) |
| 261028-nzm | DISA→GFTP圆孔、长圆槽孔及矩形孔几何 | 2026-10-28 | 未提交 | fresh Release、58/58 CTest、schema、smoke、14 DSYM/BUSPCI及两份真实矩形孔DFOO回读通过；AOCI独立记录见摘要 | [261028-nzm-disa-gftp](./quick/261028-nzm-disa-gftp/) |
| 261028-mxg | DISA 扩展逐项诊断及 stdout 2.0 兼容 | 2026-10-28 | 未提交 | fresh Release、57/57 CTest、schema、smoke、14 DSYM/BUSPCI通过；AOCI历史Observed待审阻塞，未写索引 | [261028-mxg-disa-stdout-2-0](./quick/261028-mxg-disa-stdout-2-0/) |
| 261028-cdy | 真矩形孔/Purpose取证及剩余精度根因修复 | 2026-10-28 | 未提交 | 963/1058生成；新增14、原949无回退；孔形/Purpose仍阻断；未测试/回读 | [261028-cdy-rectangular-drill-purpose-precision-cli](./quick/261028-cdy-rectangular-drill-purpose-precision-cli/) |
| 261027-rh0 | 多层/顶底阻焊Fill及六位坐标统一量化 | 2026-10-27 | 未提交 | 949/1058生成；新增26、原923无回退；未运行测试/回读 | [261027-rh0-fill-precision-cli](./quick/261027-rh0-fill-precision-cli/) |
| 261027-quj | 三类Fill及共轴独立偏移，全库批量生成 | 2026-10-27 | 未提交 | 923/1058生成；未运行测试/回读；兼容仍partial | [261027-quj-fill-cli](./quick/261027-quj-fill-cli/) |
| 261027-qlg | 精简 AOCI 执行策略，业务优先并集中维护 | 2026-10-27 | 未提交 | 规则五场景与diff检查通过；AOCI结果见摘要 | [261027-qlg-disa-aoci](./quick/261027-qlg-disa-aoci/) |
| 261027-oka | 历史有向Arc兼容与1058份全库回归 | 2026-10-27 | 未提交 | Arc本轮Verified；整体兼容partial | [261027-oka-arc-1058](./quick/261027-oka-arc-1058/) |
| 260828-nli | 收缩为 DISA 到 GSYM/GFTP 单向转换器 | 2026-08-28 | b930b4d |  | [260828-nli-disa-gsym-gftp](./quick/260828-nli-disa-gsym-gftp/) |
| 260831-d79 | 重构 XML DISA 完整对象树并下线 JSON 输入 | 2026-08-31 | e68f0c1 |  | [260831-d79-xml-disa-json](./quick/260831-d79-xml-disa-json/) |
| 260831-fls | 任意安全 XML AST 内嵌 GSYM/GFTP，支持 partial/strict 与受信恢复 | 2026-08-31 | 439f8b8 |  | [260831-fls-xml-ast-gsym-gftp-partial-strict](./quick/260831-fls-xml-ast-gsym-gftp-partial-strict/) |
| 260901-etn | 收敛为 XML DSYM→GSYM、XML DFOO→GFTP 单向转换 | 2026-09-01 | b80232c | Verified | [260901-etn-xml-dsym-gsym-dfoo-gftp](./quick/260901-etn-xml-dsym-gsym-dfoo-gftp/) |
| 260901-j4h | 将指定目录中的 4 个 XML DSYM 严格合并为单个 GSYM | 2026-09-01 | — | Verified | [260901-j4h-4-xml-dsym-gsym](./quick/260901-j4h-4-xml-dsym-gsym/) |
| 260901-k78 | 删除完整性双模式并升级 stdout 2.0 | 2026-09-01 | 8443a65 | Verified | [260901-k78-cli-require-native-stdout-nativecomplete](./quick/260901-k78-cli-require-native-stdout-nativecomplete/) |
| 260901-lse | 根据当前 disa-converter CLI 行为更新 PC 端使用指南 | 2026-09-02 | 0bebb02 |  | [260901-lse-disa-converter-cli-docs-pc-md](./quick/260901-lse-disa-converter-cli-docs-pc-md/) |
| 260915-eo2 | 交付 4 页精简 Word 设计说明，含架构和两张转换流程图 | 2026-09-15 | 本地交付 | 文档已验收；样本脚本状态断言不符，转换补验通过 | [260915-eo2-disa-converter-word-4-5](./quick/260915-eo2-disa-converter-word-4-5/) |
| 260915-ffl | 内部 C++ 团队源码图解：六图、真实调用实验与阅读路线 | 2026-09-15 | 13ff8c6 | 图示与示例已验收；19 项测试和样本补验通过，历史状态断言仍不符 | [260915-ffl-c](./quick/260915-ffl-c/) |
| 260915-nms | 兼容 DSYM 非圆形椭圆，误差不超过 0.001 mm | 2026-09-15 | b1e163b | 20 项 CTest、TT、14 DSYM/BUSPCI 补验通过；目标端显示待验 | [260915-nms-dsym-ellipse-compat](./quick/260915-nms-dsym-ellipse-compat/) |
| 260921-fgv | DISA 2025 标准覆盖、共用几何与明确语义阻断 | 2026-09-21 | e617f29 | 21项CTest、smoke通过；历史14+BUSPCI拒绝且不写盘；目标导入待验 | [260921-fgv-disa-2025](./quick/260921-fgv-disa-2025/) |
| 260921-l6k | DISA 完整对象图、兼容视图及独立回读验收 | 2026-09-21 | fa2a082 | Verified：22项CTest、211/13/45覆盖、14+BUSPCI、1056文件与10组目录完整回读 | [260921-l6k-disa-s-expression](./quick/260921-l6k-disa-s-expression/) |
| 261008-ofx | A/B 子件属性隔离与引脚标签重影修复 | 2026-10-08 | 8e36d7d | 23项CTest、smoke、14+BUSPCI、1057文件通过；Genesis待验 | [261008-ofx-subpart-isolation](./quick/261008-ofx-subpart-isolation/) |
| 261009-fzl | 修正符号文本角度单位并定位剩余重叠 | 2026-10-09 | c75a6b4 | 23项CTest、smoke、14+BUSPCI、A0924通过；Genesis隐藏字段显示待查 | [261009-fzl-symbol-text-angle](./quick/261009-fzl-symbol-text-angle/) |
| 261009-icr | 删除多部件额外隐藏字段与原点堆叠 | 2026-10-09 | 4ba4583 | 23项CTest、smoke、14+BUSPCI、A0924通过；目标显示待验 | [261009-icr-disa-subpart](./quick/261009-icr-disa-subpart/) |
| 261012-kzy | 接入 AOCI MCP 并建立项目索引 | 2026-10-12 | 本地交付 | 161条索引已对齐；fresh静态构建、23项CTest、前向smoke及14 DSYM/BUSPCI通过 | [261012-kzy-disa-converter-aoci-mcp](./quick/261012-kzy-disa-converter-aoci-mcp/) |
| 261014-dqw | 优化复杂文件转换效率并加固 IO 源保护 | 2026-10-14 | dda5518 / 9e3cb85 / 34ab0ef / 4eff634 / 849b97f | Verified：27项CTest、1057文件字节对照、28组边界和双轮性能门禁通过；目标编辑器/其它系统待验 | [261014-dqw-disa](./quick/261014-dqw-disa/) |

### Blockers/Concerns

- 2026-10-14历史性能报告：`C:/Users/86177/AppData/Local/Temp/disa-perf-20261014-abc5f406/perf-final/report.json`，CLI SHA256 `221dcbb7bd5823ad67b77ad466b01bc94a200f97f9c7c822668de88f8e03c351`。4000独立栈、300椭圆的耗时/内存结论仅针对该程序及旧合同，不证明2026-10-27版本。Windows符号链接当时因权限1314跳过。
- 历史语料验收记录：`C:/Users/86177/AppData/Local/Temp/disa-video-verified-8jc4h_kn/validation-report.json`，CLI SHA256 `6c495e5530c4836270407e76ebb4cbc11d1817a278fa456de1b2ae129a9d9107`；非本轮结果。

- 输出没有完整源XML载荷；GSYM/GFTP均保存已承载的源信息，外部编辑后需重建Target绑定。旧省略产物须从源XML重转。原生样例仅提供对应结构证据，Genesis界面、编辑和制造行为仍需实际验收。
- 本轮必须原样执行14份DSYM/BUSPCI及扩展语料；规范保真门禁可能拒绝旧版有损成功样本，需保留精确诊断和源哈希，不能清洗源文件或沿用旧版全部成功声明。
- Windows、UOS、银河麒麟不能用 macOS 开发证据代替真实目标机验证。
- 历史规划资料只用于追溯，不得重新进入活动构建或发布路径。

## Session Continuity

Drawing验证补充：2026-10-29已完成用户确认的静态导出范围，39份原始Drawing及两份真实图框回读通过，35份活动附件仍拒绝；合并Netflag后的64项CTest和其它规定门禁通过，159项冻结源码0漂移。详情见quick/261029-jpr-disa-symbol-purpose-drawing-gsym/261029-jpr-SUMMARY.md。保留Netflag记录及外部已暂存内容，本任务代理未stage/commit/push；原生模板与AOCI对齐未验证。

Last activity: 2026-11-03 - 261103-oie本地阶段完成，源码/测试及真实语料证据见quick/261103-oie-disa/261103-oie-SUMMARY.md；完整标准门禁仍未通过，后续从严格报告的61项及Genesis取证继续，不重做已通过的本地验收。
