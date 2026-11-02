"""核对独立读取器拒绝电气、焊盘、禁布、文本样式及属性语义篡改。"""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import read_tree, verify
from verify_fidelity_fields import children, one, semantic_property_prefix, verify_semantic_properties
from fidelity_text_cases import footprint_font_source, footprint_attribute_source
from fidelity_readback_quantization_cases import run as quantization_cases


def root(objects):
    return '<root xmlns="http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage">' + objects + '</root>'


def region_source(layer, options, circle=False, open_outline=False):
    if circle:
        geometry = ('<Circle2D><ID>outline</ID><CenterPoint><X>1.25</X><Y>-2.5</Y></CenterPoint>'
                    '<Radius>0.75</Radius></Circle2D>')
    else:
        points = ((2, 3), (6, 3), (6, 1), (2, 1), (2, 3))
        segments = list(zip(points, points[1:]))[:3 if open_outline else 4]
        geometry = ''.join(
            f'<LineSegment2D><ID>l{i}</ID><StartPoint><X>{a[0]}</X><Y>{a[1]}</Y></StartPoint>'
            f'<EndPoint><X>{b[0]}</X><Y>{b[1]}</Y></EndPoint></LineSegment2D>'
            for i, (a, b) in enumerate(segments))
        geometry += '<Polycurve2D><ID>outline</ID>' + ''.join(
            f'<Curve>l{i}</Curve>' for i in range(len(segments))) + '</Polycurve2D>'
    return root(geometry + '<Polygon2D><ID>polygon</ID><Outline>outline</Outline></Polygon2D>'
        '<FootprintRegion><ID>region</ID><Layer>' + layer + '</Layer><RegionType>Keepout</RegionType>' +
        ''.join(f'<ProhibitedOption>{option}</ProhibitedOption>' for option in options) +
        '<Shape>polygon</Shape></FootprintRegion><Footprint><ID>fp</ID><Name>keepout-readback</Name>'
        '<Shapes>region</Shapes></Footprint>')


def expression(node):
    if isinstance(node, list):
        return '(' + ' '.join(expression(value) for value in node) + ')'
    return str(node) if re.fullmatch(r'[^\s()";]+', str(node)) else json.dumps(node, ensure_ascii=False)


def tolerance(kind="DistanceTolerance", zero="true", limit="1e-8"):
    return f'<Tolerance><ToleranceType>{kind}</ToleranceType><IsZero>{zero}</IsZero><LimitsValue>{limit}</LimitsValue></Tolerance>'


def semantic_symbol_source():
    geometry = ''.join(f'<LineSegment2D><ID>l{i}</ID><StartPoint><X>{i}</X><Y>0</Y></StartPoint>'
                       f'<EndPoint><X>{i + 1}</X><Y>0</Y></EndPoint></LineSegment2D>'
                       f'<SymbolShape><ID>sh{i}</ID><Shape>l{i}</Shape><LineWidth>0.1</LineWidth>'
                       f'<Depth>{i + 0.125}</Depth><FillLineWidth>0.25</FillLineWidth></SymbolShape>' for i in (1, 2))
    attributes = '<SymbolAttribute><ID>name</ID><Key>PinName</Key><Value>NAME</Value><Depth>2.5</Depth></SymbolAttribute>'
    attributes += '<SymbolAttribute><ID>number</ID><Key>PinNumber</Key><Value>42</Value><Depth>3.5</Depth></SymbolAttribute>'
    attributes += ''.join(f'<SymbolAttribute><ID>collision{i}</ID><Key>{key}</Key><Value>BUSINESS{i}</Value></SymbolAttribute>'
                          for i, key in enumerate(('DISA.Semantics', 'DISA.Semantics_/Note')))
    pin = '<Pin><ID>p/~1</ID><PinName>name</PinName><PinNumber>number</PinNumber><PinLength>1</PinLength><ElectricalType>Power</ElectricalType><Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation><Depth>7.5</Depth><PinColor>0099aA7f</PinColor></Pin>'
    refs = ''.join(f'<Shapes>{key}</Shapes>' for key in ('sh1', 'sh2', 'p/~1', 'collision0', 'collision1'))
    return root(geometry + attributes + pin + '<SymbolAttribute><ID>inactive</ID><Key>unused</Key><Depth>999</Depth></SymbolAttribute>'
                '<Symbol><ID>s</ID><Name>semantics</Name><SubPart><Name>1</Name>' + refs + '</SubPart>' +
                tolerance(limit='7e-9') + tolerance('AngleTolerance', '0', '-2.5') + '</Symbol>'
                '<Symbol><ID>other</ID><Name>other-semantics</Name><SubPart><Name>1</Name><Shapes>sh2</Shapes></SubPart>' +
                tolerance('UserDefined', 'false', '0.125') + '</Symbol>')


