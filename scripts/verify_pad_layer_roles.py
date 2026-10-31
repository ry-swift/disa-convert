"""独立合并同源层的互补焊盘角色，保留引用冲突和层展开边界。"""


def merged_layer_roles(stack, roles, copper):
    layers = {}
    for declaration in stack.findall('LayerPadShape'):
        layer = declaration.findtext('Layer', '').strip()
        combined = layers.setdefault(layer, {})
        for role in roles:
            fields = declaration.findall(role)
            if len(fields) > 1:
                raise ValueError('单个层声明重复给出同一焊盘角色')
            reference = (fields[0].text or '').strip() if fields else ''
            if not reference:
                continue
            if role in combined and combined[role] != reference:
                raise ValueError('同层焊盘角色引用冲突')
            combined[role] = reference
    owners = {}
    for layer in layers:
        for native in copper.get(layer, ()):
            if native in owners and owners[native] != layer:
                raise ValueError('MultipleLayer 与显式铜层展开冲突')
            owners[native] = layer
    return layers.items()
