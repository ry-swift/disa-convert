"""按源子件与使用角色消费原生对象；不读取或重建转换器的 Target 属性。"""
import math
from dataclasses import dataclass
from xml.etree import ElementTree as ET

from verify_pad_fields import children, one, close
from verify_pin_names import expected_pin_name
from verify_semantic_properties import _hidden, _bind_text, _bind_geometry, semantic_property_prefix
from verify_embedded_fonts import subset_for, verify_glyph_group
from verify_symbol_fill import patterned, _verify_group
from verify_text_styles import _verify_text_style
from verify_symbol_properties import projected_subpart_properties

GRAPHICS = {'circle', 'rectangle', 'polyline', 'arc', 'bezier'}
REQUIRED = ('Reference', 'Value', 'Footprint', 'Datasheet')


@dataclass
class Use:
    source: object
    kind: str
    value: str = ''
    hidden: bool = False
    property: object = None
    auxiliary: str = ''


def _invisible(source, key='ValueVisible'):
    return source.findtext(key, 'true').strip() in ('false', '0')


def _text(source, objects):
    return source if source.tag == 'Text2D' else objects.get(source.findtext('Text'))


def _text_use(source, objects, value=None, prop=None):
    text = _text(source, objects)
    if value is None:
        value = source.findtext('Value', '') if source.tag == 'SymbolAttribute' else text.findtext('Text', '')
    return Use(source, 'text' if prop is None else 'property', value,
               source.tag == 'SymbolAttribute' and _invisible(source), prop,
               'glyph' if subset_for(text, objects) is not None else '')


def _frame(source):
    frame = ET.Element('SymbolShape')
    for key, value in (('ID', source.findtext('ID')), ('Shape', source.findtext('Board')),
                       ('LineWidth', '.127'), ('LineStyle', 'Dash'), ('FillStyle', 'None')):
        ET.SubElement(frame, key).text = value
    return frame


def _base(native, use, objects):
    source = use.source
    if use.kind in ('shape', 'frame'):
        if native[0] not in GRAPHICS:
            raise ValueError('源图形被替换为其它原生对象')
        from verify_compatibility import verify_point_disk
        if verify_point_disk(native, source, objects):
            return
        from verify_drawing import _verify_style
        _verify_style(native, source)
        _bind_geometry(native, source, objects, {})
        from verify_rectangle_geometry import verify_rectangle_targets
        verify_rectangle_targets([native], source, objects)
        if use.kind == 'frame':
            from verify_arc_graphics import _verify_symbol_graphic
            _verify_symbol_graphic(native, source.findtext('Shape'), objects)
        return
    if native[0] != use.kind:
        raise ValueError('原生对象类型与源使用角色不一致')
    if use.kind == 'pin':
        from verify_fidelity_fields import verify_pin_types
        verify_pin_types([source], [native], objects)
        for field, head in (('PinName', 'name'), ('PinNumber', 'number')):
            attribute = objects.get(source.findtext(field))
            value = attribute.findtext('Value', '') if attribute is not None else source.findtext(field, '')
            if one(native, head)[1] != (expected_pin_name(value) if head == 'name' else value):
                raise ValueError('引脚标签归属错误')
        position = one(native, 'at')[1:]
        expected = [float(source.findtext('Location/' + axis)) for axis in ('X', 'Y')]
        expected.append(float(source.findtext('Rotation')) * 180 / math.pi)
        if len(position) != 3:
            raise ValueError('引脚位置字段数量错误')
        for actual, value, tolerance in zip(position, expected, (.0000011, .0000011, .00011)):
            close(actual, value, '引脚位置', tolerance)
        close(one(native, 'length')[1], float(source.findtext('PinLength')), '引脚长度', .0000011)
        styles = {'Dot': 'inverted', 'Clock': 'clock', 'DotClock': 'inverted_clock',
                  'ClockLow': 'clock_low', 'InputLow': 'input_low', 'OutputLow': 'output_low',
                  'FallingEdgeClock': 'edge_clock_high'}
        if native[2] != styles.get(source.findtext('PinShape'), 'line'):
            raise ValueError('引脚图形类型被改变')
        return
    text = _text(source, objects)
    if use.kind == 'property':
        if native[1:3] != [source.findtext('Key', ''), use.value]:
            raise ValueError('业务属性键值被改变')
        if text is not None:
            at = one(native, 'at')[1:]
            if len(at) != 3:
                raise ValueError('属性位置字段数量错误')
            expected = [float(text.findtext('OriginPoint/' + axis, '0')) for axis in ('X', 'Y')]
            expected.append(float(text.findtext('Rotation', '0')) * 180 / math.pi)
            for actual, value, tolerance in zip(at, expected, (.0000011, .0000011, .00011)):
                close(actual, value, '属性位置', tolerance)
    else:
        if text is None:
            if native[1] != use.value or [float(v) for v in one(native, 'at')[1:]] != [0., 0., 0.]:
                raise ValueError('无定位源属性的文字内容或位置被改变')
        elif source.tag == 'Text2D':
            role = ET.Element('SymbolText')
            ET.SubElement(role, 'Text').text = source.findtext('ID')
            _bind_text(native, role, objects, {use.value})
        else:
            _bind_text(native, source, objects, {use.value})
    _verify_text_style(native, text, None if source.tag == 'Text2D' else source, objects,
                       hidden=use.hidden)


