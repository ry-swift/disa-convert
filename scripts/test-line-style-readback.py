"""五种符号线型的文件级验收；源 XML 与篡改产物均只写临时目录。"""
import copy
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify, xml_root
from verify_drawing import _verify_style


STYLES = {'Solid': 'solid', 'Dot': 'dot', 'Dash': 'dash', 'DotDash': 'dash_dot', 'Phantom': 'dash_dot_dot'}
GRAPHICS = {'polyline', 'rectangle', 'circle', 'arc', 'bezier'}
KINDS = ['polyline', 'rectangle', 'circle', 'arc', 'bezier', 'polyline']


def point(name, x, y):
    return f'<{name}><X>{x}</X><Y>{y}</Y></{name}>'


def document(style, purpose='Component', parts=1, mode='visible', only=None):
    geometries = [
        '<LineSegment2D><ID>g0</ID>' + point('StartPoint', 1, 2) + point('EndPoint', 4, 6) + '</LineSegment2D>',
        '<Rectangle><ID>g1</ID>' + point('Position', 3, 5) + '<Width>4</Width><Height>3</Height></Rectangle>',
        '<Circle2D><ID>g2</ID>' + point('CenterPoint', -3, 2) + '<Radius>2</Radius></Circle2D>',
        '<Arc2D><ID>g3</ID>' + point('CenterPoint', 0, 0) +
        '<Radius>3</Radius><StartAngle>0</StartAngle><EndAngle>1.5</EndAngle></Arc2D>',
        '<BezierCurve2D><ID>g4</ID>' + ''.join(point('ControlPoint', x, y) for x, y in
                                                   ((0, 0), (1, 2), (3, 2), (4, 0))) + '</BezierCurve2D>',
        '<Ellipse2D><ID>g5</ID>' + point('CenterPoint', 5, -4) + point('AxisX', 1, 0) +
        '<RadiusX>3</RadiusX><RadiusY>2</RadiusY></Ellipse2D>',
    ]
    indices = list(range(6)) if only is None else [only]
    fields = ('' if style is None else f'<LineStyle>{style}</LineStyle>')
    fields += '<LineColor>' + ('AABBCC00' if mode == 'transparent' else 'AABBCC80') + '</LineColor>'
    fields += '<LineVisible>' + ('false' if mode in ('hidden', 'no-outline') else 'true') + '</LineVisible>'
    fields += '<FillStyle>' + ('None' if mode == 'hidden' else 'Solid') + '</FillStyle><FillColor>112233FF</FillColor>'
    shapes = ''.join(f'<SymbolShape><ID>sh{i}</ID><Shape>g{i}</Shape><LineWidth>{0.1 + i / 100:.2f}</LineWidth>' +
                     fields + '</SymbolShape>' for i in indices)
    units = ''.join('<SubPart><Name>' + str(part + 1) + '</Name>' + ''.join(
        f'<Shapes>sh{i}</Shapes>' for i in (indices if part == 0 else reversed(indices))) + '</SubPart>'
                    for part in range(parts))
    return ('<root xmlns="' + NS + '">' + ''.join(geometries[i] for i in indices) + shapes +
            '<Symbol><ID>s</ID><Name>line-styles</Name><Purpose>' + purpose + '</Purpose>' + units + '</Symbol></root>')


def expression(node):
    if isinstance(node, list):
        return '(' + ' '.join(expression(value) for value in node) + ')'
    return str(node) if re.fullmatch(r'[^\s()";]+', str(node)) else json.dumps(node, ensure_ascii=False)


def units(tree):
    return children(children(tree, 'symbol')[0], 'symbol')


def graphics(unit):
    return [node for node in unit if isinstance(node, list) and node and node[0] in GRAPHICS]


