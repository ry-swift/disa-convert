"""独立回读测试使用的临时字体及封装属性 XML。"""


def _root(objects):
    return '<root xmlns="http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage">' + objects + '</root>'


def footprint_font_source():
    declarations, refs = [], []
    aligns = ('TopLeft', 'TopCenter', 'TopRight', 'CenterLeft', 'Center', 'CenterRight', 'BottomLeft', 'BottomCenter', 'BottomRight')
    for index, align in enumerate(aligns + ('TopCenter', 'Center')):
        family, weight = ('Arial', '700') if index == 9 else ('', '0') if index == 10 else ('default', '0.1')
        width = '0' if index == 10 else '0.6'
        declarations.append(f'<FontDefinition><ID>f{index}</ID><FontFamily>{family}</FontFamily><Weight>{weight}</Weight>'
            f'<Width>{width}</Width><Italic>true</Italic><Align>{align}</Align></FontDefinition>'
            f'<Text2D><ID>t{index}</ID><FontDefinition>f{index}</FontDefinition><FontSize>2</FontSize>'
            f'<OriginPoint><X>{index}</X><Y>{index}</Y></OriginPoint><Text>STYLE{index}</Text></Text2D>'
            f'<FootprintText><ID>st{index}</ID><Text>t{index}</Text><Layer>TopSilkscreenLayer</Layer></FootprintText>')
        refs.append(f'<Shapes>st{index}</Shapes>')
    declarations.append('<FootprintAttribute><ID>note</ID><Key>Note</Key><Value>HIDDEN</Value><Text>t0</Text>'
                        '<Layer>TopSilkscreenLayer</Layer><ValueVisible>false</ValueVisible></FootprintAttribute>')
    for index in range(2):
        visibility = ' false ' if index == 0 else 'false'
        declarations.append(f'<FootprintAttribute><ID>ref{index}</ID><Key>Designator</Key><Value>REF**</Value><Text>t0</Text><Layer>TopSilkscreenLayer</Layer><ValueVisible>{visibility}</ValueVisible></FootprintAttribute>')
        refs.append(f'<Shapes>ref{index}</Shapes>')
    return _root(''.join(declarations) + '<Footprint><ID>fp</ID><Name>font-styles</Name>' + ''.join(refs) + '<Shapes>note</Shapes></Footprint>')


def footprint_attribute_source():
    declarations = '<FontDefinition><ID>f</ID><FontFamily>default</FontFamily><Weight>0.1</Weight><Width>0.6</Width><Italic>true</Italic><Align>TopLeft</Align></FontDefinition>'
    for index, value in enumerate(('FIRST', 'SECOND'), 1):
        key_visible = ' false ' if index == 2 else ' 0 '
        declarations += f'<Text2D><ID>t{index}</ID><FontDefinition>f</FontDefinition><FontSize>{index}</FontSize>'
        declarations += f'<Text>{value}</Text><OriginPoint><X>{index}</X><Y>{index * 2}</Y></OriginPoint></Text2D>'
        declarations += f'<FootprintAttribute><ID>a{index}</ID><Key>Designator</Key><Value>{value}</Value><Text>t{index}</Text>'
        declarations += f'<Layer>TopSilkscreenLayer</Layer><KeyVisible>{key_visible}</KeyVisible><ValueVisible> 1 </ValueVisible></FootprintAttribute>'
    declarations += '<FootprintAttribute><ID>note</ID><Key> Note&#10; </Key><Value> A&#10;B </Value><Text>t2</Text><Layer>TopSilkscreenLayer</Layer><ValueVisible>false</ValueVisible></FootprintAttribute>'
    return _root(declarations + '<Footprint><ID>fp</ID><Name>visible-attributes</Name><Shapes>a1</Shapes><Shapes>a2</Shapes><Shapes>note</Shapes></Footprint>')


def run_mirror_cases(directory, convert, rejected_tree):
    from verify_disa_semantics import children, read_tree
    declarations, refs = [], []
    for index, mirror in enumerate((' true ', 'false', None)):
        flag = '' if mirror is None else '<Mirror>' + mirror + '</Mirror>'
        declarations.append(f'<Text2D><ID>mt{index}</ID><Text>MIRROR{index}</Text><FontSize>1</FontSize>'
            f'<OriginPoint><X>{index}</X><Y>2</Y></OriginPoint>' + flag + '</Text2D>'
            f'<FootprintText><ID>ms{index}</ID><Text>mt{index}</Text><Layer>TopSilkscreenLayer</Layer></FootprintText>')
        refs.append(f'<Shapes>ms{index}</Shapes>')
    declarations.append('<FootprintAttribute><ID>hidden</ID><Key>Designator</Key><Value>REF**</Value>'
        '<Text>mt0</Text><Layer>BottomLayer</Layer><ValueVisible>false</ValueVisible></FootprintAttribute>')
    source = directory / 'mirror.dfoo'
    source.write_text(_root(''.join(declarations) + '<Footprint><ID>fp</ID><Name>mirror-test</Name>' +
        ''.join(refs) + '<Shapes>hidden</Shapes></Footprint>'), encoding='utf-8')
    output = convert(source, 'mirror.gftp', 'disa-xml-dfoo')
    mirrored = [index for index, node in enumerate(children(read_tree(output), 'fp_text')) if ['mirror', '1'] in children(node, 'mirror')]
    assert len(mirrored) == 2, '普通文字及隐藏底层属性均必须保留源镜像'
    for index in mirrored:
        for action in ('remove', 'reverse', 'duplicate', 'nested'):
            def mutate(tree, index=index, action=action):
                node = children(tree, 'fp_text')[index]
                mirror = children(node, 'mirror')[0]
                if action == 'remove':
                    node.remove(mirror)
                elif action == 'reverse':
                    mirror[1] = '0'
                elif action == 'duplicate':
                    node.append(list(mirror))
                else:
                    node.remove(mirror)
                    children(node, 'effects')[0].append(mirror)
            rejected_tree(output, source, mutate)
    for value in ('MIRROR1', 'MIRROR2'):
        def changed_default(tree, value=value):
            node = next(node for node in children(tree, 'fp_text') if node[2] == value)
            node[:] = [field for field in node if not isinstance(field, list) or not field or field[0] != 'mirror']
            node.append(['mirror', '1'])
        rejected_tree(output, source, changed_default)
