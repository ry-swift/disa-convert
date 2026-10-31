"""验收多片直线/圆弧热焊兼容，并独立拒绝漏片、连桥、改形和归属篡改。"""
import copy
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def field(node, key, value):
    ET.SubElement(node, key).text = str(value)


def position(node, key, point):
    item = ET.SubElement(node, key)
    field(item, 'X', point[0]); field(item, 'Y', point[1])


def source(pieces=4, reverse_lines=False, seam=0, hole=False, overlap=False):
    root = ET.Element('root', xmlns=NS)
    for identity, radius in (('regular', .5), ('anti', 1.2), ('hole', .15)):
        circle = ET.SubElement(root, 'Circle2D'); field(circle, 'ID', identity)
        position(circle, 'CenterPoint', (0, 0)); field(circle, 'Radius', radius)
        if identity != 'hole':
            shape = ET.SubElement(root, 'PadShape'); field(shape, 'ID', identity + '-shape'); field(shape, 'Shape', identity)
    thermal = ET.SubElement(root, 'PadShape'); field(thermal, 'ID', 'thermal')
    for index in range(pieces):
        start = .2 + (0 if overlap and index == 1 else index) * math.pi / 2
        end = start + 1
        refs = []
        for suffix, radius in (('outer', 1), ('inner', .6)):
            arc = ET.SubElement(root, 'Arc2D'); field(arc, 'ID', f'{suffix}{index}')
            position(arc, 'CenterPoint', (0, 0))
            for key, value in (('Radius', radius), ('StartAngle', start), ('EndAngle', end)):
                field(arc, key, value)
        a = tuple(round(v, 6) for v in (math.cos(end), math.sin(end)))
        b = tuple(round(.6 * v, 6) for v in (math.cos(end), math.sin(end)))
        c = tuple(round(.6 * v, 6) for v in (math.cos(start), math.sin(start)))
        d = tuple(round(v, 6) for v in (math.cos(start), math.sin(start)))
        if index == 0:
            a = a[0] + seam, a[1]
        for suffix, first, last in (('end', a, b), ('start', c, d)):
            line = ET.SubElement(root, 'LineSegment2D'); field(line, 'ID', f'{suffix}{index}')
            position(line, 'StartPoint', last if reverse_lines else first)
            position(line, 'EndPoint', first if reverse_lines else last)
        refs = [f'outer{index}', f'end{index}', f'inner{index}', f'start{index}']
        outline = ET.SubElement(root, 'Polycurve2D'); field(outline, 'ID', f'outline{index}')
        for ref in refs:
            field(outline, 'Curve', ref)
        polygon = ET.SubElement(root, 'Polygon2D'); field(polygon, 'ID', f'polygon{index}')
        field(polygon, 'Outline', f'outline{index}')
        if hole:
            field(polygon, 'Hole', 'hole')
        field(thermal, 'Shape', f'polygon{index}')
    stack = ET.SubElement(root, 'PadStack')
    for key, value in (('ID', 'stack'), ('Name', 'thermal-stack'), ('PadStackType', 'ThroughPad')):
        field(stack, key, value)
    for role, ref in (('RegularPad', 'regular-shape'), ('ThermalPad', 'thermal'), ('AntiPad', 'anti-shape')):
        layer = ET.SubElement(stack, 'LayerPadShape'); field(layer, 'Layer', 'TopLayer'); field(layer, role, ref)
    layer = ET.SubElement(stack, 'LayerPadShape'); field(layer, 'Layer', 'BottomLayer'); field(layer, 'RegularPad', 'regular-shape')
    drill = ET.SubElement(stack, 'Drill'); field(drill, 'HoleShape', 'hole'); field(drill, 'Plated', 'true')
    position(drill, 'DrillArray', (0, 0))
    owner = ET.SubElement(root, 'Footprint'); field(owner, 'ID', 'fp'); field(owner, 'Name', 'thermal-readback')
    for index, angle in enumerate((0, .37, math.pi / 2)):
        pad = ET.SubElement(root, 'Pad')
        for key, value in (('ID', f'pad{index}'), ('PadNumber', index + 1), ('PadStack', 'stack'), ('Rotation', angle)):
            field(pad, key, value)
        position(pad, 'Location', (index * 3.1, -index * 2.3)); field(owner, 'Pad', f'pad{index}')
    return ET.tostring(root, encoding='unicode')


def expression(value):
    return '(' + ' '.join(expression(n) for n in value) + ')' if isinstance(value, list) else json.dumps(str(value))


