"""历史独立阻焊矩形：固定坐标与层差、严格识别边界和错误产物回读拒绝。"""
import copy
import importlib.util
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import children, one, read_tree, verify

spec = importlib.util.spec_from_file_location('placement_fixture', Path(__file__).with_name('test-legacy-pad-placement.py'))
base = importlib.util.module_from_spec(spec)
spec.loader.exec_module(base)
WARNING = 'FOOTPRINT_LEGACY_PAD_ORIGIN_NORMALIZED'


def fixture(width=2, height=1, delta=.2, positions=((3, 4, 0), (8, 4, math.pi / 2), (13, 4, math.pi))):
    root = base.fixture(width, height, positions)
    mask = copy.deepcopy(root.find('Rectangle'))
    mask.find('ID').text = 'mask'
    for key, value in (('Width', width + delta), ('Height', height + delta),
                       ('Position/X', width / 2 - delta), ('Position/Y', -height / 2 - delta)):
        mask.find(key).text = str(value)
    root.append(mask)
    shape = ET.SubElement(root, 'PadShape')
    base.field(shape, 'ID', 'mask-shape'); base.field(shape, 'Shape', 'mask')
    root.findall('PadStack/LayerPadShape')[1].find('RegularPad').text = 'mask-shape'
    return root


def main():
    cli = str(Path(sys.argv[1]).resolve())
    passed = rejected = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-smd-mask-placement-') as temporary:
        work = Path(temporary)

        def run(name, root, expected=None, normalized=True, outputs=1, code=None):
            nonlocal passed, rejected
            source, output = work / (name + '.dfoo'), work / (name + '.gftp')
            source.write_text(ET.tostring(root, encoding='unicode'), encoding='utf-8')
            original = source.read_bytes()
            result = subprocess.run([cli, 'convert', '--input', str(source), '--output', str(output)],
                                    capture_output=True, encoding='utf-8', timeout=60)
            status = json.loads(result.stdout)
            assert source.read_bytes() == original and status['schemaVersion'] == '2.0'
            if code:
                assert result.returncode == 1 and not status['ok'] and not output.exists(), (name, status)
                assert any(d['severity'] == 'blocking' and d['code'] == code for d in status['diagnostics']), status
                assert not any(d['code'] == WARNING for d in status['diagnostics']), status
                rejected += 1
                return source, output
            assert result.returncode == 0 and status['ok'], (name, status)
            assert len(status['outputFiles']) == outputs, status
            for path in map(Path, status['outputFiles']):
                tree = read_tree(path)
                if expected is not None:
                    pads = {p[2]: tuple(map(float, one(p, 'at')[1:3])) for p in children(tree, 'pad')}
                    assert set(pads) == set(expected), pads
                    for number, point in expected.items():
                        assert math.dist(pads[number], point) < .000001, (name, number, pads[number], point)
                assert verify(path, [source])['ok'], name
            warnings = [d for d in status['diagnostics'] if d['code'] == WARNING]
            assert len(warnings) == int(normalized), (name, warnings)
            assert all(d['severity'] == 'warning' for d in warnings)
            assert not any(d['code'] == 'FOOTPRINT_LEGACY_PAD_SHAPE_NORMALIZED' for d in status['diagnostics'])
            passed += 1
            return source, Path(status['outputFiles'][0])

        def tamper(source, output, change):
            nonlocal mutations
            tree = read_tree(output)
            change(tree)
            altered = work / 'altered.gftp'
            altered.write_text(base.expression(tree), encoding='utf-8')
            try:
                verify(altered, [source])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('独立回读未拒绝错误焊盘位置或层轮廓')

        expected = {'1': (3, -4), '2': (8, -4), '3': (13, -4)}
        source, output = run('quarter-turns', fixture(), expected)
        tree = read_tree(output)
        stack = one(tree, 'gpadstack')
        copper = one(one(one(stack, 'design_layer'), 'regularpad'), 'rectangle')
        masks = {one(n, 'type')[1]: one(n, 'rectangle') for n in children(stack, 'mask_layer')}
        for shape, width, height, x, y in ((copper, 2000000, 1000000, 0, 0),
                (masks['mask_past_top'], 2000000, 1000000, 0, 0),
                (masks['mask_solder_top'], 2200000, 1200000, -100000, 300000)):
            for key, value in (('width', width), ('height', height), ('offsetX', x), ('offsetY', y)):
                assert float(one(shape, key)[1]) == value, (key, shape, value)

        def old_position(tree):
            shifts = ((2, 1), (1, -2), (-2, -1))
            for pad, (x, y) in zip(children(tree, 'pad'), shifts):
                at = one(pad, 'at')
                at[1], at[2] = str(float(at[1]) + x), str(float(at[2]) + y)
        tamper(source, output, old_position)

        def solder(tree):
            return one(next(n for n in children(one(tree, 'gpadstack'), 'mask_layer')
                            if one(n, 'type')[1] == 'mask_solder_top'), 'rectangle')
        for key, value in (('offsetX', '0'), ('offsetY', '0'), ('width', '2000000'), ('height', '1000000')):
            tamper(source, output, lambda t, key=key, value=value: one(solder(t), key).__setitem__(1, value))
        tamper(source, output, lambda t: solder(t).__setitem__(0, 'oval'))
        tamper(source, output, lambda t: children(t, 'pad')[0].__setitem__(2, '9'))

        run('arbitrary-angle', fixture(positions=((3, 4, .37),)), {'1': (3, -4)})
        # 截图源的八个锚点固定写出，期望不调用生产投影或兼容识别函数。
        positions = tuple((x, -2.77241, 0) for x in (-1.905, -.635, .635, 1.905))
        positions += tuple((x, 2.77241, 0) for x in (1.905, .635, -.635, -1.905))
        expected_soic = {'1': (-1.905, 2.77241), '2': (-.635, 2.77241),
                        '3': (.635, 2.77241), '4': (1.905, 2.77241),
                        '5': (1.905, -2.77241), '6': (.635, -2.77241),
                        '7': (-.635, -2.77241), '8': (-1.905, -2.77241)}
        root = fixture(.58801, 2.0450048, .0254, positions)
        for rect in root.findall('Rectangle'):
            for key in ('ChamferX', 'ChamferY'):
                base.field(rect, key, float(rect.findtext('Width')) / 2)
        _, soic = run('soic-eight', root, expected_soic)
        mask = solder(read_tree(soic))
        assert one(mask, 'offsetX')[1] == '-12700' and one(mask, 'offsetY')[1] == '38100'
        root = fixture(); second = copy.deepcopy(root.find('Footprint'))
        second.find('ID').text = 'fp2'; second.find('Name').text = 'second'; root.append(second)
        run('shared-two-footprints', root, expected, outputs=2)
        root = fixture(); layers = root.find('PadStack')
        for layer in reversed(root.findall('PadStack/LayerPadShape')):
            layers.remove(layer); layers.append(layer)
        run('layer-order', root, expected)
        root = fixture(); alias = copy.deepcopy(root.find('PadShape'))
        alias.find('ID').text = 'alias'; root.append(alias)
        root.findall('PadStack/LayerPadShape')[2].find('RegularPad').text = 'alias'
        run('paste-shape-alias', root, expected)
        root = fixture(); root.findall('Rectangle')[1].find('Position/X').text = str(.8 + 1e-15)
        run('rounding-only', root, expected)

        for key, value in (('Name', 'named'), ('Name', ' '), ('PadStackType', 'SMDPad')):
            root = fixture(); root.find('PadStack/' + key).text = value
            run('standard-' + key + value.strip(), root, normalized=False)
        for key, value in (('Position/X', 1.00001), ('Position/Y', -.50001), ('Rotation', .1)):
            root = fixture(); root.find('Rectangle/' + key).text = str(value)
            centers = None
            if key == 'Rotation':
                # 源Position仍是左上角；不能因支持非共轴层而误套历史居中修复。
                cx, cy = 1 + math.cos(.1) + .5 * math.sin(.1), -.5 + math.sin(.1) - .5 * math.cos(.1)
                centers = {'1': (3 + cx, -4 - cy), '2': (8 - cy, -4 - cx), '3': (13 - cx, -4 + cy)}
            _, changed = run('copper-' + key.replace('/', '-'), root, centers, normalized=False)
            if key == 'Rotation':
                native = read_tree(changed)
                assert abs(float(one(children(native, 'pad')[0], 'at')[3]) - .1 * 180 / math.pi) < .000051
                mask = next(n for n in children(one(native, 'gpadstack'), 'mask_layer')
                            if one(n, 'type')[1] == 'mask_solder_top')
                assert len(children(one(mask, 'custom'), 'gr_line')) == 4
        for key, value in (('Width', 2.20001), ('Height', 1.20001),
                           ('Position/X', .80001), ('Position/Y', -.70001), ('Rotation', .1)):
            root = fixture(); root.findall('Rectangle')[1].find(key).text = str(value)
            centers = {'1': (5, -3), '2': (9, -6), '3': (11, -5)} if key == 'Rotation' else None
            _, changed = run('mask-' + key.replace('/', '-'), root, centers, normalized=False)
            if key == 'Rotation':
                native = read_tree(changed)
                assert float(one(children(native, 'pad')[0], 'at')[3]) == 0
                mask = next(n for n in children(one(native, 'gpadstack'), 'mask_layer')
                            if one(n, 'type')[1] == 'mask_solder_top')
                assert len(children(one(mask, 'custom'), 'gr_line')) == 4
        for delta in (0, -.1):
            run('nonpositive-expansion-' + str(delta), fixture(delta=delta), normalized=False)
        for index in (0, 1):
            for corner in ('ChamferUL', 'ChamferUR', 'ChamferLL', 'ChamferLR'):
                root = fixture(); base.field(root.findall('Rectangle')[index], corner, 'LineSgement')
                run('corner-' + str(index) + corner, root, normalized=False)
        for role in ('ThermalPad', 'AntiPad'):
            root = fixture(); base.field(root.find('PadStack/LayerPadShape'), role, 'shape')
            run('negative-' + role, root, normalized=False)
        for index in (1, 2):
            root = fixture(); stack = root.find('PadStack')
            stack.remove(root.findall('PadStack/LayerPadShape')[index])
            # 移除独立阻焊后，剩余共用矩形仍应走既有兼容分支。
            run('missing-layer-' + str(index), root, normalized=index == 1)
        root = fixture(); stack = root.find('PadStack')
        stack.append(copy.deepcopy(root.findall('PadStack/LayerPadShape')[1]))
        run('duplicate-mask', root, normalized=False)
        root = fixture(); extra = copy.deepcopy(root.find('PadStack/LayerPadShape'))
        extra.find('Layer').text = 'BottomLayer'; root.find('PadStack').append(extra)
        run('extra-layer', root, normalized=False)
        root = fixture(); root.findall('PadStack/LayerPadShape')[1].find('Layer').text = 'BottomSolderMaskLayer'
        run('wrong-side', root, normalized=False)
        root = fixture(); other = copy.deepcopy(root.find('Rectangle')); other.find('ID').text = 'other'; root.append(other)
        shape = ET.SubElement(root, 'PadShape'); base.field(shape, 'ID', 'other-shape'); base.field(shape, 'Shape', 'other')
        root.findall('PadStack/LayerPadShape')[2].find('RegularPad').text = 'other-shape'
        run('different-paste-rectangle', root, normalized=False)
        root = fixture(); base.field(root.find('PadShape'), 'Shape', 'rect')
        run('multiple-shapes', root, normalized=False, code='TARGET_SEMANTICS_UNCONFIRMED')
        root = fixture(); circle = ET.SubElement(root, 'Circle2D')
        base.field(circle, 'ID', 'hole'); base.field(circle, 'Radius', .2)
        drill = ET.SubElement(root.find('PadStack'), 'Drill')
        base.field(drill, 'HoleShape', 'hole'); base.field(drill, 'Plated', 'true')
        point = ET.SubElement(drill, 'DrillArray'); base.field(point, 'X', 0); base.field(point, 'Y', 0)
        run('drill-preserved', root, expected, normalized=False)
        print(json.dumps(dict(passed=passed, rejected=rejected, tamperingDetected=mutations)))


if __name__ == '__main__':
    main()
