"""直接XML兼容回归：适用边界、原值、原生几何篡改与逐源交付。"""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import verify, read_tree, children
from verify_pad_fields import one


def expression(node):
    return '(' + ' '.join(map(expression, node)) + ')' if isinstance(node, list) else json.dumps(node, ensure_ascii=False)


def main():
    cli = Path(sys.argv[1]).resolve()
    repo = Path(__file__).resolve().parents[1]
    symbol = (repo / 'cpp/tests/fixtures/standard-symbol.dsym').read_text(encoding='utf-8')
    footprint = (repo / 'cpp/tests/fixtures/standard-smd.dfoo').read_text(encoding='utf-8')
    with tempfile.TemporaryDirectory(prefix='disa-compatibility-') as directory:
        work = Path(directory)
        sequence = 0

        def convert(text, kind='dsym', code=None, success=True):
            nonlocal sequence
            sequence += 1
            source = work / f'{sequence}.{kind}'
            output = work / (f'{sequence}.gsym' if kind == 'dsym' else f'{sequence}.gftp')
            source.write_text(text, encoding='utf-8')
            result = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                    capture_output=True, text=True, encoding='utf-8', timeout=60)
            doc = json.loads(result.stdout)
            assert doc['ok'] is success and result.returncode == (0 if success else 1), doc
            if code:
                assert any(d['code'] == code for d in doc['diagnostics']), doc
            assert source.read_text(encoding='utf-8') == text
            if success:
                assert verify(output, [source])['ok']
                return source, output, read_tree(output)
            assert not output.exists()

        zero = symbol.replace('<PinLength>1</PinLength>', '<PinLength>0</PinLength>')
        source, output, tree = convert(zero, code='DISA_ZERO_LENGTH_PIN')
        pin = next(p for unit in children(children(tree, 'symbol')[0], 'symbol') for p in children(unit, 'pin'))
        assert one(pin, 'length')[1] == '0'
        for value in ('-1', 'nan', 'inf'):
            convert(zero.replace('<PinLength>0', '<PinLength>' + value), success=False)
        convert(zero.replace('<Name>standard-symbol</Name>', '<Name>standard-symbol</Name><Purpose>Netport</Purpose>'),
                code='TARGET_SEMANTICS_UNCONFIRMED', success=False)
        for raw, kind, endpoint in ((symbol, 'dsym', '1'), (footprint, 'dfoo', '2')):
            point = raw.replace(f'<EndPoint><X>{endpoint}</X>', '<EndPoint><X>0</X>')
            source, output, tree = convert(point, kind, 'DISA_POINT_STROKE')
            disk = children(tree, 'fp_circle')[0] if kind == 'dfoo' else children(children(children(tree, 'symbol')[0], 'symbol')[0], 'circle')[0]
            one(disk, 'end' if kind == 'dfoo' else 'radius')[1] = '0.2'
            output.write_text(expression(tree), encoding='utf-8')
            try:
                verify(output, [source])
            except ValueError:
                pass
            else:
                raise AssertionError('独立回读未发现圆盘半径篡改')
            convert(point.replace('<LineWidth>0.1', '<LineWidth>0'), kind, success=False)
            convert(point.replace('<EndPoint><X>0</X>', '<EndPoint><X>0.0000001</X>'), kind, success=False)
        rectangle = footprint.replace('<Curve>l</Curve>', '<Curve>r</Curve>')
        convert(rectangle, 'dfoo', 'DISA_RECTANGLE_CURVE_REFERENCE')
        convert(rectangle.replace('<Rotation>0</Rotation></Rectangle>', '<Rotation>0.7</Rotation></Rectangle>'), 'dfoo')
        corners = '<ChamferX>0.1</ChamferX><ChamferY>0.1</ChamferY>' + ''.join(
            '<Chamfer' + side + '>LineSgement</Chamfer' + side + '>' for side in ('UL', 'UR', 'LL', 'LR'))
        convert(rectangle.replace('</Rectangle>', corners + '</Rectangle>'), 'dfoo')
        placeholder = '<Rectangle><ID>empty</ID><Width>0</Width><Height>0</Height><ChamferX>-1</ChamferX></Rectangle>'
        convert(footprint.replace('</root>', placeholder + '</root>'), 'dfoo', 'DISA_INACTIVE_CHAMFER')
        convert(footprint.replace('</root>', placeholder.replace('<Width>0', '<Width>1') + '</root>'), 'dfoo', success=False)
        text = ('<Text2D><ID>hidden</ID><FontSize>0</FontSize><Text>U?</Text></Text2D>'
                '<FootprintAttribute><ID>a</ID><Layer>TopSilkscreenLayer</Layer><Key>Designator</Key><Value>U?</Value><Text>hidden</Text>'
                '<KeyVisible>false</KeyVisible><ValueVisible>false</ValueVisible></FootprintAttribute>')
        hidden = footprint.replace('</root>', text + '</root>').replace('<Shapes>line</Shapes>', '<Shapes>line</Shapes><Shapes>a</Shapes>')
        convert(hidden, 'dfoo', 'DISA_HIDDEN_ZERO_FONT')
        convert(hidden.replace('<ValueVisible>false', '<ValueVisible>true'), 'dfoo', success=False)
        convert(hidden.replace('</root>', '<FootprintText><ID>visible</ID><Text>hidden</Text></FootprintText></root>'), 'dfoo', success=False)
        tiny = hidden.replace('<FontSize>0</FontSize>', '<FontSize>0.00017</FontSize><FontDefinition>tiny-font</FontDefinition>')
        tiny = tiny.replace('</root>', '<FontDefinition><ID>tiny-font</ID><Width>0.00002</Width></FontDefinition></root>')
        source, output, tree = convert(tiny, 'dfoo', 'DISA_HIDDEN_FONT_QUANTIZED')
        reference = next(n for n in children(tree, 'fp_text') if n[1] == 'reference')
        reference.remove('hide')
        output.write_text(expression(tree), encoding='utf-8')
        try:
            verify(output, [source])
        except ValueError:
            pass
        else:
            raise AssertionError('隐藏极小字体不得被目标改成可见')
        convert(tiny.replace('<KeyVisible>false', '<KeyVisible>true'), 'dfoo', success=False)
        convert(tiny.replace('<ValueVisible>false', '<ValueVisible>true'), 'dfoo', success=False)
        convert(tiny.replace('</root>', '<FootprintText><ID>visible</ID><Text>hidden</Text></FootprintText></root>'), 'dfoo', success=False)
        convert(tiny.replace('</root>', '<SymbolAttribute><ID>foreign</ID><Text>hidden</Text></SymbolAttribute></root>'), 'dfoo', success=False)

        def segment(name, a, b):
            return (f'<LineSegment2D><ID>{name}</ID><StartPoint><X>{a[0]}</X><Y>{a[1]}</Y></StartPoint>'
                    f'<EndPoint><X>{b[0]}</X><Y>{b[1]}</Y></EndPoint></LineSegment2D>')
        edges = ''.join(segment(n, a, b) for n, a, b in (
            ('first', (0, 0), (1, 0)), ('back', (1, 0), (0, 0)), ('left', (0, 0), (0, 1)),
            ('top', (0, 1), (1, 1)), ('right', (1, 1), (1, 0))))
        face = ('<Polycurve2D><ID>outline</ID>' + ''.join('<Curve>' + n + '</Curve>' for n in
                ('first', 'back', 'left', 'top', 'right', 'back')) + '</Polycurve2D>'
                '<Polygon2D><ID>polygon</ID><Outline>outline</Outline></Polygon2D>'
                '<FootprintRegion><ID>region</ID><Shape>polygon</Shape><Layer>TopLayer</Layer><RegionType>Fill</RegionType></FootprintRegion>')
        retrace = footprint.replace('</root>', edges + face + '</root>').replace('<Shapes>line</Shapes>', '<Shapes>region</Shapes>')
        convert(retrace, 'dfoo', 'DISA_COVERED_RETRACE')
        convert(retrace.replace('<RegionType>Fill', '<RegionType>Keepout'), 'dfoo', success=False)
        convert(retrace.replace('<Curve>right</Curve><Curve>back</Curve>', '<Curve>right</Curve><Curve>first</Curve>'), 'dfoo', success=False)
        disk_face = footprint.replace('<EndPoint><X>2</X>', '<EndPoint><X>0</X>').replace('</root>',
            '<Stroke><ID>dotface</ID><Curve>l</Curve><Width>0.2</Width></Stroke>'
            '<FootprintRegion><ID>region</ID><Shape>dotface</Shape><Layer>TopLayer</Layer><RegionType>Fill</RegionType></FootprintRegion></root>')
        disk_face = disk_face.replace('<Shapes>line</Shapes>', '<Shapes>region</Shapes>')
        convert(disk_face, 'dfoo')
        convert(disk_face.replace('<Width>0.2</Width>', '<Width>0</Width>'), 'dfoo', success=False)
        def graphic_region(points, layer='TopSilkscreenLayer', kind='Fill'):
            refs, geometries = [], []
            for index, (a, b) in enumerate(zip(points, points[1:])):
                refs.append(f'<Curve>edge{index}</Curve>')
                geometries.append(segment(f'edge{index}', a, b))
            return (f'<root xmlns="http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage">' + ''.join(geometries) +
                    '<Polycurve2D><ID>outline</ID>' + ''.join(refs) + '</Polycurve2D>'
                    '<Polygon2D><ID>face</ID><Outline>outline</Outline></Polygon2D>'
                    f'<FootprintRegion><ID>region</ID><Shape>face</Shape><RegionType>{kind}</RegionType><Layer>{layer}</Layer>'
                    '</FootprintRegion><Footprint><ID>fp</ID><Name>graphic-fill</Name><Purpose>Component</Purpose>'
                    '<Shapes>region</Shapes></Footprint></root>')

        empty = graphic_region([(0, 0), (0, 2), (0, 0)])
        convert(empty, 'dfoo', 'DISA_ZERO_AREA_GRAPHIC_FILL')
        convert(graphic_region([(0, 0), (2, 0), (3, 0), (0, 0)]), 'dfoo', 'DISA_ZERO_AREA_GRAPHIC_FILL')
        for replacement in ('TopLayer', 'TopPasteMaskLayer'):
            convert(empty.replace('TopSilkscreenLayer', replacement), 'dfoo', success=False)
        convert(empty.replace('<RegionType>Fill', '<RegionType>Keepin'), 'dfoo', success=False)
        convert(graphic_region([(0, 0), (0, 2), (0.0000001, 1), (0, 0)]), 'dfoo', success=False)
        spur = graphic_region([(0, 0), (0, 2), (0, 3), (0, 2), (2, 2), (2, 0), (0, 0)])
        source, output, tree = convert(spur, 'dfoo', 'DISA_COVERED_RETRACE')
        for prop in children(tree, 'property'):
            if prop[1].endswith('/FootprintRegion/region/Target'):
                prop[2] = '-'
        output.write_text(expression(tree), encoding='utf-8')
        try:
            verify(output, [source])
        except ValueError:
            pass
        else:
            raise AssertionError('独立回读不能把正面积填充伪装为零面积')
        convert(spur.replace('TopSilkscreenLayer', 'TopLayer'), 'dfoo', success=False)
        touching = graphic_region([(0, 0), (-2, 0), (0, -2), (0, 0), (2, 0), (0, 2), (0, 0)])
        source, output, tree = convert(touching, 'dfoo', 'DISA_GRAPHIC_FILL_LOOPS')
        assert len(children(tree, 'zone')) == 2, '两片单点相接的图形填充须保留两片原生面'
        tree.remove(children(tree, 'zone')[-1])
        output.write_text(expression(tree), encoding='utf-8')
        try:
            verify(output, [source])
        except ValueError:
            pass
        else:
            raise AssertionError('独立回读不能漏掉接触填充的一片面积')
        convert(touching.replace('TopSilkscreenLayer', 'TopLayer'), 'dfoo', success=False)
        convert(graphic_region([(0, 0), (2, 2), (0, 2), (2, 0), (0, 0)]), 'dfoo', success=False)
        convert(graphic_region([(0, 0), (3, 0), (0, 3), (0, 0), (1, 0), (0, 1), (0, 0)]), 'dfoo', success=False)
        spec = importlib.util.spec_from_file_location('delivery', Path(__file__).with_name('convert-disa-corpus.py'))
        delivery = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(delivery)
        inputs = work / 'inputs'
        inputs.mkdir()
        for name, raw in (('a.dsym', zero), ('b.dsym', zero), ('c.dfoo', footprint), ('long_' + 'x' * 100 + '.dfoo', footprint),
                          ('bad.dsym', zero.replace('<PinLength>0', '<PinLength>-1'))):
            (inputs / name).write_text(raw, encoding='utf-8')
        for p in inputs.iterdir():
            row = delivery.convert_one((str(cli), str(inputs.resolve()), str((work / 'delivery').resolve()), p.name, delivery.digest(p)))
            assert row['sourceUnchanged'] and (row['readback'] == 'passed') == (p.name != 'bad.dsym'), row
            for artifact in row['outputs']:
                generated = work / 'delivery' / artifact['path']
                assert generated.resolve().is_relative_to(work.resolve())
                Path(delivery.cli_path(generated)).unlink()
    print('兼容原XML、边界、独立篡改及逐文件交付回归通过')


if __name__ == '__main__':
    main()
