"""普通封装线及连续区域误差带的正例与篡改回归；所有样本只写临时目录。"""
import copy
import json
import math
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import read_tree, verify, validate_source_pins, xml_root
from verify_pad_fields import children, one
from verify_curve_source import _arc
from verify_region_geometry import verify_coverage, verify_ellipse, REFERENCE_ERROR


def rejected(action, label):
    try:
        action()
    except ValueError:
        return
    raise AssertionError('独立回读未拒绝: ' + label)


def expression(node):
    if isinstance(node, list):
        return '(' + ' '.join(expression(value) for value in node) + ')'
    return str(node) if re.fullmatch(r'[^\s()";]+', str(node)) else json.dumps(node, ensure_ascii=False)


def root(objects):
    return '<root xmlns="http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage">' + objects + '</root>'


def self_tests():
    pin_fields = '<ElectricalType>Power</ElectricalType><Location><X>0</X><Y>0</Y></Location>'
    for field, values in (('PinLength', ('-1', 'nan', 'inf')),
                          ('Rotation', ('7', '-7', 'nan', 'inf'))):
        for value in values:
            other = '<Rotation>0</Rotation>' if field == 'PinLength' else '<PinLength>1</PinLength>'
            source = ET.fromstring(f'<root><Pin>{pin_fields}{other}<{field}>{value}</{field}></Pin></root>')
            rejected(lambda: validate_source_pins(source), field + '=' + value)
    for length, rotation in ((0, 0), (1e-9, 0), (1, math.tau), (1, -math.tau)):
        fields = f'<PinLength>{length}</PinLength><Rotation>{rotation}</Rotation>'
        validate_source_pins(ET.fromstring('<root><Pin>' + pin_fields + fields + '</Pin></root>'))

    square = [(0, 0), (1, 0), (1, 1), (0, 1), (0, 0)]
    def spike(height):
        return [(0, 0), (1, 0), (1, 1), (0.5, 1 + height), (0, 1), (0, 0)]
    verify_coverage(square, [], [spike(0.0008)], curved=True)
    # 越界仅发生在顶点附近；旧1/3与2/3截面最大只看到真实尖刺的2/3。
    rejected(lambda: verify_coverage(square, [], [spike(0.0011)], curved=True), '截面之间的越界尖刺')
    narrow = [(0, 0), (1, 0), (1, 1), (0.5 + 5e-10, 1), (0.5 + 2.5e-10, 2),
              (0.5, 1), (0, 1), (0, 0)]
    rejected(lambda: verify_coverage(square, [], [narrow], curved=True), '不能略过极窄但越界的条带')
    shifted = [(x, y + 0.00105) for x, y in square]
    rejected(lambda: verify_coverage(square, [], [shifted], curved=True), '旧0.0012阈值内的整体偏移')
    ring = _arc((0, 0), 0.1, 0.1, 0, 0, math.tau, REFERENCE_ERROR)
    coarse = _arc((0, 0), 0.1, 0.1, 0, 0, math.tau, 0.0009)
    verify_coverage(ring, [], [coarse], curved=True)
    outside = [(0.1011 * math.cos(i * math.tau / 80), 0.1011 * math.sin(i * math.tau / 80))
               for i in range(80)]
    outside.append(outside[0])
    rejected(lambda: verify_coverage(ring, [], [outside], curved=True), '真实圆边界超出0.001mm')
    ellipse = ET.fromstring('<Ellipse2D><RadiusX>1</RadiusX><RadiusY>0.5</RadiusY></Ellipse2D>')
    verify_ellipse(_arc((0, 0), 1, 0.5, 0, 0, math.tau, 0.0009), ellipse)
    combined = [(0.9992 * math.cos(i * math.tau / 80), 0.4996 * math.sin(i * math.tau / 80))
                for i in range(80)]
    combined.append(combined[0])
    rejected(lambda: verify_ellipse(combined, ellipse), '椭圆顶点及弦误差叠加')
    from verify_arc_graphics import _verify_trace
    rejected(lambda: _verify_trace([(0, 0), (0, 0)], [(0, 0)]), '纯点源冒充线')
    opened = square[:-1] + [(0, 0.0001)]
    rejected(lambda: _verify_trace(square, opened), '真实微开口被闭合')
    rejected(lambda: _verify_trace(opened, square), '真实闭环被打开')
    topology_self_tests()
    curved_region_self_tests()
    with tempfile.TemporaryDirectory(prefix='disa-readback-source-') as temporary:
        path = Path(temporary)
        source, output = path / 'source.dsym', path / 'target.gsym'
        source.write_text(root('<Pin><ID>p</ID>' + pin_fields +
                               '<PinLength>-1</PinLength><Rotation>0</Rotation></Pin>'), encoding='utf-8')
        output.write_text('(gsch_symbol_lib)', encoding='utf-8')
        assert xml_root(source).find('Pin') is not None, '通用源事实解析不能被严格验收校验阻断'
        rejected(lambda: verify(output, [source]), '验证入口必须拒绝源负长度')


