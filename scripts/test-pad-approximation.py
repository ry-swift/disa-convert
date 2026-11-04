"""核对5μm常规圆角焊盘近似、原始轮廓回读及越界/角色保护。"""
from __future__ import annotations

import copy
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import children, one, read_tree, verify
from verify_pad_fields import contour_error


def source(radius=0.29, width=0.59, height=2.18, local_angle=0, pad_angle=math.pi / 2,
           kinds=("Elliptic",) * 4, radius_y=None, extra_role="", hole=False):
    def rectangle(identifier, w, h, r, angle):
        fields = "".join(f"<{key}>{kind}</{key}>" for key, kind in zip(
            ("ChamferUL", "ChamferUR", "ChamferLR", "ChamferLL"), kinds) if kind)
        return (f'<Rectangle><ID>{identifier}</ID><Position><X>{-w / 2}</X><Y>{h / 2}</Y></Position>'
                f'<Width>{w}</Width><Height>{h}</Height><Rotation>{angle}</Rotation>'
                f'<ChamferX>{r}</ChamferX><ChamferY>{r if radius_y is None else radius_y}</ChamferY>'
                f'{fields}</Rectangle>')
    geometry = rectangle("copper", width, height, radius, local_angle)
    geometry += rectangle("mask", 0.79, 2.38, 0.395, local_angle)
    geometry += '<PadShape><ID>shape</ID><Shape>copper</Shape></PadShape>'
    geometry += '<PadShape><ID>mask-shape</ID><Shape>mask</Shape></PadShape>'
    roles = '<RegularPad>shape</RegularPad>' + (f'<{extra_role}>shape</{extra_role}>' if extra_role else '')
    drill = ('<Drill><HoleShape>copper</HoleShape><DrillArray><X>0</X><Y>0</Y></DrillArray>'
             '<Plated>true</Plated></Drill>' if hole else '')
    geometry += (f'<PadStack><ID>stack</ID><Name>rounded</Name><PadStackType>{"ThroughPad" if hole else "SMDPad"}</PadStackType>'
                 f'<LayerPadShape><Layer>TopLayer</Layer>{roles}</LayerPadShape>'
                 '<LayerPadShape><Layer>TopPasteMaskLayer</Layer><RegularPad>shape</RegularPad></LayerPadShape>'
                 '<LayerPadShape><Layer>TopSolderMaskLayer</Layer><RegularPad>mask-shape</RegularPad></LayerPadShape>'
                 f'{drill}</PadStack>')
    for i in range(8):
        geometry += (f'<Pad><ID>p{i}</ID><PadNumber>{i + 1}</PadNumber><PadStack>stack</PadStack>'
                     f'<Location><X>{-2.368 if i < 4 else 2.368}</X><Y>{1.905 - i % 4 * 1.27}</Y></Location>'
                     f'<Rotation>{pad_angle}</Rotation></Pad>')
    geometry += '<Footprint><ID>fp</ID><Name>round-cap-test</Name>'
    geometry += ''.join(f'<Pad>p{i}</Pad>' for i in range(8))
    geometry += ('<Tolerance><IsZero>true</IsZero><LimitsValue>1e-8</LimitsValue>'
                 '<ToleranceType>DistanceTolerance</ToleranceType></Tolerance></Footprint>')
    return '<root xmlns="http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage">' + geometry + '</root>'


