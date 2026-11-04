"""标准合法合成源与独立回读：模式、同质性、非电气用途及附加引脚属性。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.sax.saxutils import escape

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, read_tree, verify, children, one


def expression(node):
    return '(' + ' '.join(expression(n) for n in node) + ')' if isinstance(node, list) else json.dumps(str(node), ensure_ascii=False)


def symbol(mode=None, homogeneous=None, purpose='Component', extra=False, multi=False):
    attrs = '<SymbolAttribute><ID>n</ID><Key>Pin Name</Key><Value>A</Value></SymbolAttribute>'
    attrs += '<SymbolAttribute><ID>v</ID><Key>Pin Number</Key><Value>1</Value></SymbolAttribute>'
    if extra:
        attrs += '<SymbolAttribute><ID>a</ID><Key>Voltage</Key><Value>3.3V</Value><ValueVisible>false</ValueVisible></SymbolAttribute>'
    pin = '<Pin><ID>p</ID><ElectricalType>Input</ElectricalType><PinName>n</PinName><PinNumber>v</PinNumber>'
    pin += '<Location><X>0</X><Y>0</Y></Location><PinLength>0</PinLength><Rotation>0</Rotation>'
    pin += ('<Attribute>a</Attribute>' if extra else '') + '</Pin>'
    part = '<SubPart><Name>A</Name>' + (f'<Mode>{escape(mode)}</Mode>' if mode is not None else '') + '<Shapes>p</Shapes></SubPart>'
    if multi:
        part += '<SubPart><Name>A</Name><Mode>second</Mode><Shapes>p</Shapes></SubPart>'
    fields = '' if homogeneous is None else f'<IsHomogeneous>{homogeneous}</IsHomogeneous>'
    return f'<root xmlns="{NS}">{attrs}{pin}<Symbol><ID>s</ID><Name>structure</Name><Purpose>{purpose}</Purpose>{fields}{part}</Symbol></root>'


def main():
    cli = Path(sys.argv[1]).resolve()
    count = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-standard-structure-') as folder:
        directory = Path(folder)
        cases = [symbol(mode=v) for v in ('', 'IEC', '中文 / ~ 模式')]
        cases += [symbol(homogeneous=v, multi=True) for v in ('true', 'false', '1', '0')]
        cases += [symbol(extra=True), symbol(extra=True, multi=True, mode='first'), symbol(purpose='NoneElectric')]
        cases += [symbol(mode='hidden-shape').replace('<Shapes>p</Shapes>', '<Shapes>p</Shapes><Shapes>g</Shapes>').replace('</root>',
                  '<Rectangle><ID>r</ID><Position><X>0</X><Y>0</Y></Position><Width>1</Width><Height>1</Height></Rectangle>'
                  '<SymbolShape><ID>g</ID><Shape>r</Shape><LineVisible>false</LineVisible><FillVisible>false</FillVisible></SymbolShape></root>')]
        cases += [f'<root xmlns="{NS}"><Footprint><ID>f</ID><Name>mechanical</Name><Purpose>Mechanical</Purpose></Footprint></root>']
        for i, raw in enumerate(cases):
            footprint = '<Footprint>' in raw
            source = directory / ('source.dfoo' if footprint else 'source.dsym')
            output = directory / ('target.gftp' if footprint else 'target.gsym')
            source.write_text(raw, encoding='utf-8')
            run = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)], capture_output=True, encoding='utf-8')
            status = json.loads(run.stdout)
            assert run.returncode == 0 and status['ok'], (i, status)
            assert verify(output, [source])['ok'], i
            count += 1
            original = read_tree(output)
            root = original if footprint else next(n for n in original if isinstance(n, list) and n[0] == 'symbol')
            if not footprint:
                assert {p[1] for p in children(root, 'property') if not p[1].startswith('DISA.Semantics/')} == {'Reference', 'Value', 'Footprint', 'Datasheet'}
                for mode in ('generated-property', 'pin-name'):
                    tree = copy.deepcopy(original)
                    owner = children(tree, 'symbol')[0]
                    if mode == 'generated-property':
                        owner.append(['property', 'DISA.Semantics/Version', '1', ['id', '4'], ['effects', 'hide']])
                    else:
                        pin = next(p for unit in children(owner, 'symbol') for p in children(unit, 'pin'))
                        one(pin, 'name')[1] = 'other'
                    output.write_text(expression(tree), encoding='utf-8')
                    try: verify(output, [source])
                    except ValueError: mutations += 1
                    else: raise AssertionError('未检出结构篡改: ' + mode)
            for prop in [n for n in root if isinstance(n, list) and n[0] == 'property' and n[1].startswith('DISA.Semantics/') and n[1] != 'DISA.Semantics/Version']:
                tree = copy.deepcopy(original)
                owner = tree if footprint else next(n for n in tree if isinstance(n, list) and n[0] == 'symbol')
                changed = next(n for n in owner if isinstance(n, list) and n[0] == 'property' and n[1] == prop[1])
                changed[2] += '-tampered'
                output.write_text(expression(tree), encoding='utf-8')
                try:
                    outcome = verify(output, [source])
                    assert not outcome['ok'], prop[1]
                except (ValueError, AssertionError) as error:
                    if isinstance(error, AssertionError):
                        raise
                mutations += 1
        raw = symbol(extra=True).replace('3.3V', 'x' * 1048576).replace('<Attribute>a</Attribute>', '<Attribute>a</Attribute>' * 150)
        source = directory / 'budget.dsym'
        output = directory / 'budget.gsym'
        source.write_text(raw, encoding='utf-8')
        run = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)], capture_output=True, encoding='utf-8')
        status = json.loads(run.stdout)
        assert run.returncode != 0 and not output.exists() and any(d['code'] == 'RESOURCE_LIMIT_EXCEEDED' for d in status['diagnostics']), status
        print(json.dumps({'passed': count, 'tamperingDetected': mutations, 'resourceRejected': 1}))


if __name__ == '__main__':
    main()