def topology_self_tests():
    from verify_arc_graphics import _verify_trace
    from verify_curve_topology import exact_turn, source_closed
    from verify_curve_source import _bezier
    from verify_region_geometry import source_outline
    for start, end in ((0, math.tau), (0, -math.tau), (-math.pi, math.pi), (math.pi, -math.pi),
                       (math.tau, 2 * math.tau), (-math.tau, -2 * math.tau),
                       (0.5, 0.5 + math.tau), (0.5, 0.5 - math.tau)):
        assert exact_turn(start, end), '严格可表示的平移整周必须保持'
    for start, end in ((0, math.nextafter(math.tau, 0)), (0, math.tau - 1e-14),
                       (0, math.tau + 1e-14), (1e-16, math.tau)):
        assert not exact_turn(start, end), '源端角差不能因浮点减法舍入而冒充整周'
        rejected(lambda: _arc((0, 0), 1, 1, 0, start, end), '近整周源圆弧须逐项拒绝')
    for tag in ('Circle2D', 'Ellipse2D', 'Rectangle', 'NGON'):
        assert source_closed('g', {'g': ET.fromstring(f'<{tag}><ID>g</ID></{tag}>')})
    def line(identity, a, b):
        return ET.fromstring(f'<LineSegment2D><ID>{identity}</ID><StartPoint><X>{a[0]}</X><Y>{a[1]}</Y>'
                             f'</StartPoint><EndPoint><X>{b[0]}</X><Y>{b[1]}</Y></EndPoint></LineSegment2D>')
    objects = {'a': line('a', (-1, 0), (1, 0)), 'tail': line('tail', (-1, 0), (-1, 0)),
               'arc': ET.fromstring(f'<Arc2D><ID>arc</ID><Radius>1</Radius><StartAngle>0</StartAngle><EndAngle>{math.pi}</EndAngle></Arc2D>'),
               'p': ET.fromstring('<Polycurve2D><ID>p</ID><Curve>a</Curve><Curve>arc</Curve><Curve>tail</Curve></Polycurve2D>')}
    assert source_closed('p', objects), '尾零长Line必须保留源闭环锚点身份'
    expected = source_outline('p', objects, reference_error=0.000005)
    assert expected[0] == expected[-1] == (-1, 0), '尾零长Line须把计算末点锚定到精确源点'
    actual = expected[:-1] + expected[:1]
    _verify_trace(actual, expected, closed=source_closed('p', objects))
    objects['tail'] = line('tail', (-1, 1e-10), (-1, 1e-10))
    assert not source_closed('p', objects), '近邻锚点不能推断闭环'

    controls = [(x, 0) for x in (0, 1, 1, 0, 0, 1)]
    reference = _bezier(controls, [8000000], error=0.000005)
    assert any(a[0] > b[0] for a, b in zip(reference, reference[1:])), '共线Bezier参考必须保留折返'
    # 直接用Bernstein多项式均匀取值，避免以同一细分函数构造正例。
    actual = [(sum(math.comb(5, k) * (1 - i / 100) ** (5 - k) * (i / 100) ** k * x
                   for k, (x, _) in enumerate(controls)), 0) for i in range(101)]
    _verify_trace(actual, reference, closed=False)
    rejected(lambda: _verify_trace([(0, 0), (1, 0)], reference, closed=False), '折返不能退化成首尾弦')


