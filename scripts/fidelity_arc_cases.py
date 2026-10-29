"""有向圆弧的CLI正例、共享归属及独立回读篡改回归。"""
import copy
import json
import math
import subprocess
from verify_pad_fields import children, one


def arc_source(footprint=False, start=0, end=math.pi / 2, ellipse=False, nested=False,
               metadata=False, shared=False, identical=False, radius=1, mixed=False):
    from fidelity_manufacturing_cases import root
    def geometry(identity, x):
        tag = 'EllipticArc2D' if ellipse else 'Arc2D'
        dimensions = (f'<RadiusX>{2 * radius}</RadiusX><RadiusY>{radius}</RadiusY><AxisX><X>1</X><Y>1</Y></AxisX>'
                      if ellipse else f'<Radius>{radius}</Radius>')
        return (f'<{tag}><ID>{identity}</ID><CenterPoint><X>{x}</X><Y>2</Y></CenterPoint>' +
                dimensions + f'<StartAngle>{start}</StartAngle><EndAngle>{end}</EndAngle></{tag}>')
    content = geometry('arc', 1) + geometry('other', 1 if identical else 5)
    reference = 'arc'
    if nested:
        content += '<Polycurve2D><ID>outer</ID><Curve>arc</Curve></Polycurve2D>'
        reference = 'outer'
    def shape(identity, ref):
        fields = '<Depth>1</Depth>' if metadata else ''
        if footprint:
            return (f'<FootprintLine><ID>{identity}</ID><Layer>DocumentLayer</Layer><LineWidth>0.1</LineWidth>' +
                    fields + f'<Shape>{ref}</Shape></FootprintLine>')
        return f'<SymbolShape><ID>{identity}</ID><Shape>{ref}</Shape><LineWidth>0.1</LineWidth>{fields}</SymbolShape>'
    content += shape('sh', reference)
    if shared:
        content += shape('sh2', 'other')
    if footprint:
        refs = '<Shapes>sh</Shapes>' + ('<Shapes>sh2</Shapes><Shapes>sh</Shapes>' if shared else '')
        if mixed:
            content += ('<LineSegment2D><ID>plain</ID><StartPoint><X>5</X><Y>0</Y></StartPoint>'
                        '<EndPoint><X>6</X><Y>0</Y></EndPoint></LineSegment2D>' + shape('plain-shape', 'plain') +
                        '<Rectangle><ID>outline</ID><Position><X>5</X><Y>5</Y></Position><Width>2</Width><Height>1</Height></Rectangle>'
                        '<Polygon2D><ID>face</ID><Outline>outline</Outline></Polygon2D>'
                        '<FootprintRegion><ID>region</ID><Layer>DocumentLayer</Layer><RegionType>Keepin</RegionType>'
                        '<ProhibitedOption>Route</ProhibitedOption><Shape>face</Shape></FootprintRegion>')
            refs += '<Shapes>plain-shape</Shapes><Shapes>region</Shapes>'
        content += '<Footprint><ID>fp</ID><Name>arc-readback</Name>' + refs + '</Footprint>'
    else:
        parts = '<SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart>'
        if shared:
            parts += '<SubPart><Name>2</Name><Shapes>sh2</Shapes><Shapes>sh</Shapes></SubPart>'
        content += '<Symbol><ID>s</ID><Name>arc-readback</Name>' + parts + '</Symbol>'
    return root(content)


