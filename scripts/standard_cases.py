"""标准场景登记；源合规见证与目标支持状态分别记录。"""
from dataclasses import dataclass, replace
from copy import deepcopy
from importlib.util import module_from_spec, spec_from_file_location
from itertools import product
import hashlib
import json
import math
import random

from standard_schema import FIXTURES, inventory
from standard_samples import (DEFAULTS, POINT, REPO, add, baseline, complete_fixture,
                              geometry_sample, node, parse, prune_unused, serialize, set_field, with_tolerance)


@dataclass(frozen=True)
class Case:
    identifier: str
    raw: bytes
    footprint: bool
    role: str
    clause: str
    expectation: str = 'success'
    limitation: str = ''
    transformed_from: str = ''


def load(name):
    spec = spec_from_file_location(name.replace('-', '_'), REPO / 'scripts' / (name + '.py'))
    result = module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def strict(raw, fp):
    return complete_fixture(raw, fp)[0]


def enum_cases():
    factory = load('test-standard-enums')
    for enum, values in inventory()['enums'].items():
        for value in values:
            raw, fp = factory.specimen(enum, value)
            root = parse(raw)
            if enum == 'EnumFootprintPurpose' and value == 'Mechanical':
                owner = root.find('Footprint')
                for pad in list(owner.findall('Pad')):
                    owner.remove(pad)
                prune_unused(root)
            if enum == 'EnumSymbolPurpose' and value in ('Short', 'DifferentialPairs'):
                pin = deepcopy(root.find('Pin'))
                set_field(pin, 'ID', 'second_pin')
                set_field(pin, 'Location', {'X': '2', 'Y': '0'})
                set_field(pin, 'PinNumber', 'second_number')
                root.append(node('SymbolAttribute', {'Key': 'Pin Number', 'Value': '2'}, 'second_number'))
                root.append(pin)
                add(root.find('Symbol/SubPart'), 'Shapes', 'second_pin')
            raw = serialize(root, fp)
            pending = value in factory.GAPS.get(enum, set())
            yield Case('enum/' + enum + '/' + value, strict(raw, fp), fp, enum,
                       '4001.23 §4' if fp else '4001.22 §4 / 4001.11 §4–5',
                       'pending' if pending else 'success',
                       '尚无目标原生语义证据' if pending else '')


def legacy_cases():
    manifest = json.loads((FIXTURES / 'legacy-cases.json').read_text())
    supported = getattr(load('test-standard-blockers'), 'SUPPORTED_CASES', set())
    for row in manifest:
        raw = (FIXTURES / row['file']).read_bytes()
        if hashlib.sha256(raw).hexdigest() != row['sourceSha256']:
            raise AssertionError('严格历史场景摘要漂移: ' + row['id'])
        yield Case('legacy/' + row['id'], raw, row['footprint'],
                   row['role'], row['clause'], 'success' if row['id'] in supported else 'pending', row['limitation'])


def geometry_cases():
    loops = ('Rectangle', 'Circle2D', 'Ellipse2D', 'NGON', 'Polycurve2D')
    curves = ('LineSegment2D', 'Arc2D', 'BezierCurve2D', 'EllipticArc2D')
    for kind in loops + curves:
        raw, fp = geometry_sample(kind, 'symbol')
        yield Case('geometry/symbol/' + kind, raw, fp, 'SymbolShape', '4001.22 §4.2.4')
    for kind in curves:
        raw, fp = geometry_sample(kind, 'line')
        yield Case('geometry/line/' + kind, raw, fp, 'FootprintLine', '4001.23 §4.1.2.4')
    for kind in loops + ('Polygon2D', 'Donut', 'Stroke'):
        # 单段开放 Polycurve 的面不是合法闭合面，另在曲线角色覆盖。
        if kind == 'Polycurve2D':
            continue
        raw, fp = geometry_sample(kind, 'region')
        yield Case('geometry/region/' + kind, raw, fp, 'FootprintRegion', '4001.23 §4.1.2.6')
    for kind, role in product(('Rectangle', 'Circle2D', 'Ellipse2D', 'NGON', 'Polygon2D', 'Donut', 'Stroke'),
                              ('regular', 'thermal', 'anti')):
        raw, fp = geometry_sample(kind, role)
        required = (kind in ('Rectangle', 'Circle2D', 'Stroke') or
                    role == 'regular' and kind in ('Ellipse2D', 'NGON') or kind == 'NGON' and role == 'thermal')
        yield Case('geometry/' + role + '/' + kind, raw, fp, role, '4001.23 §4.2.2',
                   'success' if required else 'pending', '' if required else '制造角色表达须独立证明')


