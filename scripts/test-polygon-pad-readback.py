"""标准构造多边形焊盘及独立回读；不代表 Genesis 导入验收。"""
import argparse
import copy
import json
import math
import subprocess
import tempfile
from pathlib import Path
from verify_disa_semantics import NS, read_tree, verify, xml_root
from verify_pad_fields import children, one, source_pad_at, target_pad_at
from verify_polygon_pad import compare_polygon, source_polygon

CONCAVE = [(1.5, 1.5), (2.5, 1.5), (2.5, -1.5), (-2.5, -1.5),
           (-2.5, 1.5), (-1.5, 1.5), (-1.5, -0.5), (1.5, -0.5)]


def point(name, value):
    return f'<{name}><X>{value[0]}</X><Y>{value[1]}</Y></{name}>'


def source(points=CONCAVE, closed=True, rotation=0.71, layers=None):
    layers = layers or ['TopLayer', 'TopSolderMaskLayer', 'TopPasteMaskLayer']
    geometry, uses = '', ''
    for index, layer in enumerate(layers):
        # 不同层使用不同尺寸与中心，避免共用铜轮廓掩盖掩膜投影错误。
        values = [(x * (1 + index * 0.05) + index * 0.2, y + index * 0.1) for x, y in points]
        if closed:
            values.append(values[0])
        refs = ''
        for edge, (a, b) in enumerate(zip(values, values[1:])):
            identifier = f'l{index}_{edge}'
            geometry += f'<LineSegment2D><ID>{identifier}</ID>{point("StartPoint", a)}{point("EndPoint", b)}</LineSegment2D>'
            refs += f'<Curve>{identifier}</Curve>'
        geometry += (f'<Polycurve2D><ID>c{index}</ID>{refs}</Polycurve2D>'
                     f'<Polygon2D><ID>g{index}</ID><Outline>c{index}</Outline></Polygon2D>'
                     f'<PadShape><ID>s{index}</ID><Shape>g{index}</Shape></PadShape>')
        uses += f'<LayerPadShape><Layer>{layer}</Layer><RegularPad>s{index}</RegularPad></LayerPadShape>'
    pads = ''.join(f'<Pad><ID>p{i}</ID>{point("Location", location)}<PadNumber>{i}</PadNumber>'
                   f'<PadStack>stack</PadStack><Rotation>{angle}</Rotation></Pad>'
                   for i, location, angle in [(1, (-1, -0.5), rotation), (2, (1, 1), -rotation)])
    return (f'<root xmlns="{NS}">{geometry}<PadStack><ID>stack</ID>{uses}<Name>polygon-stack</Name>'
            '<PadStackType>SMDPad</PadStackType></PadStack>' + pads +
            '<Footprint><ID>f</ID><Name>polygon-pad-synthetic</Name><Pad>p1</Pad><Pad>p2</Pad></Footprint></root>')