def curved_region_self_tests():
    from verify_curve_source import _bezier
    outer = _arc((0, 0), 0.2, 0.2, 0, 0, math.tau, REFERENCE_ERROR)
    inner = _arc((0, 0), 0.1, 0.1, 0, 0, math.tau, REFERENCE_ERROR)
    targets = []
    for start, end, sign in ((0, math.pi, 1), (math.pi, math.tau, -1)):
        boundaries = []
        for radius in (0.2, 0.1):
            arc = _arc((0, 0), radius, radius, 0, start, end, 0.0009)
            arc[0], arc[-1] = (sign * radius, 0), (-sign * radius, 0)
            boundaries.append(arc)
        targets.append(boundaries[0] + list(reversed(boundaries[1])) + boundaries[0][:1])
    verify_coverage(outer, [inner], targets, curved=True)
    controls = [(0, 0), (0.3, 0.4), (0.7, 0.4), (1, 0)]
    reference = _bezier(controls, [8000000], error=REFERENCE_ERROR)
    target = [tuple(sum(math.comb(3, k) * (1 - i / 40) ** (3 - k) * (i / 40) ** k * p[axis]
                        for k, p in enumerate(controls)) for axis in (0, 1)) for i in range(41)]
    verify_coverage(reference + reference[:1], [], [target + target[:1]], curved=True)
    # 两条仅差一个ULP的边，浮点截面会交替漏掉上、下差异；不能把它们配成贯穿区域的假尖刺。
    thin = [(0, -3.25), (1, math.nextafter(-3.25, -math.inf)), (1, -2.75),
            (0, math.nextafter(-2.75, math.inf)), (0, -3.25)]
    rectangle = [(0, -3.25), (1, -3.25), (1, -2.75), (0, -2.75), (0, -3.25)]
    verify_coverage(thin, [], [rectangle], curved=True)


def geometry_cases():
    return {
        'line': '<LineSegment2D><ID>g</ID><StartPoint><X>0</X><Y>0</Y></StartPoint><EndPoint><X>1</X><Y>0</Y></EndPoint></LineSegment2D>',
        'rectangle': '<Rectangle><ID>g</ID><Position><X>1</X><Y>2</Y></Position><Width>2</Width><Height>1</Height><Rotation>0.2</Rotation></Rectangle>',
        'ngon': '<NGON><ID>g</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><Sides>5</Sides><Radius>0.3</Radius><Rotation>0.2</Rotation><IsCircumscribed>true</IsCircumscribed></NGON>',
        'circle': '<Circle2D><ID>g</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><Radius>0.2</Radius></Circle2D>',
        'ellipse': '<Ellipse2D><ID>g</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><RadiusX>0.3</RadiusX><RadiusY>0.2</RadiusY><AxisX><X>1</X><Y>0.5</Y></AxisX></Ellipse2D>',
        'bezier': '<BezierCurve2D><ID>g</ID><ControlPoint><X>0</X><Y>0</Y></ControlPoint><ControlPoint><X>0.5</X><Y>0.4</Y></ControlPoint><ControlPoint><X>1</X><Y>0</Y></ControlPoint></BezierCurve2D>',
    }


def line_source(geometry, shared=False, keepin=False):
    shape = ('<FootprintLine><ID>sh</ID><Layer>TopSilkscreenLayer</Layer><LineWidth>0.1</LineWidth>'
             '<Shape>g</Shape></FootprintLine>')
    references = '<Shapes>sh</Shapes>' * (2 if shared else 1)
    if keepin:
        shape = ('<Polygon2D><ID>face</ID><Outline>g</Outline></Polygon2D>'
                 '<FootprintRegion><ID>region</ID><Layer>DocumentLayer</Layer><RegionType>Keepin</RegionType>'
                 '<ProhibitedOption>Route</ProhibitedOption><Shape>face</Shape></FootprintRegion>')
        references = '<Shapes>region</Shapes>'
    return root(geometry + shape + '<Footprint><ID>fp</ID><Name>graphic-readback</Name>' + references + '</Footprint>')