def extra_outline_source(kind, gap=0):
    root = ET.fromstring(source(pieces=0))
    for node in root.iter():
        node.tag = node.tag.split('}')[-1]
    root.set('xmlns', NS)
    thermal_shape = next(n for n in root.findall('PadShape') if n.findtext('ID') == 'thermal')
    if kind == 'tiny-circle':
        arc = ET.SubElement(root, 'Arc2D'); field(arc, 'ID', 'tiny-arc')
        position(arc, 'CenterPoint', (0, 0))
        for key, value in (('Radius', .0001), ('StartAngle', 0), ('EndAngle', math.tau)):
            field(arc, key, value)
        outline = ET.SubElement(root, 'Polycurve2D'); field(outline, 'ID', 'tiny-outline'); field(outline, 'Curve', 'tiny-arc')
        polygon = ET.SubElement(root, 'Polygon2D'); field(polygon, 'ID', 'tiny-polygon')
        field(polygon, 'Outline', 'tiny-outline'); field(thermal_shape, 'Shape', 'tiny-polygon')
    elif kind == 'arc-seam':
        outline = ET.SubElement(root, 'Polycurve2D'); field(outline, 'ID', 'arc-outline')
        for index in range(2):
            arc = ET.SubElement(root, 'Arc2D'); field(arc, 'ID', f'joined{index}')
            position(arc, 'CenterPoint', (gap if index else 0, 0))
            for key, value in (('Radius', .8), ('StartAngle', index * math.pi), ('EndAngle', (index + 1) * math.pi)):
                field(arc, key, value)
            field(outline, 'Curve', f'joined{index}')
        polygon = ET.SubElement(root, 'Polygon2D'); field(polygon, 'ID', 'arc-polygon')
        field(polygon, 'Outline', 'arc-outline'); field(thermal_shape, 'Shape', 'arc-polygon')
    else:
        for index in range(2):
            outline = ET.SubElement(root, kind); field(outline, 'ID', f'straight{index}')
            if kind == 'Rectangle':
                position(outline, 'Position', (-.8 + index * 1.6, .25))
                field(outline, 'Width', .3); field(outline, 'Height', .5)
            else:
                position(outline, 'CenterPoint', (-.8 + index * 1.6, 0))
                for key, value in (('Sides', 5), ('Radius', .2), ('Rotation', '.2'), ('IsCircumscribed', 'true')):
                    field(outline, key, value)
            polygon = ET.SubElement(root, 'Polygon2D'); field(polygon, 'ID', f'straight-polygon{index}')
            field(polygon, 'Outline', f'straight{index}'); field(thermal_shape, 'Shape', f'straight-polygon{index}')
    return ET.tostring(root, encoding='unicode')


def thermal(tree):
    stack = one(tree, 'gpadstack')
    layer = next(n for n in children(stack, 'design_layer') if one(n, 'name')[1] == 'BEGIN LAYER')
    return one(one(layer, 'theramlpad'), 'custom')


def self_touch_source():
    root = ET.fromstring(source(pieces=0))
    for node in root.iter():
        node.tag = node.tag.split('}')[-1]
    root.set('xmlns', NS)
    arc = ET.SubElement(root, 'Arc2D'); field(arc, 'ID', 'touch-arc')
    position(arc, 'CenterPoint', (0, 1.04))
    for key, value in (('Radius', 1.04), ('StartAngle', math.pi), ('EndAngle', math.tau)):
        field(arc, key, value)
    points = ((1.04, 1.04), (1.04, 0), (-1.04, 0), (-1.04, 1.04))
    outline = ET.SubElement(root, 'Polycurve2D'); field(outline, 'ID', 'touch-outline'); field(outline, 'Curve', 'touch-arc')
    for i, (a, b) in enumerate(zip(points, points[1:])):
        line = ET.SubElement(root, 'LineSegment2D'); field(line, 'ID', f'touch-line{i}')
        position(line, 'StartPoint', a); position(line, 'EndPoint', b); field(outline, 'Curve', f'touch-line{i}')
    polygon = ET.SubElement(root, 'Polygon2D'); field(polygon, 'ID', 'touch-polygon'); field(polygon, 'Outline', 'touch-outline')
    shape = next(n for n in root.findall('PadShape') if n.findtext('ID') == 'thermal'); field(shape, 'Shape', 'touch-polygon')
    return ET.tostring(root, encoding='unicode')


def rings(tree):
    result, current = [], []
    for line in children(thermal(tree), 'gr_line'):
        current.append(line)
        if one(line, 'end')[1:] == one(current[0], 'start')[1:]:
            result.append(current); current = []
    assert not current
    return result


