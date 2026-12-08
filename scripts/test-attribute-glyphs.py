"""内嵌字体用于属性及引脚标签时，验收实际字形、可见性和电气值。"""
import copy
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, verify, read_tree
from verify_pad_fields import children, one

spec = importlib.util.spec_from_file_location('font_fixture', Path(__file__).with_name('test-embedded-fonts.py'))
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)


def source(fp=False, role='attribute', hidden=False, multi=False, transparent=False, mixed=False, dual=False, missing_style=False):
    raw = fixture.source(fp, hole=True, mirror=True, angle=.4, expansion=(-.1, .2, .1, -.1))
    kind = 'Footprint' if fp else 'Symbol'
    raw = raw.replace(f'{kind}Text>', f'{kind}Attribute>')
    raw = raw.replace('<Text>t</Text>', '<Text>t</Text><Key>Custom</Key><Value>字形 A</Value>' + ('<ValueVisible>false</ValueVisible>' if hidden else ''))
    if transparent: raw = raw.replace('224466FF', '22446600')
    if role != 'attribute':
        pin = '<SymbolAttribute><ID>num</ID><Key>Number</Key><Value>1</Value></SymbolAttribute><Pin><ID>pin</ID><PinName>g</PinName><PinNumber>num</PinNumber><ElectricalType>Passive</ElectricalType><Location><X>1</X><Y>1</Y></Location><PinLength>2</PinLength><Rotation>0</Rotation>'
        if role == 'extra':
            pin = pin.replace('<PinName>g</PinName>', '<PinName>num</PinName>') + '<Attribute>g</Attribute>'
        if role == 'hidden-pin': pin += '<PinVisible>false</PinVisible>'
        raw = raw.replace('</root>', pin + '</Pin></root>').replace('<Shapes>g</Shapes>', '<Shapes>pin</Shapes>')
    if multi:
        ref = 'g' if role == 'attribute' else 'pin'
        raw = raw.replace('</SubPart>', f'</SubPart><SubPart><Name>2</Name><Shapes>{ref}</Shapes></SubPart>')
    if mixed:
        raw = raw.replace('</root>', '<SymbolShape><ID>line</ID><Shape>r</Shape><LineWidth>.1</LineWidth><FillStyle>DiagonalGrid</FillStyle><FillLineWidth>.1</FillLineWidth></SymbolShape></root>')
        raw = raw.replace('<Shapes>g</Shapes>', '<Shapes>g</Shapes><Shapes>line</Shapes>')
    if dual:
        root = ET.fromstring(raw)
        for node in root.iter(): node.tag = node.tag.rsplit('}', 1)[-1]
        root.set('xmlns', NS)
        text = copy.deepcopy(root.find('Text2D'))
        text.find('ID').text = 'other-text'
        if dual != 'overlap': text.find('OriginPoint/X').text = '8'
        attribute = copy.deepcopy(root.find('SymbolAttribute'))
        attribute.find('ID').text = 'other-attribute'
        attribute.find('Key').text = 'Other'
        attribute.find('Text').text = 'other-text'
        attribute.find('FillColor').text = 'AA5500FF'
        root.extend([text, attribute])
        ET.SubElement(root.find('Symbol/SubPart'), 'Shapes').text = 'other-attribute'
        raw = ET.tostring(root, encoding='unicode')
    if missing_style:
        raw = raw.replace('<FontSize>2</FontSize>', '').replace('<FillColor>224466FF</FillColor>', '')
    return raw


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = tampered = 0
    with tempfile.TemporaryDirectory(prefix='disa-attribute-font-') as tmp:
        directory = Path(tmp)
        cases = [dict(fp=fp, hidden=h) for fp in (False, True) for h in (False, True)]
        cases += [dict(role=r, multi=m, hidden=h) for r in ('attribute', 'name', 'extra', 'hidden-pin') for m in (False, True) for h in (False, True)]
        cases += [dict(transparent=True)]
        cases += [dict(mixed=True), dict(mixed=True, multi=True)]
        cases += [dict(dual=True), dict(dual='overlap')]
        cases += [dict(role='name', missing_style=True, hidden=hidden) for hidden in (False, True)]
        for options in cases:
            fp = options.get('fp', False)
            src, out = directory / ('a.dfoo' if fp else 'a.dsym'), directory / ('a.gftp' if fp else 'a.gsym')
            src.write_text(source(**options), encoding='utf-8')
            out.unlink(missing_ok=True)
            run = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)], capture_output=True, encoding='utf-8')
            assert run.returncode == 0, (options, run.stdout)
            report = json.loads(run.stdout)
            native_label = not fp and options.get('role') in ('name', 'hidden-pin')
            if native_label:
                assert any(d['code'] == 'PIN_LABEL_FONT_APPROXIMATED' for d in report['diagnostics']) == (options['role'] == 'name')
            try: assert verify(out, [src])['ok']
            except ValueError as error: raise ValueError(f'{options}: {error}') from error
            passed += 1
            original = read_tree(out)
            if native_label:
                assert not any(children(u, 'text') or children(u, 'polyline') for u in children(one(original, 'symbol'), 'symbol'))
            omitted = not fp and options.get('role', 'attribute') == 'attribute' and options.get('hidden', False)
            if omitted:
                assert not any(children(u, 'text') or children(u, 'polyline') for u in children(one(original, 'symbol'), 'symbol'))
            for mode in ('definition', 'ownership', 'value', 'show', 'geometry', 'pin-binding', 'color', 'label-size', 'label-face', 'label-color'):
                if mode == 'definition' and not fp:
                    continue
                tree = copy.deepcopy(original)
                owner = tree if fp else children(tree, 'symbol')[0]
                if mode.startswith('label-'):
                    if not native_label: continue
                    pin = next(p for unit in children(owner, 'symbol') for p in children(unit, 'pin'))
                    label = one(pin, 'name')
                    if not children(label, 'effects'): label.append(['effects', ['font']])
                    font = one(one(label, 'effects'), 'font')
                    if mode == 'label-size':
                        if children(font, 'size'): one(font, 'size')[1] = '99'
                        else: font.append(['size', '99', '99'])
                    elif mode == 'label-face': font.append(['face', 'WrongFont'])
                    elif children(font, 'color'): one(font, 'color')[1] = '255'
                    else: font.append(['color', '255', '0', '0', '1'])
                elif mode in ('definition', 'ownership', 'value') and fp:
                    suffix = {'definition': '/EmbeddedFont/FontSubsetting/Width', 'ownership': '/Target', 'value': '/Value'}[mode]
                    prop = next(p for p in children(owner, 'property') if '/FootprintAttribute/g/' in p[1] and p[1].endswith(suffix))
                    prop[2] = '-' if mode == 'ownership' else prop[2] + 'changed'
                elif omitted and mode in ('ownership', 'value'):
                    if mode == 'value': continue
                    children(owner, 'symbol')[0].append(['text', '字形 A', ['at', '0', '0', '0'], ['effects', 'hide']])
                elif mode in ('ownership', 'value'):
                    pending = [owner]
                    while pending:
                        node = pending.pop()
                        if node[0] in ('text', 'name') and node[1] == '字形 A':
                            break
                        pending.extend(n for n in node if isinstance(n, list))
                    else:
                        raise AssertionError(options)
                    if mode == 'value': node[1] += 'changed'
                    else: children(owner, 'symbol')[0].append(copy.deepcopy(node))
                elif mode == 'pin-binding':
                    if fp or options.get('role', 'attribute') in ('attribute', 'extra'): continue
                    pin = next(p for unit in children(owner, 'symbol') for p in children(unit, 'pin'))
                    one(pin, 'name')[1] = 'other-pin'
                elif mode == 'color':
                    if fp: continue
                    polygons = [p for unit in children(owner, 'symbol') for p in children(unit, 'polyline')
                                if children(one(p, 'fill'), 'color')]
                    if not polygons: continue
                    one(one(polygons[0], 'fill'), 'color')[1] = '255'
                else:
                    pending = [owner]
                    found = False
                    while pending:
                        node = pending.pop()
                        if mode == 'show' and node[0] in ('effects', 'fp_text') and 'hide' in node:
                            node.remove('hide'); found = True; break
                        if mode == 'geometry' and node[0] in ('xy', 'start') and len(node) == 3:
                            node[1] = str(float(node[1]) + .2); found = True; break
                        pending.extend(n for n in node if isinstance(n, list))
                    if not found: continue
                out.write_text(fixture.expression(tree), encoding='utf-8')
                try: verify(out, [src])
                except ValueError: tampered += 1
                else: raise AssertionError(f'未检出属性字形篡改 {options}/{mode}')
        for hidden in (False, True):
            raw = source(hidden=hidden).replace('<Key>Custom</Key>', '<Key>Value</Key>')
            src, out = directory / 'value.dsym', directory / 'value.gsym'
            src.write_text(raw, encoding='utf-8')
            run = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)],
                                 capture_output=True, encoding='utf-8')
            assert run.returncode == 0, run.stdout
            warnings = [d['code'] for d in json.loads(run.stdout)['diagnostics']]
            assert ('GSYM_VALUE_FONT_APPROXIMATED' in warnings) == (not hidden)
            owner = one(read_tree(out), 'symbol')
            prop = next(p for p in children(owner, 'property') if p[1] == 'Value')
            assert prop[2] == 'glyph' and ('hide' in one(prop, 'effects')) == hidden
            assert not any(children(u, 'polyline') for u in children(owner, 'symbol')), '不能绘制旧 Value 的字形'
            assert verify(out, [src])['ok']
            passed += 1
        print(json.dumps(dict(passed=passed, tamperingDetected=tampered)))


if __name__ == '__main__': main()
