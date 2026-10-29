"""矢量图片静态子集的成组Target、洞和变换篡改回归。"""
import copy
import json
import subprocess

from verify_pad_fields import children, one
from verify_disa_semantics import read_tree


def image_source(layer="TopSilkscreenLayer", holes=True, depth=True):
    from fidelity_manufacturing_cases import root
    geometry = '<Rectangle><ID>board</ID><Position><X>1</X><Y>4</Y></Position><Width>4</Width><Height>3</Height></Rectangle>'
    geometry += '<Rectangle><ID>outer</ID><Position><X>1</X><Y>4</Y></Position><Width>4</Width><Height>3</Height></Rectangle>'
    geometry += '<Rectangle><ID>hole1</ID><Position><X>1.5</X><Y>3.5</Y></Position><Width>0.5</Width><Height>0.5</Height></Rectangle>'
    geometry += '<Rectangle><ID>hole2</ID><Position><X>3</X><Y>2</Y></Position><Width>0.4</Width><Height>0.4</Height></Rectangle>'
    geometry += '<Polygon2D><ID>face</ID><Outline>outer</Outline>' + ('<Hole>hole1</Hole><Hole>hole2</Hole>' if holes else '') + '</Polygon2D>'
    image = f'<FootprintImage><ID>img/~1</ID><Layer>{layer}</Layer><Board>board</Board><Source>face</Source><Mirror>false</Mirror><KeepRatio>false</KeepRatio>'
    image += ('<Depth>7.25</Depth>' if depth else '') + '</FootprintImage>'
    return root(geometry + image + '<Footprint><ID>fp</ID><Name>vector-image</Name><Shapes>img/~1</Shapes></Footprint>')


def _targets(tree):
    from verify_region_fields import region_targets
    from xml.etree import ElementTree as ET
    image = ET.fromstring('<FootprintImage><ID>img/~1</ID></FootprintImage>')
    return region_targets(tree, image)


def run_image_cases(directory, convert, rejected_tree, cli):
    for layer, holes, depth in (('TopSilkscreenLayer', True, True), ('DocumentLayer', False, False)):
        source = directory / ('image-' + layer + '.dfoo')
        source.write_text(image_source(layer, holes, depth), encoding='utf-8')
        output = convert(source, 'image-' + layer + '.gftp', 'disa-xml-dfoo')
        assert _targets(read_tree(output)), '无Depth图片同样必须绑定原生填充面'
        def missing_piece(tree):
            tree.remove(_targets(tree)[0])
        rejected_tree(output, source, missing_piece)
        def extra_piece(tree):
            tree.append(copy.deepcopy(_targets(tree)[0]))
        rejected_tree(output, source, extra_piece)
        def disabled_fill(tree):
            one(_targets(tree)[0], 'fill')[1] = 'no'
        rejected_tree(output, source, disabled_fill)
        def wrong_layer(tree):
            target = _targets(tree)[0]
            one(target, 'layer' if target[0] == 'fp_poly' else 'subclass')[1] = 'WRONG' if target[0] == 'fp_poly' else '999'
        rejected_tree(output, source, wrong_layer)
        def moved_image(tree):
            for target in _targets(tree):
                points = children(one(target, 'pts'), 'xy') if target[0] == 'fp_poly' else [one(line, field) for line in children(one(target, 'boundary'), 'line') for field in ('start', 'end')]
                for p in points:
                    p[1] = str(float(p[1]) + 0.02)
        rejected_tree(output, source, moved_image)
        def changed_control(tree):
            next(p for p in children(tree, 'property') if p[1].endswith('/FootprintImage/img~1~01/Mirror'))[2] = 'true'
        rejected_tree(output, source, changed_control)
        if depth:
            def changed_depth(tree):
                next(p for p in children(tree, 'property') if p[1].endswith('/Depth'))[2] = '0'
            rejected_tree(output, source, changed_depth)
        if holes:
            def filled_hole(tree):
                piece = copy.deepcopy(_targets(tree)[0])
                points = ((1.5, -3.5), (2, -3.5), (2, -3), (1.5, -3), (1.5, -3.5))
                boundary = one(piece, 'boundary')
                boundary[:] = ['boundary', ['shape', 'Polygon'], *[
                    ['line', ['start', *a], ['end', *b]] for a, b in zip(points, points[1:])]]
                prop = next(p for p in children(tree, 'property') if p[1].endswith('/FootprintImage/img~1~01/Target'))
                prop[2] += ' $/' + str(len(tree))
                tree.append(piece)
            rejected_tree(output, source, filled_hole)
    base = image_source()
    unsupported = {
        'mirror': base.replace('<Mirror>false</Mirror>', '<Mirror>true</Mirror>'),
        'ratio': base.replace('<KeepRatio>false</KeepRatio>', '<KeepRatio>true</KeepRatio>'),
        'frame': base.replace('<Width>4</Width>', '<Width>4.2</Width>', 1),
        'many-source': base.replace('<Source>face</Source>', '<Source>face</Source><Source>face</Source>'),
        'no-source': base.replace('<Source>face</Source>', ''),
        'frame-rotation': base.replace('<ID>board</ID>', '<ID>board</ID><Rotation>0.25</Rotation>'),
    }
    for name, content in unsupported.items():
        source = directory / ('image-rejected-' + name + '.dfoo')
        target = directory / ('image-rejected-' + name + '.gftp')
        source.write_text(content, encoding='utf-8')
        run = subprocess.run([str(cli), 'convert', '--input', str(source), '--format', 'auto', '--output', str(target)], capture_output=True, text=True)
        result = json.loads(run.stdout)
        assert run.returncode == 1 and not result['ok'] and not target.exists(), result
    circle = image_source(holes=False).replace('<Width>4</Width>', '<Width>3</Width>', 1)
    circle = circle.replace('<Rectangle><ID>outer</ID><Position><X>1</X><Y>4</Y></Position><Width>4</Width><Height>3</Height></Rectangle>',
                            '<Circle2D><ID>outer</ID><CenterPoint><X>2.5</X><Y>2.5</Y></CenterPoint><Radius>1.5</Radius></Circle2D>')
    source = directory / 'image-circle.dfoo'
    source.write_text(circle, encoding='utf-8')
    output = convert(source, 'image-circle.gftp', 'disa-xml-dfoo')
    def changed_radius(tree):
        one(one(one(_targets(tree)[0], 'boundary'), 'arc'), 'radius')[1] = '1.2'
    rejected_tree(output, source, changed_radius)
    print('独立图片回读通过静态全局轮廓、带洞分片、无Depth绑定及删片/补洞/层/位置/控制字段篡改')
