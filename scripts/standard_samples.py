"""严格样本的显式取值；这些是合成输入，不是生产解析器的缺省规则。"""
from copy import deepcopy
from pathlib import Path
import re
from lxml import etree as ET

from standard_schema import canonicalize

REPO = Path(__file__).resolve().parent.parent
POINT = {'X': '0', 'Y': '0'}
AXIS = {'X': '1', 'Y': '0'}
FONT = {'Align': 'BottomLeft', 'CharSpace': '0', 'FontFamily': 'default',
        'Italic': 'false', 'LineSpace': '0', 'Overline': 'false',
        'Strikenout': 'false', 'Underline': 'false', 'Weight': '0', 'Width': '0'}
DEFAULTS = {
    'FontDefinition': FONT,
    'Rectangle': {'Position': POINT, 'Rotation': '0'},
    'Circle2D': {'CenterPoint': POINT},
    'Ellipse2D': {'CenterPoint': POINT, 'AxisX': AXIS},
    'EllipticArc2D': {'CenterPoint': POINT, 'AxisX': AXIS},
    'Arc2D': {'CenterPoint': POINT},
    'NGON': {'CenterPoint': POINT, 'Rotation': '0', 'IsCircumscribed': 'true'},
    'Symbol': {'IsHomogeneous': 'false', 'Purpose': 'Component'},
    'Footprint': {'Purpose': 'Component'},
    'SymbolShape': {'Depth': '0', 'FillColor': '224466FF', 'FillLineWidth': '.1',
                    'FillStyle': 'None', 'FillVisible': 'false', 'LineColor': '112233FF',
                    'LineStyle': 'Solid', 'LineVisible': 'true', 'LineWidth': '.1', 'Mirror': 'false'},
    'SymbolAttribute': {'Depth': '0', 'FillColor': '112233FF', 'KeyVisible': 'false',
                        'ValueVisible': 'true', 'Value': ''},
    'SymbolText': {'Depth': '0', 'FillColor': '112233FF'},
    'SymbolAttachment': {'Depth': '0', 'KeepRatio': 'false', 'Mirror': 'false'},
    'Pin': {'Depth': '0', 'PinColor': '000000FF', 'PinVisible': 'true', 'PinShape': 'Line'},
    'FootprintAttribute': {'Depth': '0', 'KeyVisible': 'false', 'ValueVisible': 'true', 'Value': ''},
    'FootprintText': {'Depth': '0'}, 'FootprintLine': {'Depth': '0'},
    'FootprintRegion': {'Depth': '0'}, 'FootprintImage': {'Depth': '0'},
    'Text2D': {'FontSize': '1', 'Mirror': 'false', 'OriginPoint': POINT, 'Rotation': '0'},
}


def node(tag, values=None, identifier=None):
    result = ET.Element(tag)
    if identifier is not None:
        add(result, 'ID', identifier)
    for key, value in (values or {}).items():
        add(result, key, value)
    return result


def add(parent, key, value):
    if isinstance(value, list):
        for item in value:
            add(parent, key, item)
        return
    child = ET.SubElement(parent, key)
    if isinstance(value, dict):
        for field, item in value.items():
            add(child, field, item)
    else:
        child.text = str(value)
    return child


def set_field(parent, key, value):
    old = parent.find(key)
    if old is not None:
        parent.remove(old)
    return add(parent, key, value)


def parse(raw):
    parser = ET.XMLParser(resolve_entities=False, no_network=True, load_dtd=False)
    root = ET.fromstring(raw.encode() if isinstance(raw, str) else raw, parser)
    for item in root.iter():
        if isinstance(item.tag, str):
            item.tag = ET.QName(item).localname
    ET.cleanup_namespaces(root)
    return root


def serialize(root, footprint=False):
    return ET.tostring(canonicalize(root, 23 if footprint else 22), encoding='utf-8')


def prune_unused(root):
    references = {'Shape', 'Shapes', 'Curve', 'Outline', 'Hole', 'FontDefinition', 'FontShape',
                  'Text', 'PinName', 'PinNumber', 'Attribute', 'Pad', 'PadStack',
                  'RegularPad', 'ThermalPad', 'AntiPad', 'HoleShape', 'Board', 'Source'}
    by_id = {item.findtext('ID'): item for item in root if item.find('ID') is not None}
    pending = [item for item in root if item.tag in ('Symbol', 'Footprint')]
    used = set()
    while pending:
        item = pending.pop()
        key = item.findtext('ID')
        if key in used:
            continue
        used.add(key)
        pending.extend(by_id[c.text] for c in item.iter()
                       if c.tag in references and c.text in by_id)
    for item in list(root):
        if item.findtext('ID') not in used:
            root.remove(item)


