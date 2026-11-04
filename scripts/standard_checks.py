"""严格场景的独立篡改与边界检查，不调用生产投影算法。"""
from copy import deepcopy
import json

from standard_samples import baseline, parse, serialize, set_field
from standard_schema import XML_NS
from verify_disa_semantics import read_tree, verify


def expression(value):
    return '(' + ' '.join(expression(v) for v in value) + ')' if isinstance(value, list) else json.dumps(str(value))


def tamper_check(output, source, role=''):
    tree = read_tree(output)
    pending = [tree]
    primitive = None
    graphics = ('circle', 'arc', 'polyline', 'bezier', 'rectangle')
    glyph_role = role in ('FontSubsetting', 'SymbolText', 'FootprintText') and parse(source.read_bytes()).find('FontSubsetting') is not None
    suffix = {'SubPart.Mode': '/SubPart/0/Mode', 'EnumDrillFigureType': '/Drill/Figure/Type',
              'EnumPadStackType': '/PadStackType', 'EnumToleranceType': '/Tolerance/0/Type',
              'EnumProhibitedOption': '/ProhibitedOption/0', 'EnumRegionType': '/RegionType'}.get(role)
    if role == 'SymbolAttachment.Source':
        identity = parse(source.read_bytes()).findtext('SymbolAttachment/ID')
        suffix = '/SymbolAttachment/' + identity.replace('~', '~0').replace('/', '~1') + '/Source'
    if suffix:
        preferred = ('property',)
    elif role in ('EnumElectricalType', 'EnumPinShape', 'Pin.Location'):
        preferred = ('pin',)
    elif 'Drill' in role:
        preferred = ('drill',)
    elif role in ('regular', 'thermal', 'anti', 'EnumPadStackType') or 'PadShape' in role or 'RegularPad' in role:
        preferred = ('gpadstack',)
    elif 'Region' in role or role == 'EnumProhibitedOption' or 'FootprintImage' in role:
        preferred = ('zone', 'keepout', 'fp_poly', 'fp_line')
    elif glyph_role:
        preferred = ('polyline', 'zone', 'fp_poly')
    elif role in ('EnumTextAlign', 'FootprintAttribute'):
        preferred = ('text', 'fp_text')
    elif role in ('Footprint', 'EnumFootprintPurpose'):
        preferred = ('pad', 'fp_line')
    elif role == 'FootprintLine':
        preferred = ('fp_line', 'fp_circle')
    else:
        preferred = graphics + ('pin', 'pad', 'zone', 'keepout', 'text', 'fp_line', 'fp_poly')
    while pending:
        item = pending.pop(0)
        if item and item[0] in preferred and (not suffix or item[1].endswith(suffix)) and not (
                item[0] == 'fp_text' and item[2] in ('REF**', 'VAL**')):
            primitive = item
            break
        pending.extend(c for c in item if isinstance(c, list))
    if primitive is None:
        raise AssertionError('成功案例没有可篡改的原生业务对象')
    if glyph_role:
        pending = [tree]
        glyphs = []
        while pending:
            item = pending.pop()
            if item and item[0] in ('polyline', 'zone', 'fp_poly'):
                glyphs.append(item)
            else:
                pending.extend(v for v in item if isinstance(v, list))
        for glyph in glyphs:
            pending = [glyph]
            while pending:
                item = pending.pop()
                if item and item[0] in ('xy', 'start', 'end', 'center', 'at'):
                    item[1] = str(float(item[1]) + .25)
                else:
                    pending.extend(v for v in item if isinstance(v, list))
        mutation = 'glyph_group_position'
    elif primitive[0] == 'property':
        primitive[2] = 'data:text/plain;base64,RVZJTA==' if role == 'SymbolAttachment.Source' else 'other-mode'
        mutation = 'source_metadata/' + role
    elif primitive[0] == 'pin':
        primitive[1] = 'output' if primitive[1] != 'output' else 'input'
        mutation = 'electrical_type'
    elif primitive[0] == 'drill':
        plating = next(n for n in primitive if isinstance(n, list) and n[0] == 'plating')
        plating[1] = '1' if plating[1] == '0' else '0'
        mutation = 'drill_plating'
    else:
        manufacturing = primitive[0] == 'gpadstack'
        if manufacturing:
            key = 'theramlpad' if role == 'thermal' or role.endswith('/thermal') else (
                'antipad' if role == 'anti' or role.endswith('/anti') else 'regularpad')
            layers = [n for n in primitive if isinstance(n, list) and n[0] in ('design_layer', 'mask_layer')]
            if role.startswith('LayerPadShape/'):
                source_layer = role.split('/')[1]
                names = {'TopLayer': 'BEGIN LAYER', 'BottomLayer': 'END LAYER', 'InnerLayer': 'DEFAULT INTERNAL',
                         'MultipleLayer': 'DEFAULT INTERNAL'}
                masks = {'TopSolderMaskLayer': 'mask_solder_top', 'BottomSolderMaskLayer': 'mask_solder_bottom',
                         'TopPasteMaskLayer': 'mask_past_top', 'BottomPasteMaskLayer': 'mask_past_bottom'}
                field, value = ('name', names[source_layer]) if source_layer in names else ('type', masks[source_layer])
                layers = [n for n in layers if any(isinstance(v, list) and v[:2] == [field, value] for v in n)]
            primitive = next(n[2] if n[0] == 'mask_layer' else v for n in layers
                             for v in n if isinstance(v, list) and (n[0] == 'mask_layer' or v[0] == key))
        pending = [primitive]
        changed = False
        while pending and not changed:
            item = pending.pop(0)
            if item and item[0] in ('at', 'xy', 'start', 'center', 'end', 'radius', 'diameter', 'width', 'size') and len(item) > 1:
                # GPAD 制造坐标是百万分之一毫米，其余原生绘图坐标是毫米。
                item[1] = str(float(item[1]) + (250000 if manufacturing else .25))
                changed = True
            else:
                pending.extend(c for c in item if isinstance(c, list))
        if not changed:
            raise AssertionError('缺少几何篡改入口: ' + primitive[0])
        mutation = 'geometry'
    original = output.read_bytes()
    try:
        output.write_text(expression(tree), encoding='utf-8')
        try:
            result = verify(output, [source])
        except ValueError:
            return mutation
        if result.get('ok'):
            raise AssertionError('独立回读未检出原生数据篡改: ' + mutation)
        return mutation
    finally:
        output.write_bytes(original)