def _face(node):
    if node[0] != 'polyline':
        return False
    fills, strokes = children(node, 'fill'), children(node, 'stroke')
    return bool(fills and strokes and children(fills[0], 'type') and
                one(fills[0], 'type')[1] == 'outline' and children(strokes[0], 'width') and
                float(one(strokes[0], 'width')[1]) == 0 and children(strokes[0], 'color') and
                float(one(strokes[0], 'color')[-1]) == 0)


def _verify_auxiliary(use, group, objects):
    if use.auxiliary == 'pattern':
        _verify_group(group, use.source, objects, 1)
    elif use.auxiliary == 'glyph':
        verify_glyph_group(group, use.source, objects, 1)


def _consume(nodes, uses, objects, budget, bind):
    """轮廓/文字是边界，连续字形面以独立覆盖校验确定分组，拒绝未消费节点。"""
    cursor, removed = 0, set()
    for index, use in enumerate(uses):
        if use.property is not None:
            base = use.property
            _base(base, use, objects)
        else:
            if cursor == len(nodes):
                raise ValueError('源图元或文字没有对应原生对象')
            base = nodes[cursor]
            _base(base, use, objects)
            cursor += 1
        if use.kind == 'frame':
            removed.add(id(base))
        bind(use.source, base, 'SymbolAttachment' if use.kind == 'frame' else None)
        if use.kind == 'pin':
            for field, head in (('PinName', 'name'), ('PinNumber', 'number')):
                attribute = objects.get(use.source.findtext(field))
                if attribute is not None:
                    bind(attribute, one(base, head))
        if not use.auxiliary:
            continue
        end = cursor
        while end < len(nodes) and _face(nodes[end]):
            end += 1
        following = uses[index + 1] if index + 1 < len(uses) else None
        candidates = []
        for stop in range(cursor, end + 1):
            budget[0] -= 1
            if budget[0] < 0:
                raise ValueError('原生对象分组超过8M工作预算')
            if following is None:
                if stop == len(nodes): candidates.append(stop)
            elif following.property is not None:
                candidates.append(stop)
            elif stop < len(nodes):
                try: _base(nodes[stop], following, objects)
                except (ValueError, KeyError, IndexError): continue
                candidates.append(stop)
        for stop in candidates:
            budget[0] -= sum(len(n) for n in nodes[cursor:stop]) + 1
            if budget[0] < 0:
                raise ValueError('原生对象分组超过8M工作预算')
            try: _verify_auxiliary(use, [base, *nodes[cursor:stop]], objects)
            except ValueError: continue
            removed.update(id(n) for n in nodes[cursor:stop])
            for node in nodes[cursor:stop]:
                bind(use.source, node)
            cursor = stop
            break
        else:
            raise ValueError('字形或图案分片的覆盖、颜色或归属不一致')
    if cursor != len(nodes):
        raise ValueError('符号存在无源、重复或未消费的原生对象')
    return removed


