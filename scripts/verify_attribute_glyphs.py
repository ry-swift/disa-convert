"""按源子件和引脚关系确定属性字形使用位置，原生标签另验电气值和父引脚。"""
from verify_pad_fields import children
from collections import Counter


def verify_attribute_glyphs(target, targets, owner, source, objects):
    from verify_embedded_fonts import verify_glyph_group
    identity = source.findtext('ID')
    parts, units = owner.findall('SubPart'), children(target, 'symbol')
    root_properties = [n for n in targets if n[0] == 'property']
    remaining = [n for n in targets if n[0] not in ('property', 'name', 'number')]
    visible = source.findtext('ValueVisible', 'true').strip() not in ('false', '0')
    seen = 0
    label_seen = 0
    for index, unit in enumerate(units):
        part = parts[index] if len(parts) > 1 else parts[0] if parts else None
        refs = [objects[r.text.strip()] for r in part.findall('Shapes')] if part is not None else list(objects.values())
        uses = sum(n is source for n in refs)
        expected_labels = Counter()
        for pin in (n for n in refs if n.tag == 'Pin'):
            for field, native in (('PinName', 'name'), ('PinNumber', 'number')):
                if pin.findtext(field) == identity:
                    expected_labels[native] += 1
            uses += sum(r.text.strip() == identity for r in pin.findall('Attribute'))
            if visible and source.findtext('Value', '') and pin.findtext('PinVisible', 'true').strip() not in ('false', '0'):
                uses += sum(pin.findtext(field) == identity for field in ('PinName', 'PinNumber'))
        labels = [n for pin in children(unit, 'pin') for n in pin if isinstance(n, list) and n[0] in ('name', 'number')
                  and any(n is bound for bound in targets)]
        if Counter(n[0] for n in labels) != expected_labels:
            raise ValueError('内嵌字形属性的原生引脚标签绑定缺失或归属错误')
        label_seen += len(labels)
        group = [n for n in remaining if any(n is child for child in unit)]
        seen += len(group)
        if len(parts) <= 1:
            if index == 0:
                group += root_properties
            elif root_properties:
                uses -= sum(n is source for n in refs)
        if uses:
            verify_glyph_group(group, source, objects, uses)
        elif group:
            raise ValueError('属性字形位于未引用该属性的子件')
    if seen != len(remaining):
        raise ValueError('属性字形绑定超出所属符号单元')
    if label_seen != sum(n[0] in ('name', 'number') for n in targets):
        raise ValueError('内嵌字形属性绑定到了外部引脚')