def expression(value):
    if isinstance(value, list):
        return '(' + ' '.join(expression(item) for item in value) + ')'
    return json.dumps(str(value), ensure_ascii=False)


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    cli = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix="disa-pad-approximation-") as temporary:
        directory = Path(temporary)
        successes = rejections = mutations = 0

        def run(name, content, accepted=True, approximated=True):
            nonlocal successes, rejections
            path, output = directory / (name + '.dfoo'), directory / (name + '.gftp')
            path.write_text(content, encoding='utf-8')
            original = path.read_bytes()
            result = subprocess.run([cli, 'convert', '--input', str(path), '--output', str(output)],
                                    capture_output=True, encoding='utf-8', timeout=60)
            status = json.loads(result.stdout)
            assert path.read_bytes() == original
            assert status['schemaVersion'] == '2.0' and status['exitCode'] == result.returncode
            if accepted:
                assert result.returncode == 0 and status['ok'] and status['metrics']['padCount'] == 8, status
                warnings = [d for d in status['diagnostics'] if d['code'] == 'FOOTPRINT_PAD_APPROXIMATED']
                assert bool(warnings) is approximated
                assert all(d['severity'] == 'warning' and '0.005mm' in d['message'] for d in warnings)
                assert verify(output, [path])['ok']
                successes += 1
                return path, output
            assert result.returncode == 1 and not status['ok'] and status['metrics']['blockingDiagnosticCount'] > 0
            assert not output.exists() and not status['artifacts'] and not status['outputFiles']
            rejections += 1
            return path, output

        # 对照原始圆角的支撑函数，不能只比较近似后的宽高或包围盒。
        error = contour_error('oval', (0.59, 2.18), 0, 'rounded_rectangle', (0.59, 2.18, 0.29), 0, (0, 0))
        assert abs(error - 0.005 * (math.sqrt(2) - 1)) < 1e-14
        original, output = run('sop8', source())
        tree = read_tree(output)
        stack = children(tree, 'gpadstack')[0]
        assert one(one(stack, 'design_layer'), 'regularpad')[1][0] == 'oval'
        assert len(children(stack, 'mask_layer')) == 2
        for name, edits in (
            ('rotated', {'local_angle': 0.37, 'pad_angle': 0.42}),
            ('orthogonal-local', {'local_angle': math.pi / 2}),
            ('swapped', {'width': 2.18, 'height': 0.59}),
            ('near-circle', {'width': 0.59, 'height': 0.59}),
            ('barely-inside', {'radius': 0.295 - 0.004999 / (math.sqrt(2) - 1)}),
        ):
            run(name, source(**edits))
        for name, edits in (
            ('exact-oval', {'radius': 0.295}),
            ('exact-circle', {'radius': 0.295, 'height': 0.59}),
            ('no-radius', {'radius': 0}),
            ('zero-axis', {'radius_y': 0}),
            ('inactive', {'kinds': ('',) * 4}),
        ):
            run(name, source(**edits), approximated=False)
        numeric = source(kinds=('0',) * 4)
        run('legacy-zero', numeric)
        for name, edits in (
            ('barely-outside', {'radius': 0.295 - 0.005001 / (math.sqrt(2) - 1)}),
            ('unequal-radii', {'radius_y': 0.28}),
            ('one-sharp-corner', {'kinds': ('', 'Elliptic', 'Elliptic', 'Elliptic')}),
            ('mixed-corners', {'kinds': ('LineSgement', 'Elliptic', 'Elliptic', 'Elliptic')}),
        ):
            run(name, source(**edits), approximated=False)
        for name, edits in (
            ('overlap', {'radius': 0.296}),
            ('negative', {'radius': -0.29}),
            ('nan-radius', {'radius': 'NaN'}),
            ('hole', {'hole': True}),
            ('thermal', {'extra_role': 'ThermalPad'}),
            ('anti', {'extra_role': 'AntiPad'}),
        ):
            run(name, source(**edits), accepted=False)

        def rejected_tree(edit):
            nonlocal mutations
            modified = copy.deepcopy(tree)
            edit(modified)
            path = directory / 'tampered.gftp'
            path.write_text(expression(modified), encoding='utf-8')
            try:
                verify(path, [original])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('独立回读放过了超限或角色篡改')

        def geometry(t):
            return one(one(children(t, 'gpadstack')[0], 'design_layer'), 'regularpad')[1]
        rejected_tree(lambda t: one(geometry(t), 'width').__setitem__(1, '610000'))
        rejected_tree(lambda t: one(children(t, 'pad')[0], 'at').__setitem__(1, '20'))
        rejected_tree(lambda t: geometry(t).__setitem__(0, 'rectangle'))
        rejected_tree(lambda t: one(children(t, 'pad')[0], 'at').__setitem__(3, '95'))
        rejected_tree(lambda t: children(t, 'gpadstack')[0].remove(children(children(t, 'gpadstack')[0], 'mask_layer')[0]))
        print(f'pad approximation: accepted={successes}; rejected={rejections}; tampered={mutations}; sourceUnchanged=true')


if __name__ == '__main__':
    main()
