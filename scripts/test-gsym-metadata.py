"""GSYM仅保留原生字段；逐符号告警、特殊用途拒绝和同名业务属性回归。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.sax.saxutils import escape

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def symbol(identity, *, purpose='Component', keys=(), depth=True, tolerance=False):
    result = (f'<Circle2D><ID>{identity}-circle</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>'
              f'<Radius>1</Radius></Circle2D><SymbolShape><ID>{identity}-shape</ID>'
              f'<Shape>{identity}-circle</Shape>' + ('<Depth>2</Depth>' if depth else '') + '</SymbolShape>')
    refs = [identity + '-shape']
    for index, key in enumerate(keys):
        attr = identity + '-attribute-' + str(index)
        result += (f'<SymbolAttribute><ID>{attr}</ID><Key>{escape(key)}</Key>'
                   f'<Value>{escape("业务 " + identity + " / ~ & value")}</Value>'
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
        status, source, output = convert(symbol('business', keys=keys, tolerance=True) +
                                         symbol('other', tolerance=True))
        warnings = [d for d in status['diagnostics'] if d['code'] == 'GSYM_METADATA_NOT_EXPORTED']
        assert len(warnings) == 2 and all(d['severity'] == 'warning' for d in warnings), status
        for identity in ('business', 'other'):
            scoped = [d for d in warnings if f'对象 {identity}:' in d['message']]
            assert len(scoped) == 1 and 'Depth=1' in scoped[0]['message'] and 'Tolerance=3' in scoped[0]['message'], warnings
        original = read_tree(output)
        first, second = children(original, 'symbol')
        required = {'Reference', 'Value', 'Footprint', 'Datasheet'}
        assert {p[1] for p in children(first, 'property')} == required | set(keys)
        assert {p[1] for p in children(second, 'property')} == required
        assert all(p[2] == '业务 business / ~ & value' and 'hide' in one(p, 'effects')
                   for p in children(first, 'property') if p[1] in keys)
        for mode in ('extra', 'shapes', 'wrong-value', 'cross-root', 'missing', 'visible', 'geometry'):
            changed = copy.deepcopy(original)
            owner = children(changed, 'symbol')[0]
            version = next(p for p in children(owner, 'property') if p[1] == 'DISA.Semantics/Version')
            if mode == 'extra':
                owner.append(['property', 'DISA.Semantics__/Version', '1', ['id', '99'], ['effects', 'hide']])
            elif mode == 'shapes':
                owner.append(['property', 'DISA.Semantics/Symbol/business/SubPart/0/Shapes/0',
                              'business-shape', ['id', '99'], ['effects', 'hide']])
            elif mode == 'wrong-value':
                version[2] = '1'
            elif mode == 'cross-root':
                children(changed, 'symbol')[1].append(copy.deepcopy(next(p for p in children(owner, 'property') if p[1] == 'Manufacturer')))
            elif mode == 'missing':
                owner.remove(version)
            elif mode == 'visible':
                one(version, 'effects').remove('hide')
            else:
                one(one(one(owner, 'symbol'), 'circle'), 'radius')[1] = '2'
            reject_changed(output, source, changed, mode)

        status, _, _ = convert('<Symbol><ID>neutral</ID><Name>neutral</Name></Symbol>')
        assert not any(d['code'] == 'GSYM_METADATA_NOT_EXPORTED' for d in status['diagnostics']), status
        layout = ('<FontDefinition><ID>font</ID><FontFamily>Arial</FontFamily><Weight>400</Weight>'
                  '<Align>Center</Align><CharSpace>0</CharSpace><LineSpace>2</LineSpace></FontDefinition>'
                  '<Text2D><ID>text</ID><FontDefinition>font</FontDefinition><FontSize>1.2500</FontSize>'
                  '<OriginPoint><X>2.375</X><Y>-1.25</Y></OriginPoint><Rotation>0.2</Rotation>'
                  '<Mirror>false</Mirror><Text>保留 &amp; Layout</Text></Text2D>'
                  '<SymbolText><ID>label</ID><Text>text</Text></SymbolText>')
        _, source, output = convert(layout + symbol('layout').replace('</SubPart>', '<Shapes>label</Shapes></SubPart>'))
        original = read_tree(output)
        for field in ('value', 'size', 'position', 'font'):
            changed = copy.deepcopy(original)
            text = one(one(one(changed, 'symbol'), 'symbol'), 'text')
            if field == 'value':
                text[1] += '-tampered'
            elif field == 'position':
                one(text, 'at')[1] = '9'
            else:
                font = one(one(text, 'effects'), 'font')
                one(font, 'size' if field == 'size' else 'face')[1] = '9' if field == 'size' else 'Other'
            reject_changed(output, source, changed, field)
        for purpose in ('Netflag', 'Netport'):
            convert(symbol('special', purpose=purpose), success=False)
            convert(symbol('ordinary') + symbol('special', purpose=purpose), success=False)
        for purpose, code in (('Drawing', 'DRAWING_STATIC_EXPORT'), ('NoneElectric', 'SYMBOL_NON_ELECTRIC_STATIC')):
            status, _, _ = convert(symbol('static', purpose=purpose))
            assert any(d['code'] == code for d in status['diagnostics']), status
    print(json.dumps({'cases': cases, 'rejected': rejected, 'tamperingDetected': mutations}))


if __name__ == '__main__':
    main()
