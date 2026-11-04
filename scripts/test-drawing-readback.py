"""静态 Drawing 导出与独立篡改回读；全部输入和产物只写临时目录。"""
import copy
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def root(objects):
    return '<root xmlns="' + NS + '">' + objects + '</root>'


def symbol_source(name, purpose='Drawing', explicit=False, collision=False, pin_length=None):
    def identity(value):
        return name + '-' + value

    geometry = ('<Rectangle><ID>' + identity('r') + '</ID><Position><X>10</X><Y>20</Y></Position>'
                '<Width>8</Width><Height>6</Height></Rectangle>'
                '<SymbolShape><ID>' + identity('sh') + '</ID><Shape>' + identity('r') + '</Shape>'
                '<LineWidth>0.1</LineWidth></SymbolShape>'
                '<LineSegment2D><ID>' + identity('l') + '</ID><StartPoint><X>1</X><Y>2</Y></StartPoint>'
                '<EndPoint><X>4</X><Y>5</Y></EndPoint></LineSegment2D>'
                '<SymbolShape><ID>' + identity('line') + '</ID><Shape>' + identity('l') + '</Shape>'
                '<LineWidth>0.1</LineWidth></SymbolShape>'
                '<Text2D><ID>' + identity('t') + '</ID><FontSize>1</FontSize>'
                '<OriginPoint><X>12</X><Y>17</Y></OriginPoint><Text>图框 title</Text></Text2D>'
                '<SymbolText><ID>' + identity('text') + '</ID><Text>' + identity('t') + '</Text></SymbolText>')
    refs = [identity(value) for value in ('sh', 'line', 'text')]
    for suffix, key, value in ([('ref', 'Reference', '图框R'), ('value', 'Value', '标题栏')] if explicit else []):
        geometry += ('<SymbolAttribute><ID>' + identity(suffix) + '</ID><Key>' + key + '</Key><Value>' + value +
                     '</Value><ValueVisible>true</ValueVisible></SymbolAttribute>')
        refs.append(identity(suffix))
    for i, key in enumerate(('DISA.Semantics', 'DISA.Semantics_/Note') if collision else ()):
        geometry += ('<SymbolAttribute><ID>' + identity('collision' + str(i)) + '</ID><Key>' + key +
                     '</Key><Value>业务属性' + str(i) + '</Value></SymbolAttribute>')
        refs.append(identity('collision' + str(i)))
    if pin_length is not None:
        for suffix, value in (('pn', 'P'), ('num', '1')):
            geometry += ('<SymbolAttribute><ID>' + identity(suffix) + '</ID><Key>' + suffix + '</Key><Value>' +
                         value + '</Value></SymbolAttribute>')
        geometry += ('<Pin><ID>' + identity('pin') + '</ID><PinName>' + identity('pn') + '</PinName><PinNumber>' +
                     identity('num') + '</PinNumber><PinLength>' + pin_length + '</PinLength>'
                     '<ElectricalType>Power</ElectricalType><Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation></Pin>')
        refs.append(identity('pin'))
    return geometry + ('<Symbol><ID>' + identity('s/~') + '</ID><Name>' + name + '</Name><Purpose>' + purpose +
                       '</Purpose><SubPart><Name>1</Name>' + ''.join('<Shapes>' + ref + '</Shapes>' for ref in refs) +
                       '</SubPart></Symbol>')


def expression(node):
    if isinstance(node, list):
        return '(' + ' '.join(expression(value) for value in node) + ')'
    return str(node) if re.fullmatch(r'[^\s()";]+', str(node)) else json.dumps(node, ensure_ascii=False)


