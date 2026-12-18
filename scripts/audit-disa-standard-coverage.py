"""从正式PDF提取的XSD生成逐字段覆盖清单；支持状态由人工审查的规则给出，不由字段识别推定。"""
import argparse
from pathlib import Path
import re
import runpy

REPO = Path(__file__).resolve().parent.parent
extract = runpy.run_path(str(REPO / 'scripts/extract-disa-standard-schema.py'))
NS = extract['NS']

# 状态记录文件级证据；一行可有多个已实现子集，但有合法组合缺口即标未完成。
RULES = {
    'Arc2D': ('原生支持/有界近似', '单弧原生、组合采样；保留方向、闭合及精度门禁', 'test-fidelity-readback.py'),
    'BezierCurve2D': ('原生支持/有界近似', '四点原生，其余在工作及段数预算内采样', 'test-graphic-readback.py'),
    'Circle2D': ('原生支持', '圆心与半径；目标精度不足明确拒绝', 'test-fidelity-readback.py'),
    'Ellipse2D': ('原生支持/有界近似', '等轴圆；一般椭圆保留AxisX并有界采样', 'test-graphic-readback.py'),
    'EllipticArc2D': ('有界近似', '有向椭圆弧、整周与连续性验证', 'test-graphic-readback.py'),
    'Rectangle': ('未完成', '图形及常规焊盘逐角轮廓已支持，常规单闭环custom总界0.001mm；一般圆角/切角孔仍缺口；既有普通等圆角近似总界0.005mm', 'test-general-pad.py / test-fidelity-readback.py'),
    'LineSegment2D': ('未完成', '非零线段原生；正宽点笔画为圆盘，零宽点仍缺表达', 'test-fidelity-readback.py'),
    'NGON': ('原生支持', '中心、3..100整数边数、内外接、旋转闭合轮廓', 'test-graphic-readback.py'),
    'Polycurve2D': ('有界近似', '按顺序连接曲线、验证端点及闭合；历史兼容单独告警', 'test-fidelity-readback.py'),
    'Polygon2D': ('未完成', '区域、字形面洞有界分解；普通焊盘支持直边或曲边单闭环，带洞/多岛仍缺口', 'test-general-pad.py / test-fidelity-readback.py'),
    'Donut': ('未完成', '区域和内嵌字形保留真实内洞；焊盘/负片等角色仍缺口', 'test-embedded-fonts.py'),
    'Stroke': ('未完成', 'Curve2D距离集支持直线、点、圆弧端帽相交/相切和内孔消失、Bezier与椭圆弧；用于字形/区域及无洞单闭环常规焊盘；复杂负片仍有目标表达缺口', 'test-general-stroke.py / test-arc-stroke.py / test-general-pad.py'),
    'FontDefinition': ('未完成', '普通文本支持九对齐/部分字重；DSYM单行有限非负行距不影响几何；DFOO数字字体保留原间距合同，来源DEFAULT按比例线粗告警替代；非零行距多行仍阻断，内嵌字形不重复排版，目标字体显示未验收', 'test-symbol-line-spacing.py / test-default-footprint-font.py / test-numbered-fonts.py / test-embedded-fonts.py'),
    'FontSubsetting': ('未完成', '按Text+FontDefinition匹配，属性值须一致；实际字形含一般Curve2D笔画并独立回读；GFTP保留源参数及Target，GSYM省略元数据并告警；其它填充层仍有缺口', 'test-embedded-fonts.py / test-general-stroke.py / test-attribute-glyphs.py'),
    'Text2D': ('原生支持/有界近似', '文本/位置/旋转/字号；非默认能力见字段覆盖及匹配字形条件', 'test-embedded-fonts.py'),
    'Symbol': ('未完成', '保留原生符号、子件、四个标准字段和图形。GSYM_METADATA_NOT_EXPORTED汇总省略的元数据', 'test-standard-structure.py / test-gsym-metadata.py'),
    'SubPart': ('原生投影/告警省略', '保持单元顺序和图元归属，省略源名称、Mode和引用清单的内部属性副本。模式切换及互换未实现', 'test-standard-structure.py'),
    'Pin': ('未完成', '9种原生电气映射、8种图形及附加属性。普通元件可见Ground兼容为power_in并告警，原类型可查源XML。隐藏或特殊用途Ground及活动Terminator阻断，标签布局及混合显隐近似告警', 'test-standard-enums.py / test-pin-name-readback.py'),
    'SymbolShape': ('未完成', '原生线型和None/Solid；六种图案按允许的工具间距裁剪实心面，Mirror仍阻断', 'test-symbol-fill.py / test-standard-enums.py'),
    'SymbolText': ('原生支持/有界近似', '原生文字或实际内嵌填充面保留原文与颜色，省略原始参数副本。按源角色和原生节点独立核对', 'test-embedded-fonts.py / test-gsym-metadata.py'),
    'SymbolAttribute': ('未完成', 'Value取非空SymbolName或Symbol/Name，额外可见属性在所属部件绘为静态文字。引脚名和编号输出原生标签，内嵌字形退为默认字体并告警。键显示、重复键仍阻断', 'test-standard-structure.py / test-attribute-glyphs.py'),
    'SymbolAttachment': ('静态占位/告警省略', '用源Board生成占位框，省略附件Source及布局元数据。非空blob:引用告警兼容，空引用及非法数据仍阻断', 'test-attachment-readback.py / test-gsym-metadata.py'),
    'Footprint': ('原生支持/属性保留', '多封装根及顺序、名称、引用；Mechanical原用途property保留', 'test-standard-structure.py'),
    'Pad': ('原生支持', '实例位置/旋转/编号/栈引用；物理能力受PadShape/Drill约束', 'test-fidelity-readback.py'),
    'PadShape': ('未完成', '既有原生形状、逐角/曲边及已支持无洞Stroke单闭环custom；热焊无洞分离直线/圆弧多片告警兼容；常规多Shape、内洞/多岛及交叠负片仍缺口，目标导入未验', 'test-general-pad.py / test-thermal-pad-readback.py'),
    'PadStack': ('未完成', '类型property与物理孔铜分开；常规非共轴层烘焙为单闭环custom，孔/负片定轴；单层纯负片告警兼容；多孔、孔/负片轴冲突及全栈无正铜仍缺口', 'test-general-pad.py / test-layer-role-merge.py'),
    'LayerPadShape': ('未完成', '同源层互补三角色合并，同角色异引用拒绝；热焊多片及纯负片层告警兼容；其它制造层/复杂Anti仍缺口，目标导入未验', 'test-layer-role-merge.py / test-thermal-pad-readback.py'),
    'Drill': ('未完成', '正文表16限定Circle2D/Rectangle；单圆孔、长圆槽、直角矩形孔已支持，多孔及一般倒角孔仍阻断', 'test-fidelity-readback.py / test-standard-blockers.py'),
    'DrillFigure': ('属性保留', '12枚举、字符、宽高按孔栈归属保留；不作为孔的制造几何', 'test-standard-enums.py'),
    'FootprintLine': ('原生支持/有界近似', '原生或采样曲线，保留层、线宽及闭合身份', 'test-fidelity-readback.py'),
    'FootprintText': ('未完成', '原生文字或已有Fill层的内嵌字形；高级系统排版及其它字形填充层仍缺口', 'test-embedded-fonts.py'),
    'FootprintAttribute': ('未完成', '键值与显隐保留；键单独显示按非空源文字输出user或内嵌字形，标准值隐藏；键值同时显示仍阻断', 'test-footprint-key-visible.py / test-attribute-glyphs.py'),
    'FootprintRegion': ('未完成', 'Fill十一层与面洞，Keepout顶/底/全层，KEEPOUT有原生禁止项时兼容全层并告警，Keepin及附加规则存属性，未映射的Fill/Keepout层阻断', 'test-standard-enums.py / test-fidelity-readback.py'),
    'FootprintImage': ('未完成', '等框静态多Source并集及Polygon/Donut/已支持Stroke；Mirror/KeepRatio/一般Board变换仍缺证据', 'test-image-union.py / test-fidelity-readback.py'),
    'ZeroDomain': ('属性保留/告警省略', 'GFTP保留类型、IsZero、精确数值与重复顺序，GSYM在输入校验后告警省略。制造及采样误差界沿用现有规则', 'test-standard-enums.py / test-gsym-metadata.py'),
}
ABSTRACT = {'EntRoot', 'Curve2D', 'Loop2D', 'Face2D', 'SymbolBase', 'FootprintBase'}
POINTS = {'Direction2D', 'Position2D', 'Vector2Dd'}


