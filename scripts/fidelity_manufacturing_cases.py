"""制造几何与区域分片的CLI正例和独立篡改回读。"""
import copy
import math
from verify_pad_fields import children, one
from verify_disa_semantics import read_tree
from verify_region_fields import POLYGON_FILL_LAYERS


def root(content):
    return '<root xmlns="http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage">' + content + '</root>'


def pad_source(kind="rectangle", drilling=False):
    center, local_angle = (0.4, -0.2), 0.35
    if kind == "rectangle":
        x = center[0] - math.cos(local_angle) - 0.5 * math.sin(local_angle)
        y = center[1] - math.sin(local_angle) + 0.5 * math.cos(local_angle)
        geometry = f'<Rectangle><ID>g</ID><Width>2</Width><Height>1</Height><Position><X>{x}</X><Y>{y}</Y></Position><Rotation>{local_angle}</Rotation></Rectangle>'
    elif kind == "oval":
        geometry = '<LineSegment2D><ID>line</ID><StartPoint><X>-0.6</X><Y>-1.2</Y></StartPoint><EndPoint><X>1.4</X><Y>0.8</Y></EndPoint></LineSegment2D><Stroke><ID>g</ID><Curve>line</Curve><Width>0.4</Width></Stroke>'
    else:
        geometry = '<Circle2D><ID>g</ID><CenterPoint><X>0.4</X><Y>-0.2</Y></CenterPoint><Radius>1</Radius></Circle2D>'
    drill = ''
    if drilling:
        geometry += '<Circle2D><ID>hole</ID><CenterPoint><X>0.1</X><Y>-0.3</Y></CenterPoint><Radius>0.25</Radius></Circle2D>'
        drill = '<Drill><HoleShape>hole</HoleShape><DrillArray><X>0.3</X><Y>0.1</Y></DrillArray><Plated>false</Plated><HoleTolerance><X>0.025</X><Y>0.03</Y></HoleTolerance><DrillFigure><DrillFigureType>Cross</DrillFigureType><Characters>H@1</Characters><Width>0.3</Width><Height>0.4</Height></DrillFigure></Drill>'
    layers = ''.join(f'<LayerPadShape><Layer>{layer}</Layer><RegularPad>shape</RegularPad></LayerPadShape>' for layer in ('TopLayer', 'TopSolderMaskLayer', 'TopPasteMaskLayer'))
    pads = ''.join(f'<Pad><ID>p{i}</ID><PadStack>stack</PadStack><PadNumber>1</PadNumber><Location><X>{3 + i}</X><Y>4</Y></Location><Rotation>0.6</Rotation></Pad>' for i in range(2))
    return root(geometry + '<PadShape><ID>shape</ID><Shape>g</Shape></PadShape><PadStack><ID>stack</ID><Name>native-stack</Name><PadStackType>BlindBuriedVia</PadStackType>' + drill + layers + '</PadStack>' + pads + '<Footprint><ID>fp</ID><Name>manufacturing</Name><Pad>p0</Pad><Pad>p1</Pad></Footprint>')


