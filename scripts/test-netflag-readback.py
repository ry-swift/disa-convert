"""Netflag 文件级用途、引脚数据及独立篡改回读；源与产物只写临时目录。"""
import copy
import json
import math
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.sax.saxutils import escape

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def symbol_source(identity, name=None, purpose='Netflag', pin_name='Pin1', electrical='Input',
                  visible=True, explicit=False, collision=False):
    def attribute(suffix, key, value, shown=False):
        return ('<SymbolAttribute><ID>' + identity + '-' + suffix + '</ID><Key>' + escape(key) +
                '</Key><Value>' + escape(value) + '</Value><ValueVisible>' + str(shown).lower() +
                '</ValueVisible></SymbolAttribute>')

    records = attribute('name', 'Pin Name', pin_name) + attribute('number', 'Pin Number', '1')
    records += ('<Pin><ID>' + identity + '-pin</ID><ElectricalType>' + electrical + '</ElectricalType>'
                '<Location><X>1.25</X><Y>-2.5</Y></Location><PinLength>1.75</PinLength>'
                '<Rotation>' + str(math.pi / 2) + '</Rotation><PinVisible>' + str(visible).lower() +
                '</PinVisible><PinName>' + identity + '-name</PinName><PinNumber>' + identity +
                '-number</PinNumber></Pin>')
    refs = [identity + '-pin']
    for suffix, key, value in ([('ref', 'Reference', '#电源'), ('value', 'Value', 'VCC & GND')] if explicit else []):
        records += attribute(suffix, key, value, shown=True)
        refs.append(identity + '-' + suffix)
    for index, key in enumerate(('DISA.Semantics', 'DISA.Semantics_/Note') if collision else ()):
        records += attribute('business' + str(index), key, '原值 "A"\\B & <C>', shown=True)
        refs.append(identity + '-business' + str(index))
    return records + ('<Symbol><ID>' + identity + '-s/~</ID><Name>' + escape(name or identity) +
                      '</Name><Purpose>' + purpose + '</Purpose><SubPart><Name>1</Name>' +
                      ''.join('<Shapes>' + ref + '</Shapes>' for ref in refs) + '</SubPart></Symbol>')


def expression(node):
    if isinstance(node, list):
        return '(' + ' '.join(expression(value) for value in node) + ')'
    return str(node) if re.fullmatch(r'[^\s()";]+', str(node)) else json.dumps(node, ensure_ascii=False)


def symbol(tree, index=0):
    return children(tree, 'symbol')[index]


def field(tree, suffix, index=0):
    return next(prop for prop in children(symbol(tree, index), 'property') if prop[1].endswith(suffix))


def pin(tree, index=0):
    return next(pin for unit in children(symbol(tree, index), 'symbol') for pin in children(unit, 'pin'))