def glyph_cases():
    factory = load('test-embedded-fonts')
    aligns = inventory()['enums']['EnumTextAlign']
    for fp, align, mirror in product((False, True), aligns, (False, True)):
        raw = strict(factory.source(fp, align=align, mirror=mirror, angle=.7), fp)
        yield Case(f'glyph/{23 if fp else 22}/{align}/mirror-{int(mirror)}', raw, fp,
                   'FootprintText' if fp else 'SymbolText', '4001.11 §5.2.2–5.2.3')
    for fp, face in product((False, True), ('polygon', 'donut', 'stroke')):
        raw = strict(factory.source(fp, face=face, hole=face == 'polygon', extra=True,
                    expansion=(-.15, .1, .3, -.2), mirror=True, angle=.7), fp)
        yield Case(f'glyph/{23 if fp else 22}/{face}/holes-xor', raw, fp,
                   'FontSubsetting', '4001.11 §5.2.2–5.2.3')
    styles = ('<CharSpace>.2</CharSpace><LineSpace>.3</LineSpace><Weight>523</Weight>'
              '<Underline>true</Underline><Overline>true</Overline><Strikenout>true</Strikenout>'
              '<Width>1.3</Width><Italic>true</Italic><FontFamily>custom</FontFamily>')
    for fp in (False, True):
        yield Case(f'glyph/{23 if fp else 22}/final-geometry',
                   strict(factory.source(fp, styles=styles), fp), fp,
                   'FontSubsetting', '4001.11 §5.2.3')


def structure_cases():
    raw = with_tolerance(baseline())
    root = parse(raw)
    symbol = root.find('Symbol')
    symbol.find('SubPart').append(node('Mode', {}))
    symbol.find('SubPart/Mode').text = 'Normal'
    attribute = root.find('SymbolAttribute')
    extra = node('SymbolAttribute', {**DEFAULTS['SymbolAttribute'], 'Key': 'Extra', 'Value': 'IN',
                                   'Text': attribute.findtext('Text')}, 'extra')
    root.append(extra)
    add(root.find('Pin'), 'Attribute', 'extra')
    root.append(node('Rectangle', {'Position': POINT, 'Width': '2', 'Height': '1', 'Rotation': '0'}, 'board'))
    root.append(node('SymbolAttachment', {**DEFAULTS['SymbolAttachment'], 'Board': 'board',
                      'Source': 'data:text/plain;base64,RElTQQ=='}, 'attachment'))
    add(symbol.find('SubPart'), 'Shapes', 'attachment')
    yield Case('structure/symbol/attributes-attachment', serialize(root), False,
               'SubPart/Pin.Attribute/SymbolAttachment', '4001.22 §4.2.2/4.2.7/4.2.8')
    yield Case('structure/symbol/attachment-payload', serialize(root), False,
               'SymbolAttachment.Source', '4001.22 §4.2.7', limitation='仅投影Board占位框，附件载荷留在源XML')
    yield Case('structure/symbol/mode-metadata', serialize(root), False,
               'SubPart.Mode', '4001.22 §4.2.2', limitation='子件按静态单元投影，模式元数据告警省略')
    factory = load('fidelity_manufacturing_cases')
    root = parse(strict(factory.pad_source('circle', True), True))
    # 标准阵列中心使用无偏心孔形，避开正文未唯一规定的组合解释。
    set_field(next(n for n in root.findall('Circle2D') if n.findtext('ID') == 'hole'), 'CenterPoint', POINT)
    yield Case('structure/footprint/drill-tolerance', with_tolerance(serialize(root, True), True), True,
               'Drill/DrillFigure/HoleTolerance', '4001.23 §4.2.2.4–4.2.2.5')
    image = load('fidelity_image_cases')
    yield Case('structure/footprint/image', strict(image.image_source(), True), True,
               'FootprintImage', '4001.23 §4.1.2.7')
    attributes = load('fidelity_text_cases')
    yield Case('structure/footprint/attribute', strict(attributes.footprint_attribute_source(), True), True,
               'FootprintAttribute', '4001.23 §4.1.2.3')