def main():
    cli = Path(sys.argv[1]).resolve()
    checks = 0
    with tempfile.TemporaryDirectory(prefix='disa-drawing-readback-') as temporary:
        directory = Path(temporary)

        def convert(name, objects, success=True, code=None):
            source, output = directory / (name + '.dsym'), directory / (name + '.gsym')
            source.write_text(root(objects), encoding='utf-8')
            process = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                     capture_output=True, text=True, encoding='utf-8')
            document = json.loads(process.stdout)
            assert process.returncode == (0 if success else 1) and document['ok'] is success, document
            if code:
                assert any(d['code'] == code and d['severity'] == ('warning' if success else 'blocking')
                           for d in document['diagnostics']), document
            if not success:
                assert not output.exists() and not document['artifacts'] and not document['outputFiles'], document
                return
            assert verify(output, [source])['ok']
            return source, output, read_tree(output)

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

        def drawing(tree):
            return children(tree, 'symbol')[0]

        default = convert('default', symbol_source('default'), code='DRAWING_STATIC_EXPORT')
        for key in ('in_bom', 'on_board'):
            mutate(default, key, lambda tree, key=key: one(drawing(tree), key).__setitem__(1, 'yes'))
        mutate(default, '内部用途属性重新混入', lambda tree: drawing(tree).append(
            ['property', 'DISA.Semantics/Symbol/default/Purpose', 'Drawing', ['id', '4'], ['effects', 'hide']]))
        mutate(default, '删除图形', lambda tree: children(drawing(tree), 'symbol')[0].remove(
            children(children(drawing(tree), 'symbol')[0], 'rectangle')[0]))
        for key in ('Reference', 'Value'):
            mutate(default, '合成' + key + '暴露', lambda tree, key=key: one(next(
                p for p in children(drawing(tree), 'property') if p[1] == key), 'effects').remove('hide'))
        mutate(default, '图框边界', lambda tree: one(children(children(drawing(tree), 'symbol')[0], 'rectangle')[0],
               'end').__setitem__(1, '99'))
        mutate(default, '线段端点', lambda tree: children(one(children(children(drawing(tree), 'symbol')[0],
               'polyline')[0], 'pts'), 'xy')[-1].__setitem__(2, '99'))
        mutate(default, '文字内容', lambda tree: children(children(drawing(tree), 'symbol')[0], 'text')[0].__setitem__(1, '篡改'))
        mutate(default, '线宽', lambda tree: one(one(children(children(drawing(tree), 'symbol')[0], 'rectangle')[0],
               'stroke'), 'width').__setitem__(1, '999'))

        styled = convert('styled', symbol_source('styled').replace('<LineWidth>0.1</LineWidth>',
            '<LineWidth>0.1</LineWidth><LineStyle>DotDash</LineStyle><LineColor>AABBCC80</LineColor>'
            '<FillStyle>Solid</FillStyle><FillColor>11223380</FillColor>', 1), code='DRAWING_STATIC_EXPORT')
        def rectangle(tree):
            return children(children(drawing(tree), 'symbol')[0], 'rectangle')[0]
        mutate(styled, '线型', lambda tree: one(one(rectangle(tree), 'stroke'), 'type').__setitem__(1, 'solid'))
        mutate(styled, '线色', lambda tree: one(one(rectangle(tree), 'stroke'), 'color').__setitem__(1, '99'))
        mutate(styled, '填充类型', lambda tree: one(one(rectangle(tree), 'fill'), 'type').__setitem__(1, 'none'))
        mutate(styled, '填充颜色', lambda tree: one(one(rectangle(tree), 'fill'), 'color').__setitem__(1, '99'))
        hidden_line = convert('hidden-line', symbol_source('hidden-line').replace('<LineWidth>0.1</LineWidth>',
            '<LineWidth>0.1</LineWidth><LineVisible>false</LineVisible><FillColor>112233FF</FillColor>', 1),
            code='DRAWING_STATIC_EXPORT')
        assert one(one(rectangle(hidden_line[2]), 'stroke'), 'width')[1] == '0'
        assert one(one(rectangle(hidden_line[2]), 'stroke'), 'color')[1:] == ['0', '0', '1', '0']
        mutate(hidden_line, '隐藏轮廓重新可见', lambda tree: one(one(rectangle(tree), 'stroke'), 'color').__setitem__(4, '1'))
        hidden_fill = convert('hidden-fill', symbol_source('hidden-fill').replace('<LineWidth>0.1</LineWidth>',
            '<LineWidth>0.1</LineWidth><FillVisible>false</FillVisible><FillColor>112233FF</FillColor>', 1),
            code='DRAWING_STATIC_EXPORT')
        mutate(hidden_fill, '隐藏填充重新可见', lambda tree: one(one(rectangle(tree), 'fill'), 'type').__setitem__(1, 'outline'))

        ngon_objects = ('<NGON><ID>ngon</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>'
                        '<Radius>5</Radius><Sides>4</Sides></NGON>'
                        '<SymbolShape><ID>ngon-shape</ID><Shape>ngon</Shape><LineWidth>0.1</LineWidth></SymbolShape>')
        ngon = convert('ngon', ngon_objects + symbol_source('ngon').replace(
            '</SubPart>', '<Shapes>ngon-shape</Shapes></SubPart>'), code='DRAWING_STATIC_EXPORT')
        mutate(ngon, '缺省内接多边形轮廓', lambda tree: children(one(children(children(drawing(tree), 'symbol')[0],
               'polyline')[-1], 'pts'), 'xy')[1].__setitem__(2, '99'))

        curve_objects = ('<Circle2D><ID>circle</ID><CenterPoint><X>2</X><Y>4</Y></CenterPoint><Radius>2</Radius></Circle2D>'
                         '<SymbolShape><ID>circle-shape</ID><Shape>circle</Shape><LineWidth>0.1</LineWidth></SymbolShape>'
                         '<BezierCurve2D><ID>bezier</ID>' + ''.join(
                             '<ControlPoint><X>' + str(x) + '</X><Y>' + str(y) + '</Y></ControlPoint>'
                             for x, y in ((0, 0), (1, 2), (2, 2), (3, 0))) + '</BezierCurve2D>'
                         '<SymbolShape><ID>bezier-shape</ID><Shape>bezier</Shape><LineWidth>0.1</LineWidth></SymbolShape>')
        curved = convert('curved', curve_objects + symbol_source('curved').replace(
            '</SubPart>', '<Shapes>circle-shape</Shapes><Shapes>bezier-shape</Shapes></SubPart>'),
                         code='DRAWING_STATIC_EXPORT')
        mutate(curved, '圆半径', lambda tree: one(children(children(drawing(tree), 'symbol')[0], 'circle')[0],
               'radius').__setitem__(1, '99'))
        mutate(curved, 'Bezier轮廓', lambda tree: children(one(children(children(drawing(tree), 'symbol')[0],
               'bezier')[0], 'pts'), 'xy')[1].__setitem__(2, '99'))

        explicit = convert('explicit', symbol_source('explicit', explicit=True, collision=True, pin_length='1'),
                           code='DRAWING_STATIC_EXPORT')
        props = [p for p in children(drawing(explicit[2]), 'property') if not p[1].startswith('DISA.Semantics__/')]
        assert {p[1] for p in props} == {'Reference', 'Value', 'Footprint', 'Datasheet',
                                       'DISA.Semantics', 'DISA.Semantics_/Note'}
        assert [p[2] for p in props if p[1].startswith('DISA.Semantics')] == ['业务属性0', '业务属性1']
        assert next(p for p in props if p[1] == 'Reference')[2] == '图框R'
        for key in ('Reference', 'Value'):
            assert not any('hide' in e for e in children(next(p for p in props if p[1] == key), 'effects'))
            mutate(explicit, '显式' + key + '被隐藏', lambda tree, key=key: next(
                p for p in children(drawing(tree), 'property') if p[1] == key).append(['effects', 'hide']))

        mixed = convert('mixed', symbol_source('drawing') + symbol_source('component', 'Component'),
                        code='DRAWING_STATIC_EXPORT')
        component = children(mixed[2], 'symbol')[1]
        assert all(one(component, key)[1] == 'yes' for key in ('in_bom', 'on_board'))
        mutate(mixed, '跨根图形泄漏', lambda tree: children(children(tree, 'symbol')[1], 'symbol')[0].append(
            copy.deepcopy(children(children(drawing(tree), 'symbol')[0], 'rectangle')[0])))
        convert('Netport', symbol_source('Netport', 'Netport'), success=False, code='TARGET_SEMANTICS_UNCONFIRMED')
        convert('zero-pin', symbol_source('zero', pin_length='0'), code='DISA_ZERO_LENGTH_PIN')
    print('Drawing 正例、混合根及篡改回读通过；拒绝篡改 ' + str(checks) + ' 项')


if __name__ == '__main__':
    main()