def main():
    cli = Path(sys.argv[1]).resolve()
    checks = 0
    with tempfile.TemporaryDirectory(prefix='disa-netflag-readback-') as temporary:
        directory = Path(temporary)

        def convert(name, objects, purposes=('Netflag',), success=True):
            source, output = directory / (name + '.dsym'), directory / (name + '.gsym')
            source.write_text('<root xmlns="' + NS + '">' + objects + '</root>', encoding='utf-8')
            process = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                     capture_output=True, text=True, encoding='utf-8')
            document = json.loads(process.stdout)
            assert process.returncode == (0 if success else 1) and document['ok'] is success, document
            if not success:
                assert any(d['code'] == 'TARGET_SEMANTICS_UNCONFIRMED' for d in document['diagnostics']), document
                assert not output.exists() and not document['artifacts'] and not document['outputFiles'], document
                return
            warnings = [d for d in document['diagnostics'] if d['code'] == 'NETFLAG_SEMANTICS_PRESERVED']
            assert len(warnings) == purposes.count('Netflag') and all(d['severity'] == 'warning' for d in warnings), document
            assert all('未验证' in d['message'] for d in warnings), document
            assert verify(output, [source])['ok']
            tree = read_tree(output)
            for index, purpose in enumerate(purposes):
                if purpose == 'Netflag':
                    assert field(tree, '/Purpose', index)[2] == 'Netflag'
                    assert field(tree, '/Target', index)[2] == '$'
                for key in ('in_bom', 'on_board'):
                    assert one(symbol(tree, index), key)[1] == ('yes' if purpose == 'Component' else 'no')
            return source, output, tree

        def mutate(case, label, change):
            nonlocal checks
            source, output, original = case
            altered = copy.deepcopy(original)
            change(altered)
            assert altered != original, '篡改目标必须实际改变: ' + label
            output.write_text(expression(altered), encoding='utf-8')
            try:
                verify(output, [source])
            except ValueError:
                checks += 1
            else:
                raise AssertionError('独立回读未拒绝: ' + label)
            finally:
                output.write_text(expression(original), encoding='utf-8')

        default = convert('default', symbol_source('default'))
        native = pin(default[2])
        assert native[1] == 'input' and one(native, 'name')[1] == 'Pin1'
        assert one(native, 'number')[1] == '1' and one(native, 'at')[1:] == ['1.25', '-2.5', '90']
        assert one(native, 'length')[1] == '1.75' and 'hide' not in native
        mutate(default, '用途删除', lambda tree: symbol(tree).remove(field(tree, '/Purpose')))
        mutate(default, '用途降为元件', lambda tree: field(tree, '/Purpose').__setitem__(2, 'Component'))
        mutate(default, '根绑定移到子单元', lambda tree: field(tree, '/Symbol/default-s~1~0/Target').__setitem__(
            2, '$/' + str(symbol(tree).index(children(symbol(tree), 'symbol')[0]))))
        for key in ('in_bom', 'on_board'):
            mutate(default, key, lambda tree, key=key: one(symbol(tree), key).__setitem__(1, 'yes'))
        for key in ('Reference', 'Value'):
            mutate(default, '合成' + key + '暴露', lambda tree, key=key: one(next(
                prop for prop in children(symbol(tree), 'property') if prop[1] == key), 'effects').remove('hide'))
        mutate(default, '引脚名猜为GND', lambda tree: one(pin(tree), 'name').__setitem__(1, 'GND'))
        mutate(default, '引脚编号', lambda tree: one(pin(tree), 'number').__setitem__(1, '2'))
        mutate(default, '强改电源输入', lambda tree: pin(tree).__setitem__(1, 'power_in'))
        mutate(default, '引脚隐藏', lambda tree: pin(tree).append('hide'))
        for index, label in ((1, '连接点X'), (2, '连接点Y'), (3, '角度')):
            mutate(default, label, lambda tree, index=index: one(pin(tree), 'at').__setitem__(index, '99'))
        mutate(default, '长度', lambda tree: one(pin(tree), 'length').__setitem__(1, '99'))
        mutate(default, '缺失连接点', lambda tree: pin(tree).remove(one(pin(tree), 'at')))
        mutate(default, '长度非有限', lambda tree: one(pin(tree), 'length').__setitem__(1, 'nan'))

        for electrical, expected, name in (('Power', 'power_in', ''), ('Undefined', 'unspecified', '1')):
            case = convert(electrical, symbol_source(electrical, pin_name=name, electrical=electrical, visible=False))
            assert pin(case[2])[1] == expected and one(pin(case[2]), 'name')[1] == name and 'hide' in pin(case[2])
        omitted = convert('omitted-length', symbol_source('omitted-length').replace('<PinLength>1.75</PinLength>', ''))
        assert one(pin(omitted[2]), 'length')[1] == '0'
        escaped = convert('escaped', symbol_source('escaped', name='供电 "A"\\B & <GND>', pin_name='V"CC\\ & 地',
                                                   explicit=True, collision=True))
        props = children(symbol(escaped[2]), 'property')
        assert any(p[1] == 'DISA.Semantics__/Symbol/escaped-s~1~0/Purpose' and p[2] == 'Netflag' for p in props)
        assert one(pin(escaped[2]), 'name')[1] == 'V"CC\\ & 地'
        assert next(p for p in props if p[1] == 'Value')[2] == 'VCC & GND'
        for key in ('Reference', 'Value'):
            assert not any('hide' in e for e in children(next(p for p in props if p[1] == key), 'effects'))
            mutate(escaped, '显式' + key + '被隐藏', lambda tree, key=key: next(
                prop for prop in children(symbol(tree), 'property') if prop[1] == key).append(['effects', 'hide']))

        mixed = convert('mixed', symbol_source('flag') + symbol_source('component', purpose='Component') +
                        symbol_source('drawing', purpose='Drawing'), purposes=('Netflag', 'Component', 'Drawing'))
        mutate(mixed, '跨根用途泄漏', lambda tree: symbol(tree, 1).append(copy.deepcopy(field(tree, '/Purpose'))))
        mutate(mixed, '跨根替换用途', lambda tree: symbol(tree).__setitem__(
            symbol(tree).index(field(tree, '/Purpose')), copy.deepcopy(field(tree, '/Purpose', 2))))
        convert('Netport', symbol_source('Netport', purpose='Netport'), purposes=('Netport',))
    print('Netflag 正例、混合用途及篡改回读通过；拒绝篡改 ' + str(checks) + ' 项')


if __name__ == '__main__':
    main()
