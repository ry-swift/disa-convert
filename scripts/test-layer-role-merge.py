"""验证同层互补焊盘角色合并及独立回读的来源与冲突保护。"""
import copy
import itertools
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def field(node, key, value):
    ET.SubElement(node, key).text = str(value)


def source(order=('RegularPad', 'ThermalPad', 'AntiPad'), repeated=False, conflict=None):
    root = ET.Element('root', xmlns=NS)
    for name, radius in (('r', .5), ('t', .6), ('a', .7), ('other', .5), ('hole', .15)):
        circle = ET.SubElement(root, 'Circle2D'); field(circle, 'ID', name)
        center = ET.SubElement(circle, 'CenterPoint'); field(center, 'X', 0); field(center, 'Y', 0)
        field(circle, 'Radius', radius)
        if name != 'hole':
            shape = ET.SubElement(root, 'PadShape'); field(shape, 'ID', name + '-shape'); field(shape, 'Shape', name)
    stack = ET.SubElement(root, 'PadStack')
    for key, value in (('ID', 'stack'), ('Name', 'merged'), ('PadStackType', 'ThroughPad')):
        field(stack, key, value)

    def layer(name, role, ref):
        declaration = ET.SubElement(stack, 'LayerPadShape')
        field(declaration, 'Layer', name); field(declaration, role, ref)

    refs = {'RegularPad': 'r-shape', 'ThermalPad': 't-shape', 'AntiPad': 'a-shape'}
    for index, role in enumerate(order):
        layer('TopLayer', role, refs[role])
        if index == 0:
            layer('BottomLayer', 'RegularPad', 'r-shape')
    layer('InnerLayer', 'AntiPad', 'a-shape')
    if repeated:
        for role in order:
            layer('TopLayer', role, refs[role])
    if conflict == 'same-role':
        layer('TopLayer', 'RegularPad', 'other-shape')
    elif conflict == 'expanded-layer':
        layer('MultipleLayer', 'RegularPad', 'r-shape')
    elif conflict == 'expanded-complement':
        layer('MultipleLayer', 'ThermalPad', 't-shape')
    drill = ET.SubElement(stack, 'Drill'); field(drill, 'HoleShape', 'hole'); field(drill, 'Plated', 'true')
    origin = ET.SubElement(drill, 'DrillArray'); field(origin, 'X', 0); field(origin, 'Y', 0)
    pad = ET.SubElement(root, 'Pad')
    for key, value in (('ID', 'pad'), ('PadNumber', '1'), ('PadStack', 'stack'), ('Rotation', '.25')):
        field(pad, key, value)
    at = ET.SubElement(pad, 'Location'); field(at, 'X', 1.25); field(at, 'Y', 2.5)
    owner = ET.SubElement(root, 'Footprint')
    for key, value in (('ID', 'fp'), ('Name', 'layer-role-merge'), ('Pad', 'pad')):
        field(owner, key, value)
    return ET.tostring(root, encoding='unicode')


def expression(value):
    return '(' + ' '.join(expression(n) for n in value) + ')' if isinstance(value, list) else json.dumps(str(value))


def layer(tree, name='BEGIN LAYER'):
    return next(n for n in children(one(tree, 'gpadstack'), 'design_layer') if one(n, 'name')[1] == name)


def main():
    cli = str(Path(sys.argv[1]).resolve())
    accepted = rejected = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-layer-roles-') as tmp:
        directory = Path(tmp)

        def run(name, content, success=True):
            nonlocal accepted, rejected
            raw, output = directory / (name + '.dfoo'), directory / (name + '.gftp')
            raw.write_text(content, encoding='utf-8')
            original = raw.read_bytes()
            proc = subprocess.run([cli, 'convert', '--input', str(raw), '--output', str(output)],
                                  capture_output=True, text=True, timeout=60)
            report = json.loads(proc.stdout)
            assert raw.read_bytes() == original
            if success:
                assert proc.returncode == 0 and report['ok'], report
                assert verify(output, [raw])['ok']
                accepted += 1
            else:
                assert proc.returncode == 1 and not report['ok'] and not output.exists(), report
                assert not report['artifacts'] and any(d['severity'] == 'blocking' for d in report['diagnostics']), report
                rejected += 1
            return raw, output

        raw, output = run('base', source())
        tree = read_tree(output)
        assert all(len(children(layer(tree), role)) == 1 for role in ('regularpad', 'theramlpad', 'antipad'))
        inner = layer(tree, 'DEFAULT INTERNAL')
        assert len(children(inner, 'antipad')) == 1 and one(inner, 'regularpad') == ['regularpad', ['none']]
        assert not children(inner, 'theramlpad')
        for index, order in enumerate(itertools.permutations(('RegularPad', 'ThermalPad', 'AntiPad'))):
            run('order-' + str(index), source(order, repeated=True))

        def reject(mutate):
            nonlocal mutations
            altered = copy.deepcopy(tree); mutate(altered)
            target = directory / 'tampered.gftp'; target.write_text(expression(altered), encoding='utf-8')
            try:
                verify(target, [raw])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('独立回读错误接受角色或几何篡改')

        for role in ('regularpad', 'theramlpad', 'antipad'):
            reject(lambda t, role=role: layer(t).remove(one(layer(t), role)))
            reject(lambda t, role=role: layer(t).append(copy.deepcopy(one(layer(t), role))))
            reject(lambda t, role=role: one(one(one(layer(t), role), 'circle'), 'diameter').__setitem__(1, '900000'))
        reject(lambda t: layer(t, 'DEFAULT INTERNAL').append(copy.deepcopy(one(layer(t), 'regularpad'))))
        reject(lambda t: layer(t, 'DEFAULT INTERNAL').remove(one(layer(t, 'DEFAULT INTERNAL'), 'regularpad')))
        reject(lambda t: layer(t, 'END LAYER').append(copy.deepcopy(one(layer(t), 'theramlpad'))))

        for conflict in ('same-role', 'expanded-layer', 'expanded-complement'):
            conflicting, _ = run(conflict, source(conflict=conflict), success=False)
            try:
                verify(output, [conflicting])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('独立回读未拒绝源角色或展开冲突')
        print(json.dumps({'accepted': accepted, 'rejected': rejected, 'tamperingDetected': mutations}, ensure_ascii=False))


if __name__ == '__main__':
    main()
