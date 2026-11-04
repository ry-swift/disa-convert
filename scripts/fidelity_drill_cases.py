"""圆孔、长圆槽孔与矩形孔的独立轮廓回读及篡改回归。"""
import json
import math
import subprocess
from verify_pad_fields import children, one, rotate, compare_shapes, target_pad_at
from verify_disa_semantics import read_tree


def drill_source(kind, size, angle=0.35, plated=True, copper_angle=0.35, circular_copper=False):
    from fidelity_manufacturing_cases import root
    from fidelity_chamfer_cases import corner_fields
    def rectangle(identifier, dimensions, center, rotation, fields=""):
        width, height = dimensions
        shift = rotate((width / 2, -height / 2), rotation)
        x, y = center[0] - shift[0], center[1] - shift[1]
        return f'<Rectangle><ID>{identifier}</ID><Width>{width}</Width><Height>{height}</Height><Position><X>{x}</X><Y>{y}</Y></Position><Rotation>{rotation}</Rotation>{fields}</Rectangle>'
    geometry = rectangle('copper', (5, 4), (0.4, -0.2), copper_angle)
    if circular_copper:
        geometry = '<Circle2D><ID>copper</ID><CenterPoint><X>-0.1</X><Y>-0.15</Y></CenterPoint><Radius>3</Radius></Circle2D>'
    if kind == 'circle':
        geometry += f'<Circle2D><ID>hole</ID><CenterPoint><X>-0.3</X><Y>0.1</Y></CenterPoint><Radius>{size[0] / 2}</Radius></Circle2D>'
    else:
        fields = corner_fields(str(min(size) / 2), str(min(size) / 2), ('Elliptic',) * 4) if kind == 'oval' else ''
        geometry += rectangle('hole', size, (-0.3, 0.1), angle, fields)
    drill = f'<Drill><HoleShape>hole</HoleShape><DrillArray><X>0.2</X><Y>-0.25</Y></DrillArray><Plated>{str(plated).lower()}</Plated><DrillFigure><DrillFigureType>Cross</DrillFigureType><Characters>20</Characters><Width>1.143</Width><Height>1.143</Height></DrillFigure></Drill>'
    layers = ''.join(f'<LayerPadShape><Layer>{layer}</Layer><RegularPad>shape</RegularPad></LayerPadShape>'
                     for layer in ('TopLayer', 'InnerLayer', 'BottomLayer', 'TopSolderMaskLayer'))
    pads = ''.join(f'<Pad><ID>p{i}</ID><PadStack>stack</PadStack><PadNumber>{i}</PadNumber><Location><X>{3 + i}</X><Y>4</Y></Location><Rotation>{rotation}</Rotation></Pad>'
                   for i, rotation in enumerate((0.6, -0.4)))
    return root(geometry + '<PadShape><ID>shape</ID><Shape>copper</Shape></PadShape><PadStack><ID>stack</ID><Name>drill-stack</Name><PadStackType>ThroughPad</PadStackType>' + layers + drill + '</PadStack>' + pads + '<Footprint><ID>fp</ID><Name>drill-geometry</Name><Pad>p0</Pad><Pad>p1</Pad></Footprint>')


