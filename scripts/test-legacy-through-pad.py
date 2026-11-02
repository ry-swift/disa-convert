"""历史通孔回归：固定铜孔几何、严格识别边界及偏移/形状篡改检出。"""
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
from verify_pad_fields import native_shape, shape_child

ORIGIN = 'FOOTPRINT_LEGACY_PAD_ORIGIN_NORMALIZED'
SHAPE = 'FOOTPRINT_LEGACY_PAD_SHAPE_NORMALIZED'
LAYERS = ('TopLayer', 'InnerLayer', 'BottomLayer', 'TopSolderMaskLayer',
          'BottomSolderMaskLayer', 'TopPasteMaskLayer', 'BottomPasteMaskLayer')


def field(node, key, value):
    ET.SubElement(node, key).text = str(value)


def point(node, key, x=0, y=0):
    value = ET.SubElement(node, key)
    field(value, 'X', x); field(value, 'Y', y)
    return value


def fixture(rounded=False, sip9=False):
    root = ET.Element('root', xmlns=NS)
    circle = ET.SubElement(root, 'Circle2D')
    field(circle, 'ID', 'hole'); field(circle, 'Radius', .4)
    point(circle, 'CenterPoint')
    for suffix, curved in (('', rounded), ('-round', True)) if sip9 else (('', rounded),):
        rectangle = ET.SubElement(root, 'Rectangle')
        for key, value in (('ID', 'rect' + suffix), ('Width', 1.6), ('Height', 1.6), ('Rotation', 0)):
            field(rectangle, key, value)
        point(rectangle, 'Position', .8, -.8)
        if curved:
            field(rectangle, 'ChamferX', .8); field(rectangle, 'ChamferY', .8)
        shape = ET.SubElement(root, 'PadShape')
        field(shape, 'ID', 'shape' + suffix); field(shape, 'Shape', 'rect' + suffix)
        stack = ET.SubElement(root, 'PadStack')
        field(stack, 'ID', 'stack' + suffix); field(stack, 'Name', '')
        field(stack, 'PadStackType', 'BlindBuriedVia')
        drill = ET.SubElement(stack, 'Drill')
        field(drill, 'HoleShape', 'hole'); field(drill, 'Plated', 'true')
        point(drill, 'DrillArray')
        for name in LAYERS:
            layer = ET.SubElement(stack, 'LayerPadShape')
            field(layer, 'Layer', name); field(layer, 'RegularPad', 'shape' + suffix)
    footprint = ET.SubElement(root, 'Footprint')
    field(footprint, 'ID', 'fp'); field(footprint, 'Name', 'through-pad')
    positions = [(2.54 * i, 0) for i in range(9)] if sip9 else [(0, 0), (2.54, math.pi / 2), (5.08, .37)]
    for i, (x, angle) in enumerate(positions):
        pad = ET.SubElement(root, 'Pad')
        field(pad, 'ID', 'p' + str(i)); field(pad, 'PadNumber', i + 1)
        field(pad, 'PadStack', 'stack-round' if sip9 and i else 'stack')
        field(pad, 'Rotation', angle); point(pad, 'Location', x, 0)
        field(footprint, 'Pad', 'p' + str(i))
    return root


def shapes(stack):
    return [shape_child(one(layer, 'regularpad')) for layer in children(stack, 'design_layer')] + [
        shape_child(layer) for layer in children(stack, 'mask_layer')]


def assert_geometry(tree, rounded=False, sip9=False):
    # 期望直接来自已确认原始封装；不能从生产归一化或源矩形中心算法生成。
    stacks = {one(s, 'name')[1]: s for s in children(tree, 'gpadstack')}
    assert set(stacks) == ({'stack', 'stack-round'} if sip9 else {'stack'})
    for name, stack in stacks.items():
        actual_shapes = shapes(stack)
        assert len(actual_shapes) == 7
        expected_kind = 'circle' if rounded or name == 'stack-round' else 'rectangle'
        for shape in actual_shapes:
            kind, size, center, angle = native_shape(shape)
            assert kind == expected_kind, (name, kind, expected_kind)
            assert max(abs(s - 1.6) for s in size) < 1e-6, size
            assert math.hypot(*center) < 1e-6, ('铜面与孔不同心', name, center)
            assert angle == 0
        drill = one(stack, 'drill')
        assert one(drill, 'type')[1] == '0' and one(drill, 'plating')[1] == '0'
        assert tuple(map(float, one(drill, 'size')[1:])) == (800000, 800000)
    positions = [(2.54 * i, 0, 0) for i in range(9)] if sip9 else [
        (0, 0, 0), (2.54, 0, 90), (5.08, 0, 21.1994)]
    pads = children(tree, 'pad')
    assert [p[2] for p in pads] == [str(i + 1) for i in range(len(positions))]
    for pad, expected in zip(pads, positions):
        assert max(abs(a - b) for a, b in zip(map(float, one(pad, 'at')[1:]), expected)) < 1e-6


