"""已知未完成能力必须绑定业务原因和对象路径，不能仅按诊断码豁免。"""
import re


def _at(reason, owner):
    return '(?:' + reason + r').*\(\$\.' + owner + r'(?:\[|\.|\))'


def pending_patterns(case):
    identifier = case.identifier
    name = identifier.rsplit('/', 1)[-1]
    secondary = []
    if identifier.startswith('enum/EnumElectricalType/') or identifier in ('legacy/Ground', 'legacy/Terminator'):
        primary = [_at('引脚电气类型无已证实映射: ' + re.escape(name), 'Pin')]
    elif identifier.startswith('enum/EnumSymbolPurpose/') or name in ('Block', 'DifferentialPairs', 'Netflag', 'Netport', 'OffPageConnector', 'Short'):
        primary = [_at('Purpose', 'Symbol')]
    elif identifier == 'legacy/shape-mirror':
        primary = [_at('Mirror', 'SymbolShape')]
    elif identifier == 'legacy/symbol-key':
        primary = [_at('KeyVisible', 'SymbolAttribute')]
    elif identifier == 'legacy/footprint-key-and-value':
        primary = [_at('KeyVisible', 'FootprintAttribute')]
    elif identifier == 'legacy/repeated-symbol-key':
        primary = [_at('重复属性键|显式属性与引脚标签双重引用', 'Symbol')]
    elif identifier.startswith('legacy/unmatched-font-'):
        field = name.removeprefix('unmatched-font-')
        primary = [_at('LineSpace', 'Text2D')] if field == 'LineSpace' else [
            _at('字重' if field == 'Weight' else field, 'FontDefinition')]
    elif identifier == 'legacy/unmatched-text-mirror':
        primary = [_at('Mirror', 'Text2D')]
    elif identifier == 'legacy/inverted-degenerate':
        primary = [_at('反相.*(?:退化|反向)', 'Text2D')]
    elif identifier == 'legacy/glyph-unmapped-layer':
        primary = [_at('字形填充层', 'FootprintText')]
    elif identifier == 'legacy/bezier-stroke':
        primary = [_at('Stroke曲线的偏移面', 'FootprintRegion')]
    elif identifier.startswith('legacy/image-'):
        primary = [_at('封装图片旋转或倒角Board' if name == 'image-board-transform' else '封装图片镜像或比例变换', 'FootprintImage')]
    elif identifier in ('legacy/Fill-unmapped-layer', 'legacy/Keepout-unmapped-layer') or identifier.startswith('region/Fill/'):
        primary = [_at('(?:填充层|Keepout层范围).*' + ('BottomPasteMaskLayer' if identifier.startswith('legacy/') else re.escape(name)), 'FootprintRegion')]
    elif identifier == 'legacy/multi-drill':
        primary = [_at('多孔阵列', r'PadStack\.stack\.Drill')]
    elif identifier in ('legacy/Elliptic-hole', 'legacy/LineSgement-hole'):
        primary = [_at('(?:此圆角焊盘不能精确归约|此孔或负片圆角不能精确归约|此孔形不能等价)', r'PadStack\.stack\.Drill\.HoleShape')]
    elif identifier in ('legacy/mechanical-stack', 'legacy/negative-stack'):
        primary = [_at('仅含负片形状或机械孔', 'PadStack')]
        secondary = [_at('非铜层的热焊盘与隔离形状', 'PadStack')]
    elif identifier == 'legacy/unmapped-pad-layer':
        primary = [_at('Unsupported DFOO pad layer: MidLayer16', 'PadStack')]
        secondary = [_at('仅含负片形状或机械孔', 'PadStack')]
    elif identifier.startswith('layer-role/'):
        primary = [_at('非铜层的热焊盘与隔离形状', 'PadStack')]
    elif identifier.startswith('geometry/') or identifier in ('legacy/multi-shape-pad', 'legacy/hole-polygon-pad', 'legacy/thermal-holed-shape'):
        if name == 'multi-shape-pad':
            reason = '组合焊盘面'
        elif name in ('Polygon2D', 'hole-polygon-pad', 'thermal-holed-shape'):
            reason = '(?:内洞|无内洞Polygon2D)'
        elif name == 'Donut':
            reason = '焊盘面尚无已验证'
        elif '/anti/' in identifier:
            reason = '(?:多边形隔离负片|多边形焊盘首版仅支持直线边界|曲边负片焊盘尚无已验证的目标填充规则)'
        else:
            reason = '热焊盘尚不支持此轮廓曲线'
        primary = [_at(reason, '(?:PadShape|PadStack)')]
        secondary = [_at('仅含负片形状或机械孔', 'PadStack')]
    else:
        primary = []
    return primary, secondary


def allowed_pending(case, diagnostics):
    if case.expectation != 'pending' or not diagnostics:
        return False
    primary, secondary = pending_patterns(case)
    codes = {'TARGET_SEMANTICS_UNCONFIRMED'}
    if case.identifier == 'legacy/unmapped-pad-layer':
        codes.add('UNSUPPORTED_DFOO_LAYER')
    matches = lambda patterns, message: any(re.search(p, message) for p in patterns)
    return bool(primary) and all(d['code'] in codes and matches(primary + secondary, d['message']) for d in diagnostics) and any(
        matches(primary, d['message']) for d in diagnostics)


def self_test(cases):
    for case in cases:
        if case.expectation == 'pending' and not pending_patterns(case)[0]:
            raise AssertionError('未完成场景缺少独立原因合同: ' + case.identifier)
    case = next(c for c in cases if c.identifier == 'enum/EnumElectricalType/Terminator')
    correct = {'code': 'TARGET_SEMANTICS_UNCONFIRMED',
               'message': '对象 p: 引脚电气类型无已证实映射: Terminator ($.Pin[0])'}
    unrelated = {'code': 'TARGET_SEMANTICS_UNCONFIRMED',
                 'message': '非中性字段尚无保真目标表达: Mirror ($.Text2D[0].Mirror[0])'}
    assert allowed_pending(case, [correct])
    assert not allowed_pending(case, [unrelated])
    assert not allowed_pending(case, [correct, unrelated])
    assert not allowed_pending(case, [dict(correct, code='INVALID_DISA_GEOMETRY')])