def execute(cli, directory):
    rows = []

    def run(name, xml, success=True, extra=()):
        src, out = directory / (name + '.dfoo'), directory / (name + '.gftp')
        src.write_text(xml, encoding='utf-8')
        result = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out), *extra],
                                capture_output=True, text=True, encoding='utf-8', timeout=60)
        status = json.loads(result.stdout)
        if success:
            assert result.returncode == 0 and status['ok'], (name, status)
            assert verify(out, [src])['ok'], name
            tree = read_tree(out)
            assert len(children(tree, 'gpadstack')) == 1 and len(children(tree, 'pad')) == 2
        else:
            assert result.returncode == 1 and not status['ok'] and not out.exists(), (name, status)
        rows.append({'name': name, 'expectedSuccess': success, 'passed': True,
                     'diagnostics': status.get('diagnostics', [])})
        return src, out

    fixture = Path(__file__).resolve().parents[1] / 'cpp/tests/fixtures/polygon-pad.dfoo'
    run('shared-shape', fixture.read_text(encoding='utf-8'))
    run('triangle', source([(0, 0), (2, 0), (0, 2)]))
    run('convex', source([(0, 0), (2, 0), (3, 1), (2, 2), (0, 2)]))
    src, out = run('concave', source())
    run('open-auto-close', source(closed=False))
    run('clockwise', source(list(reversed(CONCAVE))))
    run('quarter-turn', source(rotation=math.pi / 2))
    run('all-layers', source(layers=['TopLayer', 'BottomLayer', 'InnerLayer', 'TopSolderMaskLayer',
                                   'BottomSolderMaskLayer', 'TopPasteMaskLayer', 'BottomPasteMaskLayer']))
    mixed = source().replace('<Shape>g2</Shape>', '<Shape>rect</Shape>')
    run('mixed-local-angle', mixed.replace('</root>', '<Rectangle><ID>rect</ID><Position><X>-2</X><Y>1</Y></Position>'
                                          '<Width>4</Width><Height>2</Height><Rotation>0.31</Rotation></Rectangle></root>'))
    drill = source().replace('<PadStackType>SMDPad</PadStackType>', '<PadStackType>ThroughPad</PadStackType>'
                            '<Drill><HoleShape>hole</HoleShape><Plated>true</Plated>' + point('DrillArray', (0.3, -1)) + '</Drill>')
    run('independent-drill', drill.replace('</root>', '<Circle2D><ID>hole</ID><Radius>0.1</Radius></Circle2D></root>'))
    nested = source().replace('<Outline>c0</Outline>', '<Outline>nested</Outline>')
    run('invalid-nested-curve-ref', nested.replace('</root>', '<Polycurve2D><ID>nested</ID><Curve>c0</Curve></Polycurve2D></root>'), False)
    for name, values in [('self-intersection', [(0, 0), (2, 2), (0, 2), (2, 0)]),
                         ('degenerate', [(0, 0), (1, 0), (2, 0)]),
                         ('quantized-edge-collapse', [(0, 0), (0.0000001, 0), (2, 2), (0, 2)])]:
        run(name, source(values), False)
    run('broken-chain', source().replace('<StartPoint><X>2.5</X>', '<StartPoint><X>2.6</X>', 1), False)
    run('missing-ref', source().replace('<Outline>c0</Outline>', '<Outline>missing</Outline>'), False)
    run('holes', source().replace('<Outline>c0</Outline>', '<Hole>c1</Hole><Outline>c0</Outline>'), False)
    run('multiple-shapes', source().replace('<Shape>g0</Shape>', '<Shape>g0</Shape><Shape>g1</Shape>'), False)
    curved = source().replace('<Outline>c0</Outline>', '<Outline>circle</Outline>')
    run('curved', curved.replace('</root>', '<Circle2D><ID>circle</ID><Radius>1</Radius></Circle2D></root>'), False)
    for role in ('ThermalPad', 'AntiPad'):
        run(role, source().replace('<RegularPad>s0</RegularPad>', f'<RegularPad>s0</RegularPad><{role}>s0</{role}>'),
            role == 'ThermalPad')
        if role == 'ThermalPad':
            assert any(d['code'] == 'FOOTPRINT_THERMAL_COMPATIBILITY' and d['severity'] == 'warning'
                       for d in rows[-1]['diagnostics'])
    run('budget', source(), False, ('--max-curve-segments', '3'))

    tree = read_tree(out)
    native = one(one(one(tree, 'gpadstack'), 'design_layer'), 'regularpad')[1]
    root = xml_root(src)
    objects = {n.findtext('ID'): n for n in root if n.find('ID') is not None}
    expected = ('custom', source_polygon(objects['g0'], objects), (0, 0), 0)
    at, source_at = target_pad_at(children(tree, 'pad')[0]), source_pad_at(objects['p1'])
    compare_polygon(native, expected, at, source_at)
    for name in ('notch', 'missing-edge', 'width', 'fractional', 'offset'):
        changed = copy.deepcopy(native)
        edges = children(changed, 'gr_line')
        if name == 'notch':
            # 同时移动凹顶点的两条邻边，闭合性和外接框仍保持不变。
            one(edges[5], 'end')[1] = str(float(one(edges[5], 'end')[1]) + 200000)
            one(edges[6], 'start')[1] = one(edges[5], 'end')[1]
        elif name == 'missing-edge':
            changed.remove(edges[0])
        elif name == 'width':
            one(edges[0], 'width')[1] = '1'
        elif name == 'fractional':
            one(edges[0], 'start')[1] = str(float(one(edges[0], 'start')[1]) + 0.1)
        else:
            one(changed, 'offsetX')[1] = '100000'
        try:
            compare_polygon(changed, expected, at, source_at)
        except ValueError:
            rows.append({'name': 'tampered-' + name, 'passed': True})
        else:
            raise AssertionError('独立回读未拒绝篡改: ' + name)
    (directory / 'report.json').write_text(json.dumps({'synthetic': True, 'editorVerified': False,
                                                     'cases': rows}, ensure_ascii=False, indent=2), encoding='utf-8')
    print(f'{len(rows)} 个多边形焊盘合成样本/篡改检查通过；Genesis未验收')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cli', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=False)
        execute(args.cli.resolve(), args.output)
    else:
        with tempfile.TemporaryDirectory(prefix='disa-polygon-pad-') as temporary:
            execute(args.cli.resolve(), Path(temporary))
