"""引脚引用标签只输出原生字段；同文独立说明、显隐与布局降级分别验收。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def source(hidden_names=(), hidden_numbers=(), hidden_pins=(), positioned=True,
           mixed=False, empty=False, note=True, zero_hidden=False):
    root = ET.Element('root', xmlns=NS)

    def node(parent, tag, value):
        ET.SubElement(parent, tag).text = str(value)

    names = ('abcd', 'bcda', 'cdab', 'dabc', 'aabb', 'bbcc', 'ccdd', 'ddaa')
    for i, name in enumerate(names):
        for role, value in (('n', name), ('v', str(i + 1))):
            text = ET.SubElement(root, 'Text2D')
            node(text, 'ID', role + str(i) + 't')
            node(text, 'Text', '' if empty else value)
            node(text, 'FontSize', 0 if zero_hidden and i == 0 and role == 'n' else 1)
            position = ET.SubElement(text, 'OriginPoint')
            node(position, 'X', 1 if role == 'n' else -1)
            node(position, 'Y', i)
            attribute = ET.SubElement(root, 'SymbolAttribute')
            node(attribute, 'ID', role + str(i))
            node(attribute, 'Key', 'Name' if role == 'n' else 'Number')
            node(attribute, 'Value', '' if empty else value)
            node(attribute, 'KeyVisible', 'false')
            node(attribute, 'ValueVisible', 'false' if i in (hidden_names if role == 'n' else hidden_numbers) else 'true')
            if positioned and not (mixed and i == 0): node(attribute, 'Text', role + str(i) + 't')
        pin = ET.SubElement(root, 'Pin')
        for key, value in (('ID', 'p' + str(i)), ('PinName', 'n' + str(i)), ('PinNumber', 'v' + str(i)),
                           ('PinLength', 1), ('Rotation', 0), ('ElectricalType', 'Passive'), ('PinVisible', 'false' if i in hidden_pins else 'true')):
            node(pin, key, value)
        position = ET.SubElement(pin, 'Location')
        node(position, 'X', 0)
        node(position, 'Y', 0)
    if note:
        text = ET.SubElement(root, 'SymbolText')
        node(text, 'ID', 'note')
        node(text, 'Text', 'n0t')
    symbol = ET.SubElement(root, 'Symbol')
    node(symbol, 'ID', 's')
    node(symbol, 'Name', 'ASIC')
    part = ET.SubElement(symbol, 'SubPart')
    node(part, 'Name', 1)
    for i in range(8): node(part, 'Shapes', 'p' + str(i))
    if note: node(part, 'Shapes', 'note')
    return ET.tostring(root, encoding='unicode')


def expression(node):
    return '(' + ' '.join(expression(n) for n in node) + ')' if isinstance(node, list) else json.dumps(node, ensure_ascii=False)


def main():
    cli = Path(sys.argv[1]).resolve()
    all_pins = tuple(range(8))
    cases = [({}, False, False), ({'positioned': False}, False, False), ({'mixed': True}, False, False),
             ({'hidden_names': all_pins}, True, False), ({'hidden_numbers': all_pins}, False, True),
             ({'hidden_names': all_pins, 'hidden_numbers': all_pins}, True, True),
             ({'hidden_names': (0,), 'hidden_numbers': (1,)}, False, False),
             ({'hidden_pins': all_pins}, False, False), ({'empty': True}, False, False),
             ({'hidden_names': tuple(range(7)), 'hidden_pins': (7,)}, True, False),
             ({'hidden_names': all_pins, 'note': False, 'zero_hidden': True}, True, False)]
    mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-pin-ownership-') as directory:
        src, out = Path(directory) / 'case.dsym', Path(directory) / 'case.gsym'
        for options, names_hidden, numbers_hidden in cases:
            xml = source(**options)
            src.write_text(xml, encoding='utf-8')
            run = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)], capture_output=True, text=True)
            report = json.loads(run.stdout)
            assert run.returncode == 0 and report['ok'], report
            tree = read_tree(out)
            owner = one(tree, 'symbol')
            units = children(owner, 'symbol')
            pins = [p for u in units for p in children(u, 'pin')]
            texts = [t for u in units for t in children(u, 'text')]
            assert len(pins) == 8 and len(texts) == (1 if options.get('note', True) else 0)
            if texts:
                assert texts[0][1] == ('' if options.get('empty') else 'abcd'), '同源同文独立说明必须保留'
            if options.get('zero_hidden'):
                assert one(one(one(one(pins[0], 'name'), 'effects'), 'font'), 'size')[1:] == ['0', '0']
            for key, expected in (('pin_names', names_hidden), ('pin_numbers', numbers_hidden)):
                actual = children(owner, key)
                assert bool(actual and 'hide' in actual[0]) == expected
            warnings = [d for d in report['diagnostics'] if d['code'] == 'PIN_LABEL_VISIBILITY_APPROXIMATED']
            assert len(warnings) == (2 if options.get('hidden_names') == (0,) else 0), report
            verify(out, [src])
            for mutation in ('extra-text', 'wrong-owner', 'missing-number', 'hide-names'):
                altered = copy.deepcopy(tree)
                altered_owner = one(altered, 'symbol')
                altered_units = children(altered_owner, 'symbol')
                altered_pins = [p for u in altered_units for p in children(u, 'pin')]
                if mutation == 'extra-text':
                    altered_units[-1].append(['text', one(altered_pins[0], 'name')[1], ['at', '1', '0', '0']])
                elif mutation == 'wrong-owner': one(altered_pins[0], 'name')[1] = 'OTHER'
                elif mutation == 'missing-number': altered_pins[0].remove(one(altered_pins[0], 'number'))
                else:
                    display = one(altered_owner, 'pin_names')
                    display.remove('hide') if 'hide' in display else display.append('hide')
                out.write_text(expression(altered), encoding='utf-8')
                try: verify(out, [src])
                except ValueError: mutations += 1
                else: raise AssertionError(f'未检出标签篡改: {options}/{mutation}')
            assert src.read_text(encoding='utf-8') == xml
    print(f'引脚标签归属验收通过：{len(cases)} 成功、{mutations} 篡改检出')


if __name__ == '__main__': main()