def expression(value):
    return '(' + ' '.join(map(expression, value)) + ')' if isinstance(value, list) else json.dumps(str(value))


def main():
    cli = str(Path(sys.argv[1]).resolve())
    counts = {'passed': 0, 'rejected': 0, 'mutations': 0}
    with tempfile.TemporaryDirectory(prefix='disa-through-pad-') as temporary:
        work = Path(temporary)

        def run(name, root, normalized=True, rounded=False, sip9=False, rejected=False, outputs=1):
            source, output = work / (name + '.dfoo'), work / (name + '.gftp')
            source.write_text(ET.tostring(root, encoding='unicode'), encoding='utf-8')
            before = source.read_bytes()
            result = subprocess.run([cli, 'convert', '--input', str(source), '--output', str(output)],
                                    capture_output=True, encoding='utf-8', timeout=60)
            status = json.loads(result.stdout)
            assert source.read_bytes() == before and status['schemaVersion'] == '2.0'
            warnings = [d for d in status['diagnostics'] if d['code'] in (ORIGIN, SHAPE)]
            if rejected:
                assert result.returncode != 0 and not status['ok'] and not output.exists(), status
                assert not warnings, warnings
                counts['rejected'] += 1
                return
            assert result.returncode == 0 and status['ok'], status
            assert len(status['outputFiles']) == outputs, status
            for path in map(Path, status['outputFiles']):
                tree = read_tree(path)
                if normalized:
                    assert_geometry(tree, rounded, sip9)
                assert verify(path, [source])['ok']
            assert sum(d['code'] == ORIGIN for d in warnings) == ((2 if sip9 else 1) if normalized else 0), warnings
            assert sum(d['code'] == SHAPE for d in warnings) == int(normalized and (rounded or sip9)), warnings
            assert all(d['severity'] == 'warning' and 'stack' in d['message'] and 'rect' in d['message'] for d in warnings)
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
                raise AssertionError('未检出篡改: ' + name)

        source, output = run('sip9', fixture(sip9=True), sip9=True)

        def restore_shift(tree):
            for stack in children(tree, 'gpadstack'):
                for shape in shapes(stack):
                    shape[:] = [n for n in shape if not isinstance(n, list) or n[0] not in ('offsetX', 'offsetY')]
                    shape.extend([['offsetX', '1600000'], ['offsetY', '1600000']])

        def restore_square(tree):
            for shape in shapes(children(tree, 'gpadstack')[1]):
                shape[:] = ['rectangle', ['width', '1600000'], ['height', '1600000']]

        def change_hole(tree):
            one(one(children(tree, 'gpadstack')[0], 'drill'), 'size')[1] = '1000000'

        mutation(source, output, 'shifted-copper', restore_shift)
        mutation(source, output, 'lost-circles', restore_square)
        mutation(source, output, 'changed-hole', change_hole)
        run('square-rotations', fixture())
        run('circle-rotations', fixture(rounded=True), rounded=True)
        root = fixture(rounded=True); second = copy.deepcopy(root.find('Footprint'))
        second.find('ID').text = 'second'; second.find('Name').text = 'second'; root.append(second)
        run('shared-stack', root, rounded=True, outputs=2)
        root = fixture(rounded=True); root.find('Rectangle/Position/X').text = str(.8 + 1e-15)
        run('roundoff-position', root, rounded=True)
        root = fixture(rounded=True); root.find('Rectangle/ChamferX').text = str(.8 + 1e-15)
        run('roundoff-radius', root, rounded=True)
        root = fixture(rounded=True); root.find('Rectangle/Height').text = str(1.6 + 1e-15)
        root.find('Rectangle/Position/Y').text = str(-(1.6 + 1e-15) / 2)
        run('roundoff-diameter', root, rounded=True)
        root = fixture(); alias = copy.deepcopy(root.find('PadShape')); alias.find('ID').text = 'alias'; root.append(alias)
        root.find('PadStack/LayerPadShape/RegularPad').text = 'alias'
        run('shared-rectangle-alias', root)
        for layer_name in LAYERS:
            root = fixture(); stack = root.find('PadStack')
            stack.remove(next(n for n in stack.findall('LayerPadShape') if n.findtext('Layer') == layer_name))
            run('missing-' + layer_name, root, normalized=False)
        root = fixture(); stack = root.find('PadStack'); stack.append(copy.deepcopy(stack.find('LayerPadShape')))
        run('duplicate-layer', root, normalized=False)
        root = fixture(); stack = root.find('PadStack'); stack.remove(stack.findall('LayerPadShape')[-1])
        stack.append(copy.deepcopy(stack.find('LayerPadShape')))
        run('seven-with-duplicate', root, normalized=False)
        root = fixture(); extra = copy.deepcopy(root.find('PadStack/LayerPadShape')); extra.find('Layer').text = 'BoardOutlineLayer'
        root.find('PadStack').append(extra)
        run('extra-layer', root, normalized=False, rejected=True)
        root = fixture(); other = copy.deepcopy(root.find('Rectangle')); other.find('ID').text = 'other'; root.append(other)
        shape = ET.SubElement(root, 'PadShape'); field(shape, 'ID', 'other-shape'); field(shape, 'Shape', 'other')
        root.find('PadStack/LayerPadShape/RegularPad').text = 'other-shape'
        run('different-layer-shape', root, normalized=False)
        root = fixture(); array = root.find('PadStack/Drill/DrillArray')
        root.find('PadStack/Drill').append(copy.deepcopy(array))
        run('multiple-holes', root, normalized=False, rejected=True)
        root = fixture(); root.find('Circle2D/CenterPoint/X').text = '.1'
        root.find('PadStack/Drill/DrillArray/X').text = '-.1'
        run('cancelled-hole-offsets', root, normalized=False)
        root = fixture(); hole = ET.SubElement(root, 'Rectangle')
        for key, value in (('ID', 'slot'), ('Width', .8), ('Height', .4)):
            field(hole, key, value)
        point(hole, 'Position', -.4, .2)
        root.find('PadStack/Drill/HoleShape').text = 'slot'
        run('rectangular-hole', root, normalized=False)
        for path, value in (
                ('Circle2D/CenterPoint/X', '.1'), ('PadStack/Drill/DrillArray/Y', '.1'),
                ('PadStack/Drill/Plated', 'false'), ('Circle2D/Radius', '.8'), ('Circle2D/Radius', '1'),
                ('PadStack/Name', 'named'), ('PadStack/PadStackType', 'ThroughPad'),
                ('Rectangle/Position/X', '.81'), ('Rectangle/Rotation', str(math.pi / 2))):
            root = fixture(); root.find(path).text = value
            run('boundary-' + path.replace('/', '-') + value, root, normalized=False)
        for x, y in ((.1, .1), (.8, .7), (.8, 0), (50, 50)):
            root = fixture(rounded=True); root.find('Rectangle/ChamferX').text = str(x)
            root.find('Rectangle/ChamferY').text = str(y)
            run(f'chamfer-{x}-{y}', root, normalized=False)
        root = fixture(rounded=True); root.find('Rectangle/Width').text = '2'
        root.find('Rectangle/Position/X').text = '1'
        run('not-square', root, normalized=False)
        for kind in ('Elliptic', 'LineSgement'):
            root = fixture(rounded=True)
            for key in ('ChamferUL', 'ChamferUR', 'ChamferLL', 'ChamferLR'):
                field(root.find('Rectangle'), key, kind)
            run('explicit-' + kind, root, normalized=False)
        for role in ('ThermalPad', 'AntiPad'):
            root = fixture(); field(root.find('PadStack/LayerPadShape'), role, 'shape')
            run('negative-' + role, root, normalized=False)
        for path, value in (('Rectangle/ChamferX', '-.1'), ('Rectangle/ChamferX', 'nan'),
                            ('Circle2D/Radius', '0'), ('Circle2D/Radius', 'inf')):
            root = fixture(rounded=True); root.find(path).text = value
            run('invalid-' + path.replace('/', '-') + value, root, normalized=False, rejected=True)
        print('legacy through pad passed: ' + json.dumps(counts, sort_keys=True))


if __name__ == '__main__':
    main()
