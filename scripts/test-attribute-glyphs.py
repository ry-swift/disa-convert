"""内嵌字体用于属性及引脚标签时，验收实际字形、可见性和电气值。"""
import copy
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import verify, read_tree
from verify_pad_fields import children

spec = importlib.util.spec_from_file_location('font_fixture', Path(__file__).with_name('test-embedded-fonts.py'))
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)


def source(fp=False, role='attribute', hidden=False, multi=False, transparent=False, mixed=False):
    raw = fixture.source(fp, hole=True, mirror=True, angle=.4, expansion=(-.1, .2, .1, -.1))
    kind = 'Footprint' if fp else 'Symbol'
    raw = raw.replace(f'{kind}Text>', f'{kind}Attribute>')
    raw = raw.replace('<Text>t</Text>', '<Text>t</Text><Key>Custom</Key><Value>字形 A</Value>' + ('<ValueVisible>false</ValueVisible>' if hidden else ''))
    if transparent: raw = raw.replace('224466FF', '22446600')
    if role != 'attribute':
        pin = '<SymbolAttribute><ID>num</ID><Key>Number</Key><Value>1</Value></SymbolAttribute><Pin><ID>pin</ID><PinName>g</PinName><PinNumber>num</PinNumber><ElectricalType>Passive</ElectricalType><Location><X>1</X><Y>1</Y></Location><PinLength>2</PinLength>'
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
        for options in cases:
            fp = options.get('fp', False)
            src, out = directory / ('a.dfoo' if fp else 'a.dsym'), directory / ('a.gftp' if fp else 'a.gsym')
            src.write_text(source(**options), encoding='utf-8')
            out.unlink(missing_ok=True)
            run = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)], capture_output=True, encoding='utf-8')
            assert run.returncode == 0, (options, run.stdout)
            try: assert verify(out, [src])['ok']
            except ValueError as error: raise ValueError(f'{options}: {error}') from error
            passed += 1
            original = read_tree(out)
            for mode in ('definition', 'ownership', 'value', 'show', 'geometry', 'pin-binding'):
                tree = copy.deepcopy(original)
                owner = tree if fp else children(tree, 'symbol')[0]
                if mode in ('definition', 'ownership', 'value'):
                    suffix = {'definition': '/EmbeddedFont/FontSubsetting/Width', 'ownership': '/Target', 'value': '/Value'}[mode]
                    prop = next(p for p in children(owner, 'property') if f'/{"Footprint" if fp else "Symbol"}Attribute/g/' in p[1] and p[1].endswith(suffix))
                    prop[2] = '-' if mode == 'ownership' else prop[2] + 'changed'
                elif mode == 'pin-binding':
                    if fp or options.get('role', 'attribute') in ('attribute', 'extra'): continue
                    from verify_semantic_properties import _resolve_path
                    prop = next(p for p in children(owner, 'property') if '/SymbolAttribute/g/Target' in p[1])
                    paths = prop[2].split(' ')
                    omitted = next(p for p in paths if _resolve_path(owner, p)[0] == 'name')
                    prop[2] = ' '.join(p for p in paths if p != omitted) or '-'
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
        print(json.dumps(dict(passed=passed, tamperingDetected=tampered)))


if __name__ == '__main__': main()
