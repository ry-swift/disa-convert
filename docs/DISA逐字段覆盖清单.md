# DISA 2025 逐字段覆盖清单

由 `scripts/audit-disa-standard-coverage.py` 生成。211行与三份正式XSD交叉核对，2026-12-18更新封装禁布区的 KEEPOUT 层兼容规则。

本表记录实现子集与未完成项，不是211条全部成功声明。XSD缺省minOccurs=1不机械应用为历史输入门禁；严格样本另按完整XSD验证。正文/组合约束见[标准覆盖说明](DISA标准覆盖与缺口.md)，分层完成门槛见[符合性验收](DISA符合性验收.md)。

| 标准部分 | 对象.字段 | 类型/枚举 | XSD最小..最大 / default | 状态 | 条件、组合与缺口 | 现有验证入口 |
| --- | --- | --- | --- | --- | --- | --- |
| 11/22/23 | `Arc2D.CenterPoint` | Position2D | 1..1 / 未声明 | 原生支持/有界近似 | 单弧原生、组合采样；保留方向、闭合及精度门禁 | `test-fidelity-readback.py` |
| 11/22/23 | `Arc2D.EndAngle` | xs:double | 1..1 / 未声明 | 原生支持/有界近似 | 单弧原生、组合采样；保留方向、闭合及精度门禁 | `test-fidelity-readback.py` |
| 11/22/23 | `Arc2D.ID` | xs:ID | 1..1 / 未声明 | 原生支持/有界近似 | 单弧原生、组合采样；保留方向、闭合及精度门禁 | `test-fidelity-readback.py` |
| 11/22/23 | `Arc2D.Radius` | xs:double | 1..1 / 未声明 | 原生支持/有界近似 | 单弧原生、组合采样；保留方向、闭合及精度门禁 | `test-fidelity-readback.py` |
| 11/22/23 | `Arc2D.StartAngle` | xs:double | 1..1 / 未声明 | 原生支持/有界近似 | 单弧原生、组合采样；保留方向、闭合及精度门禁 | `test-fidelity-readback.py` |
| 11/22/23 | `BezierCurve2D.ControlPoint` | Position2D | 2..unbounded / 未声明 | 原生支持/有界近似 | 四点原生，其余在工作及段数预算内采样 | `test-graphic-readback.py` |
| 11/22/23 | `BezierCurve2D.ID` | xs:ID | 1..1 / 未声明 | 原生支持/有界近似 | 四点原生，其余在工作及段数预算内采样 | `test-graphic-readback.py` |
| 11/22/23 | `Circle2D.CenterPoint` | Position2D | 1..1 / 未声明 | 原生支持 | 圆心与半径；目标精度不足明确拒绝 | `test-fidelity-readback.py` |
| 11/22/23 | `Circle2D.ID` | xs:ID | 1..1 / 未声明 | 原生支持 | 圆心与半径；目标精度不足明确拒绝 | `test-fidelity-readback.py` |
| 11/22/23 | `Circle2D.Radius` | xs:double | 1..1 / 未声明 | 原生支持 | 圆心与半径；目标精度不足明确拒绝 | `test-fidelity-readback.py` |
| 11/22/23 | `Curve2D.ID` | xs:ID | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 11/22/23 | `Direction2D.X` | xs:double | 1..1 / 未声明 | 原生支持 | 二维坐标/方向；有限数值与目标精度验证 | `test-fidelity-readback.py` |
| 11/22/23 | `Direction2D.Y` | xs:double | 1..1 / 未声明 | 原生支持 | 二维坐标/方向；有限数值与目标精度验证 | `test-fidelity-readback.py` |
| 11/22/23 | `Donut.CenterPoint` | Position2D | 1..1 / 未声明 | 未完成 | 区域和内嵌字形保留真实内洞；焊盘/负片等角色仍缺口 | `test-embedded-fonts.py` |
| 11/22/23 | `Donut.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 区域和内嵌字形保留真实内洞；焊盘/负片等角色仍缺口 | `test-embedded-fonts.py` |
| 11/22/23 | `Donut.InnerRadius` | xs:double | 1..1 / 未声明 | 未完成 | 区域和内嵌字形保留真实内洞；焊盘/负片等角色仍缺口 | `test-embedded-fonts.py` |
| 11/22/23 | `Donut.OuterRadius` | xs:double | 1..1 / 未声明 | 未完成 | 区域和内嵌字形保留真实内洞；焊盘/负片等角色仍缺口 | `test-embedded-fonts.py` |
| 23 | `Drill.DrillArray` | Position2D | 1..unbounded / 未声明 | 未完成 | 正文表16限定Circle2D/Rectangle；单圆孔、长圆槽、直角矩形孔已支持，多孔及一般倒角孔仍阻断 | `test-fidelity-readback.py / test-standard-blockers.py` |
| 23 | `Drill.DrillFigure` | DrillFigure | 0..1 / 未声明 | 未完成 | 正文表16限定Circle2D/Rectangle；单圆孔、长圆槽、直角矩形孔已支持，多孔及一般倒角孔仍阻断 | `test-fidelity-readback.py / test-standard-blockers.py` |
| 23 | `Drill.HoleShape` | xs:IDREF | 1..1 / 未声明 | 未完成 | 正文表16限定Circle2D/Rectangle；单圆孔、长圆槽、直角矩形孔已支持，多孔及一般倒角孔仍阻断 | `test-fidelity-readback.py / test-standard-blockers.py` |
| 23 | `Drill.HoleTolerance` | Vector2Dd | 0..1 / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 23 | `Drill.Plated` | xs:boolean | 1..1 / 未声明 | 未完成 | 正文表16限定Circle2D/Rectangle；单圆孔、长圆槽、直角矩形孔已支持，多孔及一般倒角孔仍阻断 | `test-fidelity-readback.py / test-standard-blockers.py` |
| 23 | `DrillFigure.Characters` | xs:string | 1..1 / 未声明 | 属性保留 | 12枚举、字符、宽高按孔栈归属保留；不作为孔的制造几何 | `test-standard-enums.py` |
| 23 | `DrillFigure.DrillFigureType` | Diamond, HexagonY, Triangle, None, Square, EllipseX, Octagon, Circle, EllipseY, Rectangle, HexagonX, Cross | 1..1 / 未声明 | 属性保留 | 12枚举、字符、宽高按孔栈归属保留；不作为孔的制造几何 | `test-standard-enums.py` |
| 23 | `DrillFigure.Height` | xs:double | 1..1 / 未声明 | 属性保留 | 12枚举、字符、宽高按孔栈归属保留；不作为孔的制造几何 | `test-standard-enums.py` |
| 23 | `DrillFigure.Width` | xs:double | 1..1 / 未声明 | 属性保留 | 12枚举、字符、宽高按孔栈归属保留；不作为孔的制造几何 | `test-standard-enums.py` |
| 11/22/23 | `Ellipse2D.AxisX` | Direction2D | 1..1 / 未声明 | 原生支持/有界近似 | 等轴圆；一般椭圆保留AxisX并有界采样 | `test-graphic-readback.py` |
| 11/22/23 | `Ellipse2D.CenterPoint` | Position2D | 1..1 / 未声明 | 原生支持/有界近似 | 等轴圆；一般椭圆保留AxisX并有界采样 | `test-graphic-readback.py` |
| 11/22/23 | `Ellipse2D.ID` | xs:ID | 1..1 / 未声明 | 原生支持/有界近似 | 等轴圆；一般椭圆保留AxisX并有界采样 | `test-graphic-readback.py` |
| 11/22/23 | `Ellipse2D.RadiusX` | xs:double | 1..1 / 未声明 | 原生支持/有界近似 | 等轴圆；一般椭圆保留AxisX并有界采样 | `test-graphic-readback.py` |
| 11/22/23 | `Ellipse2D.RadiusY` | xs:double | 1..1 / 未声明 | 原生支持/有界近似 | 等轴圆；一般椭圆保留AxisX并有界采样 | `test-graphic-readback.py` |
| 11/22/23 | `EllipticArc2D.AxisX` | Direction2D | 1..1 / 未声明 | 有界近似 | 有向椭圆弧、整周与连续性验证 | `test-graphic-readback.py` |
| 11/22/23 | `EllipticArc2D.CenterPoint` | Position2D | 1..1 / 未声明 | 有界近似 | 有向椭圆弧、整周与连续性验证 | `test-graphic-readback.py` |
| 11/22/23 | `EllipticArc2D.EndAngle` | xs:double | 1..1 / 未声明 | 有界近似 | 有向椭圆弧、整周与连续性验证 | `test-graphic-readback.py` |
| 11/22/23 | `EllipticArc2D.ID` | xs:ID | 1..1 / 未声明 | 有界近似 | 有向椭圆弧、整周与连续性验证 | `test-graphic-readback.py` |
| 11/22/23 | `EllipticArc2D.RadiusX` | xs:double | 1..1 / 未声明 | 有界近似 | 有向椭圆弧、整周与连续性验证 | `test-graphic-readback.py` |
| 11/22/23 | `EllipticArc2D.RadiusY` | xs:double | 1..1 / 未声明 | 有界近似 | 有向椭圆弧、整周与连续性验证 | `test-graphic-readback.py` |
| 11/22/23 | `EllipticArc2D.StartAngle` | xs:double | 1..1 / 未声明 | 有界近似 | 有向椭圆弧、整周与连续性验证 | `test-graphic-readback.py` |
| 11/22/23 | `EntRoot.ID` | xs:ID | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 11/22/23 | `Face2D.ID` | xs:ID | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 11/22/23 | `FontDefinition.Align` | CenterRight, TopLeft, TopCenter, BottomLeft, TopRight, BottomCenter, BottomRight, CenterLeft, Center | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.CharSpace` | xs:double | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.FontFamily` | xs:string | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.Italic` | xs:boolean | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.LineSpace` | xs:double | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.Overline` | xs:boolean | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.Strikenout` | xs:boolean | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.Underline` | xs:boolean | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.Weight` | xs:float | 1..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontDefinition.Width` | xs:float | 0..1 / 未声明 | 未完成 | 普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收 | `test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py` |
| 11/22/23 | `FontSubsetting.FontDefinition` | xs:IDREF | 1..1 / 未声明 | 未完成 | 按Text+FontDefinition匹配，属性值须一致；实际字形含一般Curve2D笔画并独立回读；GFTP保留源参数及Target，GSYM省略元数据并告警；其它填充层仍有缺口 | `test-embedded-fonts.py / test-general-stroke.py / test-attribute-glyphs.py` |
| 11/22/23 | `FontSubsetting.FontShape` | xs:IDREF | 1..unbounded / 未声明 | 未完成 | 按Text+FontDefinition匹配，属性值须一致；实际字形含一般Curve2D笔画并独立回读；GFTP保留源参数及Target，GSYM省略元数据并告警；其它填充层仍有缺口 | `test-embedded-fonts.py / test-general-stroke.py / test-attribute-glyphs.py` |
| 11/22/23 | `FontSubsetting.Height` | xs:double | 1..1 / 未声明 | 未完成 | 按Text+FontDefinition匹配，属性值须一致；实际字形含一般Curve2D笔画并独立回读；GFTP保留源参数及Target，GSYM省略元数据并告警；其它填充层仍有缺口 | `test-embedded-fonts.py / test-general-stroke.py / test-attribute-glyphs.py` |
| 11/22/23 | `FontSubsetting.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 按Text+FontDefinition匹配，属性值须一致；实际字形含一般Curve2D笔画并独立回读；GFTP保留源参数及Target，GSYM省略元数据并告警；其它填充层仍有缺口 | `test-embedded-fonts.py / test-general-stroke.py / test-attribute-glyphs.py` |
| 11/22/23 | `FontSubsetting.Text` | xs:string | 1..1 / 未声明 | 未完成 | 按Text+FontDefinition匹配，属性值须一致；实际字形含一般Curve2D笔画并独立回读；GFTP保留源参数及Target，GSYM省略元数据并告警；其它填充层仍有缺口 | `test-embedded-fonts.py / test-general-stroke.py / test-attribute-glyphs.py` |
| 11/22/23 | `FontSubsetting.Width` | xs:double | 1..1 / 未声明 | 未完成 | 按Text+FontDefinition匹配，属性值须一致；实际字形含一般Curve2D笔画并独立回读；GFTP保留源参数及Target，GSYM省略元数据并告警；其它填充层仍有缺口 | `test-embedded-fonts.py / test-general-stroke.py / test-attribute-glyphs.py` |
| 23 | `Footprint.ID` | xs:ID | 1..1 / 未声明 | 原生支持/属性保留 | 多封装根及顺序、名称、引用；Mechanical原用途property保留 | `test-standard-structure.py` |
| 23 | `Footprint.Name` | xs:string | 1..1 / 未声明 | 原生支持/属性保留 | 多封装根及顺序、名称、引用；Mechanical原用途property保留 | `test-standard-structure.py` |
| 23 | `Footprint.Pad` | xs:IDREF | 0..unbounded / 未声明 | 原生支持/属性保留 | 多封装根及顺序、名称、引用；Mechanical原用途property保留 | `test-standard-structure.py` |
| 23 | `Footprint.Purpose` | Component, Mechanical | 1..1 / 未声明 | 属性保留 | Component/Mechanical均保留文件语义，未验收编辑器用途行为 | `test-standard-enums.py` |
| 23 | `Footprint.Shapes` | xs:IDREF | 0..unbounded / 未声明 | 原生支持/属性保留 | 多封装根及顺序、名称、引用；Mechanical原用途property保留 | `test-standard-structure.py` |
| 23 | `Footprint.Tolerance` | ZeroDomain | 0..unbounded / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 23 | `FootprintAttribute.Depth` | xs:double | 1..1 / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 23 | `FootprintAttribute.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 键值与显隐保留；键单独显示按非空源文字输出user或内嵌字形，标准值隐藏；键值同时显示仍阻断 | `test-footprint-key-visible.py / test-attribute-glyphs.py` |
| 23 | `FootprintAttribute.Key` | xs:string | 1..1 / 未声明 | 未完成 | 键值与显隐保留；键单独显示按非空源文字输出user或内嵌字形，标准值隐藏；键值同时显示仍阻断 | `test-footprint-key-visible.py / test-attribute-glyphs.py` |
| 23 | `FootprintAttribute.KeyVisible` | xs:boolean | 1..1 / 未声明 | 未完成 | false保持；true仅支持ValueVisible=false且关联Text2D非空，保留显示别名和布局；其它组合阻断 | `test-footprint-key-visible.py / test-standard-blockers.py` |
| 23 | `FootprintAttribute.Layer` | xs:string | 1..1 / 未声明 | 未完成 | 键值与显隐保留；键单独显示按非空源文字输出user或内嵌字形，标准值隐藏；键值同时显示仍阻断 | `test-footprint-key-visible.py / test-attribute-glyphs.py` |
| 23 | `FootprintAttribute.Text` | xs:IDREF | 1..1 / 未声明 | 未完成 | 键值与显隐保留；键单独显示按非空源文字输出user或内嵌字形，标准值隐藏；键值同时显示仍阻断 | `test-footprint-key-visible.py / test-attribute-glyphs.py` |
| 23 | `FootprintAttribute.Value` | xs:string | 1..1 / 未声明 | 未完成 | 键值与显隐保留；键单独显示按非空源文字输出user或内嵌字形，标准值隐藏；键值同时显示仍阻断 | `test-footprint-key-visible.py / test-attribute-glyphs.py` |
| 23 | `FootprintAttribute.ValueVisible` | xs:boolean | 1..1 / 未声明 | 未完成 | 键值与显隐保留；键单独显示按非空源文字输出user或内嵌字形，标准值隐藏；键值同时显示仍阻断 | `test-footprint-key-visible.py / test-attribute-glyphs.py` |
| 23 | `FootprintBase.Depth` | xs:double | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 23 | `FootprintBase.ID` | xs:ID | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 23 | `FootprintBase.Layer` | xs:string | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 23 | `FootprintImage.Board` | xs:IDREF | 1..1 / 未声明 | 未完成 | 等框静态多Source并集及Polygon/Donut/已支持Stroke；Mirror/KeepRatio/一般Board变换仍缺证据 | `test-image-union.py / test-fidelity-readback.py` |
| 23 | `FootprintImage.Depth` | xs:double | 1..1 / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 23 | `FootprintImage.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 等框静态多Source并集及Polygon/Donut/已支持Stroke；Mirror/KeepRatio/一般Board变换仍缺证据 | `test-image-union.py / test-fidelity-readback.py` |
| 23 | `FootprintImage.KeepRatio` | xs:boolean | 1..1 / 未声明 | 未完成 | 等框静态多Source并集及Polygon/Donut/已支持Stroke；Mirror/KeepRatio/一般Board变换仍缺证据 | `test-image-union.py / test-fidelity-readback.py` |
| 23 | `FootprintImage.Layer` | xs:string | 1..1 / 未声明 | 未完成 | 等框静态多Source并集及Polygon/Donut/已支持Stroke；Mirror/KeepRatio/一般Board变换仍缺证据 | `test-image-union.py / test-fidelity-readback.py` |
| 23 | `FootprintImage.Mirror` | xs:boolean | 1..1 / 未声明 | 未完成 | 等框静态多Source并集及Polygon/Donut/已支持Stroke；Mirror/KeepRatio/一般Board变换仍缺证据 | `test-image-union.py / test-fidelity-readback.py` |
| 23 | `FootprintImage.Source` | xs:IDREF | 1..unbounded / 未声明 | 未完成 | 等框静态多Source并集及Polygon/Donut/已支持Stroke；Mirror/KeepRatio/一般Board变换仍缺证据 | `test-image-union.py / test-fidelity-readback.py` |
| 23 | `FootprintLine.Depth` | xs:double | 1..1 / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 23 | `FootprintLine.ID` | xs:ID | 1..1 / 未声明 | 原生支持/有界近似 | 原生或采样曲线，保留层、线宽及闭合身份 | `test-fidelity-readback.py` |
| 23 | `FootprintLine.Layer` | xs:string | 1..1 / 未声明 | 原生支持/有界近似 | 原生或采样曲线，保留层、线宽及闭合身份 | `test-fidelity-readback.py` |
| 23 | `FootprintLine.LineWidth` | xs:double | 1..1 / 未声明 | 原生支持/有界近似 | 原生或采样曲线，保留层、线宽及闭合身份 | `test-fidelity-readback.py` |
| 23 | `FootprintLine.Shape` | xs:IDREF | 1..1 / 未声明 | 原生支持/有界近似 | 原生或采样曲线，保留层、线宽及闭合身份 | `test-fidelity-readback.py` |
| 23 | `FootprintRegion.Depth` | xs:double | 1..1 / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 23 | `FootprintRegion.ID` | xs:ID | 1..1 / 未声明 | 未完成 | Fill十一层与面洞，Keepout顶/底/全层，KEEPOUT有原生禁止项时兼容全层并告警，Keepin及附加规则存属性，未映射的Fill/Keepout层阻断 | `test-standard-enums.py / test-fidelity-readback.py` |
| 23 | `FootprintRegion.Layer` | xs:string | 1..1 / 未声明 | 未完成 | Fill十一层与面洞，Keepout顶/底/全层，KEEPOUT有原生禁止项时兼容全层并告警，Keepin及附加规则存属性，未映射的Fill/Keepout层阻断 | `test-standard-enums.py / test-fidelity-readback.py` |
| 23 | `FootprintRegion.ProhibitedOption` | Region, Route, Image, Via, Outline, Pour, Pad, Text | 0..unbounded / 未声明 | 未完成 | Fill十一层与面洞，Keepout顶/底/全层，KEEPOUT有原生禁止项时兼容全层并告警，Keepin及附加规则存属性，未映射的Fill/Keepout层阻断 | `test-standard-enums.py / test-fidelity-readback.py` |
| 23 | `FootprintRegion.RegionType` | Fill, Keepout, Keepin | 1..1 / 未声明 | 未完成 | Fill十一层与面洞，Keepout顶/底/全层，KEEPOUT有原生禁止项时兼容全层并告警，Keepin及附加规则存属性，未映射的Fill/Keepout层阻断 | `test-standard-enums.py / test-fidelity-readback.py` |
| 23 | `FootprintRegion.Shape` | xs:IDREF | 1..1 / 未声明 | 未完成 | Fill十一层与面洞，Keepout顶/底/全层，KEEPOUT有原生禁止项时兼容全层并告警，Keepin及附加规则存属性，未映射的Fill/Keepout层阻断 | `test-standard-enums.py / test-fidelity-readback.py` |
| 23 | `FootprintText.Depth` | xs:double | 1..1 / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 23 | `FootprintText.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 原生文字或已有Fill层的内嵌字形；高级系统排版及其它字形填充层仍缺口 | `test-embedded-fonts.py` |
| 23 | `FootprintText.Layer` | xs:string | 1..1 / 未声明 | 未完成 | 原生文字或已有Fill层的内嵌字形；高级系统排版及其它字形填充层仍缺口 | `test-embedded-fonts.py` |
| 23 | `FootprintText.Text` | xs:IDREF | 1..1 / 未声明 | 未完成 | 原生文字或已有Fill层的内嵌字形；高级系统排版及其它字形填充层仍缺口 | `test-embedded-fonts.py` |
| 23 | `LayerPadShape.AntiPad` | xs:IDREF | 0..1 / 未声明 | 未完成 | 同源层互补三角色合并，同角色异引用拒绝；热焊多片及纯负片层告警兼容；其它制造层/复杂Anti仍缺口，目标导入未验 | `test-layer-role-merge.py / test-thermal-pad-readback.py` |
| 23 | `LayerPadShape.Layer` | xs:string | 1..1 / 未声明 | 未完成 | 同源层互补三角色合并，同角色异引用拒绝；热焊多片及纯负片层告警兼容；其它制造层/复杂Anti仍缺口，目标导入未验 | `test-layer-role-merge.py / test-thermal-pad-readback.py` |
| 23 | `LayerPadShape.RegularPad` | xs:IDREF | 0..1 / 未声明 | 未完成 | 同源层互补三角色合并，同角色异引用拒绝；热焊多片及纯负片层告警兼容；其它制造层/复杂Anti仍缺口，目标导入未验 | `test-layer-role-merge.py / test-thermal-pad-readback.py` |
| 23 | `LayerPadShape.ThermalPad` | xs:IDREF | 0..1 / 未声明 | 未完成 | 同源层互补三角色合并，同角色异引用拒绝；热焊多片及纯负片层告警兼容；其它制造层/复杂Anti仍缺口，目标导入未验 | `test-layer-role-merge.py / test-thermal-pad-readback.py` |
| 11/22/23 | `LineSegment2D.EndPoint` | Position2D | 1..1 / 未声明 | 未完成 | 非零线段原生；正宽点笔画为圆盘，零宽点仍缺表达 | `test-fidelity-readback.py` |
| 11/22/23 | `LineSegment2D.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 非零线段原生；正宽点笔画为圆盘，零宽点仍缺表达 | `test-fidelity-readback.py` |
| 11/22/23 | `LineSegment2D.StartPoint` | Position2D | 1..1 / 未声明 | 未完成 | 非零线段原生；正宽点笔画为圆盘，零宽点仍缺表达 | `test-fidelity-readback.py` |
| 11/22/23 | `Loop2D.ID` | xs:ID | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 11/22/23 | `NGON.CenterPoint` | Position2D | 1..1 / 未声明 | 原生支持 | 中心、3..100整数边数、内外接、旋转闭合轮廓 | `test-graphic-readback.py` |
| 11/22/23 | `NGON.ID` | xs:ID | 1..1 / 未声明 | 原生支持 | 中心、3..100整数边数、内外接、旋转闭合轮廓 | `test-graphic-readback.py` |
| 11/22/23 | `NGON.IsCircumscribed` | xs:boolean | 1..1 / 未声明 | 原生支持 | 中心、3..100整数边数、内外接、旋转闭合轮廓 | `test-graphic-readback.py` |
| 11/22/23 | `NGON.Radius` | xs:double | 1..1 / 未声明 | 原生支持 | 中心、3..100整数边数、内外接、旋转闭合轮廓 | `test-graphic-readback.py` |
| 11/22/23 | `NGON.Rotation` | xs:double | 1..1 / 未声明 | 原生支持 | 中心、3..100整数边数、内外接、旋转闭合轮廓 | `test-graphic-readback.py` |
| 11/22/23 | `NGON.Sides` | xs:integer | 1..1 / 未声明 | 原生支持 | 中心、3..100整数边数、内外接、旋转闭合轮廓 | `test-graphic-readback.py` |
| 23 | `Pad.ID` | xs:ID | 1..1 / 未声明 | 原生支持 | 实例位置/旋转/编号/栈引用；物理能力受PadShape/Drill约束 | `test-fidelity-readback.py` |
| 23 | `Pad.Location` | Position2D | 1..1 / 未声明 | 原生支持 | 实例位置/旋转/编号/栈引用；物理能力受PadShape/Drill约束 | `test-fidelity-readback.py` |
| 23 | `Pad.PadNumber` | xs:string | 1..1 / 未声明 | 原生支持 | 实例位置/旋转/编号/栈引用；物理能力受PadShape/Drill约束 | `test-fidelity-readback.py` |
| 23 | `Pad.PadStack` | xs:IDREF | 1..1 / 未声明 | 原生支持 | 实例位置/旋转/编号/栈引用；物理能力受PadShape/Drill约束 | `test-fidelity-readback.py` |
| 23 | `Pad.Rotation` | xs:double | 1..1 / 未声明 | 原生支持 | 实例位置/旋转/编号/栈引用；物理能力受PadShape/Drill约束 | `test-fidelity-readback.py` |
| 23 | `PadShape.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 既有原生形状、逐角/曲边及已支持无洞Stroke单闭环custom；热焊无洞分离直线/圆弧多片告警兼容；常规多Shape、内洞/多岛及交叠负片仍缺口，目标导入未验 | `test-general-pad.py / test-thermal-pad-readback.py` |
| 23 | `PadShape.Shape` | xs:IDREF | 1..unbounded / 未声明 | 未完成 | 既有原生形状、逐角/曲边及已支持无洞Stroke单闭环custom；热焊无洞分离直线/圆弧多片告警兼容；常规多Shape、内洞/多岛及交叠负片仍缺口，目标导入未验 | `test-general-pad.py / test-thermal-pad-readback.py` |
| 23 | `PadShape.Tolerance` | ZeroDomain | 0..unbounded / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 23 | `PadStack.Drill` | Drill | 0..1 / 未声明 | 未完成 | 类型property与物理孔铜分开；常规非共轴层烘焙为单闭环custom，孔/负片定轴；单层纯负片告警兼容；多孔、孔/负片轴冲突及全栈无正铜仍缺口 | `test-general-pad.py / test-layer-role-merge.py` |
| 23 | `PadStack.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 类型property与物理孔铜分开；常规非共轴层烘焙为单闭环custom，孔/负片定轴；单层纯负片告警兼容；多孔、孔/负片轴冲突及全栈无正铜仍缺口 | `test-general-pad.py / test-layer-role-merge.py` |
| 23 | `PadStack.LayerPadShape` | LayerPadShape | 1..unbounded / 未声明 | 未完成 | 类型property与物理孔铜分开；常规非共轴层烘焙为单闭环custom，孔/负片定轴；单层纯负片告警兼容；多孔、孔/负片轴冲突及全栈无正铜仍缺口 | `test-general-pad.py / test-layer-role-merge.py` |
| 23 | `PadStack.Name` | xs:string | 1..1 / 未声明 | 未完成 | 类型property与物理孔铜分开；常规非共轴层烘焙为单闭环custom，孔/负片定轴；单层纯负片告警兼容；多孔、孔/负片轴冲突及全栈无正铜仍缺口 | `test-general-pad.py / test-layer-role-merge.py` |
| 23 | `PadStack.PadStackType` | ThroughPad, Fiducial, MountingHole, MechanicalHole, ToolingHole, SMDPad, MicroVia, BlindBuriedVia, SlotHole, TestPoint, Via | 1..1 / 未声明 | 未完成 | 类型property与物理孔铜分开；常规非共轴层烘焙为单闭环custom，孔/负片定轴；单层纯负片告警兼容；多孔、孔/负片轴冲突及全栈无正铜仍缺口 | `test-general-pad.py / test-layer-role-merge.py` |
| 23 | `PadStack.Tolerance` | ZeroDomain | 0..unbounded / 未声明 | 属性保留 | 原值、顺序、对象归属及Target绑定；不推定消费端执行 | `test-standard-structure.py / test-fidelity-readback.py` |
| 22 | `Pin.Attribute` | xs:IDREF | 0..unbounded / 未声明 | 静态文字/告警省略 | 附加属性按引脚归属投影文字，省略源键和引用的内部属性副本。目标附加属性交互未实现 | `test-standard-structure.py / test-attribute-glyphs.py` |
| 22 | `Pin.Depth` | xs:double | 1..1 / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `Pin.ElectricalType` | OpenEmitter, Terminator, Output, Bidirectional, Power, Passive, Undefined, Ground, OpenCollector, ThreeState, Input | 1..1 / 未声明 | 未完成 | 显式必需，缺失阻断且不补默认值；9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-required-pin-fields.py / test-standard-enums.py` |
| 22 | `Pin.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-standard-enums.py / test-pin-name-readback.py` |
| 22 | `Pin.Location` | Position2D | 1..1 / 未声明 | 未完成 | 显式必需，缺失阻断且不补默认值；9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-required-pin-fields.py / test-standard-enums.py` |
| 22 | `Pin.PinColor` | RGBA | 1..1 / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `Pin.PinLength` | xs:double | 1..1 / 未声明 | 未完成 | 显式必需，缺失阻断且不补默认值；9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-required-pin-fields.py / test-standard-enums.py` |
| 22 | `Pin.PinName` | xs:IDREF | 1..1 / 未声明 | 未完成 | 9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-standard-enums.py / test-pin-name-readback.py` |
| 22 | `Pin.PinNumber` | xs:IDREF | 1..1 / 未声明 | 未完成 | 9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-standard-enums.py / test-pin-name-readback.py` |
| 22 | `Pin.PinShape` | ClockLow, DotClock, Dot, Line, InputLow, Clock, FallingEdgeClock, OutputLow | 0..1 / 未声明 | 未完成 | 9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-standard-enums.py / test-pin-name-readback.py` |
| 22 | `Pin.PinVisible` | xs:boolean | 1..1 / 未声明 | 未完成 | 9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-standard-enums.py / test-pin-name-readback.py` |
| 22 | `Pin.Rotation` | xs:double | 1..1 / 未声明 | 未完成 | 显式必需，缺失阻断且不补默认值；9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警 | `test-required-pin-fields.py / test-standard-enums.py` |
| 11/22/23 | `Polycurve2D.Curve` | xs:IDREF | 1..unbounded / 未声明 | 有界近似 | 按顺序连接曲线、验证端点及闭合；历史兼容单独告警 | `test-fidelity-readback.py` |
| 11/22/23 | `Polycurve2D.ID` | xs:ID | 1..1 / 未声明 | 有界近似 | 按顺序连接曲线、验证端点及闭合；历史兼容单独告警 | `test-fidelity-readback.py` |
| 11/22/23 | `Polygon2D.Hole` | xs:IDREF | 0..unbounded / 未声明 | 未完成 | 区域、字形面洞有界分解；普通焊盘支持直边或曲边单闭环，带洞/多岛仍缺口 | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Polygon2D.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 区域、字形面洞有界分解；普通焊盘支持直边或曲边单闭环，带洞/多岛仍缺口 | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Polygon2D.Outline` | xs:IDREF | 1..1 / 未声明 | 未完成 | 区域、字形面洞有界分解；普通焊盘支持直边或曲边单闭环，带洞/多岛仍缺口 | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Position2D.X` | xs:double | 1..1 / 未声明 | 原生支持 | 二维坐标/方向；有限数值与目标精度验证 | `test-fidelity-readback.py` |
| 11/22/23 | `Position2D.Y` | xs:double | 1..1 / 未声明 | 原生支持 | 二维坐标/方向；有限数值与目标精度验证 | `test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.ChamferLL` | Elliptic, LineSgement | 0..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.ChamferLR` | Elliptic, LineSgement | 0..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.ChamferUL` | Elliptic, LineSgement | 0..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.ChamferUR` | Elliptic, LineSgement | 0..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.ChamferX` | xs:double | 0..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.ChamferY` | xs:double | 0..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.Height` | xs:double | 1..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.Position` | Position2D | 1..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.Rotation` | xs:double | 1..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Rectangle.Width` | xs:double | 1..1 / 未声明 | 未完成 | 图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm | `test-general-pad.py / test-fidelity-readback.py` |
| 11/22/23 | `Stroke.Curve` | xs:IDREF | 1..1 / 未声明 | 未完成 | Curve2D距离集支持直线、点、圆弧端帽相交/相切和内孔消失、Bezier与椭圆弧；用于字形/区域及无洞单闭环常规焊盘；复杂负片仍有目标表达缺口 | `test-general-stroke.py / test-arc-stroke.py / test-general-pad.py` |
| 11/22/23 | `Stroke.ID` | xs:ID | 1..1 / 未声明 | 未完成 | Curve2D距离集支持直线、点、圆弧端帽相交/相切和内孔消失、Bezier与椭圆弧；用于字形/区域及无洞单闭环常规焊盘；复杂负片仍有目标表达缺口 | `test-general-stroke.py / test-arc-stroke.py / test-general-pad.py` |
| 11/22/23 | `Stroke.Width` | xs:double | 1..1 / 未声明 | 未完成 | Curve2D距离集支持直线、点、圆弧端帽相交/相切和内孔消失、Bezier与椭圆弧；用于字形/区域及无洞单闭环常规焊盘；复杂负片仍有目标表达缺口 | `test-general-stroke.py / test-arc-stroke.py / test-general-pad.py` |
| 22 | `SubPart.Mode` | xs:string | 0..1 / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `SubPart.Name` | xs:string | 1..1 / 未声明 | 原生投影/告警省略 | 保持单元顺序和图元归属，省略源名称、Mode和引用清单的内部属性副本。模式切换及互换未实现 | `test-standard-structure.py` |
| 22 | `SubPart.Shapes` | xs:IDREF | 0..unbounded / 未声明 | 原生投影/告警省略 | 保持单元顺序和图元归属，省略源名称、Mode和引用清单的内部属性副本。模式切换及互换未实现 | `test-standard-structure.py` |
| 22 | `Symbol.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 保留原生符号、子件、四个标准字段和图形。GSYM_METADATA_NOT_EXPORTED汇总省略的元数据 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `Symbol.IsHomogeneous` | xs:boolean | 1..1 / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `Symbol.Name` | xs:string | 1..1 / 未声明 | 未完成 | 保留原生符号、子件、四个标准字段和图形。GSYM_METADATA_NOT_EXPORTED汇总省略的元数据 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `Symbol.Purpose` | Drawing, DifferentialPairs, Component, NoneElectric, Netflag, OffPageConnector, Short, Block, Netport | 1..1 / 未声明 | 未完成 | Netflag、Netport 追加隐藏的 Purpose（编号 4），排除 BOM 和上板，报告 GSYM_NETWORK_CONNECTION_UNVERIFIED。原生接网待验。DifferentialPairs、OffPageConnector、Short、Block 仍阻断 | `test-netflag-readback.py / test-standard-enums.py` |
| 22 | `Symbol.SubPart` | SubPart | 1..unbounded / 未声明 | 未完成 | 保留原生符号、子件、四个标准字段和图形。GSYM_METADATA_NOT_EXPORTED汇总省略的元数据 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `Symbol.Tolerance` | ZeroDomain | 0..unbounded / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `SymbolAttachment.Board` | xs:IDREF | 1..1 / 未声明 | 静态占位/告警省略 | 用源Board生成占位框，省略附件Source及布局元数据。非空blob:引用告警兼容，空引用及非法数据仍阻断 | `test-attachment-readback.py / test-gsym-metadata.py` |
| 22 | `SymbolAttachment.Depth` | xs:double | 1..1 / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `SymbolAttachment.ID` | xs:ID | 1..1 / 未声明 | 静态占位/告警省略 | 用源Board生成占位框，省略附件Source及布局元数据。非空blob:引用告警兼容，空引用及非法数据仍阻断 | `test-attachment-readback.py / test-gsym-metadata.py` |
| 22 | `SymbolAttachment.KeepRatio` | xs:boolean | 1..1 / 未声明 | 静态占位/告警省略 | 用源Board生成占位框，省略附件Source及布局元数据。非空blob:引用告警兼容，空引用及非法数据仍阻断 | `test-attachment-readback.py / test-gsym-metadata.py` |
| 22 | `SymbolAttachment.Mirror` | xs:boolean | 1..1 / 未声明 | 静态占位/告警省略 | 用源Board生成占位框，省略附件Source及布局元数据。非空blob:引用告警兼容，空引用及非法数据仍阻断 | `test-attachment-readback.py / test-gsym-metadata.py` |
| 22 | `SymbolAttachment.Source` | BLOB | 1..1 / 未声明 | 静态占位/告警省略 | 用源Board生成占位框，省略附件Source及布局元数据。非空blob:引用告警兼容，空引用及非法数据仍阻断 | `test-attachment-readback.py / test-gsym-metadata.py` |
| 22 | `SymbolAttribute.Depth` | xs:double | 1..1 / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `SymbolAttribute.FillColor` | RGBA | 1..1 / 未声明 | 未完成 | Value取非空SymbolName或Symbol/Name，额外可见属性在所属部件绘为静态文字。引脚名和编号输出原生标签，内嵌字形退为默认字体并告警。键显示、重复键仍阻断 | `test-standard-structure.py / test-attribute-glyphs.py` |
| 22 | `SymbolAttribute.ID` | xs:ID | 1..1 / 未声明 | 未完成 | Value取非空SymbolName或Symbol/Name，额外可见属性在所属部件绘为静态文字。引脚名和编号输出原生标签，内嵌字形退为默认字体并告警。键显示、重复键仍阻断 | `test-standard-structure.py / test-attribute-glyphs.py` |
| 22 | `SymbolAttribute.Key` | xs:string | 1..1 / 未声明 | 未完成 | Value取非空SymbolName或Symbol/Name，额外可见属性在所属部件绘为静态文字。引脚名和编号输出原生标签，内嵌字形退为默认字体并告警。键显示、重复键仍阻断 | `test-standard-structure.py / test-attribute-glyphs.py` |
| 22 | `SymbolAttribute.KeyVisible` | xs:boolean | 1..1 / 未声明 | 未完成 | Value取非空SymbolName或Symbol/Name，额外可见属性在所属部件绘为静态文字。引脚名和编号输出原生标签，内嵌字形退为默认字体并告警。键显示、重复键仍阻断 | `test-standard-structure.py / test-attribute-glyphs.py` |
| 22 | `SymbolAttribute.Text` | xs:IDREF | 1..1 / 未声明 | 未完成 | Value取非空SymbolName或Symbol/Name，额外可见属性在所属部件绘为静态文字。引脚名和编号输出原生标签，内嵌字形退为默认字体并告警。键显示、重复键仍阻断 | `test-standard-structure.py / test-attribute-glyphs.py` |
| 22 | `SymbolAttribute.Value` | xs:string | 1..1 / 未声明 | 未完成 | Value取非空SymbolName或Symbol/Name，额外可见属性在所属部件绘为静态文字。引脚名和编号输出原生标签，内嵌字形退为默认字体并告警。键显示、重复键仍阻断 | `test-standard-structure.py / test-attribute-glyphs.py` |
| 22 | `SymbolAttribute.ValueVisible` | xs:boolean | 1..1 / 未声明 | 未完成 | Value取非空SymbolName或Symbol/Name，额外可见属性在所属部件绘为静态文字。引脚名和编号输出原生标签，内嵌字形退为默认字体并告警。键显示、重复键仍阻断 | `test-standard-structure.py / test-attribute-glyphs.py` |
| 22 | `SymbolBase.Depth` | xs:double | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 22 | `SymbolBase.ID` | xs:ID | 1..1 / 未声明 | 范围不适用 | 抽象基类不作为独立输入；字段继承到具体对象后按对应行验收 | `standard_rules_test.cpp` |
| 22 | `SymbolShape.Depth` | xs:double | 1..1 / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `SymbolShape.FillColor` | RGBA | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.FillLineWidth` | xs:double | 1..1 / 未声明 | 有界近似/告警省略 | 保留图案条带实际线宽，Solid按源实心面表达，省略内部属性副本 | `test-symbol-fill.py` |
| 22 | `SymbolShape.FillStyle` | None, RightSlash, Grid, VerticalLine, Solid, DiagonalGrid, TransverseLine, LeftSlash | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.FillVisible` | xs:boolean | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.ID` | xs:ID | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.LineColor` | RGBA | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.LineStyle` | Phantom, Dash, Dot, Solid, DotDash | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.LineVisible` | xs:boolean | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.LineWidth` | xs:double | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.Mirror` | xs:boolean | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolShape.Shape` | xs:IDREF | 1..1 / 未声明 | 未完成 | 原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断 | `test-symbol-fill.py / test-standard-enums.py` |
| 22 | `SymbolText.Depth` | xs:double | 1..1 / 未声明 | 告警省略 | 输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点 | `test-standard-structure.py / test-gsym-metadata.py` |
| 22 | `SymbolText.FillColor` | RGBA | 1..1 / 未声明 | 原生支持/有界近似 | 原生文字或实际内嵌填充面保留原文与颜色，省略原始参数副本。按源角色和原生节点独立核对 | `test-embedded-fonts.py / test-gsym-metadata.py` |
| 22 | `SymbolText.ID` | xs:ID | 1..1 / 未声明 | 原生支持/有界近似 | 原生文字或实际内嵌填充面保留原文与颜色，省略原始参数副本。按源角色和原生节点独立核对 | `test-embedded-fonts.py / test-gsym-metadata.py` |
| 22 | `SymbolText.Text` | xs:IDREF | 1..1 / 未声明 | 原生支持/有界近似 | 原生文字或实际内嵌填充面保留原文与颜色，省略原始参数副本。按源角色和原生节点独立核对 | `test-embedded-fonts.py / test-gsym-metadata.py` |
| 11/22/23 | `Text2D.FontDefinition` | xs:IDREF | 1..1 / 未声明 | 原生支持/有界近似 | 文本/位置/旋转/字号；非默认能力见字段覆盖及匹配字形条件 | `test-embedded-fonts.py` |
| 11/22/23 | `Text2D.FontSize` | xs:double | 1..1 / 未声明 | 原生支持/有界近似 | 文本/位置/旋转/字号；非默认能力见字段覆盖及匹配字形条件 | `test-embedded-fonts.py` |
| 11/22/23 | `Text2D.ID` | xs:ID | 1..1 / 未声明 | 原生支持/有界近似 | 文本/位置/旋转/字号；非默认能力见字段覆盖及匹配字形条件 | `test-embedded-fonts.py` |
| 11/22/23 | `Text2D.InvertedExpansion` | xs:double | 0..4 / 未声明 | 未完成 | 匹配内嵌字形支持镜像和正负扩展XOR；DFOO原生Mirror已支持；无字形的GSYM镜像/反相仍缺口 | `test-embedded-fonts.py` |
| 11/22/23 | `Text2D.Mirror` | xs:boolean | 1..1 / 未声明 | 未完成 | 匹配内嵌字形支持镜像和正负扩展XOR；DFOO原生Mirror已支持；无字形的GSYM镜像/反相仍缺口 | `test-embedded-fonts.py` |
| 11/22/23 | `Text2D.OriginPoint` | Position2D | 1..1 / 未声明 | 原生支持/有界近似 | 文本/位置/旋转/字号；非默认能力见字段覆盖及匹配字形条件 | `test-embedded-fonts.py` |
| 11/22/23 | `Text2D.Rotation` | xs:double | 1..1 / 未声明 | 原生支持/有界近似 | 文本/位置/旋转/字号；非默认能力见字段覆盖及匹配字形条件 | `test-embedded-fonts.py` |
| 11/22/23 | `Text2D.Text` | xs:string | 1..1 / 未声明 | 原生支持/有界近似 | 文本/位置/旋转/字号；非默认能力见字段覆盖及匹配字形条件 | `test-embedded-fonts.py` |
| 11/22/23 | `Vector2Dd.X` | xs:double | 1..1 / 未声明 | 原生支持 | 二维坐标/方向；有限数值与目标精度验证 | `test-fidelity-readback.py` |
| 11/22/23 | `Vector2Dd.Y` | xs:double | 1..1 / 未声明 | 原生支持 | 二维坐标/方向；有限数值与目标精度验证 | `test-fidelity-readback.py` |
| 11/22/23 | `ZeroDomain.IsZero` | xs:boolean | 1..1 / 未声明 | 属性保留/告警省略 | GFTP保留类型、IsZero、精确数值与重复顺序，GSYM在输入校验后告警省略。制造及采样误差界沿用现有规则 | `test-standard-enums.py / test-gsym-metadata.py` |
| 11/22/23 | `ZeroDomain.LimitsValue` | xs:double | 1..1 / 未声明 | 属性保留/告警省略 | GFTP保留类型、IsZero、精确数值与重复顺序，GSYM在输入校验后告警省略。制造及采样误差界沿用现有规则 | `test-standard-enums.py / test-gsym-metadata.py` |
| 11/22/23 | `ZeroDomain.ToleranceType` | AngleTolerance, OffsetTolerance, IntersectionTolerance, UserDefined, DistanceTolerance | 1..1 / 未声明 | 属性保留/告警省略 | GFTP保留类型、IsZero、精确数值与重复顺序，GSYM在输入校验后告警省略。制造及采样误差界沿用现有规则 | `test-standard-enums.py / test-gsym-metadata.py` |