def main():
    cli = str(Path(sys.argv[1]).resolve())
    accepted = rejected = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-thermal-readback-') as tmp:
        directory = Path(tmp)

        def run(name, content, success=True):
            nonlocal accepted, rejected
            raw, output = directory / (name + '.dfoo'), directory / (name + '.gftp')
            raw.write_text(content, encoding='utf-8'); original = raw.read_bytes()
            proc = subprocess.run([cli, 'convert', '--input', str(raw), '--output', str(output)],
                                  capture_output=True, text=True, timeout=60)
            report = json.loads(proc.stdout)
            assert raw.read_bytes() == original
            if success:
                assert proc.returncode == 0 and report['ok'], report
                assert verify(output, [raw])['ok']
                accepted += 1
            else:
                assert proc.returncode == 1 and not report['ok'] and not output.exists() and not report['artifacts'], report
                rejected += 1
            return raw, output

        raw, output = run('four-pieces', source())
        tree = read_tree(output)
        assert len(rings(tree)) == 4
        run('single-piece', source(pieces=1))
        run('reversed-lines', source(reverse_lines=True))
        run('bounded-seam', source(seam=.00009))
        run('rectangle-pieces', extra_outline_source('Rectangle'))
        run('ngon-pieces', extra_outline_source('NGON'))
        run('single-small-circle', extra_outline_source('tiny-circle'))
        run('bounded-arc-seam', extra_outline_source('arc-seam', .00015))
        run('unbounded-arc-seam', extra_outline_source('arc-seam', .00021), False)
        for name, options in (('unbounded-seam', {'seam': .00011}), ('holed', {'hole': True}), ('overlap', {'overlap': True})):
            run(name, source(**options), False)
        touching, _ = run('self-touch', self_touch_source(), False)
        # 75条弦在真实切点上方制造假间隙；目标折线本身合法，仍必须拒绝无效的解析源。
        false_gap = copy.deepcopy(tree)
        shape = thermal(false_gap)
        shape[:] = [n for n in shape if not isinstance(n, list) or n[0] != 'gr_line']
        points = [(1.04 * math.cos(math.pi + math.pi * i / 75), 1.04 + 1.04 * math.sin(math.pi + math.pi * i / 75)) for i in range(76)]
        points[0], points[-1] = (-1.04, 1.04), (1.04, 1.04)
        points += [(1.04, 0), (-1.04, 0), points[0]]
        for a, b in zip(points, points[1:]):
            value = lambda p: [str(round(p[0] * 1000000)), str(round(-p[1] * 1000000))]
            shape.append(['gr_line', ['start', *value(a)], ['end', *value(b)], ['width', '0']])
        from verify_thermal_pad import native_thermal, source_thermal
        assert len(native_thermal(shape)) == 1
        source_root = ET.fromstring(self_touch_source())
        for node in source_root.iter():
            node.tag = node.tag.split('}')[-1]
        objects = {n.findtext('ID'): n for n in source_root if n.findtext('ID')}
        try:
            source_thermal(objects['thermal'], objects)
        except ValueError as error:
            assert '误差带相接' in str(error), error
        else:
            raise AssertionError('源自接触被高精度参考采样隐藏')
        false_target = directory / 'false-gap.gftp'; false_target.write_text(expression(false_gap), encoding='utf-8')
        try:
            verify(false_target, [touching])
        except ValueError:
            mutations += 1
        else:
            raise AssertionError('假间隙目标掩盖了源自接触')

        def reject(mutate):
            nonlocal mutations
            modified = copy.deepcopy(tree); mutate(modified)
            target = directory / 'tampered.gftp'; target.write_text(expression(modified), encoding='utf-8')
            try:
                verify(target, [raw])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('独立回读未拒绝热焊篡改')

        def drop_piece(t):
            shape = thermal(t)
            for line in rings(t)[0]:
                shape.remove(line)
        reject(drop_piece)
        reject(lambda t: thermal(t).extend(copy.deepcopy(rings(t)[0])))
        reject(lambda t: one(thermal(t), 'offsetX').__setitem__(1, '100000'))
        reject(lambda t: one(thermal(t), 'name').__setitem__(1, ''))

        def move_vertex(t):
            edges = rings(t)[0]
            value = str(float(one(edges[0], 'end')[1]) + 100000)
            one(edges[0], 'end')[1] = one(edges[1], 'start')[1] = value
        reject(move_vertex)

        def translate(t):
            for edge in children(thermal(t), 'gr_line'):
                for key in ('start', 'end'):
                    value = one(edge, key); value[1] = str(float(value[1]) + 100000)
        reject(translate)

        def bridge(t):
            first, second = rings(t)[:2]
            one(first[-1], 'end')[1:] = one(second[0], 'start')[1:]
            one(second[-1], 'end')[1:] = one(first[0], 'start')[1:]
        reject(bridge)
        reject(lambda t: one(children(thermal(t), 'gr_line')[0], 'width').__setitem__(1, '1'))
        reject(lambda t: one(children(thermal(t), 'gr_line')[0], 'start').__setitem__(1, '0.5'))
        reject(lambda t: thermal(t).__setitem__(slice(None), ['circle', ['diameter', '2000000']]))
        changed = ET.fromstring(source())
        for node in changed.iter():
            if node.tag.split('}')[-1] == 'ThermalPad':
                node.text = 'anti-shape'
        wrong = directory / 'wrong-source.dfoo'; wrong.write_text(ET.tostring(changed, encoding='unicode'), encoding='utf-8')
        try:
            verify(output, [wrong])
        except ValueError:
            mutations += 1
        else:
            raise AssertionError('独立回读未拒绝错误热焊来源')
        print(json.dumps({'accepted': accepted, 'rejected': rejected, 'tamperingDetected': mutations}, ensure_ascii=False))


if __name__ == '__main__':
    main()