def manufacturing_combinations():
    factory = load('fidelity_manufacturing_cases')
    for kind, plated, rotation in product(('circle', 'rectangle', 'oval'), (False, True), ('0', '.4')):
        root = parse(strict(factory.pad_source(kind, True), True))
        set_field(root.find('PadStack/Drill'), 'Plated', str(plated).lower())
        hole = next(n for n in root.findall('Circle2D') if n.findtext('ID') == 'hole')
        if kind == 'circle':
            set_field(hole, 'CenterPoint', POINT)
        else:
            root.remove(hole)
            shape = {'Position': {'X': '-.2', 'Y': '.3'}, 'Width': '.4', 'Height': '.6', 'Rotation': '0'}
            if kind == 'oval':
                shape.update(ChamferX='.2', ChamferY='.2', **{'Chamfer' + c: 'Elliptic' for c in ('UL', 'UR', 'LL', 'LR')})
            root.append(node('Rectangle', shape, 'hole'))
        for pad in root.findall('Pad'):
            set_field(pad, 'Rotation', rotation)
        yield Case(f'manufacturing/{kind}/plated-{int(plated)}/rotation-{rotation}', serialize(root, True), True,
                   'RegularPad/Drill', '4001.23 §4.2.2.3–4.2.2.5')
    for region, layer in product(('Fill', 'Keepin', 'Keepout'), ('TopLayer', 'BottomLayer', 'MultipleLayer')):
        supported = region != 'Fill' or layer in ('TopLayer', 'MultipleLayer')
        yield Case(f'region/{region}/{layer}', strict(factory.region_source(kind=region, layer=layer, hole=True), True),
                   True, 'FootprintRegion', '4001.23 §4.1.2.6', 'success' if supported else 'pending',
                   '' if supported else '尚无对应原生填充层映射')


def general_pad_cases():
    factory = load('test-general-pad')
    for index, corners in enumerate(product(('', 'Elliptic', 'LineSgement'), repeat=4)):
        raw = factory.source(factory.rectangle('body', corners=corners))
        yield Case(f'pad/corners/{index:02d}', strict(raw, True), True,
                   'RegularPad/Rectangle', '4001.11 §4.6 / 4001.23 §4.2.2.1')


def layer_role_cases():
    layers = ('TopLayer', 'BottomLayer', 'InnerLayer', 'MultipleLayer',
              'TopSolderMaskLayer', 'BottomSolderMaskLayer', 'TopPasteMaskLayer', 'BottomPasteMaskLayer')
    copper = {'TopLayer', 'BottomLayer', 'InnerLayer', 'MultipleLayer'}
    for layer, role in product(layers, ('regular', 'thermal', 'anti')):
        raw, _ = geometry_sample('Circle2D', 'regular')
        root = parse(raw)
        stack = root.find('PadStack')
        for item in list(stack.findall('LayerPadShape')):
            stack.remove(item)
        field = {'regular': 'RegularPad', 'thermal': 'ThermalPad', 'anti': 'AntiPad'}[role]
        current = {'Layer': layer, field: 'padshape'}
        if layer in ('TopLayer', 'MultipleLayer'):
            current.setdefault('RegularPad', 'padshape')
        else:
            add(stack, 'LayerPadShape', {'Layer': 'TopLayer', 'RegularPad': 'padshape'})
        add(stack, 'LayerPadShape', current)
        supported = role == 'regular' or layer in copper
        yield Case(f'layer-role/{layer}/{role}', serialize(root, True), True,
                   f'LayerPadShape/{layer}/{role}', '4001.23 表4/表13',
                   'success' if supported else 'pending', '' if supported else '非铜层负片尚无原生制造映射')


