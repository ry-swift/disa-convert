"""从源XML独立核对子件模式、同质性及引脚附加属性的文件级语义。"""


def structure_fields(node, boolean):
    fields = {}
    if node.tag == 'Symbol' and (node.find('IsHomogeneous') is not None or
                               any(p.find('Mode') is not None for p in node.findall('SubPart'))):
        if node.find('IsHomogeneous') is not None:
            fields['IsHomogeneous'] = ('string', boolean(node.findtext('IsHomogeneous', '').strip()))
        parts = node.findall('SubPart')
        fields['SubPart/Count'] = ('string', str(len(parts)))
        for i, part in enumerate(parts):
            stem = f'SubPart/{i}/'
            fields[stem + 'Name'] = ('string', part.findtext('Name', '1'))
            if part.find('Mode') is not None:
                fields[stem + 'Mode'] = ('string', part.findtext('Mode', ''))
            fields[stem + 'Target'] = ('subpart_target', (node, i))
            refs = part.findall('Shapes')
            fields[stem + 'Shapes/Count'] = ('string', str(len(refs)))
            for j, reference in enumerate(refs):
                fields[stem + f'Shapes/{j}'] = ('string', (reference.text or '').strip())
    if node.tag == 'Pin':
        for i, reference in enumerate(node.findall('Attribute')):
            fields[f'Attribute/{i}'] = ('string', (reference.text or '').strip())
    return fields


def verify_subpart_target(value, expected, target, objects, resolve):
    owner, index = expected
    parts = owner.findall('SubPart')
    part = parts[index]
    name = owner.findtext('Name') or owner.findtext('ID')
    if len(parts) > 1:
        names = {f'{name}_{index + 1}_1'}
    elif part.findtext('Name', '1').startswith(name + '_'):
        names = {part.findtext('Name')}
    else:
        sources = [objects[ref.text.strip()] for ref in part.findall('Shapes')]
        pins = any(n.tag == 'Pin' for n in sources)
        from verify_semantic_properties import _hidden
        graphics = any(n.tag not in ('Pin', 'SymbolAttribute') and
                       not (n.tag == 'SymbolShape' and _hidden(n)) for n in sources)
        names = ({name + '_0_1'} if graphics or not pins else set()) | ({name + '_1_1'} if pins else set())
    paths = value.split(' ')
    if len(set(paths)) != len(paths) or len(paths) != len(names):
        raise ValueError('子件Target数量或唯一性错误')
    nodes = [resolve(target, path) for path in paths]
    if any(n[0] != 'symbol' or not any(n is c for c in target) for n in nodes):
        raise ValueError('子件Target必须指向当前符号的直属单元')
    if {n[1] for n in nodes} != names:
        raise ValueError('子件Target归属被改变')
