"""引脚名上划线的 CLI、独立回读及篡改验收；只使用临时文件。"""
import copy
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.sax.saxutils import escape

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def source(name, mode='positioned', parts=1, shared=False):
    def text(identity, value, x):
        return (f'<Text2D><ID>{identity}</ID><FontDefinition>f</FontDefinition><FontSize>1.5</FontSize>'
                f'<OriginPoint><X>{x}</X><Y>2</Y></OriginPoint><Text>{escape(value)}</Text></Text2D>')

    def attribute(identity, key, value, text_id, hidden=False):
        return (f'<SymbolAttribute><ID>{identity}</ID><Key>{key}</Key><Value>{escape(value)}</Value>'
                '<Depth>3</Depth><FillColor>123456FF</FillColor>' +
                (f'<Text>{text_id}</Text>' if text_id else '') +
                f'<ValueVisible>{str(not hidden).lower()}</ValueVisible></SymbolAttribute>')

    objects = ('<FontDefinition><ID>f</ID><FontFamily>default</FontFamily><Weight>0.1</Weight>'
               '<Overline>false</Overline><Align>CenterLeft</Align></FontDefinition>')
    objects += text('raw', '~RAW~', 3)
    positioned = mode != 'unpositioned'
    if positioned:
        objects += text('tn', name, 1) + text('tno', '~NUMBER~', 2)
    objects += attribute('n', 'Pin Name', name, 'tn' if positioned else '', mode == 'label-hidden')
    if not shared:
        objects += attribute('num', 'Pin Number', '~NUMBER~', 'tno' if positioned else '')
    objects += attribute('a', 'Note', '~RAW~', 'raw')
    objects += '<SymbolText><ID>t</ID><Text>raw</Text></SymbolText>'
    objects += ('<Pin><ID>p</ID><PinName>n</PinName><PinNumber>' + ('n' if shared else 'num') + '</PinNumber>'
                '<Location><X>4</X><Y>5</Y></Location><PinLength>2</PinLength><Rotation>0</Rotation>'
                '<Depth>4</Depth><PinColor>112233FF</PinColor><ElectricalType>Input</ElectricalType>'
                '<PinVisible>' + ('false' if mode == 'hidden' else 'true') + '</PinVisible></Pin>')
    units = ''.join(f'<SubPart><Name>{i + 1}</Name><Shapes>p</Shapes><Shapes>t</Shapes><Shapes>a</Shapes></SubPart>'
                    for i in range(parts))
    return '<root xmlns="' + NS + '">' + objects + '<Symbol><ID>s</ID><Name>overline</Name>' + units + '</Symbol></root>'


def units(tree):
    return children(one(tree, 'symbol'), 'symbol')


def pins(tree):
    return [p for u in units(tree) for p in children(u, 'pin')]


def labels(tree):
    return [t for u in units(tree) for t in children(u, 'text') if one(t, 'at')[1:3] == ['1', '2']]