def boundary_cases():
    for value in ('.01', '1', '1000'):
        raw, fp = geometry_sample('Circle2D', 'symbol')
        root = parse(raw)
        set_field(root.find('Circle2D'), 'Radius', value)
        yield Case('boundary/circle/radius-' + value, serialize(root), fp, 'SymbolShape/Circle2D',
                   '4001.11 §4.6', transformed_from='geometry/symbol/Circle2D')
    for value in ('1.00000049', '1.00000051', '-1.00000049', '-1.00000051'):
        root = parse(baseline())
        set_field(root.find('Pin/Location'), 'X', value)
        yield Case('boundary/pin/grid-' + value, serialize(root), False, 'Pin.Location',
                   '4001.22 §4.2.8', transformed_from='base/symbol')
    for value in ('0', '1'):
        root = parse(baseline())
        set_field(root.find('Symbol'), 'IsHomogeneous', value)
        set_field(root.find('Pin'), 'PinVisible', value)
        yield Case('boundary/boolean/' + value, serialize(root), False, 'xs:boolean', '4001.11 §4')
    randomizer = random.Random(40012025)
    for index in range(16):
        angle = randomizer.uniform(-math.pi, math.pi)
        scale = randomizer.choice((.1, 1, 10))
        dx, dy = randomizer.uniform(-10, 10), randomizer.uniform(-10, 10)
        raw, fp = geometry_sample('LineSegment2D', 'line')
        root = parse(raw)
        line = root.find('LineSegment2D')
        for key, x in (('StartPoint', -1), ('EndPoint', 1)):
            set_field(line, key, {'X': format(dx + scale * x * math.cos(angle), '.15g'),
                                 'Y': format(dy + scale * x * math.sin(angle), '.15g')})
        yield Case(f'metamorphic/line/seed-40012025/{index:02d}', serialize(root, fp), fp,
                   'FootprintLine', '4001.11 §4.4–4.5', transformed_from='geometry/line/LineSegment2D')


def metamorphic_cases(cases):
    references = {'Shape', 'Shapes', 'Curve', 'Outline', 'Hole', 'FontDefinition', 'FontShape',
                  'Text', 'PinName', 'PinNumber', 'Attribute', 'Pad', 'PadStack',
                  'RegularPad', 'ThermalPad', 'AntiPad', 'HoleShape', 'Board', 'Source'}
    for base in (case for case in cases if case.identifier.startswith(('base/', 'structure/'))):
        root = parse(base.raw)
        ids = {n.findtext('ID') for n in root if n.find('ID') is not None}
        for item in root.iter():
            if item.tag == 'ID' or item.tag in references and item.text in ids:
                item.text = 'renamed_' + item.text
        yield replace(base, identifier=base.identifier + '/rename', raw=serialize(root, base.footprint),
                      transformed_from=base.identifier)
        root = parse(base.raw)
        root[:] = list(reversed(list(root)))
        yield replace(base, identifier=base.identifier + '/declaration-order', raw=serialize(root, base.footprint),
                      transformed_from=base.identifier)


def positive_cases():
    cases = [Case('base/symbol', baseline(), False, 'Symbol', '4001.22 §4'),
             Case('base/footprint', with_tolerance(baseline(True), True), True, 'Footprint', '4001.23 §4')]
    for factory in (enum_cases, legacy_cases, geometry_cases, glyph_cases, structure_cases,
                    manufacturing_combinations, general_pad_cases, layer_role_cases, boundary_cases):
        cases.extend(factory())
    cases.extend(metamorphic_cases(cases[:]))
    assert len({case.identifier for case in cases}) == len(cases), '场景ID重复'
    return cases
