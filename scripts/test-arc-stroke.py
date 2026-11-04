"""弯曲Stroke面积验收覆盖双向、整周内洞、端帽、字体变换及未证实边界。"""
import importlib.util
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, verify

spec = importlib.util.spec_from_file_location('font_fixture', Path(__file__).with_name('test-embedded-fonts.py'))
fixture = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fixture)


def source(begin, end, role, width=.2):
    arc = f'<Arc2D><ID>c</ID><CenterPoint><X>.5</X><Y>-.3</Y></CenterPoint><Radius>1</Radius><StartAngle>{begin}</StartAngle><EndAngle>{end}</EndAngle></Arc2D>'
    stroke = f'<Stroke><ID>k</ID><Curve>c</Curve><Width>{width}</Width></Stroke>'
    if role == 'region':
        return f'<root xmlns="{NS}">{arc}{stroke}<FootprintRegion><ID>g</ID><Shape>k</Shape><Layer>TopSilkscreenLayer</Layer><RegionType>Fill</RegionType></FootprintRegion><Footprint><ID>root</ID><Name>arc</Name><Shapes>g</Shapes></Footprint></root>'
    raw = fixture.source(role == 'footprint', face='stroke', mirror=True, angle=.4)
    raw = raw.replace('<Curve>l</Curve>', '<Curve>c</Curve>').replace('<Width>.2</Width>', f'<Width>{width}</Width>')
    return raw.replace('</root>', arc + '</root>')


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = rejected = tampered = 0
    with tempfile.TemporaryDirectory(prefix='disa-arc-stroke-') as tmp:
        for role in ('region', 'symbol', 'footprint'):
            directory = Path(tmp)
            src = directory / ('a.dsym' if role == 'symbol' else 'a.dfoo')
            out = directory / ('a.gsym' if role == 'symbol' else 'a.gftp')
            def run(raw, options=()):
                src.write_text(raw, encoding='utf-8'); out.unlink(missing_ok=True)
                result = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out), *options], capture_output=True, encoding='utf-8')
                return result, json.loads(result.stdout)
            cases = [(a, b, .2) for a, b in ((0, 1), (1, 0), (-1, 1), (2, -1),
                     (0, 6.283185307179586), (0, -6.283185307179586), (0, 4), (4, 0))]
            cases += [(0, 1, 2.1), (0, 4, 2.1), (0, 6.283185307179586, 2.1)]
            cases += [(0, 5, 1.5), (5, 0, 1.5),
                      (0, 5, 2 * math.sin(2.5)), (5, 0, 2 * math.sin(2.5)),
                      (0, 6.28, .2), (6.28, 0, .2), (0, 1, 2), (0, 4, 2)]
            for begin, end, width in cases:
                result, status = run(source(begin, end, role, width))
                assert result.returncode == 0, (role, begin, end, width, status)
                assert verify(out, [src])['ok'], (role, begin, end)
                passed += 1
                src.write_text(source(begin, end, role, width * 1.7), encoding='utf-8')
                try: verify(out, [src])
                except ValueError: tampered += 1
                else: raise AssertionError('未发现Stroke线宽改变')
            for raw, options, code in ((source(0, 1, role), ('--max-curve-segments', '2'), 'RESOURCE_LIMIT_EXCEEDED'),):
                result, status = run(raw, options)
                assert result.returncode != 0 and not out.exists(), status
                assert any(d['code'] == code and d['severity'] == 'blocking' for d in status['diagnostics']), status
                rejected += 1
    print(json.dumps(dict(passed=passed, rejected=rejected, tamperingDetected=tampered)))


if __name__ == '__main__': main()
