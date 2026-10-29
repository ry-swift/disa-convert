"""倒角与微小层中心差的临时源、原生轮廓及篡改回归。"""
import json
import copy
import subprocess
from verify_pad_fields import children, one


def corner_fields(x="0.2", y="0.2", kinds=("LineSgement",) * 4):
    fields = f"<ChamferX>{x}</ChamferX><ChamferY>{y}</ChamferY>"
    return fields + "".join(f"<{field}>{kind}</{field}>" for field, kind in zip(
        ("ChamferUL", "ChamferUR", "ChamferLR", "ChamferLL"), kinds) if kind)


def graphic_source(footprint, fields):
    from fidelity_manufacturing_cases import root
    geometry = '<Rectangle><ID>g</ID><Position><X>1</X><Y>2</Y></Position><Width>2</Width><Height>1</Height><Rotation>0.4</Rotation>' + fields + '</Rectangle>'
    if footprint:
        content = '<FootprintLine><ID>sh</ID><Layer>TopSilkscreenLayer</Layer><LineWidth>0.1</LineWidth><Depth>1</Depth><Shape>g</Shape></FootprintLine><Footprint><ID>fp</ID><Name>chamfer-graphic</Name><Shapes>sh</Shapes></Footprint>'
    else:
        content = '<SymbolShape><ID>sh</ID><Shape>g</Shape><LineWidth>0.1</LineWidth><Depth>1</Depth></SymbolShape><Symbol><ID>s</ID><Name>chamfer-graphic</Name><SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart></Symbol>'
    return root(geometry + content)


