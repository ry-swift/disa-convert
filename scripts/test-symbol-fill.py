"""标准允许工具定义图案间距；验收线宽、裁剪、颜色、重复归属及篡改拒绝。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, verify, read_tree
from verify_pad_fields import children, one
from verify_symbol_fill import STYLES


def source(style, shape='rectangle', extra='', uses=1):
    geometry = {'rectangle': '<Rectangle><ID>r</ID><Position><X>-.3</X><Y>2.7</Y></Position><Width>3.7</Width><Height>4.1</Height></Rectangle>',
                'circle': '<Circle2D><ID>r</ID><CenterPoint><X>.3</X><Y>-.2</Y></CenterPoint><Radius>1.7</Radius></Circle2D>',
                'concave': ''}[shape]
    if shape == 'concave':
        points = ((0, 0), (3, 0), (3, 1), (1, 1), (1, 3), (0, 3), (0, 0))
        geometry = ''.join(f'<LineSegment2D><ID>l{i}</ID><StartPoint><X>{a[0]}</X><Y>{a[1]}</Y></StartPoint><EndPoint><X>{b[0]}</X><Y>{b[1]}</Y></EndPoint></LineSegment2D>' for i, (a, b) in enumerate(zip(points, points[1:])))
        geometry += '<Polycurve2D><ID>r</ID>' + ''.join(f'<Curve>l{i}</Curve>' for i in range(6)) + '</Polycurve2D>'
    return f'<root xmlns="{NS}">{geometry}<SymbolShape><ID>g</ID><Shape>r</Shape><FillStyle>{style}</FillStyle><FillColor>224466FF</FillColor><FillLineWidth>.12</FillLineWidth>{extra}</SymbolShape><Symbol><ID>root</ID><Name>fill</Name><SubPart><Name>1</Name>{"<Shapes>g</Shapes>" * uses}</SubPart></Symbol></root>'


def expression(node):
    return '(' + ' '.join(expression(n) for n in node) + ')' if isinstance(node, list) else json.dumps(str(node), ensure_ascii=False)


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = tampering = 0
    with tempfile.TemporaryDirectory(prefix='disa-fill-') as tmp:
        src, out = Path(tmp) / 'fill.dsym', Path(tmp) / 'fill.gsym'
        def convert(raw):
            src.write_text(raw, encoding='utf-8')
            out.unlink(missing_ok=True)
            run = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)], capture_output=True, encoding='utf-8')
            assert run.returncode == 0, run.stdout
            assert verify(out, [src])['ok']
        for style in sorted(STYLES):
            variants = [source(style, shape) for shape in ('rectangle', 'circle', 'concave')]
            variants += [source(style, uses=2), source(style, extra='<FillVisible>false</FillVisible>'),
                         source(style).replace('224466FF', '22446600'), source(style).replace('.12</FillLineWidth>', '.42</FillLineWidth>'),
                         source(style).replace('</SubPart>', '</SubPart><SubPart><Name>2</Name><Shapes>g</Shapes></SubPart>')]
            for raw in variants:
                convert(raw)
                passed += 1
            convert(source(style))
            original = read_tree(out)
            for mode in ('remove', 'duplicate', 'move', 'width', 'style', 'ownership'):
                tree = copy.deepcopy(original)
                symbol = children(tree, 'symbol')[0]
                unit = children(symbol, 'symbol')[0]
                polygon = next(n for n in children(unit, 'polyline') if one(one(n, 'fill'), 'type')[1] == 'outline')
                if mode == 'remove': unit.remove(polygon)
                elif mode == 'duplicate': unit.append(copy.deepcopy(polygon))
                elif mode == 'move':
                    for point in one(polygon, 'pts')[1:]: point[1] = str(float(point[1]) + .1)
                elif mode == 'width': one(one(polygon, 'stroke'), 'width')[1] = '.1'
                else:
                    key = '/FillStyle' if mode == 'style' else '/Target'
                    prop = next(p for p in children(symbol, 'property') if '/SymbolShape/g/' in p[1] and p[1].endswith(key))
                    prop[2] = 'Solid' if mode == 'style' else prop[2].split(' ')[0]
                out.write_text(expression(tree), encoding='utf-8')
                try: verify(out, [src])
                except ValueError: tampering += 1
                else: raise AssertionError(f'未检出填充篡改: {style}/{mode}')
    print(json.dumps(dict(passed=passed, tamperingDetected=tampering)))


if __name__ == '__main__':
    main()