def classify(owner, name):
    if owner in ABSTRACT: return '范围不适用', '抽象基类不作为独立输入；字段继承到具体对象后按对应行验收', 'standard_rules_test.cpp'
    if owner in POINTS: return '原生支持', '二维坐标/方向；有限数值与目标精度验证', 'test-fidelity-readback.py'
    if owner not in RULES: raise ValueError('新对象需要人工覆盖裁决: ' + owner)
    if owner == 'Symbol' and name == 'Purpose':
        return '未完成', 'Netflag、Netport 追加隐藏的 Purpose（编号 4），排除 BOM 和上板，报告 GSYM_NETWORK_CONNECTION_UNVERIFIED。原生接网待验。DifferentialPairs、OffPageConnector、Short、Block 仍阻断', 'test-netflag-readback.py / test-standard-enums.py'
    if owner == 'Pin' and name in ('ElectricalType', 'Location', 'PinLength', 'Rotation'):
        state, condition, _ = RULES[owner]
        return state, '显式必需，缺失阻断且不补默认值；' + condition, 'test-required-pin-fields.py / test-standard-enums.py'
    if owner == 'SymbolShape' and name == 'FillLineWidth': return '有界近似/告警省略', '保留图案条带实际线宽，Solid按源实心面表达，省略内部属性副本', 'test-symbol-fill.py'
    if owner == 'Pin' and name == 'Attribute':
        return '静态文字/告警省略', '附加属性按引脚归属投影文字，省略源键和引用的内部属性副本。目标附加属性交互未实现', 'test-standard-structure.py / test-attribute-glyphs.py'
    if (owner.startswith('Symbol') or owner in ('Pin', 'SubPart')) and name in ('Depth', 'Tolerance', 'PinColor', 'IsHomogeneous', 'Mode'):
        return '告警省略', '输入校验保持，GSYM_METADATA_NOT_EXPORTED汇总省略的源字段，继续输出已有原生节点', 'test-standard-structure.py / test-gsym-metadata.py'
    if name in ('Depth', 'Tolerance', 'PinColor', 'IsHomogeneous', 'Mode', 'HoleTolerance') or owner == 'Pin' and name == 'Attribute':
        return '属性保留', '原值、顺序、对象归属及Target绑定；不推定消费端执行', 'test-standard-structure.py / test-fidelity-readback.py'
    if owner == 'Text2D' and name in ('Mirror', 'InvertedExpansion'):
        return '未完成', '匹配内嵌字形支持镜像和正负扩展XOR；DFOO原生Mirror已支持；无字形的GSYM镜像/反相仍缺口', 'test-embedded-fonts.py'
    if owner == 'Footprint' and name == 'Purpose': return '属性保留', 'Component/Mechanical均保留文件语义，未验收编辑器用途行为', 'test-standard-enums.py'
    if owner == 'FootprintAttribute' and name == 'KeyVisible': return '未完成', 'false保持；true仅支持ValueVisible=false且关联Text2D非空，保留显示别名和布局；其它组合阻断', 'test-footprint-key-visible.py / test-standard-blockers.py'
    return RULES[owner]