def run_chamfer_cases(directory, convert, rejected_tree, cli):
    from fidelity_manufacturing_cases import pad_source, region_source
    def make(name, content, footprint=True):
        source = directory / (name + ('.dfoo' if footprint else '.dsym'))
        source.write_text(content, encoding='utf-8')
        return source, convert(source, name + ('.gftp' if footprint else '.gsym'),
                               'disa-xml-dfoo' if footprint else 'disa-xml-dsym')
    def geometry(tree):
        return one(one(children(tree, 'gpadstack')[0], 'design_layer'), 'regularpad')[1]
    cases = [('inactive-corners', corner_fields(kinds=('',) * 4), 'rectangle'),
             ('zero-axis-corners', corner_fields(x='0'), 'rectangle'),
             ('line-corners', corner_fields(), 'chamferedrect'),
             ('oval-corners', corner_fields('0.5', '0.5', ('Elliptic',) * 4), 'oval')]
    for name, fields, expected in cases:
        source, output = make(name, pad_source().replace('</Rectangle>', fields + '</Rectangle>', 1))
        from verify_disa_semantics import read_tree
        assert geometry(read_tree(output))[0] == expected, '倒角必须进入实际原生制造形状'
        if expected != 'chamferedrect':
            continue
        def changed_radius(tree):
            one(geometry(tree), 'radius')[1] = '250000'
        rejected_tree(output, source, changed_radius)
        def missing_corner(tree):
            shape = geometry(tree)
            shape.remove(one(shape, 'tl'))
        rejected_tree(output, source, missing_corner)
        def wrong_corner(tree):
            one(geometry(tree), 'br')[1] = 'false'
        rejected_tree(output, source, wrong_corner)
        def duplicated_corner(tree):
            geometry(tree).append(['tl', 'true'])
        rejected_tree(output, source, duplicated_corner)
        def shifted_shape(tree):
            geometry(tree).append(['offsetY', '20000'])
        rejected_tree(output, source, shifted_shape)
        def wrong_target(tree):
            next(prop for prop in children(tree, 'property') if prop[1].endswith('/PadStack/stack/Target'))[2] = '$'
        rejected_tree(output, source, wrong_target)
    content = pad_source().replace('<Layer>TopSolderMaskLayer</Layer><RegularPad>shape</RegularPad>',
        '<Layer>TopSolderMaskLayer</Layer><RegularPad>shifted</RegularPad>')
    content = content.replace('</root>', '<Circle2D><ID>micro</ID><CenterPoint><X>0.4003</X><Y>-0.2</Y></CenterPoint><Radius>1</Radius></Circle2D><PadShape><ID>shifted</ID><Shape>micro</Shape></PadShape></root>')
    source, output = make('micro-mask-center', content)
    def wrong_micro_center(tree):
        one(children(tree, 'pad')[0], 'at')[1] = str(float(one(children(tree, 'pad')[0], 'at')[1]) + 0.02)
    rejected_tree(output, source, wrong_micro_center)
    for name, fields in (('line', corner_fields()), ('mixed', corner_fields('0.2', '0.15', ('Elliptic', 'LineSgement', '', 'Elliptic')))):
        for footprint in (False, True):
            for metadata in (False, True):
                content = graphic_source(footprint, fields)
                if not metadata:
                    content = content.replace('<Depth>1</Depth>', '')
                source, output = make('graphic-' + name + str(footprint) + str(metadata), content, footprint)
                def changed_outline(tree, footprint=footprint):
                    if footprint:
                        point = one(children(tree, 'fp_line')[0], 'end')
                    else:
                        target = next(p for unit in children(children(tree, 'symbol')[0], 'symbol') for p in children(unit, 'polyline'))
                        point = children(one(target, 'pts'), 'xy')[0]
                    point[1] = str(float(point[1]) + 0.05)
                rejected_tree(output, source, changed_outline)
    content = graphic_source(False, corner_fields()).replace('<Depth>1</Depth>', '')
    content = content.replace('</root>', '<Rectangle><ID>g2</ID><Position><X>4</X><Y>2</Y></Position><Width>2</Width><Height>1</Height><Rotation>0.4</Rotation>' + corner_fields() + '</Rectangle><SymbolShape><ID>sh2</ID><Shape>g2</Shape><LineWidth>0.1</LineWidth></SymbolShape></root>')
    content = content.replace('</SubPart>', '</SubPart><SubPart><Name>2</Name><Shapes>sh2</Shapes><Shapes>sh</Shapes></SubPart>', 1)
    source, output = make('graphic-shared-parts', content, False)
    def wrong_part(tree):
        units = children(children(tree, 'symbol')[0], 'symbol')
        first, second = children(units[0], 'polyline')[0], children(units[1], 'polyline')[0]
        first[:], second[:] = copy.deepcopy(second), copy.deepcopy(first)
    rejected_tree(output, source, wrong_part)
    def missing_symbol_graphic(tree):
        unit = children(children(tree, 'symbol')[0], 'symbol')[1]
        unit.remove(children(unit, 'polyline')[0])
    rejected_tree(output, source, missing_symbol_graphic)
    content = graphic_source(True, corner_fields()).replace('<Depth>1</Depth>', '')
    content = content.replace('</root>', '<FootprintLine><ID>sh2</ID><Layer>TopSilkscreenLayer</Layer><LineWidth>0.1</LineWidth><Shape>g</Shape></FootprintLine></root>')
    content = content.replace('<Shapes>sh</Shapes>', '<Shapes>sh</Shapes><Shapes>sh2</Shapes><Shapes>sh</Shapes>')
    source, output = make('graphic-shared-lines', content)
    def duplicated_outline(tree):
        tree.extend(copy.deepcopy(children(tree, 'fp_line')[:8]))
    rejected_tree(output, source, duplicated_outline)
    def missing_outline(tree):
        for node in children(tree, 'fp_line')[:8]:
            tree.remove(node)
    rejected_tree(output, source, missing_outline)
    for kind in ('LineSgement', 'Elliptic'):
        content = region_source(layer='TopSilkscreenLayer', hole=True)
        content = content.replace('</Rectangle>', corner_fields('0.3', '0.2', (kind,) * 4) + '</Rectangle>', 1)
        source, output = make('region-corners-' + kind, content)
        def missing_fragment(tree):
            tree.remove(children(tree, 'zone')[0])
        rejected_tree(output, source, missing_fragment)
    source = directory / 'non-equivalent-round-corners.dfoo'
    source.write_text(pad_source().replace('</Rectangle>', corner_fields('0.48', '0.48', ('Elliptic',) * 4) + '</Rectangle>', 1), encoding='utf-8')
    target = directory / 'non-equivalent-round-corners.gftp'
    result = subprocess.run([str(cli), 'convert', '--input', str(source), '--input-format', 'disa-xml-dfoo',
                             '--output', str(target)], capture_output=True, text=True, encoding='utf-8')
    document = json.loads(result.stdout)
    assert result.returncode == 1 and not document['ok'] and not target.exists(), document
    assert any(d['code'] == 'TARGET_SEMANTICS_UNCONFIRMED' for d in document['diagnostics']), document