def expression(node):
    if isinstance(node, list):
        return '(' + ' '.join(expression(item) for item in node) + ')'
    return node if re.fullmatch(r'[-+]?\d+(?:\.\d+)?', node) else json.dumps(node, ensure_ascii=False)


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-pin-name-') as temporary:
        directory = Path(temporary)

        def convert(original, expected, code=None, mode='positioned', parts=1, shared=False):
            nonlocal passed
            xml = source(original, mode, parts, shared)
            input_path, output = directory / 'case.dsym', directory / f'case-{passed}.gsym'
            input_path.write_text(xml, encoding='utf-8')
            result = subprocess.run([str(cli), 'convert', '--input', str(input_path), '--output', str(output)],
                                    capture_output=True, text=True, encoding='utf-8')
            report = json.loads(result.stdout)
            assert result.returncode == 0 and report['ok'], report
            diagnostics = [d for d in report['diagnostics'] if d['code'].startswith('PIN_NAME_OVERLINE_')]
            assert [d['code'] for d in diagnostics] == ([code] if code else []), report
            assert all(d['severity'] == 'warning' and '$.Pin.p.PinName' in d['message'] for d in diagnostics), report
            tree = read_tree(output)
            for p in pins(tree):
                assert one(p, 'name')[1] == expected and one(p, 'number')[1] == (original if shared else '~NUMBER~')
                assert p[1] == 'input' and one(p, 'length')[1] == '2' and one(p, 'at')[1:] == ['4', '5', '0']
            if mode == 'positioned' and original:
                assert len(labels(tree)) == parts * (2 if shared else 1)
                assert all(t[1] == expected for t in labels(tree) if not shared)
            else:
                assert not labels(tree)
            assert all(t[1] == '~RAW~' for u in units(tree) for t in children(u, 'text')
                       if one(t, 'at')[1:3] == ['3', '2'])
            verify(output, [input_path])
            assert input_path.read_text(encoding='utf-8') == xml
            passed += 1
            return tree, input_path

        def mutate(case, action):
            nonlocal mutations
            tree, input_path = case
            changed = copy.deepcopy(tree)
            action(changed)
            output = directory / 'tampered.gsym'
            output.write_text(expression(changed), encoding='utf-8')
            try:
                verify(output, [input_path])
            except (ValueError, AssertionError):
                mutations += 1
            else:
                raise AssertionError('独立回读漏检引脚名或上划线范围篡改')

        changed = 'PIN_NAME_OVERLINE_COMPATIBILITY'
        unparsed = 'PIN_NAME_OVERLINE_UNPARSED'
        cases = [('~A1~/CS', '~{A1}/CS', changed), ('A5/~RST~', 'A5/~{RST}', changed),
                 ('~A~B', '~{A}B', changed), ('~A~/~B~', '~{A}/~{B}', changed),
                 ('~A~~B~', '~{A}~{B}', changed), ('~中文~\\"/&', '~{中文}\\"/&', changed),
                 ('NORMAL', 'NORMAL', None), ('', '', None), ('~{A1}/CS', '~{A1}/CS', None),
                 ('~{A_{1}}', '~{A_{1}}', None), ('~{A~{B}}', '~{A~{B}}', None)]
        cases += [(s, s, unparsed) for s in ('~', '~A', 'A~', '~A~B~', '~~', '~A~~~', '~A{B}~',
                                            '~{A}/~B~', '~A~/~{B}', '~{A', '~{}', '~{A}}', '~{A~B~}')]
        for original, expected, code in cases:
            convert(original, expected, code)
        for mode in ('unpositioned', 'hidden', 'label-hidden'):
            convert('~A1~/CS', '~{A1}/CS', changed, mode)
        convert('~A1~/CS', '~{A1}/CS', changed, parts=2)
        convert('~A1~/CS', '~{A1}/CS', changed, shared=True)
        for original, expected in (('~A1~/CS', '~{A1}/CS'), ('A5/~RST~', 'A5/~{RST}')):
            case = convert(original, expected, changed, parts=2)
            mutate(case, lambda t: one(pins(t)[0], 'name').__setitem__(1, original))
            mutate(case, lambda t: labels(t)[0].__setitem__(1, original))
            mutate(case, lambda t: one(pins(t)[0], 'name').__setitem__(1, expected.replace('~{', '').replace('}', '')))

            def wrong_span(tree):
                for p in pins(tree):
                    one(p, 'name')[1] = '~{' + original.replace('~', '') + '}'
                for label in labels(tree):
                    label[1] = '~{' + original.replace('~', '') + '}'
            mutate(case, wrong_span)
            mutate(case, lambda t: one(pins(t)[0], 'number').__setitem__(1, '~{NUMBER}'))
        input_path = directory / 'global.dsym'
        input_path.write_text(source('~A~').replace('<Overline>false</Overline>', '<Overline>true</Overline>'), encoding='utf-8')
        output = directory / 'global.gsym'
        result = subprocess.run([str(cli), 'convert', '--input', str(input_path), '--output', str(output)],
                                capture_output=True, text=True, encoding='utf-8')
        report = json.loads(result.stdout)
        assert result.returncode != 0 and not report['ok'] and not output.exists(), report
        assert any(d['code'] == 'TARGET_SEMANTICS_UNCONFIRMED' for d in report['diagnostics']), report
    print(f'引脚名验收通过：{passed} 成功、1 拒绝、{mutations} 篡改检出')


if __name__ == '__main__':
    main()