def metadata_mutations(output, source, rejected_tree):
    raw = ET.fromstring(source.read_text(encoding="utf-8"))
    for element in raw.iter():
        element.tag = element.tag.rsplit('}', 1)[-1]
    owner = raw.find('Symbol') if output.suffix == '.gsym' else raw.find('Footprint')
    prefix = semantic_property_prefix(raw, owner)
    def target(tree):
        return children(tree, 'symbol')[0] if tree[0] == 'gsch_symbol_lib' else tree
    def metadata(tree):
        return [p for p in children(target(tree), 'property') if p[1].startswith(prefix + '/')]
    def field(tree, suffix):
        return next(p for p in metadata(tree) if p[1].endswith(suffix))
    def alter(suffix, value):
        def mutate(tree):
            field(tree, suffix)[2] = value
        rejected_tree(output, source, mutate)
    if output.suffix == '.gsym':
        assert not metadata(read_tree(output)), 'GSYM不得再生成内部语义属性'
        def business_changed(tree):
            next(p for p in children(target(tree), 'property') if p[1] == 'DISA.Semantics')[2] = 'CHANGED'
        rejected_tree(output, source, business_changed)
        def internal_added(tree):
            target(tree).append(['property', prefix + '/Version', '1', ['id', '99'], ['effects', 'hide']])
        rejected_tree(output, source, internal_added)
        def swapped_shapes(tree):
            unit = children(target(tree), 'symbol')[0]
            a, b = children(unit, 'polyline')[:2]
            ai, bi = unit.index(a), unit.index(b)
            unit[ai], unit[bi] = b, a
        rejected_tree(output, source, swapped_shapes)
        def cross_root(tree):
            unit = children(target(tree), 'symbol')[0]
            unit.append(children(children(children(tree, 'symbol')[1], 'symbol')[0], 'polyline')[0])
        return rejected_tree(output, source, cross_root)
    assert metadata(read_tree(output)), '正例必须实际生成语义属性'
    alter('/Version', '2')
    alter('/Depth', '0.000000001')
    alter('/Tolerance/0/Type', 'AngleTolerance')
    def flipped_boolean(tree):
        prop = field(tree, '/Tolerance/0/IsZero')
        prop[2] = 'false' if prop[2] == 'true' else 'true'
    rejected_tree(output, source, flipped_boolean)
    alter('/Tolerance/0/Limit', '0')
    alter('/Tolerance/0/Limit', 'nan')
    def deleted(tree):
        target(tree).remove(metadata(tree)[0])
    rejected_tree(output, source, deleted)
    def duplicated(tree):
        target(tree).append(metadata(tree)[0])
    rejected_tree(output, source, duplicated)
    def wrong_owner(tree):
        field(tree, '/Depth')[1] += '/WrongOwner'
    rejected_tree(output, source, wrong_owner)
    binding = next(p[1][len(prefix):] for p in metadata(read_tree(output)) if p[1].endswith('/Target') and p[2] != '$')
    alter(binding, '$/999999')
    alter(binding, '$')
    alter(binding, '-')
    def duplicate_binding(tree):
        prop = field(tree, binding)
        prop[2] += ' ' + prop[2]
    rejected_tree(output, source, duplicate_binding)
def attribute_mutations(output, source, rejected_tree):
    def field(tree, identity, key):
        return next(prop for prop in children(tree, 'property') if prop[1].endswith('/FootprintAttribute/' + identity + '/' + key))
    for key, value in (('Key', 'Name'), ('Value', 'CHANGED'), ('KeyVisible', 'true'), ('ValueVisible', 'false')):
        def changed(tree, key=key, value=value):
            field(tree, 'a1', key)[2] = value
        rejected_tree(output, source, changed)
    def swapped(tree):
        a, b = field(tree, 'a1', 'Target'), field(tree, 'a2', 'Target')
        a[2], b[2] = b[2], a[2]
    rejected_tree(output, source, swapped)