def cli_tests(cli):
    checks = 0
    with tempfile.TemporaryDirectory(prefix='disa-graphic-readback-') as temporary:
        directory = Path(temporary)
        def convert(name, text):
            source, output = directory / (name + '.dfoo'), directory / (name + '.gftp')
            source.write_text(text, encoding='utf-8')
            process = subprocess.run([str(cli), 'convert', '--input', str(source), '--input-format',
                                      'disa-xml-dfoo', '--output', str(output)],
                                     capture_output=True, text=True, encoding='utf-8')
            document = json.loads(process.stdout)
            assert process.returncode == 0 and document['ok'], document
            verify(output, [source])
            return source, output, read_tree(output)

        def mutate(source, output, original, label, change):
            nonlocal checks
            altered = copy.deepcopy(original)
            change(altered)
            assert altered != original, '篡改目标必须实际改变'
            output.write_text(expression(altered), encoding='utf-8')
            rejected(lambda: verify(output, [source]), source.stem + ':' + label)
            output.write_text(expression(original), encoding='utf-8')
            checks += 1

        def first(tree):
            return children(tree, 'fp_line')[0]

        for name, geometry in geometry_cases().items():
            source, output, tree = convert(name, line_source(geometry))
            assert children(tree, 'fp_line'), '必须产生实际封装线'
            # 无Depth等语义元数据，防止Target路径检查替代完整几何检查而让回归假通过。
            assert not any('/FootprintLine/' in prop[1] for prop in children(tree, 'property'))
            mutate(source, output, tree, '层', lambda t: one(first(t), 'layer').__setitem__(1, 'Silkscreen_Bottom'))
            mutate(source, output, tree, '宽', lambda t: one(first(t), 'width').__setitem__(1, '0.6'))
            mutate(source, output, tree, '轨迹', lambda t: one(first(t), 'end').__setitem__(1, str(float(one(first(t), 'end')[1]) + 0.25)))
            mutate(source, output, tree, '缺失', lambda t: t.remove(first(t)))
            mutate(source, output, tree, '重复', lambda t: t.append(copy.deepcopy(first(t))))
            def extra(t):
                node = copy.deepcopy(first(t))
                one(node, 'tstamp')[1] = 'unowned-native-line'
                t.append(node)
            mutate(source, output, tree, '无源新增', extra)
            if len(children(tree, 'fp_line')) > 2:
                mutate(source, output, tree, '中间缺段', lambda t: t.remove(children(t, 'fp_line')[1]))
        source, output, tree = convert('shared', line_source(geometry_cases()['line'], shared=True))
        assert len(children(tree, 'fp_line')) == 2
        mutate(source, output, tree, '共享使用次数', lambda t: t.remove(children(t, 'fp_line')[-1]))
        source, output, tree = convert('keepin-only', line_source(geometry_cases()['rectangle'], keepin=True))
        mutate(source, output, tree, 'Keepin无源新增', extra)
        mutate(source, output, tree, 'Keepin线宽', lambda t: one(first(t), 'width').__setitem__(1, '0.1'))
        # 不含圆弧的复合线与Bezier也必须经过完整回读，不能由has_arc开关遗漏。
        for name, controls in (('quadratic', [(-1, 0), (0, 1), (1, 0)]),
                               ('cubic', [(-1, 0), (-.5, 1), (.5, -1), (1, 0)]),
                               ('polycurve', None)):
            if controls is None:
                geometry = ('<LineSegment2D><ID>l</ID><StartPoint><X>-1</X><Y>0</Y></StartPoint>'
                            '<EndPoint><X>1</X><Y>0</Y></EndPoint></LineSegment2D>'
                            '<Polycurve2D><ID>g</ID><Curve>l</Curve></Polycurve2D>')
            else:
                geometry = '<BezierCurve2D><ID>g</ID>' + ''.join(
                    f'<ControlPoint><X>{x}</X><Y>{y}</Y></ControlPoint>' for x, y in controls) + '</BezierCurve2D>'
            source, output = directory / (name + '.dsym'), directory / (name + '.gsym')
            source.write_text(root(geometry + '<SymbolShape><ID>sh</ID><Shape>g</Shape>'
                '<LineWidth>.1</LineWidth></SymbolShape><Symbol><ID>s</ID><Name>trace</Name>'
                '<SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart></Symbol>'), encoding='utf-8')
            process = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                     capture_output=True, text=True, encoding='utf-8')
            assert process.returncode == 0 and json.loads(process.stdout)['ok'], process.stdout
            verify(output, [source])
            tree = read_tree(output)
            def move_vertex(value):
                unit = children(children(value, 'symbol')[0], 'symbol')[0]
                graphic = next(n for n in unit if isinstance(n, list) and n[0] in ('polyline', 'bezier'))
                vertices = children(one(graphic, 'pts'), 'xy')
                vertices[len(vertices) // 2][1] = str(float(vertices[len(vertices) // 2][1]) + .25)
            mutate(source, output, tree, '非圆弧曲线顶点', move_vertex)
    return checks


if __name__ == '__main__':
    self_tests()
    checks = cli_tests(Path(sys.argv[1]).resolve()) if len(sys.argv) > 1 else 0
    print(json.dumps({'ok': True, 'pureSelfTests': True, 'cliMutationsRejected': checks}))