def run_drill_cases(directory, convert, rejected_tree, cli):
    cases = [('circle', 'circle', (0.508, 0.508), 0.35, True),
             ('rectangle', 'rectangle', (0.4, 0.6), 0.35, False),
             ('rectangle-quarter', 'rectangle', (0.4, 0.6), 0.35 + math.pi / 2, True),
             ('rectangle-negative', 'rectangle', (0.4, 0.6), 0.35 - math.pi / 2, False),
             ('rectangle-three-quarter', 'rectangle', (0.4, 0.6), 0.35 + 3 * math.pi / 2, True),
             ('rectangle-unaligned', 'rectangle', (0.4, 0.6), 0.45, True),
             ('oval-horizontal', 'oval', (2.4384, 0.762), 0.35, True),
             ('oval-vertical', 'oval', (0.762, 2.9464), 0.35, False),
             ('oval-quarter', 'oval', (0.6604, 2.4384), 0.35 + math.pi / 2, True),
             ('oval-circle', 'oval', (0.4, 0.4), 0.35 + math.pi / 2, True)]
    for name, kind, size, angle, plated in cases:
        source = directory / ('drill-' + name + '.dfoo')
        source.write_text(drill_source(kind, size, angle, plated), encoding='utf-8')
        output = convert(source, 'drill-' + name + '.gftp', 'disa-xml-dfoo')
        stack = children(read_tree(output), 'gpadstack')[0]
        expected_type = 0 if kind == 'circle' or size[0] == size[1] and kind == 'oval' else {'oval': 1, 'rectangle': 3}[kind]
        assert int(one(one(stack, 'drill'), 'type')[1]) == expected_type, '孔形必须进入真实原生drill.type'
        assert one(stack, 'type')[1] == ('through-pin' if expected_type == 0 else 'slot')
        if name == 'rectangle-unaligned':
            for index, (pad, rotation) in enumerate(zip(children(read_tree(output), 'pad'), (.6, -.4))):
                at = one(pad, 'at')
                shift = rotate((-.1, -.15), rotation)
                assert math.dist(tuple(map(float, at[1:3])), (3 + index + shift[0], -4 - shift[1])) < .000001
                assert abs(float(at[3]) - (rotation + angle) * 180 / math.pi) < .000051
                for layer in children(stack, 'design_layer'):
                    copper = one(layer, 'regularpad')[1]
                    assert copper[0] == 'custom'
                    compare_shapes(copper, ('rectangle', (5, 4), (.4, -.2), .35),
                                   target_pad_at(pad), (3 + index, 4, rotation))
        def wrong_type(tree):
            one(one(children(tree, 'gpadstack')[0], 'drill'), 'type')[1] = str(3 if expected_type != 3 else 1)
        rejected_tree(output, source, wrong_type)
        def wrong_stack_type(tree):
            one(children(tree, 'gpadstack')[0], 'type')[1] = 'slot' if expected_type == 0 else 'through-pin'
        rejected_tree(output, source, wrong_stack_type)
        def wrong_size(tree):
            one(one(children(tree, 'gpadstack')[0], 'drill'), 'size')[1] = str(size[0] * 1000000 + 100000)
        rejected_tree(output, source, wrong_size)
        def figure_as_size(tree):
            one(one(children(tree, 'gpadstack')[0], 'drill'), 'size')[1:] = ['1143000', '1143000']
        rejected_tree(output, source, figure_as_size)
        def shifted_hole(tree):
            one(children(tree, 'pad')[0], 'at')[1] = str(float(one(children(tree, 'pad')[0], 'at')[1]) + 0.02)
        rejected_tree(output, source, shifted_hole)
        def wrong_plating(tree):
            one(one(children(tree, 'gpadstack')[0], 'drill'), 'plating')[1] = '1' if plated else '0'
        rejected_tree(output, source, wrong_plating)
        if expected_type:
            def swapped_axes(tree):
                dimensions = one(one(children(tree, 'gpadstack')[0], 'drill'), 'size')
                dimensions[1], dimensions[2] = dimensions[2], dimensions[1]
            rejected_tree(output, source, swapped_axes)
            def wrong_angle(tree):
                one(children(tree, 'pad')[0], 'at')[3] = str(float(one(children(tree, 'pad')[0], 'at')[3]) + 10)
            rejected_tree(output, source, wrong_angle)
    for kind, size in (('rectangle', (0.4, 0.6)), ('oval', (2.4384, 0.762))):
        source = directory / ('drill-circular-copper-' + kind + '.dfoo')
        source.write_text(drill_source(kind, size, circular_copper=True), encoding='utf-8')
        output = convert(source, 'drill-circular-copper-' + kind + '.gftp', 'disa-xml-dfoo')
        def isolated_hole_angle(tree):
            pad = children(tree, 'pad')[0]
            one(pad, 'at')[3] = str(float(one(pad, 'at')[3]) + 10)
            # 同心圆铜不受角度改变影响，拒绝必须来自非圆孔方向。
            for layer in children(children(tree, 'gpadstack')[0], 'design_layer'):
                compare_shapes(one(layer, 'regularpad')[1], ('circle', (6, 6), (-0.1, -0.15), 0),
                               target_pad_at(pad), (3, 4, 0.6))
        rejected_tree(output, source, isolated_hole_angle)
    from fidelity_chamfer_cases import corner_fields
    for name, content in (
        ('partial-round', drill_source('rectangle', (0.4, 0.6)).replace('</Rectangle><PadShape>', corner_fields('0.1', '0.1', ('Elliptic',) * 4) + '</Rectangle><PadShape>')),
        ('cut-corners', drill_source('rectangle', (0.4, 0.6)).replace('</Rectangle><PadShape>', corner_fields('0.1', '0.1') + '</Rectangle><PadShape>'))):
        source = directory / ('drill-rejected-' + name + '.dfoo')
        target = directory / ('drill-rejected-' + name + '.gftp')
        source.write_text(content, encoding='utf-8')
        result = subprocess.run([str(cli), 'convert', '--input', str(source), '--input-format', 'disa-xml-dfoo',
                                 '--output', str(target)], capture_output=True, text=True, encoding='utf-8')
        document = json.loads(result.stdout)
        assert result.returncode == 1 and not document['ok'] and not target.exists(), document
        assert any(d['code'] in ('TARGET_SEMANTICS_UNCONFIRMED', 'UNSUPPORTED_GFTP_PADSTACK') for d in document['diagnostics']), document
    print('独立钻孔回读通过圆孔、横纵长圆槽孔、矩形孔、共同角/90度换轴、偏心和金属化篡改')
