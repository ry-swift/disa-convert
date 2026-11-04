"""常规单闭环焊盘的圆角、曲边、层间旋转与独立篡改回读。"""
import copy
import itertools
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, read_tree, verify
from verify_pad_fields import children, one


def point(name, x, y):
    return f'<{name}><X>{x}</X><Y>{y}</Y></{name}>'


def rectangle(identifier, corners=('',) * 4, angle=0, origin=(-1, 0.8), width=2, height=1.6):
    fields = ''.join(f'<Chamfer{key}>{value}</Chamfer{key}>' for key, value in
                     zip(('UL', 'UR', 'LR', 'LL'), corners) if value)
    return (f'<Rectangle><ID>{identifier}</ID>{point("Position", *origin)}'
            f'<Width>{width}</Width><Height>{height}</Height><Rotation>{angle}</Rotation>'
            f'<ChamferX>.3</ChamferX><ChamferY>.2</ChamferY>{fields}</Rectangle>')


def source(geometry, reference='body', mask_angle=-0.27, drill=False, negative=False,
           pad_angle=0.63, location=(3, -2)):
    geometry += rectangle('mask', angle=mask_angle, origin=(-1.1, .9), width=2.2, height=1.8)
    geometry += '<PadShape><ID>regular</ID><Shape>' + reference + '</Shape></PadShape>'
    geometry += '<PadShape><ID>mask-shape</ID><Shape>mask</Shape></PadShape>'
    if drill:
        geometry += rectangle('hole', angle=.19, origin=(-.2, .3), width=.4, height=.6)
    if negative:
        geometry += rectangle('anti', angle=.31, origin=(-1.2, 1), width=2.4, height=2)
        geometry += '<PadShape><ID>anti-shape</ID><Shape>anti</Shape></PadShape>'
    stack = ('<PadStack><ID>stack</ID><Name>single-contour</Name><PadStackType>' +
             ('ThroughPad' if drill else 'SMDPad') + '</PadStackType>'
             '<LayerPadShape><Layer>TopLayer</Layer><RegularPad>regular</RegularPad>' +
             ('<AntiPad>anti-shape</AntiPad>' if negative else '') + '</LayerPadShape>'
             '<LayerPadShape><Layer>TopSolderMaskLayer</Layer><RegularPad>mask-shape</RegularPad></LayerPadShape>' +
             ('<Drill><HoleShape>hole</HoleShape><Plated>true</Plated>' +
              point('DrillArray', .1, -.1) + '</Drill>' if drill else '') + '</PadStack>')
    return (f'<root xmlns="{NS}">{geometry}{stack}<Pad><ID>p</ID><PadStack>stack</PadStack>'
            f'<PadNumber>1</PadNumber>{point("Location", *location)}<Rotation>{pad_angle}</Rotation></Pad>'
            '<Footprint><ID>footprint</ID><Name>general-pad</Name><Purpose>Component</Purpose>'
            '<Pad>p</Pad></Footprint></root>')


def expression(value):
    return '(' + ' '.join(map(expression, value)) + ')' if isinstance(value, list) else json.dumps(str(value))