def region_source(kind="Fill", layer="TopLayer", hole=False, ellipse=False, donut=False, circle=False):
    if donut:
        geometry = '<Donut><ID>face</ID><CenterPoint><X>0.5</X><Y>-0.5</Y></CenterPoint><InnerRadius>0.5</InnerRadius><OuterRadius>1.5</OuterRadius></Donut>'
    else:
        if circle:
            geometry = '<Circle2D><ID>outer</ID><CenterPoint><X>0.5</X><Y>-0.5</Y></CenterPoint><Radius>2</Radius></Circle2D>'
        elif ellipse:
            geometry = '<Ellipse2D><ID>outer</ID><CenterPoint><X>1.2</X><Y>-0.3</Y></CenterPoint><RadiusX>2</RadiusX><RadiusY>1</RadiusY><AxisX><X>0.6</X><Y>0.8</Y></AxisX></Ellipse2D>'
        else:
            geometry = '<Rectangle><ID>outer</ID><Position><X>-2</X><Y>2</Y></Position><Width>4</Width><Height>4</Height></Rectangle>'
        if hole:
            geometry += '<Rectangle><ID>inner</ID><Position><X>-0.5</X><Y>0.5</Y></Position><Width>1</Width><Height>1</Height></Rectangle>'
        geometry += '<Polygon2D><ID>face</ID><Outline>outer</Outline>' + ('<Hole>inner</Hole>' if hole else '') + '</Polygon2D>'
    options = '<ProhibitedOption>Route</ProhibitedOption><ProhibitedOption>Pad</ProhibitedOption>' if kind in ('Keepout', 'Keepin') else ''
    return root(geometry + f'<FootprintRegion><ID>region</ID><Layer>{layer}</Layer><RegionType>{kind}</RegionType>' + options + '<Shape>face</Shape></FootprintRegion><Footprint><ID>fp</ID><Name>region-manufacturing</Name><Shapes>region</Shapes></Footprint>')


