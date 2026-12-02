"""从原XML核对GSYM源信息；Target预期来自独立原生对象消费，不读取目标声明推导归属。"""
import base64
import re

from verify_semantic_fields import _expected_fields, _number, _boolean
from verify_semantic_properties import _active_objects, semantic_property_prefix, _resolve_path
from verify_structure_semantics import verify_subpart_target
from verify_embedded_fonts import subset_for


def _children(node, name):
    return [child for child in node if isinstance(child, list) and child and child[0] == name]


def _layout(source, objects):
    if source.tag not in ('SymbolText', 'SymbolAttribute'):
        return {}
    text = objects.get(source.findtext('Text'))
    if text is None or subset_for(text, objects) is not None:
        return {}
    definitions = [('Text2D/', text)]
    font = objects.get(text.findtext('FontDefinition'))
    if font is not None:
        definitions.append(('FontDefinition/', font))
    fields = {}
    for prefix, node in definitions:
        expansion = 0
        for field in node:
            key = 'TextLayout/' + prefix + field.tag
            if field.tag == 'InvertedExpansion':
                key += '/' + str(expansion)
                expansion += 1
            if field.tag == 'OriginPoint':
                for axis in ('X', 'Y'):
                    fields[key + '/' + axis] = ('string', field.findtext(axis, '0'))
            else:
                fields[key] = ('string', field.text or '')
    return fields


def _attachment(source, objects):
    if source.tag != 'SymbolAttachment':
        return {}
    board = objects.get(source.findtext('Board'))
    if board is None or board.tag != 'Rectangle':
        raise ValueError('附件缺少有效Board')
    fields = {key: ('string', source.findtext(key, '')) for key in ('Source', 'Board')}
    for key in ('Mirror', 'KeepRatio'):
        fields[key] = ('string', _boolean(source.findtext(key, 'false').strip()))
    for key in ('X', 'Y'):
        fields['Board/' + key] = ('number', _number(board.findtext('Position/' + key, '0').strip()))
    for key in ('Width', 'Height', 'Rotation', 'ChamferX', 'ChamferY'):
        fields['Board/' + key] = ('number', _number(board.findtext(key, '0').strip()))
    for key in ('ChamferUL', 'ChamferUR', 'ChamferLR', 'ChamferLL'):
        fields['Board/' + key] = ('string', board.findtext(key, ''))
    return fields


def verify_symbol_metadata(target, source_root, source_owner, bindings):
    active, objects = _active_objects(source_root, source_owner)
    fields, owners = _expected_fields(active, objects)
    for identity, source in active.items():
        extra = _layout(source, objects)
        extra.update(_attachment(source, objects))
        if source.tag == 'Pin' and source.findtext('ElectricalType') == 'Ground':
            if (source_owner.findtext('Purpose', '').strip() not in ('', 'Component') or
                    source.findtext('PinVisible', 'true').strip() not in ('true', '1')):
                raise ValueError('Ground 兼容导出仅适用于普通元件的可见引脚')
            extra['ElectricalType'] = ('string', 'Ground')
        if extra:
            stem = source.tag + '/' + identity.replace('~', '~0').replace('/', '~1')
            owners[stem] = source
            fields.update({stem + '/' + key: value for key, value in extra.items()})
    prefix = semantic_property_prefix(source_root, source_owner)
    expected = {prefix + '/' + key for key in fields}
    expected.update(prefix + '/' + stem + '/Target' for stem in owners)
    if owners:
        expected.add(prefix + '/Version')
    business = {n.findtext('Key', '') for n in active.values() if n.tag == 'SymbolAttribute'}
    found = {}
    for prop in _children(target, 'property'):
        key = prop[1]
        if not key.startswith(prefix + '/'):
            if re.match(r'^DISA\.Semantics_*/', key) and key not in business:
                raise ValueError('GSYM源信息使用了错误根或碰撞前缀')
            continue
        effects = _children(prop, 'effects')
        if key in found or len(effects) != 1 or 'hide' not in effects[0]:
            raise ValueError('GSYM源信息属性重复或未隐藏')
        found[key] = prop[2]
    if set(found) != expected:
        raise ValueError('GSYM源信息缺失、多余或源对象归属改变')
    if owners and found[prefix + '/Version'] != '1':
        raise ValueError('GSYM源信息版本错误')
    for field, (kind, value) in fields.items():
        actual = found[prefix + '/' + field]
        if kind == 'number':
            if _number(actual).hex() != value.hex():
                raise ValueError('GSYM源数值被改变: ' + field)
        elif kind == 'subpart_target':
            verify_subpart_target(actual, value, target, objects, _resolve_path)
        elif actual != value:
            raise ValueError('GSYM源字段被改变: ' + field)
        if field.endswith('/Source') and actual.startswith('data:'):
            payload = re.sub(r'[ \t\r\n]', '', actual.split(',', 1)[1])
            try:
                decoded = base64.b64decode(payload, validate=True)
            except ValueError as error:
                raise ValueError('附件载荷不能回收') from error
            if base64.b64encode(decoded).decode('ascii') != payload:
                raise ValueError('附件载荷不是规范Base64')
    for stem in owners:
        value = found[prefix + '/' + stem + '/Target']
        actual = [] if value == '-' else value.split(' ')
        if len(set(actual)) != len(actual) or set(actual) != bindings.get(stem, set()):
            raise ValueError('GSYM源对象Target与独立原生归属不一致: ' + stem)
        for path in actual:
            _resolve_path(target, path)
