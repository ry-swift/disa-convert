"""一般Stroke的距离集、角色、反向及篡改回读；不把Polycurve的非法引用当标准正例。"""
import importlib.util
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import verify, read_tree

spec = importlib.util.spec_from_file_location('stroke_fixture', Path(__file__).with_name('test-arc-stroke.py'))
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)


def bezier(points):
    return '<BezierCurve2D><ID>c</ID>' + ''.join(
        f'<ControlPoint><X>{x}</X><Y>{y}</Y></ControlPoint>' for x, y in points) + '</BezierCurve2D>'


def ellipse(begin, end):
    return ('<EllipticArc2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>'
            '<AxisX><X>1</X><Y>0</Y></AxisX><RadiusX>1.5</RadiusX><RadiusY>.7</RadiusY>'
            f'<StartAngle>{begin}</StartAngle><EndAngle>{end}</EndAngle></EllipticArc2D>')


def source(curve, role, width=.3):
    return re.sub(r'<Arc2D>.*?</Arc2D>', curve, fixture.source(0, 1, role, width))


def expression(node):
    return '(' + ' '.join(expression(n) for n in node) + ')' if isinstance(node, list) else json.dumps(str(node), ensure_ascii=False)


def move_vertex(node):
    for child in node:
        if not isinstance(child, list):
            continue
        if child and child[0] in ('xy', 'start') and len(child) >= 3:
            child[1] = str(float(child[1]) + .1)
            return True
        if move_vertex(child):
            return True
    return False


def cases():
    yield 'quadratic', bezier([(0, 0), (1, 1), (2, 0)])
    yield 'quadratic-reverse', bezier([(2, 0), (1, 1), (0, 0)])
    yield 'cubic-s', bezier([(0, 0), (1, 1), (1, -1), (2, 0)])
    yield 'collinear-retrace', bezier([(0, 0), (2, 0), (-1, 0), (1, 0)])
    yield 'collinear-retrace-reverse', bezier([(1, 0), (-1, 0), (2, 0), (0, 0)])
    yield 'closed-cubic', bezier([(0, 0), (2, 2), (-2, 2), (0, 0)])
    yield 'point-bezier', bezier([(1, 2), (1, 2), (1, 2)])
    yield 'ellipse', ellipse(0, 4.5)
    yield 'ellipse-reverse', ellipse(4.5, 0)
    yield 'ellipse-full', ellipse(0, math.tau)


def main():
    cli = Path(sys.argv[1]).resolve()
    samples = list(cases())
    assert len({name for name, _ in samples}) == len(samples), 'Stroke案例ID重复'
    passed = tampered = rejected = 0
    with tempfile.TemporaryDirectory(prefix='disa-general-stroke-') as temp:
        directory = Path(temp)
        for role in ('region', 'symbol', 'footprint'):
            src = directory / ('a.dsym' if role == 'symbol' else 'a.dfoo')
            out = directory / ('a.gsym' if role == 'symbol' else 'a.gftp')
            for name, curve in samples:
                raw = source(curve, role)
                src.write_text(raw, encoding='utf-8'); out.unlink(missing_ok=True)
                result = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)],
                                        capture_output=True, encoding='utf-8', timeout=30)
                status = json.loads(result.stdout)
                assert result.returncode == 0 and status['ok'], (role, name, status)
                try: assert verify(out, [src])['ok']
                except ValueError as error: raise ValueError(f'{role}/{name}: {error}') from error
                passed += 1
                tree = read_tree(out)
                assert move_vertex(tree), (role, name)
                out.write_text(expression(tree), encoding='utf-8')
                try: verify(out, [src])
                except ValueError: tampered += 1
                else: raise AssertionError((role, name, '未检出Stroke边界移动'))
            raw = source(bezier([(0, 0), (1, 1), (2, 0)]), role)
            for label, candidate, options in (
                ('budget', raw, ('--max-curve-segments', '2')),
                ('reference', raw.replace('<Curve>c</Curve>', '<Curve>poly</Curve>').replace('</root>',
                    '<Polycurve2D><ID>poly</ID><Curve>c</Curve></Polycurve2D></root>'), ())):
                src.write_text(candidate, encoding='utf-8'); out.unlink(missing_ok=True)
                result = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out), *options],
                                        capture_output=True, encoding='utf-8', timeout=30)
                status = json.loads(result.stdout)
                code = 'RESOURCE_LIMIT_EXCEEDED' if label == 'budget' else 'INVALID_DISA_REFERENCE_TYPE'
                assert result.returncode and not out.exists(), (label, status)
                assert any(d['code'] == code for d in status['diagnostics']), (label, status)
                rejected += 1
    print(json.dumps(dict(passed=passed, tamperingDetected=tampered, rejected=rejected)))


if __name__ == '__main__':
    main()