def run_manufacturing_cases(directory, convert, rejected_tree, cli):
    from fidelity_region_sweep_cases import run_region_sweep_cases
    run_region_sweep_cases()
    from fidelity_text_cases import run_mirror_cases
    run_mirror_cases(directory, convert, rejected_tree)
    from fidelity_chamfer_cases import run_chamfer_cases
    run_chamfer_cases(directory, convert, rejected_tree, cli)
    from fidelity_drill_cases import run_drill_cases
    run_drill_cases(directory, convert, rejected_tree, cli)
    from fidelity_image_cases import run_image_cases
    run_image_cases(directory, convert, rejected_tree, cli)
    def make(name, content):
        source = directory / (name + '.dfoo')
        source.write_text(content, encoding='utf-8')
        return source, convert(source, name + '.gftp', 'disa-xml-dfoo')
    for kind, drilling in (('rectangle', False), ('oval', False), ('circle', True)):
        source, output = make('manufacturing-' + kind, pad_source(kind, drilling))
        def changed_at(tree):
            one(children(tree, 'pad')[0], 'at')[1] = str(float(one(children(tree, 'pad')[0], 'at')[1]) + 0.02)
        rejected_tree(output, source, changed_at)
        def changed_angle(tree):
            one(children(tree, 'pad')[0], 'at')[3] = str(float(one(children(tree, 'pad')[0], 'at')[3]) + 10)
        if kind != 'circle':
            rejected_tree(output, source, changed_angle)
        def missing_pad(tree):
            tree.remove(children(tree, 'pad')[0])
        rejected_tree(output, source, missing_pad)
        def extra_stack(tree):
            tree.append(copy.deepcopy(children(tree, 'gpadstack')[0]))
        rejected_tree(output, source, extra_stack)
        def changed_size(tree):
            shape = one(one(children(tree, 'gpadstack')[0], 'design_layer'), 'regularpad')[1]
            field = 'diameter' if kind == 'circle' else 'width'
            one(shape, field)[1] = str(float(one(shape, field)[1]) + 100000)
        rejected_tree(output, source, changed_size)
        suffixes = ['/PadStackType'] + (['/Drill/HoleTolerance/X', '/Drill/Figure/Type', '/Drill/Figure/Characters', '/Drill/Figure/Width'] if drilling else [])
        for suffix in suffixes:
            def changed_property(tree, suffix=suffix):
                prop = next(p for p in children(tree, 'property') if p[1].endswith(suffix))
                prop[2] = '0' if suffix.endswith(('/X', '/Width')) else 'CHANGED'
            rejected_tree(output, source, changed_property)
        if drilling:
            def filled_hole(tree):
                stack = children(tree, 'gpadstack')[0]
                stack.remove(one(stack, 'drill'))
            rejected_tree(output, source, filled_hole)
            def changed_plating(tree):
                one(one(children(tree, 'gpadstack')[0], 'drill'), 'plating')[1] = '0'
            rejected_tree(output, source, changed_plating)
    cases = [('fill-top', dict()), ('fill-paste', dict(layer='TopPasteMaskLayer')),
             ('fill-assembly', dict(layer='TopAssemblyLayer')), ('fill-hole', dict(hole=True)),
             ('keepout-hole', dict(kind='Keepout', hole=True)), ('keepin-hole', dict(kind='Keepin', hole=True)),
             ('fill-ellipse', dict(ellipse=True)), ('fill-donut', dict(donut=True)),
             ('fill-silk-top', dict(layer='TopSilkscreenLayer', hole=True)),
             ('fill-silk-bottom', dict(layer='BottomSilkscreenLayer', hole=True)),
             ('fill-silk-top-circle', dict(layer='TopSilkscreenLayer', circle=True)),
             ('fill-silk-bottom-circle', dict(layer='BottomSilkscreenLayer', circle=True))]
    cases.extend((f'fill-{layer}-{shape}', dict(layer=layer, **options))
                 for layer in sorted(POLYGON_FILL_LAYERS)
                 for shape, options in (('hole', dict(hole=True)), ('circle', dict(circle=True))))
    for name, options in cases:
        polygon_fill = options.get('kind', 'Fill') == 'Fill' and options.get('layer') in POLYGON_FILL_LAYERS
        source, output = make(name, region_source(**options))
        for suffix in ('/RegionType', '/Layer'):
            def altered_metadata(tree, suffix=suffix):
                next(prop for prop in children(tree, 'property') if prop[1].endswith(suffix))[2] = 'CHANGED'
            rejected_tree(output, source, altered_metadata)
        def lost_geometry(tree):
            node = next(n for n in tree if isinstance(n, list) and n and n[0] in ('zone', 'keepout', 'fp_line', 'fp_poly'))
            tree.remove(node)
        rejected_tree(output, source, lost_geometry)
        if options.get('kind') == 'Keepin':
            continue
        if options.get('kind', 'Fill') == 'Fill':
            def wrong_layer(tree):
                if polygon_fill:
                    one(children(tree, 'fp_poly')[0], 'layer')[1] = 'CHANGED'
                else:
                    one(children(tree, 'zone')[0], 'subclass')[2] = '420'
            rejected_tree(output, source, wrong_layer)
            def wrong_description(tree):
                one(children(tree, 'zone')[0], 'subclass_des')[2] = 'WRONG_LAYER'
            if not polygon_fill:
                rejected_tree(output, source, wrong_description)
            def disabled_fill(tree):
                one(children(tree, 'fp_poly' if polygon_fill else 'zone')[0], 'fill')[1] = 'no'
            rejected_tree(output, source, disabled_fill)
            def wrong_target(tree):
                next(p for p in children(tree, 'property') if p[1].endswith('/FootprintRegion/region/Target'))[2] = '$'
            rejected_tree(output, source, wrong_target)
        def extra_region(tree):
            node = next(n for n in tree if isinstance(n, list) and n and n[0] in ('zone', 'keepout', 'fp_poly'))
            tree.append(copy.deepcopy(node))
        rejected_tree(output, source, extra_region)
        def wrong_boundary(tree):
            node = next(n for n in tree if isinstance(n, list) and n and n[0] in ('zone', 'keepout', 'fp_poly'))
            if node[0] == 'fp_poly':
                point = children(one(node, 'pts'), 'xy')[0]
                point[1] = str(float(point[1]) + 0.1)
                return
            boundary = one(node, 'boundary')
            if children(boundary, 'arc'):
                one(children(boundary, 'arc')[0], 'radius')[1] = '1.5'
                return
            line = children(boundary, 'line')[0]
            one(line, 'start')[1] = str(float(one(line, 'start')[1]) + 0.1)
        rejected_tree(output, source, wrong_boundary)
    print('独立制造回读通过倒角、微小中心差、锚点/共同局部角、oval、偏心圆孔及原始公差/符号property、zone与源层名Fill、面洞分片、Donut和椭圆篡改')
