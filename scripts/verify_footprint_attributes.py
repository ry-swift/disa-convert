"""从源属性独立确定封装显示文字、隐藏标准值和原生节点归属。"""
import math
from verify_pad_fields import children, one


def key_display(source):
    return source.tag == 'FootprintAttribute' and source.findtext('KeyVisible', 'false').strip() in ('true', '1')


def footprint_text_value(source, kind, objects):
    text = objects.get(source.findtext('Text'))
    value = text.findtext('Text', '') if text is not None else ''
    if key_display(source):
        if source.findtext('ValueVisible', 'true').strip() not in ('false', '0') or not value:
            raise ValueError('键名显示必须具有源文字且属性值明确隐藏')
        return source.findtext('Value', '') if kind in ('reference', 'value') else value
    return value or source.findtext('Value', '')


def footprint_text_roles(footprint, objects):
    sources = [objects[(ref.text or '').strip()] for ref in footprint.findall('Shapes')]
    sources = [node for node in sources if node.tag in ('FootprintAttribute', 'FootprintText')]
    reference = next((i for i in range(len(sources) - 1, -1, -1) if sources[i].findtext('Key') == 'Designator'), None)
    value = next((i for i in range(len(sources) - 1, -1, -1) if sources[i].findtext('Key') in ('Name', 'value')), None)
    roles = []
    for i, source in enumerate(sources):
        kind = 'reference' if i == reference else 'value' if i == value else 'user'
        roles.append((source, kind))
        if kind != 'user' and key_display(source):
            roles.append((source, 'user'))
    return roles


def verify_footprint_text_styles(tree, footprint, objects):
    from verify_footprint_props import verify_footprint_props
    verify_footprint_props(tree, footprint, objects)
    from verify_text_styles import _point, _verify_text_style
    from verify_numbered_fonts import read_text_blocks
    blocks = read_text_blocks(tree)
    texts = list(children(tree, 'fp_text'))
    roles = footprint_text_roles(footprint, objects)
    layers = {'TopSilkscreenLayer': 'Silkscreen_Top', 'BottomSilkscreenLayer': 'Silkscreen_Bottom',
              'TopAssemblyLayer': 'Assembly_Top', 'BottomAssemblyLayer': 'Assembly_Bottom'}
    key_nodes = {}
    for source, kind in roles:
        text = objects.get(source.findtext('Text'))
        value = footprint_text_value(source, kind, objects)
        hidden = (kind != 'user' if key_display(source) else
                  source.tag == 'FootprintAttribute' and source.findtext('ValueVisible', 'true').strip() in ('false', '0'))
        x, y = _point(text) if text is not None else (0, 0)
        angle = float(text.findtext('Rotation', '0')) * 180 / math.pi if text is not None else 0
        layer = source.findtext('Layer', '')
        layer = layers.get(layer, layer)
        matched = None
        for actual in texts:
            if actual[1:3] != [kind, value] or one(actual, 'layer')[1] != layer:
                continue
            at = one(actual, 'at')
            if len(at) != 4 or not all(math.isclose(float(a), b, abs_tol=tolerance, rel_tol=0)
                                      for a, b, tolerance in zip(at[1:], (x, -y, angle), (0.0000011, 0.0000011, 0.00011))):
                continue
            try:
                _verify_text_style(actual, text, source, objects, hidden=hidden, footprint=True, blocks=blocks)
            except ValueError:
                continue
            matched = actual
            break
        if matched is None:
            raise ValueError('封装文字或属性的位置、可见性、层或字体样式丢失')
        texts.remove(matched)
        if key_display(source):
            key_nodes.setdefault(source.findtext('ID'), set()).add(id(matched))
    if any(node[1] == 'user' for node in texts):
        raise ValueError('封装出现源中没有的额外用户文字')
    for kind, value in (('reference', 'REF**'), ('value', tree[1])):
        defaults = [node for node in texts if node[1] == kind]
        expected_count = 0 if any(role == kind for source, role in roles) else 1
        if len(defaults) != expected_count:
            raise ValueError('封装标准文字或合成默认文字数量不一致')
        for actual in defaults:
            if actual[2] != value:
                raise ValueError('封装默认文字内容与默认合同不一致')
            _verify_text_style(actual, None, None, objects, hidden=True, footprint=True)
    if key_nodes:
        from verify_semantic_properties import semantic_property_prefix, _resolve_path
        prefix = semantic_property_prefix(objects.values(), footprint)
        properties = {node[1]: node[2] for node in children(tree, 'property')}
        for identity, expected in key_nodes.items():
            stem = identity.replace('~', '~0').replace('/', '~1')
            paths = properties.get(prefix + '/FootprintAttribute/' + stem + '/Target', '').split()
            actual = [_resolve_path(tree, path) for path in paths]
            if {id(node) for node in actual if node[0] == 'fp_text'} != expected:
                raise ValueError('键名或隐藏标准值的 Target 归属遗漏、重复或串绑')
