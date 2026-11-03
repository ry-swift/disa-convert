"""历史焊盘位置回归：明确坐标基准、识别边界与错误平移篡改检出。"""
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

WARNING = 'FOOTPRINT_LEGACY_PAD_ORIGIN_NORMALIZED'


def field(node, key, value):
    ET.SubElement(node, key).text = str(value)


def fixture(width=2, height=1, positions=((3, 4, 0), (8, 4, math.pi / 2), (13, 4, math.pi)),
            origin=None):
    root = ET.Element('root', xmlns=NS)
    rectangle = ET.SubElement(root, 'Rectangle')
    for key, value in (('ID', 'rect'), ('Width', width), ('Height', height), ('Rotation', 0)):
        field(rectangle, key, value)
    point = ET.SubElement(rectangle, 'Position')
    for axis, value in zip(('X', 'Y'), origin or (width / 2, -height / 2)):
        field(point, axis, value)
    shape = ET.SubElement(root, 'PadShape'); field(shape, 'ID', 'shape'); field(shape, 'Shape', 'rect')
    stack = ET.SubElement(root, 'PadStack')
    for key, value in (('ID', 'stack'), ('Name', ''), ('PadStackType', 'BlindBuriedVia')):
        field(stack, key, value)
    for name in ('TopLayer', 'TopSolderMaskLayer', 'TopPasteMaskLayer'):
        layer = ET.SubElement(stack, 'LayerPadShape')
        field(layer, 'Layer', name); field(layer, 'RegularPad', 'shape')
    footprint = ET.SubElement(root, 'Footprint'); field(footprint, 'ID', 'fp'); field(footprint, 'Name', 'placement')
    for i, (x, y, angle) in enumerate(positions):
        pad = ET.SubElement(root, 'Pad')
        for key, value in (('ID', f'p{i}'), ('PadNumber', i + 1), ('PadStack', 'stack'), ('Rotation', angle)):
            field(pad, key, value)
        point = ET.SubElement(pad, 'Location'); field(point, 'X', x); field(point, 'Y', y)
        field(footprint, 'Pad', f'p{i}')
    return root


def expression(value):
    return '(' + ' '.join(map(expression, value)) + ')' if isinstance(value, list) else json.dumps(str(value))