def negative_cases():
    raw = baseline()
    for field in ('ElectricalType', 'Location', 'PinLength', 'Rotation'):
        root = parse(raw)
        pin = root.find('Pin')
        pin.remove(pin.find(field))
        yield 'pin-required/' + field, serialize(root), (), {'MISSING_REQUIRED_DISA_FIELD'}
    root = parse(raw)
    set_field(root.find('Pin'), 'ElectricalType', '__INVALID__')
    yield 'enum', serialize(root), (), {'INVALID_DISA_ENUM'}
    root = parse(raw)
    set_field(root.find('Pin'), 'PinName', 'missing')
    yield 'missing-reference', serialize(root), (), {'MISSING_OBJECT_REFERENCE'}
    root = parse(raw)
    set_field(root.find('Pin'), 'PinName', 'l')
    yield 'reference-type', serialize(root), (), {'INVALID_DISA_REFERENCE_TYPE'}
    root = parse(raw)
    root.append(deepcopy(root.find('Pin')))
    yield 'duplicate-id', serialize(root), (), set()
    yield 'namespace', raw.replace(XML_NS.encode(), b'urn:wrong'), (), {'XML_NAMESPACE_MISMATCH'}
    yield 'dtd', b'<!DOCTYPE root [<!ENTITY bad "secret">]>' + raw, (), set()
    yield 'resource', raw, ('--max-bytes', '1'), {'CLI_IO_ERROR'}