def verify_symbol_native(target, symbol, objects, source_root):
    from verify_disa_semantics import symbol_parts, check_symbol_units
    check_symbol_units(target, symbol, objects, semantic_property_prefix(source_root, symbol))
    paths = {}
    pending = [(target, '$')]
    while pending:
        node, path = pending.pop()
        paths[id(node)] = path
        pending.extend((child, path + '/' + str(i)) for i, child in enumerate(node) if isinstance(child, list))
    bindings = {}

    def bind(source, node, kind=None):
        identity = source.findtext('ID', '').strip()
        stem = (kind or source.tag) + '/' + identity.replace('~', '~0').replace('/', '~1')
        bindings.setdefault(stem, set()).add(paths[id(node)])

    bind(symbol, target)
    parts, units = symbol_parts(symbol, objects), children(target, 'symbol')
    references = [[objects[r.text.strip()] for r in part.findall('Shapes')] for part in parts]
    pins = [n for refs in references for n in refs if n.tag == 'Pin']
    pin_attributes = {pin.findtext(key) for pin in pins for key in ('PinName', 'PinNumber')}
    pin_attributes.update(r.text.strip() for pin in pins for r in pin.findall('Attribute'))
    properties = {p[1]: p for p in children(target, 'property')}
    projected = projected_subpart_properties(symbol, objects)
    if len(parts) > 1:
        selected = set()
        for refs in references:
            for source in refs:
                key = source.findtext('Key')
                if source.tag == 'SymbolAttribute' and source.findtext('ID') not in pin_attributes and key in REQUIRED and key not in selected:
                    bind(source, properties[key])
                    selected.add(key)
    root_uses = []
    for key, (source, value) in projected.items():
        use = _text_use(source, objects, value=value, prop=properties[key])
        _base(use.property, use, objects)
        bind(source, use.property)
        if use.auxiliary:
            root_uses.append(use)
    if len(parts) == 1:
        for source in objects.values():
            if source in references[0] and source.tag == 'SymbolAttribute' and source.findtext('ID') not in pin_attributes:
                use = _text_use(source, objects, prop=properties[source.findtext('Key')])
                _base(use.property, use, objects)
                bind(source, use.property)
                if use.auxiliary:
                    root_uses.append(use)
    # 父属性按原生字段顺序生成字形，必需字段0..3不能按源对象声明顺序猜测。
    root_uses.sort(key=lambda use: int(one(use.property, 'id')[1]))
    root_uses = [use for use in root_uses if not use.hidden]
    removed, budget = set(), [8000000]
    for index, unit in enumerate(units):
        if symbol.findall('SubPart'):
            part_index = index if len(parts) > 1 else 0
            bindings.setdefault('SubPart/' + str(part_index), set()).add(paths[id(unit)])
        refs = references[index] if len(parts) > 1 else references[0]
        explicit = len(parts) > 1 or parts[0].findtext('Name', '1').startswith(target[1] + '_')
        shapes_here = explicit or unit[1] == target[1] + '_0_1'
        pins_here = explicit or unit[1] == target[1] + '_1_1'
        uses = list(root_uses) if index == 0 else []
        if shapes_here:
            for source in refs:
                if source.tag == 'SymbolShape' and not _hidden(source):
                    uses.append(Use(source, 'shape', auxiliary='pattern' if patterned(source) else ''))
                elif source.tag in ('SymbolText', 'Text2D'):
                    uses.append(_text_use(source, objects))
                elif source.tag == 'SymbolAttachment':
                    uses.append(Use(_frame(source), 'frame'))
        if len(parts) > 1:
            uses.extend(_text_use(source, objects) for source in refs
                        if source.tag == 'SymbolAttribute' and source.findtext('ID') not in pin_attributes and
                        source.findtext('Key') not in projected)
        local_pins = [p for p in refs if p.tag == 'Pin'] if pins_here else []
        for pin in local_pins:
            uses.extend(_text_use(objects[r.text.strip()], objects) for r in pin.findall('Attribute'))
        uses.extend(Use(pin, 'pin') for pin in local_pins)
        nodes = [n for n in unit[2:] if isinstance(n, list)]
        removed.update(_consume(nodes, uses, objects, budget, bind))
    from verify_symbol_metadata import verify_symbol_metadata
    verify_symbol_metadata(target, source_root, symbol, bindings)
    return [[n for n in item if id(n) not in removed] if isinstance(item, list) and item and item[0] == 'symbol'
            else item for item in target]