def detailed(root):
    types = {n.get('name'): n for n in root.findall('x:complexType', NS)}
    def fields(name):
        node = types[name]
        extension = node.find('.//x:extension', NS)
        result = fields(extension.get('base')) if extension is not None else []
        return result + list(node.findall('.//x:element', NS))
    return {(owner, f.get('name')): (f.get('minOccurs', '1'), f.get('maxOccurs', '1'), f.get('default', '未声明'))
            for owner in types if owner != 'root' for f in fields(owner)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('text_directory', type=Path)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    rows, sources, details, enums, roots = {}, {}, {}, {}, set()
    for part in (11, 22, 23):
        schema = extract['read_schema'](args.text_directory / f'DISA-4001.{part}-2025.txt')
        detail = detailed(schema)
        for owner, name, kind, maximum in extract['inventory'](schema):
            key = owner, name
            if key in rows and rows[key] != (kind, maximum): raise ValueError('标准字段冲突: ' + str(key))
            rows[key] = kind, maximum
            sources.setdefault(key, []).append(part)
            details.setdefault(key, set()).add(detail[key])
        for node in schema.findall('x:simpleType', NS):
            values = [e.get('value') for e in node.findall('.//x:enumeration', NS)]
            if values:
                name = node.get('name')
                if name in enums and set(enums[name]) != set(values): raise ValueError('标准枚举冲突: ' + name)
                enums[name] = values
        if part in (22, 23):
            root = next(n for n in schema.findall('x:complexType', NS) if n.get('name') == 'root')
            roots.update((str(part), n.get('name')) for n in root.findall('.//x:element', NS))
    runtime = (REPO/'cpp/src/disa_standard_schema.inc').read_text(encoding='utf-8')
    actual = {(a, b): (c, 'unbounded' if d == '0' else d) for a, b, c, d in re.findall(
        r'\{"([^"]+)", "([^"]+)", "([^"]+)", (\d+)\}', runtime)}
    if rows != actual or len(rows) != 211: raise ValueError('XSD与运行时211字段目录不一致')
    actual_enums = {name: set(values.split('|')) for name, values in re.findall(r'\{"(Enum\w+)", "([^"]+)"\}', runtime)}
    if {name: set(values) for name, values in enums.items()} != actual_enums or len(enums) != 13:
        raise ValueError('XSD与运行时13组枚举目录不一致')
    if roots != set(re.findall(r'\{(22|23), "([^"]+)"\}', runtime)) or len(roots) != 45:
        raise ValueError('XSD与运行时45根声明不一致')
    lines = ['# DISA 2025 逐字段覆盖清单', '',
             '由 `scripts/audit-disa-standard-coverage.py` 生成。211行与三份正式XSD交叉核对，2026-12-18更新封装禁布区的 KEEPOUT 层兼容规则。', '',
             '本表记录实现子集与未完成项，不是211条全部成功声明。XSD缺省minOccurs=1不机械应用为历史输入门禁；严格样本另按完整XSD验证。正文/组合约束见[标准覆盖说明](DISA标准覆盖与缺口.md)，分层完成门槛见[符合性验收](DISA符合性验收.md)。', '',
             '| 标准部分 | 对象.字段 | 类型/枚举 | XSD最小..最大 / default | 状态 | 条件、组合与缺口 | 现有验证入口 |',
             '| --- | --- | --- | --- | --- | --- | --- |']
    for (owner, name), (kind, maximum) in sorted(rows.items()):
        state, condition, test = classify(owner, name)
        values = ', '.join(enums[kind]) if kind in enums else kind
        count = '; '.join(f'{a}..{b} / {c}' for a,b,c in sorted(details[(owner,name)]))
        parts = '/'.join(str(p) for p in sources[(owner,name)])
        lines.append(f'| {parts} | `{owner}.{name}` | {values} | {count} | {state} | {condition} | `{test}` |')
    content = '\n'.join(lines) + '\n'
    output = REPO / 'docs/DISA逐字段覆盖清单.md'
    if args.check:
        if output.read_text(encoding='utf-8') != content: raise ValueError('覆盖清单需要重新生成')
    else: output.write_text(content, encoding='utf-8')
    print(f'fields={len(rows)} enums={len(enums)} output={output}')


if __name__ == '__main__': main()
