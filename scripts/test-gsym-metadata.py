"""通过 CLI 和独立回读检查符号字段、名称来源和逐符号告警。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.sax.saxutils import escape

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def symbol(identity, *, purpose='Component', attributes=(), depth=True, tolerance=False):
    result = (f'<Circle2D><ID>{identity}-circle</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>'
              f'<Radius>1</Radius></Circle2D><SymbolShape><ID>{identity}-shape</ID>'
              f'<Shape>{identity}-circle</Shape>' + ('<Depth>2</Depth>' if depth else '') + '</SymbolShape>')
    refs = [identity + '-shape']
    for index, (key, value) in enumerate(attributes):
        attr = identity + '-attribute-' + str(index)
        result += (f'<SymbolAttribute><ID>{attr}</ID><Key>{escape(key)}</Key>'
                   f'<Value>{escape(value)}</Value>'
                   '<ValueVisible>false</ValueVisible></SymbolAttribute>')
        refs.append(attr)
    result += (f'<Symbol><ID>{identity}</ID><Name>{identity}</Name><Purpose>{purpose}</Purpose>'
               '<SubPart><Name>1</Name>' + ''.join(f'<Shapes>{ref}</Shapes>' for ref in refs) + '</SubPart>')
    if tolerance:
        result += ('<Tolerance><ToleranceType>DistanceTolerance</ToleranceType><IsZero>true</IsZero>'
                   '<LimitsValue>1e-8</LimitsValue></Tolerance>')
    return result + '</Symbol>'


def expression(node):
    return '(' + ' '.join(map(expression, node)) + ')' if isinstance(node, list) else json.dumps(node, ensure_ascii=False)


def main():
    cli = Path(sys.argv[1]).resolve()
    cases = rejected = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-gsym-metadata-') as temporary:
        work = Path(temporary)

        def convert(body, success=True):
            nonlocal cases, rejected
            cases += 1
            source = work / f'case-{cases}.dsym'
            output = work / f'out-{cases}'
            output.mkdir()
            raw = f'<root xmlns="{NS}">{body}</root>'
            source.write_text(raw, encoding='utf-8')
            result = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                    capture_output=True, text=True, encoding='utf-8')
            status = json.loads(result.stdout)
            assert result.returncode == (0 if success else 1) and status['ok'] is success, status
            assert status['schemaVersion'] == '2.0' and source.read_text(encoding='utf-8') == raw
            if not success:
                assert not status['artifacts'] and not status['outputFiles'] and not list(output.iterdir()), status
                assert any(d['severity'] == 'blocking' and d['code'] == 'TARGET_SEMANTICS_UNCONFIRMED'
                           for d in status['diagnostics']), status
                rejected += 1
                return status, source, None
            paths = list(output.glob('*.gsym'))
            assert len(paths) == 1 and verify(paths[0], [source])['ok'], status
            return status, source, paths[0]

        def reject_changed(output, source, tree, description):
            nonlocal mutations
            output.write_text(expression(tree), encoding='utf-8')
            try:
                verify(output, [source])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('未检出篡改: ' + description)

        keys = ('Manufacturer', 'DISA.Semantics', 'DISA.Semantics/Version', 'DISA.Semantics/SymbolShape/business-shape/Depth',
                'DISA.Semantics_/Note')
        attributes = [(key, '业务 / ~ & value') for key in keys]
        attributes += [('SymbolName', '型号 / ~ & A'), ('Value', '旧值')]
        status, source, output = convert(symbol('business', attributes=attributes, tolerance=True) +
                                         symbol('other', tolerance=True))
        warnings = [d for d in status['diagnostics'] if d['code'] == 'GSYM_METADATA_NOT_EXPORTED']
        assert len(warnings) == 2 and all(d['severity'] == 'warning' for d in warnings), status
        for identity in ('business', 'other'):
            scoped = [d for d in warnings if f'对象 {identity}:' in d['message']]
            assert len(scoped) == 1 and 'Depth=1' in scoped[0]['message'] and 'Tolerance=3' in scoped[0]['message'], warnings
        original = read_tree(output)
        first, second = children(original, 'symbol')
        required = ['Reference', 'Value', 'Footprint', 'Datasheet']
        for owner, expected in ((first, '型号 / ~ & A'), (second, 'other')):
            props = children(owner, 'property')
            assert [p[1] for p in props] == required
            assert [one(p, 'id')[1] for p in props] == ['0', '1', '2', '3']
            assert props[1][2] == expected
            assert not any(children(u, 'text') for u in children(owner, 'symbol'))
        for mode in ('extra', 'shapes', 'empty-value', 'cross-root', 'missing', 'visible', 'order', 'geometry'):
            changed = copy.deepcopy(original)
            owner = children(changed, 'symbol')[0]
            value = next(p for p in children(owner, 'property') if p[1] == 'Value')
            if mode == 'extra':
                owner.append(['property', 'SymbolName', value[2], ['id', '4'], ['effects', 'hide']])
            elif mode == 'shapes':
                owner.append(['property', 'DISA.Semantics/Symbol/business/SubPart/0/Shapes/0',
                              'business-shape', ['id', '99'], ['effects', 'hide']])
            elif mode == 'empty-value':
                value[2] = ''
            elif mode == 'cross-root':
                children(children(changed, 'symbol')[1], 'property')[1][2] = value[2]
            elif mode == 'missing':
                owner.remove(value)
            elif mode == 'visible':
                one(value, 'effects').remove('hide')
            elif mode == 'order':
                props = children(owner, 'property')
                first_index, second_index = map(owner.index, props[:2])
                owner[first_index], owner[second_index] = owner[second_index], owner[first_index]
            else:
                one(one(one(owner, 'symbol'), 'circle'), 'radius')[1] = '2'
            reject_changed(output, source, changed, mode)

        # XML 对象声明顺序与部件引用顺序相反；空别名和引脚使用的 SymbolName 都不能抢占 Value。
        def alias(identity, value):
            return (f'<SymbolAttribute><ID>{identity}</ID><Key>SymbolName</Key><Value>{value}</Value>'
                    '<ValueVisible>false</ValueVisible></SymbolAttribute>')

        names = alias('last', '第三部件') + alias('first', '第二部件') + alias('empty', '')
        pin = (alias('pn', 'PIN') + '<SymbolAttribute><ID>num</ID><Key>Number</Key><Value>1</Value></SymbolAttribute>'
               '<Pin><ID>p</ID><PinName>pn</PinName><PinNumber>num</PinNumber><PinLength>1</PinLength>'
               '<Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation><ElectricalType>Input</ElectricalType></Pin>')
        parts = ('<SubPart><Name>A</Name><Shapes>p</Shapes><Shapes>empty</Shapes></SubPart>'
                 '<SubPart><Name>B</Name><Shapes>first</Shapes></SubPart>'
                 '<SubPart><Name>C</Name><Shapes>last</Shapes></SubPart>')
        _, _, output = convert(names + pin + '<Symbol><ID>m</ID><Name>Multi</Name>' + parts + '</Symbol>')
        assert children(one(read_tree(output), 'symbol'), 'property')[1][2] == '第二部件'
        _, _, output = convert(pin + '<Symbol><ID>s</ID><Name>Implicit</Name></Symbol>')
        assert children(one(read_tree(output), 'symbol'), 'property')[1][2] == 'Implicit'

        status, _, _ = convert('<Symbol><ID>neutral</ID><Name>neutral</Name></Symbol>')
        assert not any(d['code'] == 'GSYM_METADATA_NOT_EXPORTED' for d in status['diagnostics']), status
        layout = ('<FontDefinition><ID>font</ID><FontFamily>Arial</FontFamily><Weight>400</Weight>'
                  '<Align>Center</Align><CharSpace>0</CharSpace><LineSpace>2</LineSpace></FontDefinition>'
                  '<Text2D><ID>text</ID><FontDefinition>font</FontDefinition><FontSize>1.2500</FontSize>'
                  '<OriginPoint><X>2.375</X><Y>-1.25</Y></OriginPoint><Rotation>0.2</Rotation>'
                  '<Mirror>false</Mirror><Text>保留 &amp; Layout</Text></Text2D>'
                  '<SymbolText><ID>label</ID><Text>text</Text></SymbolText>'
                  '<SymbolAttribute><ID>designator</ID><Key>Designator</Key><Value>K?</Value>'
                  '<Text>text</Text><ValueVisible>true</ValueVisible></SymbolAttribute>')
        _, source, output = convert(layout + symbol('layout').replace(
            '</SubPart>', '<Shapes>label</Shapes><Shapes>designator</Shapes></SubPart>'))
        original = read_tree(output)
        def texts(tree):
            return children(one(one(tree, 'symbol'), 'symbol'), 'text')

        assert [t[1] for t in texts(original)] == ['保留 & Layout', 'K?']
        for index in range(2):
            for field in ('value', 'size', 'position', 'font'):
                changed = copy.deepcopy(original)
                text = texts(changed)[index]
                if field == 'value':
                    text[1] += '-tampered'
                elif field == 'position':
                    one(text, 'at')[1] = '9'
                else:
                    font = one(one(text, 'effects'), 'font')
                    one(font, 'size' if field == 'size' else 'face')[1] = '9' if field == 'size' else 'Other'
                reject_changed(output, source, changed, field)
        for purpose in ('Netflag', 'Netport'):
            network = symbol('special', purpose=purpose, attributes=[('Purpose', '业务值')])
            status, _, output = convert(symbol('ordinary') + network)
            ordinary, special = children(read_tree(output), 'symbol')
            assert [p[1] for p in children(ordinary, 'property')] == required
            assert [p[1] for p in children(special, 'property')] == required + ['Purpose']
            assert children(special, 'property')[-1][2] == purpose
            omissions = [d['message'] for d in status['diagnostics'] if d['code'] == 'GSYM_METADATA_NOT_EXPORTED']
            assert any('对象 ordinary:' in m and 'Purpose=1' in m for m in omissions), omissions
            assert any('对象 special:' in m and 'Depth=1' in m and 'Purpose=' not in m for m in omissions), omissions
        convert(symbol('ordinary') + symbol('unsupported', purpose='Block'), success=False)
        for purpose, code in (('Drawing', 'DRAWING_STATIC_EXPORT'), ('NoneElectric', 'SYMBOL_NON_ELECTRIC_STATIC')):
            status, _, _ = convert(symbol('static', purpose=purpose))
            assert any(d['code'] == code for d in status['diagnostics']), status
    print(json.dumps({'cases': cases, 'rejected': rejected, 'tamperingDetected': mutations}))


if __name__ == '__main__':
    main()
