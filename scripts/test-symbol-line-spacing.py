"""单行行距不改变原生几何；多行及属性实际值必须由转换和独立回读共同拒绝。"""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, verify, read_tree, children


def source(spacing='1', text='TEXT', property_value='PROPERTY', name='NAME', number='1',
           character='0', graphic=True, shared=None):
    root = ET.Element('root', xmlns=NS)

    def fields(parent, values):
        for key, value in values.items(): ET.SubElement(parent, key).text = str(value)

    fields(ET.SubElement(root, 'FontDefinition'), {'ID': 'f', 'FontFamily': 'Arial', 'Weight': '0',
                                                  'CharSpace': character, 'LineSpace': spacing})

    def add_text(identity, value):
        node = ET.SubElement(root, 'Text2D')
        fields(node, {'ID': identity, 'FontDefinition': 'f', 'FontSize': 2, 'Text': value})
        fields(ET.SubElement(node, 'OriginPoint'), {'X': 1, 'Y': 2})

    add_text('t', text)
    fields(ET.SubElement(root, 'SymbolText'), {'ID': 'g', 'Text': 't'})
    for identity, key, value in (('a', 'Note', property_value), ('n', 'PinName', name), ('v', 'PinNumber', number)):
        fields(ET.SubElement(root, 'SymbolAttribute'), {'ID': identity, 'Key': key, 'Value': value, 'Text': 't'})
    pin = ET.SubElement(root, 'Pin')
    fields(pin, {'ID': 'p', 'PinName': 'n', 'PinNumber': 'v', 'PinLength': 1, 'ElectricalType': 'Passive', 'Rotation': 0})
    fields(ET.SubElement(pin, 'Location'), {'X': 0, 'Y': 0})
    owner = ET.SubElement(root, 'Symbol')
    fields(owner, {'ID': 's', 'Name': 'spacing'})
    part = ET.SubElement(owner, 'SubPart'); fields(part, {'Name': '1'})
    for identity in (('g', 'a', 'p') if graphic else ('a', 'p')): fields(part, {'Shapes': identity})
    if shared is not None:
        add_text('t2', shared)
        fields(ET.SubElement(root, 'SymbolText'), {'ID': 'g2', 'Text': 't2'})
        fields(part, {'Shapes': 'g2'})
    return ET.tostring(root, encoding='unicode')


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = blocked = readback_rejected = 0
    with tempfile.TemporaryDirectory(prefix='disa-symbol-line-spacing-') as tmp:
        src, out = Path(tmp) / 'case.dsym', Path(tmp) / 'case.gsym'

        def run(raw):
            src.write_text(raw, encoding='utf-8')
            process = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)],
                                     capture_output=True, encoding='utf-8')
            return process, json.loads(process.stdout)

        def accepted(raw):
            nonlocal passed
            process, report = run(raw)
            assert process.returncode == 0 and report['ok'], report
            assert verify(out, [src])['ok']
            passed += 1
            native = read_tree(out)
            for symbol in children(native, 'symbol'):
                symbol[:] = [n for n in symbol if not (isinstance(n, list) and n and n[0] == 'property' and n[1].startswith('DISA.Semantics/'))]
            return native

        def refused(raw, code='TARGET_SEMANTICS_UNCONFIRMED'):
            nonlocal blocked
            out.write_bytes(b'KEEP')
            process, report = run(raw)
            assert process.returncode != 0 and not report['ok'] and out.read_bytes() == b'KEEP', report
            assert code is None or any(d['severity'] == 'blocking' and d['code'] == code for d in report['diagnostics']), report
            blocked += 1

        def verifier_refuses(raw):
            nonlocal readback_rejected
            src.write_text(raw, encoding='utf-8')
            try: verify(out, [src])
            except ValueError: readback_rejected += 1
            else: raise AssertionError('独立回读未检出非零行距的多行或不支持间距')

        baseline = accepted(source('0'))
        for spacing in ('.25', '1', '2', '1e300'):
            assert accepted(source(spacing)) == baseline, '单行不应改变原生几何或增添行距节点'
        # 仅属性消费的 Text2D 是排版来源，真正显示的是 Value。
        accepted(source('2', text='PLACEHOLDER\nMULTILINE', graphic=False))
        for separator in ('\n', '\r', '\x85', '\u2028', '\u2029'):
            value = 'FIRST' + separator + 'SECOND'
            for role in ('text', 'property_value', 'name', 'number', 'shared'):
                options = {role: value}
                raw = source('2', **options)
                refused(raw)
                accepted(source('0', **options))
                verifier_refuses(raw)
        for spacing, code in (('-.25', 'TARGET_SEMANTICS_UNCONFIRMED'), ('NaN', 'INVALID_DISA_NUMBER'),
                              ('INF', 'INVALID_DISA_NUMBER'), ('-INF', 'INVALID_DISA_NUMBER'),
                              ('1e999', 'INVALID_DISA_NUMBER')):
            refused(source(spacing), code)
            accepted(source('0'))
            verifier_refuses(source(spacing))
        refused(source(character='.2'))
        accepted(source('0'))
        verifier_refuses(source(character='.2'))
        for control in ('\v', '\f'): refused(source(text='A' + control + 'B'), None)

        spec = importlib.util.spec_from_file_location('spacing_embedded', Path(__file__).with_name('test-embedded-fonts.py'))
        embedded = importlib.util.module_from_spec(spec); spec.loader.exec_module(embedded)
        for spacing in ('2', '-.25'):
            accepted(embedded.source(styles=f'<LineSpace>{spacing}</LineSpace>').replace('字形 A', '字形 A&#10;B'))
    print(json.dumps({'passed': passed, 'blocked': blocked, 'readbackRejected': readback_rejected}, ensure_ascii=False))


if __name__ == '__main__': main()
