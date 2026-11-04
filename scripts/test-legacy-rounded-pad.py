"""历史百分比圆角回归：固定原始尺寸、严格识别边界与独立轮廓篡改检测。"""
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
from verify_pad_fields import shape_child, target_pad_at
from verify_polygon_pad import native_polygon
from verify_rounded_pad import compare_rounded, rounded_contour_error

SHAPE = 'FOOTPRINT_LEGACY_PAD_SHAPE_NORMALIZED'
APPROX = 'FOOTPRINT_PAD_APPROXIMATED'


def field(node, key, value):
    ET.SubElement(node, key).text = str(value)


def point(node, key, x=0, y=0):
    value = ET.SubElement(node, key)
    field(value, 'X', x); field(value, 'Y', y)
    return value


def fixture(single=False, angle=0, percent=38.46154):
    root = ET.Element('root', xmlns=NS)
    for name, width in [('a', 1.3)] if single else [('a', 1.3), ('b', 2)]:
        rectangle = ET.SubElement(root, 'Rectangle')
        for key, value in (('ID', 'rect-' + name), ('Width', width), ('Height', 1.3),
                           ('Rotation', 0), ('ChamferX', percent), ('ChamferY', percent)):
            field(rectangle, key, value)
        point(rectangle, 'Position', width / 2, -.65)
        shape = ET.SubElement(root, 'PadShape')
        field(shape, 'ID', 'shape-' + name); field(shape, 'Shape', 'rect-' + name)
        stack = ET.SubElement(root, 'PadStack')
        field(stack, 'ID', 'stack-' + name); field(stack, 'Name', '')
        field(stack, 'PadStackType', 'BlindBuriedVia')
        for layer_name in ('TopLayer', 'TopSolderMaskLayer', 'TopPasteMaskLayer'):
            layer = ET.SubElement(stack, 'LayerPadShape')
            field(layer, 'Layer', layer_name); field(layer, 'RegularPad', 'shape-' + name)
    footprint = ET.SubElement(root, 'Footprint')
    field(footprint, 'ID', 'fp'); field(footprint, 'Name', 'legacy-rounded')
    pads = [('1', 'a', -1.15, 2.75)] if single else [
        ('1', 'a', -1.15, 2.75), ('2', 'b', 0, -2.75), ('3', 'a', 1.15, 2.75)]
    for number, stack, x, y in pads:
        pad = ET.SubElement(root, 'Pad')
        field(pad, 'ID', 'p' + number); field(pad, 'PadNumber', number)
        field(pad, 'PadStack', 'stack-' + stack); field(pad, 'Rotation', angle)
        point(pad, 'Location', x, y); field(footprint, 'Pad', 'p' + number)
    return root


def shapes(stack):
    return [shape_child(one(layer, 'regularpad')) for layer in children(stack, 'design_layer')] + [
        shape_child(layer) for layer in children(stack, 'mask_layer')]


def expression(value):
    return '(' + ' '.join(map(expression, value)) + ')' if isinstance(value, list) else json.dumps(str(value))


def polygon(points, name='test'):
    points = points + points[:1]
    raw = lambda p: [str(round(p[0] * 1000000)), str(round(-p[1] * 1000000))]
    return ['custom', ['name', name], ['offsetX', '0'], ['offsetY', '0']] + [
        ['gr_line', ['start', *raw(a)], ['end', *raw(b)], ['width', '0']]
        for a, b in zip(points, points[1:])]


def analytic_checker_self_test():
    # 正方形和菱形相对单位圆的解析Hausdorff距离，独立覆盖圆弧中点极值。
    square = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    diamond = [(1, 0), (0, 1), (-1, 0), (0, -1)]
    assert abs(rounded_contour_error(square, (2, 2, 1)) - (math.sqrt(2) - 1)) < 1e-12
    assert abs(rounded_contour_error(diamond, (2, 2, 1)) - (1 - math.sqrt(.5))) < 1e-12
    assert abs(rounded_contour_error([(x + .2, y) for x, y in square], (2, 2, 1)) -
               (math.hypot(1.2, 1) - 1)) < 1e-12
    from verify_pad_fields import rotate
    points = [(math.cos(i * 2 * math.pi / 128), math.sin(i * 2 * math.pi / 128)) for i in range(128)]
    for angle in (0, .37, -math.pi / 2):
        errors = [compare_rounded(polygon(order), ('legacy_rounded_rectangle', (2, 2, 1), (0, 0), 0),
                                  (3.0001, 3.9999, angle), (3, 4, angle))
                  for order in (points, list(reversed(points)))]
        assert abs(errors[0] - errors[1]) < 1e-12 and errors[0] < .0005, errors
        contour = [rotate((.8 * math.cos(i * 2 * math.pi / 17), .5 * math.sin(i * 2 * math.pi / 17)), angle)
                   for i in range(17)]
        contour = [(x + .13, y - .07) for x, y in contour]
        exact = rounded_contour_error(contour, (2.3, 1.6, .2))
        directions = [i * 2 * math.pi / 20000 for i in range(20000)]
        directions += [math.atan2(a[0] - b[0], b[1] - a[1])
                       for a, b in zip(contour, contour[1:] + contour[:1])]
        sampled = 0
        for a in directions:
            x, y = math.cos(a), math.sin(a)
            value = max(px * x + py * y for px, py in contour) - (.95 * abs(x) + .6 * abs(y) + .2)
            sampled = max(sampled, abs(value))
        assert -1e-12 <= exact - sampled < 1e-6, (exact, sampled)