def _source_noop_cases():
    from xml.etree import ElementTree as ET
    from verify_region_geometry import source_outline
    from verify_semantic_properties import _binding_count
    def line(identity, start, end):
        return ET.fromstring(f'<LineSegment2D><ID>{identity}</ID><StartPoint><X>{start[0]}</X><Y>{start[1]}</Y>'
                             f'</StartPoint><EndPoint><X>{end[0]}</X><Y>{end[1]}</Y></EndPoint></LineSegment2D>')
    def chain(identity, references):
        return ET.fromstring(f'<Polycurve2D><ID>{identity}</ID>' +
                             ''.join(f'<Curve>{ref}</Curve>' for ref in references) + '</Polycurve2D>')
    objects = {'first': line('first', (0, 0), (0, 0)), 'edge': line('edge', (0, 0), (1, 0)),
               'last': line('last', (1, 0), (1, 0))}
    objects['inner'] = chain('inner', ('first', 'edge', 'last', 'last'))
    objects['outer'] = chain('outer', ('inner', 'last'))
    assert source_outline('outer', objects) == [(0, 0), (1, 0)]
    owner = ET.fromstring('<Footprint><Shapes>shape</Shapes></Footprint>')
    shape = ET.fromstring('<FootprintLine><ID>shape</ID><Shape>outer</Shape></FootprintLine>')
    assert _binding_count(owner, shape, objects) == 1
    objects['last'] = line('last', (1 + 1e-10, 0), (1 + 1e-10, 0))
    try:
        source_outline('outer', objects)
    except ValueError:
        pass
    else:
        raise AssertionError('精确Line后的源点位移不能按1e-9连续性容差吞掉')
    objects['outer'] = chain('outer', ('first', 'first'))
    try:
        _binding_count(owner, shape, objects)
    except ValueError:
        pass
    else:
        raise AssertionError('全零长Line图形不能绑定为可发布的线')
    objects['arc'] = ET.fromstring('<Arc2D><ID>arc</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>'
        f'<Radius>1</Radius><StartAngle>{math.pi / 2}</StartAngle><EndAngle>{math.pi}</EndAngle></Arc2D>')
    objects['last'] = line('last', (-1, 0), (-1, 0))
    objects['outer'] = chain('outer', ('arc', 'last', 'last'))
    anchored, raw = source_outline('outer', objects), source_outline('arc', objects)
    assert anchored[:-1] == raw[:-1] and anchored[-1] == (-1, 0), '尾零长Line须保留精确源锚点'
    objects['edge'] = line('edge', (-1, 0), (0, 1))
    objects['outer'] = chain('outer', ('arc', 'edge'))
    ordinary = source_outline('outer', objects)
    assert ordinary[0] != ordinary[-1]
    ring = source_outline('outer', objects, explicit_closed=True)
    assert ring[0] == ring[-1] == (0, 1)
    objects['outer'] = chain('outer', ('edge', 'last'))
    objects['edge'] = line('edge', (0, 0), (0, 1e-10))
    objects['last'] = line('last', (0, 1e-10), (0, 1e-10))
    try:
        source_outline('outer', objects, explicit_closed=True)
    except ValueError:
        pass
    else:
        raise AssertionError('真实非零短边被六位网格吞掉时必须拒绝，不能由面语义消除')