def main():
    quantization_cases()
    cli = Path(sys.argv[1]).resolve()
    repo = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(prefix="disa-fidelity-readback-") as temporary:
        directory = Path(temporary)
        def convert(source, name, family):
            path = directory / name
            process = subprocess.run([str(cli), "convert", "--input", str(source), "--input-format", family,
                                      "--output", str(path)], capture_output=True, text=True, encoding="utf-8")
            document = json.loads(process.stdout)
            assert process.returncode == 0 and document["ok"], document["diagnostics"]
            verify(path, [source])
            return path
        def rejected(path, source, pattern, replacement):
            original = path.read_text(encoding="utf-8")
            changed, count = re.subn(pattern, replacement, original, count=1)
            assert count == 1 and changed != original, "篡改目标不存在"
            path.write_text(changed, encoding="utf-8")
            try:
                verify(path, [source])
            except ValueError:
                pass
            else:
                raise AssertionError("独立回读错误接受了语义篡改")
            finally:
                path.write_text(original, encoding="utf-8")
        def rejected_tree(path, source, mutate):
            original = path.read_text(encoding="utf-8")
            tree = read_tree(path)
            mutate(tree)
            path.write_text(expression(tree), encoding="utf-8")
            try:
                verify(path, [source])
            except ValueError:
                pass
            else:
                raise AssertionError("独立回读接受了语义篡改")
            finally:
                path.write_text(original, encoding="utf-8")
        symbol = repo / "cpp/tests/fixtures/standard-symbol.dsym"
        output = convert(symbol, "symbol.gsym", "disa-xml-dsym")
        rejected(output, symbol, r"\(pin\s+input\s+", "(pin output ")
        large_source = directory / "large.dsym"
        large_source.write_bytes(symbol.read_bytes() + b" " * (5 * 1024 * 1024))
        large_output = convert(large_source, "large.gsym", "disa-xml-dsym")
        length = large_source.stat().st_size
        verify(large_output, [large_source], max_bytes=length)
        def rejected_budget(sources, budget):
            try:
                verify(large_output, sources, max_bytes=budget)
            except ValueError as error:
                assert "预算" in str(error), error
            else:
                raise AssertionError("独立回读接受了超过实际读取预算的源文件")
        rejected_budget([large_source], 5 * 1024 * 1024)
        rejected_budget([large_source], 0)
        rejected_budget([large_source, large_source], length + 1)
        # 只给临时源追加空白，复用语义不变的目标，验证显式预算可超过默认32MiB。
        with large_source.open("ab") as stream:
            for _ in range(28):
                stream.write(b" " * (1024 * 1024))
        rejected_budget([large_source], 32 * 1024 * 1024)
        verify(large_output, [large_source], max_bytes=64 * 1024 * 1024)
        process = subprocess.run([sys.executable, "-X", "utf8", str(repo / "scripts/verify_disa_semantics.py"),
            str(large_output), str(large_source), "--max-bytes", str(64 * 1024 * 1024)],
            capture_output=True, text=True, encoding="utf-8")
        assert process.returncode == 0 and json.loads(process.stdout)["ok"], process.stderr
        footprint = repo / "cpp/tests/fixtures/standard-smd.dfoo"
        output = convert(footprint, "footprint.gftp", "disa-xml-dfoo")
        rejected(output, footprint, r"\(width 2000000\)", "(width 1000000)")
        rejected(output, footprint, r"\(at 3 -4 0\)", "(at 4 -4 0)")
        source = directory / "negative.dfoo"
        source.write_text(footprint.read_text(encoding="utf-8").replace(
            "<RegularPad>shape</RegularPad>", "<RegularPad>shape</RegularPad><AntiPad>shape</AntiPad>"), encoding="utf-8")
        output = convert(source, "negative.gftp", "disa-xml-dfoo")
        rejected(output, source, r"\(antipad\s*\(rectangle", "(theramlpad (rectangle")

        for layer in ("TopLayer", "BottomLayer", "MultipleLayer"):
            for denied in (False, True):
                source = directory / f"{layer}-{denied}.dfoo"
                source.write_text(region_source(layer, ("Route", "Via", "Pad", "Pour") if denied else (),
                                                open_outline=not denied), encoding="utf-8")
                output = convert(source, f"{layer}-{denied}.gftp", "disa-xml-dfoo")
                for flag in ("tracks", "vias", "pads", "copperpour", "footprints"):
                    expected = "not_allowed" if denied and flag != "footprints" else "allowed"
                    replacement = "allowed" if expected == "not_allowed" else "not_allowed"
                    rejected(output, source, rf"\({flag}\s+{expected}\)", f"({flag} {replacement})")
                code = {"TopLayer": "0", "BottomLayer": "127", "MultipleLayer": "-3"}[layer]
                rejected(output, source, rf"\(subclass\s+19\s+{code}\)", "(subclass 19 1)")
                rejected_tree(output, source, lambda tree: tree.remove(one(tree, "keepout")))
                rejected_tree(output, source, lambda tree: tree.append(one(tree, "keepout")))
                def missing_flag(tree):
                    keepout = one(tree, "keepout")
                    keepout.remove(one(keepout, "pads"))
                rejected_tree(output, source, missing_flag)
                def missing_line(tree):
                    boundary = one(one(tree, "keepout"), "boundary")
                    boundary.remove(children(boundary, "line")[0])
                rejected_tree(output, source, missing_line)
                def broken_closure(tree):
                    line = children(one(one(tree, "keepout"), "boundary"), "line")[-1]
                    one(line, "end")[1] = "2.5"
                rejected_tree(output, source, broken_closure)
                def shifted_geometry(tree):
                    for line in children(one(one(tree, "keepout"), "boundary"), "line"):
                        for key in ("start", "end"):
                            point = one(line, key)
                            point[1] = str(float(point[1]) + 1)
                rejected_tree(output, source, shifted_geometry)

        source = directory / "circle.dfoo"
        source.write_text(region_source("MultipleLayer", ("Route",), circle=True), encoding="utf-8")
        output = convert(source, "circle.gftp", "disa-xml-dfoo")
        rejected(output, source, r"\(radius\s+0\.75\)", "(radius 0.5)")
        rejected(output, source, r"\(center\s+1\.25\s+2\.5\)", "(center 1.5 2.5)")
        rejected(output, source, r"\(subclass_des\s+\"Route Keepout\"\s+\"All\"\)",
                 '(subclass_des "Route Keepout" "TOP")')

        source = directory / "font.dsym"
        source.write_text(root('<FontDefinition><ID>f</ID><FontFamily>default</FontFamily><Weight>0.1</Weight>'
            '<Width>0.6</Width><Align>TopRight</Align><Italic>true</Italic>'
            '</FontDefinition><Text2D><ID>t</ID><FontDefinition>f</FontDefinition><FontSize>2.54</FontSize>'
            '<OriginPoint><X>1</X><Y>2</Y></OriginPoint><Rotation>0</Rotation><Text>RATIO</Text></Text2D>'
            '<SymbolText><ID>st</ID><Text>t</Text><FillColor>11223380</FillColor></SymbolText>'
            '<SymbolText><ID>plain</ID><Text>t</Text></SymbolText>'
            '<SymbolAttribute><ID>note</ID><Key>Note</Key><Value>NOTE</Value><Text>t</Text>'
            '<FillColor>00000000</FillColor></SymbolAttribute>'
            '<SymbolAttribute><ID>name</ID><Key>PinName</Key><Value>PINNAME</Value><Text>t</Text>'
            '<FillColor>DD4422FF</FillColor></SymbolAttribute>'
            '<SymbolAttribute><ID>number</ID><Key>PinNumber</Key><Value>42</Value><Text>t</Text>'
            '<FillColor>2211FF40</FillColor></SymbolAttribute>'
            '<Pin><ID>pin</ID><PinName>name</PinName><PinNumber>number</PinNumber><PinLength>1</PinLength><ElectricalType>Power</ElectricalType><Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation></Pin>'
            '<Symbol><ID>s</ID><Name>font</Name><SubPart><Name>1</Name><Shapes>st</Shapes>'
            '<Shapes>plain</Shapes><Shapes>note</Shapes><Shapes>pin</Shapes></SubPart></Symbol>'), encoding="utf-8")
        output = convert(source, "font.gsym", "disa-xml-dsym")
        rejected(output, source, r"\(thickness\s+0\.254\)", "(thickness 0.127)")
        rejected(output, source, r"\(thickness\s+0\.254\)", "")
        def style_nodes(tree):
            parent = one(tree, "symbol")
            prop = next(p for p in children(parent, "property") if p[1] == "Note")
            texts = [t for unit in children(parent, "symbol") for t in children(unit, "text")]
            pin = next(p for unit in children(parent, "symbol") for p in children(unit, "pin"))
            return [prop, *texts, one(pin, "name"), one(pin, "number")]
        for index in range(len(style_nodes(read_tree(output)))):
            def changed_weight(tree, index=index):
                font = one(one(style_nodes(tree)[index], "effects"), "font")
                one(font, "thickness")[1] = "0.127"
            rejected_tree(output, source, changed_weight)
            if index != 0:
                def hidden_text(tree, index=index):
                    one(style_nodes(tree)[index], "effects").append("hide")
                rejected_tree(output, source, hidden_text)
            node = style_nodes(read_tree(output))[index]
            font = one(one(node, "effects"), "font")
            if children(font, "color"):
                def lost_color(tree, index=index):
                    font = one(one(style_nodes(tree)[index], "effects"), "font")
                    font.remove(one(font, "color"))
                rejected_tree(output, source, lost_color)
                def changed_color(tree, index=index):
                    color = one(one(one(style_nodes(tree)[index], "effects"), "font"), "color")
                    color[4] = "1" if color[4] != "1" else "0.5"
                rejected_tree(output, source, changed_color)
                if index == 0:
                    def invalid_transparent_rgb(tree):
                        color = one(one(one(style_nodes(tree)[0], "effects"), "font"), "color")
                        color[1:4] = ["0.5", "-20", "1"]
                    rejected_tree(output, source, invalid_transparent_rgb)
            else:
                def leaked_color(tree, index=index):
                    one(one(style_nodes(tree)[index], "effects"), "font").append(["color", "17", "34", "51", "1"])
                rejected_tree(output, source, leaked_color)
        def font_mutations(output, source, nodes):
            for index in range(len(nodes(read_tree(output)))):
                for operation in ('extra', 'missing'):
                    def invalid_thickness(tree, index=index, operation=operation):
                        thickness = one(one(one(nodes(tree)[index], 'effects'), 'font'), 'thickness')
                        thickness.append('EXTRA') if operation == 'extra' else thickness.pop()
                    rejected_tree(output, source, invalid_thickness)
                for dimension in (1, 2):
                    def wrong_size(tree, index=index, dimension=dimension):
                        font = one(one(nodes(tree)[index], 'effects'), 'font')
                        size = one(font, 'size')
                        size[dimension] = str(float(size[dimension]) + 1)
                    rejected_tree(output, source, wrong_size)
                for field in ('face', 'italic', 'bold', 'justify'):
                    def wrong_style(tree, index=index, field=field):
                        effects = one(nodes(tree)[index], 'effects')
                        owner = effects if field == 'justify' else one(effects, 'font')
                        existing = children(owner, field)
                        if existing:
                            owner.remove(existing[0])
                        else:
                            owner.append([field, 'left' if field == 'justify' else 'InjectedFont' if field == 'face' else 'yes'])
                    rejected_tree(output, source, wrong_style)
        font_mutations(output, source, style_nodes)
        def duplicate_text(tree):
            parent = one(tree, 'symbol')
            unit = next(unit for unit in children(parent, 'symbol') if children(unit, 'text'))
            unit.append(children(unit, 'text')[0])
        rejected_tree(output, source, duplicate_text)
        for visibility in (' false ', ' true '):
            content = source.read_text(encoding='utf-8').replace('</PinLength>', '</PinLength><PinVisible>' + visibility + '</PinVisible>')
            content = content.replace('<Value>PINNAME</Value>', '<Value>PINNAME</Value><ValueVisible> false </ValueVisible>')
            boolean_source = directory / f'boolean-{visibility.strip()}.dsym'
            boolean_source.write_text(content, encoding='utf-8')
            convert(boolean_source, f'boolean-{visibility.strip()}.gsym', 'disa-xml-dsym')
        empty_pin = directory / 'empty-pin.dsym'
        empty_pin.write_text(root('<Pin><ID>p</ID><PinLength>1</PinLength><ElectricalType>Power</ElectricalType><Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation></Pin><Symbol><ID>s</ID><Name>empty-pin</Name><SubPart><Shapes>p</Shapes></SubPart></Symbol>'), encoding='utf-8')
        empty_result = subprocess.run([str(cli), 'convert', '--input', str(empty_pin)], capture_output=True, text=True, encoding='utf-8')
        assert empty_result.returncode != 0 and not json.loads(empty_result.stdout)['ok']
        source = directory / 'font-styles.dfoo'
        source.write_text(footprint_font_source(), encoding='utf-8')
        output = convert(source, 'font-styles.gftp', 'disa-xml-dfoo')
        footprint_styles = lambda tree: [node for node in children(tree, 'fp_text') if node[1] == 'user']
        font_mutations(output, source, footprint_styles)
        def wrong_visibility(tree):
            footprint_styles(tree)[0].append('hide')
        rejected_tree(output, source, wrong_visibility)
        source = directory / 'visible-attributes.dfoo'
        source.write_text(footprint_attribute_source(), encoding='utf-8')
        output = convert(source, 'visible-attributes.gftp', 'disa-xml-dfoo')
        assert any(node[1:3] == ['user', 'FIRST'] for node in children(read_tree(output), 'fp_text'))
        assert any(node[1:3] == ['reference', 'SECOND'] for node in children(read_tree(output), 'fp_text'))
        attribute_mutations(output, source, rejected_tree)
        for kind in ('reference', 'value'):
            def duplicate_standard_text(tree, kind=kind):
                tree.append(next(node for node in children(tree, 'fp_text') if node[1] == kind))
            rejected_tree(output, source, duplicate_standard_text)
        source = directory / 'semantics.dsym'
        source.write_text(semantic_symbol_source(), encoding='utf-8')
        output = convert(source, 'semantics.gsym', 'disa-xml-dsym')
        metadata_mutations(output, source, rejected_tree)
        source = directory / 'semantics.dfoo'
        content = footprint.read_text(encoding='utf-8')
        content = content.replace('</FootprintLine>', '<Depth>7.125</Depth></FootprintLine>')
        content = content.replace('</PadShape>', tolerance(limit='7e-9') + '</PadShape>')
        content = content.replace('</PadStack>', tolerance('OffsetTolerance', 'false', '-2.5') + '</PadStack>', 1)
        content = content.replace('</Footprint>', tolerance() + '</Footprint>')
        source.write_text(content, encoding='utf-8')
        output = convert(source, 'semantics.gftp', 'disa-xml-dfoo')
        metadata_mutations(output, source, rejected_tree)
        source = directory / 'zero-paste.dfoo'
        content = footprint.read_text(encoding='utf-8').replace('</PadStack>', '<LayerPadShape><Layer>TopPasteMaskLayer</Layer><RegularPad>paste</RegularPad></LayerPadShape></PadStack>', 1)
        content = content.replace('</root>', '<Rectangle><ID>zero</ID><Width>0</Width><Height>0</Height></Rectangle><PadShape><ID>paste</ID><Shape>zero</Shape>' + tolerance() + '</PadShape></root>')
        source.write_text(content, encoding='utf-8')
        convert(source, 'zero-paste.gftp', 'disa-xml-dfoo')
        from fidelity_manufacturing_cases import run_manufacturing_cases
        run_manufacturing_cases(directory, convert, rejected_tree, cli)
        from fidelity_arc_cases import run_arc_cases
        run_arc_cases(directory, convert, rejected_tree, cli)
    print("独立回读通过输入预算，拒绝GSYM业务/原生图元和GFTP逐对象语义篡改")


if __name__ == "__main__":
    main()