def main():
    analytic_checker_self_test()
    cli = str(Path(sys.argv[1]).resolve())
    counts = {'passed': 0, 'rejected': 0, 'mutations': 0}
    with tempfile.TemporaryDirectory(prefix='disa-legacy-rounded-', dir='/tmp') as temporary:
        work = Path(temporary)

        def run(name, root, rounded=None, rejected=None, options=(), outputs=1, legacy_warnings=None):
            source, output = work / (name + '.dfoo'), work / (name + '.gftp')
            source.write_text(ET.tostring(root, encoding='unicode'), encoding='utf-8')
            before = source.read_bytes()
            result = subprocess.run([cli, 'convert', '--input', str(source), '--output', str(output), *options],
                                    capture_output=True, encoding='utf-8', timeout=60)
            status = json.loads(result.stdout)
            assert status['schemaVersion'] == '2.0' and source.read_bytes() == before
            if rejected:
                assert result.returncode != 0 and not status['ok'] and not output.exists(), status
                assert rejected in [d['code'] for d in status['diagnostics']], status
                counts['rejected'] += 1
                return
            assert result.returncode == 0 and status['ok'], status
            expected = len(root.findall('PadStack')) if rounded is None else rounded
            assert len(status['outputFiles']) == outputs, status
            for path in map(Path, status['outputFiles']):
                tree = read_tree(path)
                assert verify(path, [source])['ok']
                stacks = children(tree, 'gpadstack')
                assert sum(any(s[0] == 'custom' for s in shapes(stack)) for stack in stacks) == expected
                if rounded is None:
                    source_pads = {p.findtext('PadNumber'): p for p in root.findall('Pad')}
                    for pad in children(tree, 'pad'):
                        original = source_pads[pad[2]]
                        at = target_pad_at(pad)
                        assert math.dist(at[:2], tuple(float(original.findtext('Location/' + a)) for a in ('X', 'Y'))) < 1e-6
                    for stack in stacks:
                        entries = shapes(stack)
                        assert len(entries) == 3 and all(s[0] == 'custom' for s in entries)
            for code in (SHAPE, APPROX):
                warnings = [d for d in status['diagnostics'] if d['code'] == code]
                assert len(warnings) == (expected if legacy_warnings is None else legacy_warnings), (name, code, warnings)
                assert all(d['severity'] == 'warning' and 'stack-' in d['message'] for d in warnings)
            counts['passed'] += 1
            return source, Path(status['outputFiles'][0])

        def mutation(source, output, name, change):
            tree = read_tree(output); change(tree)
            path = work / (name + '.gftp'); path.write_text(expression(tree), encoding='utf-8')
            try:
                verify(path, [source])
            except ValueError:
                counts['mutations'] += 1
            else:
                raise AssertionError('独立回读未检出篡改: ' + name)

        source, output = run('potentiometer', fixture())
        tree = read_tree(output)
        for stack in children(tree, 'gpadstack'):
            width = 1.3 if one(stack, 'name')[1] == 'stack-a' else 2
            for shape in shapes(stack):
                # 基准直接锁定原始封装0.25mm半径，不从XML百分比或生产采样推导。
                compare_rounded(shape, ('legacy_rounded_rectangle', (width, 1.3, .25), (0, 0), 0))

        def first_shape(tree):
            return shapes(children(tree, 'gpadstack')[0])[0]

        def replace_square(tree):
            first_shape(tree)[:] = ['rectangle', ['width', '1300000'], ['height', '1300000']]

        def wrong_radius(tree):
            shape = first_shape(tree)
            points = native_polygon(shape)[:-1]
            # 保持外框及切点的圆角中心位置变化，产生0.1mm半径而非0.25mm。
            changed = []
            for x, y in points:
                cx, cy = math.copysign(.4, x), math.copysign(.4, y)
                changed.append((math.copysign(.55, x) + (x - cx) * .4,
                                math.copysign(.55, y) + (y - cy) * .4))
            shape[:] = polygon(changed, one(shape, 'name')[1])

        def shifted(tree):
            one(first_shape(tree), 'offsetX')[1] = '10000'

        def missing_layer(tree):
            stack = children(tree, 'gpadstack')[0]
            stack.remove(children(stack, 'mask_layer')[0])

        def dent(tree):
            shape = first_shape(tree)
            points = native_polygon(shape)[:-1]
            index = next(i for i, p in enumerate(points) if p[1] == max(y for _, y in points))
            a, b = points[index], points[(index + 1) % len(points)]
            points.insert(index + 1, ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2 - .01))
            shape[:] = polygon(points, one(shape, 'name')[1])

        for name, change in [('sharp', replace_square), ('radius', wrong_radius), ('offset', shifted),
                             ('missing-mask', missing_layer), ('dent', dent)]:
            mutation(source, output, name, change)
        for angle in (math.pi / 2, .37, -math.pi / 3):
            run('rotation-' + str(angle), fixture(angle=angle))
        root = fixture(); second = copy.deepcopy(root.find('Footprint'))
        second.find('ID').text = 'fp2'; second.find('Name').text = 'second'; root.append(second)
        run('shared-stack-two-footprints', root, outputs=2)
        root = fixture(single=True); root.find('Rectangle/Position/X').text = str(.65 + 1e-15)
        run('roundoff-position', root)
        for percentage in (50, 100, math.nextafter(.65, math.inf)):
            run('percent-' + str(percentage), fixture(single=True, percent=percentage))
        root = fixture(single=True); alias = copy.deepcopy(root.find('PadShape'))
        alias.find('ID').text = 'alias'; root.append(alias)
        root.findall('PadStack/LayerPadShape')[1].find('RegularPad').text = 'alias'
        run('same-rectangle-alias', root)
        for percentage in (0, .65, 100.000001):
            run('inactive-' + str(percentage), fixture(single=True, percent=percentage), rounded=0)
        for path, value in [('PadStack/Name', 'named'), ('PadStack/PadStackType', 'SMDPad'),
                            ('Rectangle/Position/X', '.65001'), ('Rectangle/Rotation', '.2'),
                            ('Rectangle/ChamferY', '38.46155')]:
            root = fixture(single=True); root.find(path).text = value
            run('nonmatch-' + path.replace('/', '-'), root, rounded=0)
        root = fixture(single=True); root.find('PadStack').remove(root.findall('PadStack/LayerPadShape')[-1])
        run('missing-source-layer', root, rounded=0)
        root = fixture(single=True); root.find('PadStack').append(copy.deepcopy(root.find('PadStack/LayerPadShape')))
        run('duplicate-source-layer', root, rounded=0)
        root = fixture(single=True); circle = ET.SubElement(root, 'Circle2D')
        field(circle, 'ID', 'hole'); field(circle, 'Radius', .2); point(circle, 'CenterPoint')
        drill = ET.SubElement(root.find('PadStack'), 'Drill')
        field(drill, 'HoleShape', 'hole'); field(drill, 'Plated', 'true'); point(drill, 'DrillArray')
        run('hole', root, rounded=0)
        for role in ('ThermalPad', 'AntiPad'):
            root = fixture(single=True); field(root.find('PadStack/LayerPadShape'), role, 'shape-a')
            run('negative-' + role, root, rounded=0)
        root = fixture(single=True, percent=.25)
        for corner in ('ChamferUL', 'ChamferUR', 'ChamferLL', 'ChamferLR'):
            field(root.find('Rectangle'), corner, 'LineSgement')
        run('explicit-chamfer', root, rounded=0)
        root = fixture(single=True, percent=.25)
        for corner in ('ChamferUL', 'ChamferUR', 'ChamferLL', 'ChamferLR'):
            field(root.find('Rectangle'), corner, 'Elliptic')
        run('explicit-rounded-outline', root, rounded=1, legacy_warnings=0)
        run('segment-budget', fixture(single=True), rejected='RESOURCE_LIMIT_EXCEEDED',
            options=('--max-curve-segments', '4'))
        run('negative-percent', fixture(single=True, percent=-1), rejected='INVALID_DISA_GEOMETRY')
        print('legacy rounded pad passed: ' + json.dumps(counts))


if __name__ == '__main__':
    main()