def main():
    cli = Path(sys.argv[1]).resolve()
    accepted = rejected = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-general-pad-') as temporary:
        directory = Path(temporary)

        def run(name, raw, success=True, extra=()):
            nonlocal accepted, rejected
            src, out = directory / (name + '.dfoo'), directory / (name + '.gftp')
            src.write_text(raw, encoding='utf-8')
            result = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out), *extra],
                                    capture_output=True, text=True, timeout=60)
            status = json.loads(result.stdout)
            if success:
                assert result.returncode == 0 and status['ok'], (name, status)
                assert verify(out, [src])['ok'], name
                accepted += 1
            else:
                assert result.returncode == 1 and not status['ok'] and not out.exists(), (name, status)
                rejected += 1
            return src, out, status

        # 每个角独立取三种合法声明，不能只验证四角相同的快捷路径。
        for index, corners in enumerate(itertools.product(('', 'LineSgement', 'Elliptic'), repeat=4)):
            run('corners-' + str(index), source(rectangle('body', corners, angle=.43)))

        curves = {
            'circle': '<Circle2D><ID>curve</ID>' + point('CenterPoint', .4, -.2) + '<Radius>1</Radius></Circle2D>',
            'ellipse': '<Ellipse2D><ID>curve</ID>' + point('CenterPoint', -.3, .1) + point('AxisX', .6, .8) +
                       '<RadiusX>1.7</RadiusX><RadiusY>.8</RadiusY></Ellipse2D>',
            'bezier': '<BezierCurve2D><ID>b</ID>' + ''.join(point('ControlPoint', *p) for p in
                       ((-1, 0), (-.5, 2), (.5, 2), (1, 0))) + '</BezierCurve2D>'
                       '<Polycurve2D><ID>curve</ID><Curve>b</Curve></Polycurve2D>',
            'elliptic-arc': '<EllipticArc2D><ID>a</ID>' + point('CenterPoint', 0, 0) + point('AxisX', 1, 0) +
                       '<RadiusX>1.5</RadiusX><RadiusY>.7</RadiusY><StartAngle>0</StartAngle><EndAngle>4.5</EndAngle>'
                       '</EllipticArc2D><Polycurve2D><ID>curve</ID><Curve>a</Curve></Polycurve2D>',
        }
        for name, geometry in curves.items():
            geometry += '<Polygon2D><ID>body</ID><Outline>curve</Outline></Polygon2D>'
            run(name, source(geometry))
        bent = ('<LineSegment2D><ID>l1</ID>' + point('StartPoint', 0, 0) + point('EndPoint', 1, 0) +
                '</LineSegment2D><LineSegment2D><ID>l2</ID>' + point('StartPoint', 1, 0) + point('EndPoint', 1, 1) +
                '</LineSegment2D><Polycurve2D><ID>curve</ID><Curve>l1</Curve><Curve>l2</Curve></Polycurve2D>')
        for name, geometry, reference, width, success in (
            ('invalid-stroke-polycurve', bent, 'curve', .3, False),
            ('stroke-bezier', curves['bezier'], 'b', .3, True),
            ('stroke-elliptic', curves['elliptic-arc'], 'a', .3, True),
            *[(name, '<Arc2D><ID>curve</ID>' + point('CenterPoint', 0, 0) +
               f'<Radius>1</Radius><StartAngle>0</StartAngle><EndAngle>{end}</EndAngle></Arc2D>', 'curve', width, success)
              for name, end, width, success in (('stroke-wide-arc', 4.5, .3, True),
                  ('stroke-disk', math.tau, 2.1, True), ('stroke-hole', math.tau, .3, False))],
        ):
            geometry += f'<Stroke><ID>body</ID><Curve>{reference}</Curve><Width>{width}</Width></Stroke>'
            run(name, source(geometry), success)
        run('drill-axis', source(rectangle('body', angle=.73), drill=True))
        run('negative-axis', source(rectangle('body', angle=.73), negative=True))
        run('rigid-axis-conflict', source(rectangle('body', angle=.73), drill=True, negative=True), False)
        run('quarter-rotation', source(rectangle('body', angle=math.pi / 2), pad_angle=-math.pi / 2))
        run('large-position', source(rectangle('body', ('Elliptic',) * 4), location=(100000, -100000)))
        run('zero-area', source(rectangle('body', width=0)), False)
        run('sampling-budget', source(rectangle('body', ('Elliptic',) * 4)), False,
            ('--max-curve-segments', '4'))
        src, out, _ = run('tamper-base', source(rectangle('body', ('Elliptic', 'LineSgement', '', 'Elliptic'), angle=.43)))
        tree = read_tree(out)
        for kind in ('missing-edge', 'filled-corner', 'rotate-pad', 'shift-mask', 'role', 'integer'):
            changed = copy.deepcopy(tree)
            stack = one(changed, 'gpadstack')
            custom = one(one(one(stack, 'design_layer'), 'regularpad'), 'custom')
            edge = children(custom, 'gr_line')[0]
            if kind == 'missing-edge':
                custom.remove(edge)
            elif kind == 'filled-corner':
                one(edge, 'start')[1] = str(float(one(edge, 'start')[1]) + 200000)
                one(children(custom, 'gr_line')[-1], 'end')[1] = one(edge, 'start')[1]
            elif kind == 'rotate-pad':
                one(one(changed, 'pad'), 'at')[3] = '0'
            elif kind == 'shift-mask':
                mask = children(stack, 'mask_layer')[0]
                shape = next(n for n in mask[1:] if isinstance(n, list) and n[0] in ('custom', 'rectangle'))
                offsets = children(shape, 'offsetX')
                if offsets: offsets[0][1] = '200000'
                else: shape.append(['offsetX', '200000'])
            elif kind == 'role':
                one(one(stack, 'design_layer'), 'regularpad')[0] = 'antipad'
            else:
                one(edge, 'start')[1] = str(float(one(edge, 'start')[1]) + .25)
            bad = directory / ('changed-' + kind + '.gftp')
            bad.write_text(expression(changed), encoding='utf-8')
            try:
                verify(bad, [src])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('独立回读漏检: ' + kind)
    print(json.dumps(dict(accepted=accepted, rejected=rejected, tampered=mutations, editorVerified=False)))


if __name__ == '__main__':
    main()