def normalized(tree):
    result = copy.deepcopy(tree)
    for unit in units(result):
        for graphic in graphics(unit):
            one(one(graphic, 'stroke'), 'type')[1] = 'solid'
    return result


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = rejected = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-line-style-') as temporary:
        directory = Path(temporary)

        def convert(name, source, code=None):
            nonlocal passed, rejected
            original, output = directory / (name + '.dsym'), directory / (name + '.gsym')
            original.write_text(source, encoding='utf-8')
            process = subprocess.run([str(cli), 'convert', '--input', str(original), '--output', str(output)],
                                     capture_output=True, text=True, encoding='utf-8')
            result = json.loads(process.stdout)
            assert result['schemaVersion'] == '2.0', result
            assert process.returncode == result['exitCode'] == (1 if code else 0), result
            assert result['ok'] is (code is None), result
            if code:
                assert any(d['code'] == code and d['severity'] == 'blocking' for d in result['diagnostics']), result
                assert not result['artifacts'] and not result['outputFiles'] and not output.exists(), result
                rejected += 1
                return
            assert output.is_file() and len(result['outputFiles']) == 1, result
            root = xml_root(original)
            expected = [n for n in root.findall('SymbolShape') if n.findtext('LineStyle') == 'Phantom']
            warnings = [d for d in result['diagnostics'] if d['code'] == 'PHANTOM_LINE_STYLE_UNVERIFIED']
            assert len(warnings) == len(expected), result
            for node, warning in zip(expected, warnings):
                assert warning['severity'] == 'warning' and node.findtext('ID') in warning['message'], warning
                assert re.search(r'\$\.SymbolShape\[\d+\]\.LineStyle\[0\]', warning['message']), warning
                assert 'Genesis 导入和显示尚未验证' in warning['message'], warning
            verify(output, [original])
            tree = read_tree(output)
            assert one(tree, 'version')[1] == '20211014'
            passed += 1
            return original, output, tree

        def mutate(case, action):
            nonlocal mutations
            source, _, tree = case
            altered = copy.deepcopy(tree)
            action(altered)
            path = directory / 'tampered.gsym'
            path.write_text(expression(altered), encoding='utf-8')
            try:
                verify(path, [source])
            except (ValueError, AssertionError):
                mutations += 1
            else:
                raise AssertionError('独立回读漏检线型篡改')

        for purpose in ('Component', 'Drawing'):
            for count in (1, 2):
                baseline = None
                for style, native_style in STYLES.items():
                    case = convert(f'{purpose}-{count}-{style}', document(style, purpose, count))
                    source, _, tree = case
                    objects = {n.findtext('ID'): n for n in xml_root(source) if n.findtext('ID')}
                    actual_units = units(tree)
                    assert len(actual_units) == count
                    for index, unit in enumerate(actual_units):
                        native = graphics(unit)
                        order = list(range(6)) if index == 0 else list(reversed(range(6)))
                        assert [g[0] for g in native] == [KINDS[i] for i in order]
                        for g, i in zip(native, order):
                            _verify_style(g, objects[f'sh{i}'])
                            assert one(one(g, 'stroke'), 'type')[1] == native_style
                    if baseline is None:
                        baseline = normalized(tree)
                    else:
                        assert normalized(tree) == baseline, '线型以外的几何或样式发生变化'
                    if style == 'Phantom' and count == 1:
                        for i in range(6):
                            for replacement in ('dash_dot', 'solid'):
                                mutate(case, lambda t, i=i, replacement=replacement:
                                       one(one(graphics(units(t)[0])[i], 'stroke'), 'type').__setitem__(1, replacement))
                            mutate(case, lambda t, i=i: one(graphics(units(t)[0])[i], 'stroke').remove(
                                one(one(graphics(units(t)[0])[i], 'stroke'), 'type')))

            for mode in ('no-outline', 'transparent', 'hidden'):
                baseline = convert(purpose + '-' + mode + '-solid', document('Solid', purpose, mode=mode))
                case = convert(purpose + '-' + mode, document('Phantom', purpose, mode=mode))
                assert normalized(case[2]) == normalized(baseline[2]), '隐藏或透明样式行为改变'
                if mode == 'hidden':
                    assert not graphics(units(case[2])[0])
                else:
                    objects = {n.findtext('ID'): n for n in xml_root(case[0]) if n.findtext('ID')}
                    for i, g in enumerate(graphics(units(case[2])[0])):
                        _verify_style(g, objects[f'sh{i}'])

        # 纯直线和纯 Bezier 不能依赖同一子件中恰好有圆弧才检查线型。
        for i in (0, 4):
            case = convert(f'only-{i}', document('Phantom', only=i))
            mutate(case, lambda t: one(one(graphics(units(t)[0])[0], 'stroke'), 'type').__setitem__(1, 'dash_dot'))
        convert('unspecified', document(None))
        for i, style in enumerate(('', 'phantom', 'DashDotDot')):
            convert('invalid-' + str(i), document(style), 'INVALID_DISA_ENUM')
        convert('grid', document('Phantom').replace('<FillStyle>Solid</FillStyle>', '<FillStyle>Grid</FillStyle>'),
                'TARGET_SEMANTICS_UNCONFIRMED')
        convert('bad-geometry', document('Phantom').replace('<Radius>2</Radius>', '<Radius>-2</Radius>'),
                'INVALID_DISA_GEOMETRY')
    print(f'线型验收通过：{passed} 成功、{rejected} 拒绝、{mutations} 篡改检出；Genesis 显示未验证')


if __name__ == '__main__':
    main()
