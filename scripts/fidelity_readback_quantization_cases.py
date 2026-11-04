"""检查矩形等价端点及多单元文本量化，防止放宽归属校验。"""
import copy
import math
from xml.etree import ElementTree as ET

from verify_disa_semantics import check_symbol_units
from verify_semantic_properties import _bind_geometry, semantic_property_prefix


def run():
    shape = ET.fromstring('<SymbolShape><Shape>r</Shape></SymbolShape>')
    rect = ET.fromstring('<Rectangle><Position><X>1</X><Y>5</Y></Position><Width>3</Width><Height>2</Height></Rectangle>')
    objects = {'r': rect}
    for start, end in ((('1', '5'), ('4', '3')), (('1', '3'), ('4', '5')), (('4', '5'), ('1', '3'))):
        _bind_geometry(['rectangle', ['start', *start], ['end', *end]], shape, objects, {})
    try:
        _bind_geometry(['rectangle', ['start', '1', '3'], ['end', '4.01', '5']], shape, objects, {})
    except ValueError:
        pass
    else:
        raise AssertionError('矩形边界变化必须被拒绝')

    root = ET.fromstring('<root><Text2D><ID>a</ID><OriginPoint><X>1.2345678</X><Y>-2.3456782</Y></OriginPoint>'
                         '<Rotation>0.123456789</Rotation><Text>A</Text></Text2D>'
                         '<Text2D><ID>b</ID><OriginPoint><X>-1.2345678</X><Y>2.3456782</Y></OriginPoint>'
                         '<Text>B</Text></Text2D><Symbol><ID>s</ID><Name>S</Name>'
                         '<SubPart><Shapes>a</Shapes></SubPart><SubPart><Shapes>b</Shapes></SubPart></Symbol></root>')
    symbol = root.find('Symbol')
    objects = {node.findtext('ID'): node for node in root}
    prefix = semantic_property_prefix(root, symbol)
    angle = str(math.floor(0.123456789 * 180 / math.pi * 10 * 10000 + 0.5) / 10000)
    target = ['symbol', 'S', *[['property', key, value, ['id', str(i)], ['effects'] + (['hide'] if i != 1 else [])]
                              for i, (key, value) in enumerate((('Reference', ''), ('Value', 'S'), ('Footprint', ''), ('Datasheet', '')))],
              ['symbol', 'S_1_1', ['text', 'A', ['at', '1.234568', '-2.345678', angle], ['effects']]],
              ['symbol', 'S_2_1', ['text', 'B', ['at', '-1.234568', '2.345678', '0'], ['effects']]]]
    check_symbol_units(target, symbol, objects, prefix)
    objects['a'].find('OriginPoint/X').text = '0.0000004999999999999999'
    objects['a'].find('OriginPoint/Y').text = '-0.0000005'
    boundary = copy.deepcopy(target)
    boundary[-2][2][2] = ['at', '0', '-0.000001', angle]
    check_symbol_units(boundary, symbol, objects, prefix)
    objects['a'].find('OriginPoint/X').text = '1.2345678'
    objects['a'].find('OriginPoint/Y').text = '-2.3456782'
    for field, value in ((1, 'WRONG'), (2, ['at', '1.234569', '-2.345678', angle]),
                         (2, ['at', '1.234568', '-2.345678', '0']), (3, ['effects', 'hide'])):
        changed = copy.deepcopy(target)
        changed[-2][2][field] = value
        try:
            check_symbol_units(changed, symbol, objects, prefix)
        except ValueError:
            pass
        else:
            raise AssertionError('文本内容、坐标、角度或可见性篡改必须被拒绝')
    changed = copy.deepcopy(target)
    changed[-2][2], changed[-1][2] = changed[-1][2], changed[-2][2]
    try:
        check_symbol_units(changed, symbol, objects, prefix)
    except ValueError:
        pass
    else:
        raise AssertionError('交换子单元文本必须被拒绝')