def complete_fixture(raw, footprint=False):
    """把历史工厂改造成明确声明的测试输入；每个新增取值均进入报告。"""
    root, changes = parse(raw), []
    renamed = {item.findtext('ID'): f'_strict_id{index}' for index, item in enumerate(root)
               if item.find('ID') is not None and
               not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_.-]*', item.findtext('ID', ''))}
    references = {'Shape', 'Shapes', 'Curve', 'Outline', 'Hole', 'FontDefinition', 'FontShape',
                  'PinName', 'PinNumber', 'Attribute', 'Pad', 'PadStack', 'RegularPad',
                  'ThermalPad', 'AntiPad', 'HoleShape', 'Board', 'Source'}
    for item in root.iter():
        reference = item.tag in references or item.tag == 'Text' and item.getparent().tag in (
            'SymbolAttribute', 'SymbolText', 'FootprintAttribute', 'FootprintText')
        if (item.tag == 'ID' or reference) and item.text in renamed:
            previous = item.text
            item.text = renamed[previous]
            changes.append(f'测试标识符一致重命名: {previous} → {item.text}')
    identifiers = {item.findtext('ID') for item in root}
    def identifier(prefix):
        candidate, index = prefix, 0
        while candidate in identifiers:
            index += 1
            candidate = prefix + str(index)
        identifiers.add(candidate)
        return candidate
    def fill(item, key, value):
        if item.find(key) is None:
            add(item, key, value)
            changes.append(f'{item.tag}[{item.findtext("ID", "")}].{key}')
    def font():
        key = '_strict_font'
        found = next((item for item in root if item.findtext('ID') == key), None)
        if found is None:
            root.append(node('FontDefinition', FONT, identifier(key)))
        elif found.tag != 'FontDefinition':
            key = identifier(key)
            root.append(node('FontDefinition', FONT, key))
        return key
    def text(value):
        key = identifier('_strict_text')
        root.append(node('Text2D', {**DEFAULTS['Text2D'], 'FontDefinition': font(), 'Text': value}, key))
        return key
    for item in list(root):
        for key, value in DEFAULTS.get(item.tag, {}).items():
            fill(item, key, value)
        if item.tag == 'Text2D':
            fill(item, 'FontDefinition', font())
        if item.tag in ('SymbolAttribute', 'FootprintAttribute') and item.find('Text') is None:
            shown = item.findtext('Key', '') if item.findtext('ValueVisible') == 'false' else item.findtext('Value', '')
            fill(item, 'Text', text(shown))
        if item.tag == 'Pin':
            for field, value in (('PinName', 'P'), ('PinNumber', '1')):
                if item.find(field) is None:
                    key = identifier('_strict_' + field)
                    root.append(node('SymbolAttribute', {**DEFAULTS['SymbolAttribute'],
                        'Key': 'Pin Name' if field == 'PinName' else 'Pin Number',
                        'Value': value, 'Text': text(value)}, key))
                    fill(item, field, key)
    return serialize(root, footprint), changes


def baseline(footprint=False):
    name = 'standard-smd.dfoo' if footprint else 'standard-symbol.dsym'
    return complete_fixture((REPO / 'cpp/tests/fixtures' / name).read_bytes(), footprint)[0]