def run_arc_cases(directory, convert, rejected_tree, cli):
    _source_noop_cases()
    def make(name, footprint=False, **options):
        source = directory / (name + ('.dfoo' if footprint else '.dsym'))
        source.write_text(arc_source(footprint, **options), encoding='utf-8')
        return source, convert(source, name + ('.gftp' if footprint else '.gsym'),
                               'disa-xml-dfoo' if footprint else 'disa-xml-dsym')
    def graphics(tree):
        return [node for unit in children(children(tree, 'symbol')[0], 'symbol')
                for node in unit if isinstance(node, list) and node and node[0] in ('arc', 'circle', 'polyline')]
    cases = [('standard', {}), ('clockwise', {'start': 1.5 * math.pi, 'end': math.pi}),
             ('shifted', {'start': 6 * math.tau + 0.2, 'end': 6 * math.tau + 1.7}),
             ('positive-full', {'end': math.tau}), ('negative-full', {'end': -math.tau}),
             ('elliptic-clockwise', {'start': 1.7, 'end': -0.3, 'ellipse': True}),
             ('nested-clockwise', {'end': -math.pi / 2, 'nested': True})]
    for name, options in cases:
        for footprint in (False, True):
            make('arc-' + name + str(footprint), footprint, **options)
    make('arc-high-segment-readback', True, radius=20, end=-math.tau + 0.002)
    source, output = make('arc-native-full-combined-error', end=math.tau)
    def combined_circle_error(tree):
        circle = graphics(tree)[0]
        center, radius = one(circle, 'center'), one(circle, 'radius')
        center[1] = str(float(center[1]) + 0.0006)
        radius[1] = str(float(radius[1]) + 0.0006)
    rejected_tree(output, source, combined_circle_error)
    source, output = make('arc-native-clockwise', start=1.5 * math.pi, end=math.pi)
    def complement(tree):
        one(graphics(tree)[0], 'mid')[1:] = ['1.7071', '2.7071']
    rejected_tree(output, source, complement)
    def reverse_arc(tree):
        arc = graphics(tree)[0]
        a, b = one(arc, 'start'), one(arc, 'end')
        a[1:], b[1:] = b[1:], a[1:]
    rejected_tree(output, source, reverse_arc)
    def shifted_midpoint(tree):
        middle = one(graphics(tree)[0], 'mid')
        middle[1] = str(float(middle[1]) + 0.02)
    rejected_tree(output, source, shifted_midpoint)
    source, output = make('arc-native-ellipse', start=1.7, end=-0.3, ellipse=True)
    def reverse_points(tree):
        points = one(graphics(tree)[0], 'pts')
        points[1:] = reversed(points[1:])
    rejected_tree(output, source, reverse_points)
    def missing_point(tree):
        points = one(graphics(tree)[0], 'pts')
        del points[len(points) // 2]
    rejected_tree(output, source, missing_point)
    source, output = make('arc-footprint-clockwise', True, start=1.5 * math.pi, end=math.pi)
    def missing_segment(tree):
        tree.remove(children(tree, 'fp_line')[len(children(tree, 'fp_line')) // 2])
    rejected_tree(output, source, missing_segment)
    def duplicate_segment(tree):
        tree.append(copy.deepcopy(children(tree, 'fp_line')[1]))
    rejected_tree(output, source, duplicate_segment)
    def reverse_segment(tree):
        line = children(tree, 'fp_line')[1]
        a, b = one(line, 'start'), one(line, 'end')
        a[1:], b[1:] = b[1:], a[1:]
    rejected_tree(output, source, reverse_segment)
    def unknown_line(tree):
        line = copy.deepcopy(children(tree, 'fp_line')[0])
        one(line, 'tstamp')[1] = '00000000-0000-0000-0000-000000000001'
        one(line, 'end')[1] = str(float(one(line, 'end')[1]) + 10)
        tree.append(line)
    rejected_tree(output, source, unknown_line)
    source, output = make('arc-mixed-keepin', True, mixed=True)
    rejected_tree(output, source, unknown_line)
    for ellipse in (False, True):
        for full in (False, True):
            source, output = make('arc-tiny-direction' + str(ellipse) + str(full), True,
                                  radius=0.0001, ellipse=ellipse, end=math.tau if full else math.pi / 2)
            def reversed_trace(tree):
                lines = children(tree, 'fp_line')
                points = [one(lines[0], 'start')[1:]] + [one(line, 'end')[1:] for line in lines]
                points.reverse()
                for index, line in enumerate(lines):
                    one(line, 'start')[1:] = points[index]
                    one(line, 'end')[1:] = points[index + 1]
            rejected_tree(output, source, reversed_trace)
            if not ellipse and not full:
                def tiny_complement(tree):
                    lines = children(tree, 'fp_line')
                    one(lines[0], 'end')[1:] = ['0.9999', '-1.9999']
                    one(lines[1], 'start')[1:] = ['0.9999', '-1.9999']
                rejected_tree(output, source, tiny_complement)
    for metadata in (False, True):
        for identical in (False, True):
            source, output = make('arc-shared-symbol' + str(metadata) + str(identical),
                                  shared=True, metadata=metadata, identical=identical, end=-math.pi / 2)
            def missing_shared(tree):
                unit = children(children(tree, 'symbol')[0], 'symbol')[1]
                unit.remove(children(unit, 'arc')[0])
            rejected_tree(output, source, missing_shared)
            if not identical:
                def swapped_parts(tree):
                    a, b = graphics(tree)[:2]
                    a[:], b[:] = copy.deepcopy(b), copy.deepcopy(a)
                rejected_tree(output, source, swapped_parts)
            if metadata:
                def shared_target(tree):
                    properties = children(children(tree, 'symbol')[0], 'property')
                    a = next(p for p in properties if p[1].endswith('/SymbolShape/sh/Target'))
                    b = next(p for p in properties if p[1].endswith('/SymbolShape/sh2/Target'))
                    b[2] = a[2]
                rejected_tree(output, source, shared_target)
            source, output = make('arc-shared-footprint' + str(metadata) + str(identical), True,
                                  shared=True, metadata=metadata, identical=identical, end=-math.pi / 2)
            rejected_tree(output, source, duplicate_segment)
            def wrong_stamp(tree):
                lines = children(tree, 'fp_line')
                one(lines[-1], 'tstamp')[1] = one(lines[0], 'tstamp')[1]
            rejected_tree(output, source, wrong_stamp)
    for start, end in ((0, 0), (0, 7), ('NaN', 1)):
        source = directory / ('arc-invalid-' + str(start) + '-' + str(end) + '.dsym')
        source.write_text(arc_source(start=start, end=end), encoding='utf-8')
        target = source.with_suffix('.gsym')
        result = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(target)],
                                capture_output=True, text=True, encoding='utf-8')
        document = json.loads(result.stdout)
        assert result.returncode == 1 and not document['ok'] and not target.exists(), document