def main():
    cli = str(Path(sys.argv[1]).resolve())
    successes = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-legacy-pad-placement-') as temporary:
        work = Path(temporary)

        def run(name, root, expected, normalized=True, outputs=1):
            nonlocal successes
            source, output = work / (name + '.dfoo'), work / (name + '.gftp')
            source.write_text(ET.tostring(root, encoding='unicode'), encoding='utf-8')
            original = source.read_bytes()
            result = subprocess.run([cli, 'convert', '--input', str(source), '--output', str(output)],
                                    capture_output=True, encoding='utf-8', timeout=60)
            status = json.loads(result.stdout)
            assert result.returncode == 0 and status['ok'], status
            assert status['schemaVersion'] == '2.0' and source.read_bytes() == original
            warnings = [d for d in status['diagnostics'] if d['code'] == WARNING]
            assert len(status['outputFiles']) == outputs, status
            for path in map(Path, status['outputFiles']):
                tree = read_tree(path)
                actual = {p[2]: tuple(map(float, one(p, 'at')[1:3])) for p in children(tree, 'pad')}
                assert set(actual) == set(expected), actual
                for number, wanted in expected.items():
                    assert math.dist(actual[number], wanted) < 0.000001, (name, number, actual[number], wanted)
                assert verify(path, [source])['ok']
            assert len(warnings) == int(normalized), warnings
            assert all(d['severity'] == 'warning' and 'stack' in d['message'] and 'rect' in d['message'] for d in warnings)
            successes += 1
            return source, Path(status['outputFiles'][0])

        def rejects_shift(source, output, shift):
            nonlocal mutations
            tree = read_tree(output)
            for pad in children(tree, 'pad'):
                at = one(pad, 'at')
                at[1], at[2] = str(float(at[1]) + shift[0]), str(float(at[2]) + shift[1])
            tampered = work / 'shifted.gftp'
            tampered.write_text(expression(tree), encoding='utf-8')
            try:
                verify(tampered, [source])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('错误平移未被独立回读拒绝')

        expected = {'1': (3, -4), '2': (8, -4), '3': (13, -4)}
        run('quarter-turns', fixture(), expected)
        run('arbitrary-angle', fixture(positions=((3, 4, .37),)), {'1': (3, -4)})
        for count, height, angle, delta in ((20, 5.715, math.pi, (-2.05, -.6)), (28, 8.255, 0, (2.05, .6))):
            positions = [(-4.65, height - i * 1.27, angle) for i in range(count // 2)]
            positions += [(4.65, -height + i * 1.27, angle) for i in range(count // 2)]
            wanted = {str(i + 1): (x, -y) for i, (x, y, _) in enumerate(positions)}
            source, output = run(f'soic-{count}', fixture(2.05, .6, positions), wanted)
            rejects_shift(source, output, delta)
        source, output = run('jumper', fixture(1, 1.5, ((-.65, 0, math.pi), (.65, 0, math.pi))),
                             {'1': (-.65, 0), '2': (.65, 0)})
        rejects_shift(source, output, (-1, -1.5))

        root = fixture(); root.find('Rectangle/Position/X').text = str(1 + 1e-15)
        run('rounding-only', root, expected)
        root = fixture(); field(root.find('Rectangle'), 'ChamferX', 50); field(root.find('Rectangle'), 'ChamferY', 50)
        _, rounded_output = run('legacy-percent-chamfer', root, expected)
        copper = children(children(read_tree(rounded_output), 'gpadstack')[0], 'design_layer')[0]
        assert one(copper, 'regularpad')[1][0] == 'custom'
        root = fixture(); field(root.find('Rectangle'), 'ChamferX', 101); field(root.find('Rectangle'), 'ChamferY', 101)
        run('inactive-nonpercent-chamfer', root, expected)
        root = fixture(); second = copy.deepcopy(root.find('Footprint')); second.find('ID').text = 'fp2'
        second.find('Name').text = 'second'; root.append(second)
        run('shared-stack-two-footprints', root, expected, outputs=2)
        root = fixture(); alias = copy.deepcopy(root.find('PadShape')); alias.find('ID').text = 'alias'; root.append(alias)
        root.findall('PadStack/LayerPadShape')[1].find('RegularPad').text = 'alias'
        run('shared-rectangle-alias', root, expected)

        # 下列明确坐标来自矩形局部中心(2,-1)，不从生产变换或识别函数生成期望。
        standard_offset = {'1': (5, -3), '2': (9, -6), '3': (11, -5)}
        for key, value in (('Name', 'named'), ('PadStackType', 'SMDPad')):
            root = fixture(); root.find('PadStack/' + key).text = value
            run('standard-' + key, root, standard_offset, normalized=False)
        root = fixture(); root.find('PadStack/Name').text = '  '
        run('whitespace-name', root, standard_offset, normalized=False)
        root = fixture(origin=(-1, .5)); root.find('PadStack/PadStackType').text = 'SMDPad'
        run('standard-centered', root, expected, normalized=False)
        root = fixture(origin=(-.8, .6)); root.find('PadStack/PadStackType').text = 'SMDPad'
        run('real-offset', root, {'1': (3.2, -4.1), '2': (7.9, -4.2), '3': (12.8, -3.9)}, normalized=False)
        root = fixture(origin=(1.00001, -.5))
        run('beyond-rounding', root, {'1': (5.00001, -3), '2': (9, -6.00001), '3': (10.99999, -5)}, normalized=False)
        root = fixture(); root.find('Rectangle/Rotation').text = str(math.pi / 2)
        run('local-rotation', root, {'1': (4.5, -4.5), '2': (7.5, -5.5), '3': (11.5, -3.5)}, normalized=False)
        for role in ('ThermalPad', 'AntiPad'):
            root = fixture(); field(root.find('PadStack/LayerPadShape'), role, 'shape')
            run('negative-' + role, root, standard_offset, normalized=False)
        for corner in ('ChamferUL', 'ChamferUR', 'ChamferLL', 'ChamferLR'):
            root = fixture(); field(root.find('Rectangle'), corner, 'LineSgement')
            run('declared-' + corner, root, standard_offset, normalized=False)

        root = fixture(); other = copy.deepcopy(root.find('Rectangle')); other.find('ID').text = 'other'; root.append(other)
        shape = ET.SubElement(root, 'PadShape'); field(shape, 'ID', 'other-shape'); field(shape, 'Shape', 'other')
        root.findall('PadStack/LayerPadShape')[1].find('RegularPad').text = 'other-shape'
        run('separate-layer-rectangle', root, standard_offset, normalized=False)
        root = fixture(); circle = ET.SubElement(root, 'Circle2D'); field(circle, 'ID', 'hole'); field(circle, 'Radius', .2)
        drill = ET.SubElement(root.find('PadStack'), 'Drill'); field(drill, 'HoleShape', 'hole'); field(drill, 'Plated', 'true')
        point = ET.SubElement(drill, 'DrillArray'); field(point, 'X', 0); field(point, 'Y', 0)
        # 原生栈锚点在孔心，正铜应保留真实偏心；独立回读同时检查铜面和孔。
        run('drill-preserved', root, expected, normalized=False)
        print(f'legacy pad placement passed: cases={successes}; mutations={mutations}')


if __name__ == '__main__':
    main()