def geometry_objects():
    """选择无争议尺寸和引用，曲线本身与闭合面角色分别测试。"""
    return [
        node('Rectangle', {'Position': {'X': '-2', 'Y': '2'}, 'Width': '4', 'Height': '4', 'Rotation': '0'}, 'r'),
        node('Circle2D', {'CenterPoint': POINT, 'Radius': '.5'}, 'c'),
        node('LineSegment2D', {'StartPoint': {'X': '-1', 'Y': '0'}, 'EndPoint': {'X': '1', 'Y': '0'}}, 'l'),
        node('Arc2D', {'CenterPoint': POINT, 'Radius': '1', 'StartAngle': '0', 'EndAngle': '1.5'}, 'a'),
        node('BezierCurve2D', {'ControlPoint': [{'X': '-1', 'Y': '0'}, {'X': '0', 'Y': '1'}, {'X': '1', 'Y': '0'}]}, 'b'),
        node('Ellipse2D', {'AxisX': AXIS, 'CenterPoint': POINT, 'RadiusX': '2', 'RadiusY': '1'}, 'e'),
        node('EllipticArc2D', {'AxisX': AXIS, 'CenterPoint': POINT, 'RadiusX': '2', 'RadiusY': '1',
                             'StartAngle': '0', 'EndAngle': '1.5'}, 'ea'),
        node('NGON', {'CenterPoint': POINT, 'IsCircumscribed': 'true', 'Radius': '1', 'Rotation': '0', 'Sides': '5'}, 'n'),
        node('Polycurve2D', {'Curve': ['l']}, 'pc'),
        node('Polygon2D', {'Outline': 'r', 'Hole': ['c']}, 'face'),
        node('Donut', {'CenterPoint': POINT, 'InnerRadius': '.25', 'OuterRadius': '1'}, 'donut'),
        node('Stroke', {'Curve': 'l', 'Width': '.2'}, 'stroke'),
    ]


def geometry_sample(kind, role, *, width='.2', angle='0'):
    footprint = role != 'symbol'
    root = node('root')
    root.extend(deepcopy(geometry_objects()))
    chosen = {'Rectangle': 'r', 'Circle2D': 'c', 'LineSegment2D': 'l', 'Arc2D': 'a',
              'BezierCurve2D': 'b', 'Ellipse2D': 'e', 'EllipticArc2D': 'ea', 'NGON': 'n',
              'Polycurve2D': 'pc', 'Polygon2D': 'face', 'Donut': 'donut', 'Stroke': 'stroke'}[kind]
    if role == 'symbol':
        root.append(node('SymbolShape', {**DEFAULTS['SymbolShape'], 'Shape': chosen}, 'shape'))
        root.append(node('Symbol', {**DEFAULTS['Symbol'], 'Name': kind,
            'SubPart': {'Name': '1', 'Shapes': ['shape']}}, 's'))
    elif role in ('regular', 'thermal', 'anti'):
        if kind in ('Ellipse2D', 'NGON'):
            root.append(node('Polygon2D', {'Outline': chosen}, 'targetface'))
            chosen = 'targetface'
        root.append(node('PadShape', {'Shape': chosen}, 'padshape'))
        root.append(node('PadShape', {'Shape': 'r'}, 'regular'))
        layer = {'Layer': 'TopLayer', 'RegularPad': 'padshape' if role == 'regular' else 'regular'}
        if role != 'regular':
            layer['ThermalPad' if role == 'thermal' else 'AntiPad'] = 'padshape'
        root.append(node('PadStack', {'Name': kind, 'PadStackType': 'SMDPad', 'LayerPadShape': layer}, 'stack'))
        root.append(node('Pad', {'Location': POINT, 'Rotation': angle, 'PadNumber': '1', 'PadStack': 'stack'}, 'pad'))
        root.append(node('Footprint', {'Name': kind, 'Purpose': 'Component', 'Pad': ['pad']}, 'fp'))
    elif role == 'line':
        root.append(node('FootprintLine', {'Depth': '0', 'Layer': 'TopSilkscreenLayer',
                    'LineWidth': '.1', 'Shape': chosen}, 'line'))
        root.append(node('Footprint', {'Name': kind, 'Purpose': 'Component', 'Shapes': ['line']}, 'fp'))
    else:
        if kind not in ('Polygon2D', 'Donut', 'Stroke'):
            root.append(node('Polygon2D', {'Outline': chosen}, 'targetface'))
            chosen = 'targetface'
        root.append(node('FootprintRegion', {'Depth': '0', 'Layer': 'TopLayer',
                    'RegionType': 'Fill', 'Shape': chosen}, 'region'))
        root.append(node('Footprint', {'Name': kind, 'Purpose': 'Component', 'Shapes': ['region']}, 'fp'))
    # 不相关对象不应使一个角色的合法性依赖另一个角色的投影支持。
    for item in root.findall('Stroke'):
        set_field(item, 'Width', width)
    prune_unused(root)
    return serialize(root, footprint), footprint


def with_tolerance(raw, footprint=False):
    root = parse(raw)
    for tag in (('Footprint', 'PadShape', 'PadStack') if footprint else ('Symbol',)):
        for item in root.findall(tag):
            add(item, 'Tolerance', {'IsZero': 'false', 'LimitsValue': '.001', 'ToleranceType': 'DistanceTolerance'})
    return serialize(root, footprint)
