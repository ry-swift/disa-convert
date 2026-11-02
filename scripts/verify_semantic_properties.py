"""独立核对原生 property 中逐对象保存的 DISA 语义及目标节点归属。"""
import math
import re
from verify_semantic_fields import _expected_fields, _number


PREFIX = "DISA.Semantics"
REFERENCES = {
    "Drill": {"HoleShape"}, "FontSubsetting": {"FontDefinition", "FontShape"},
    "Footprint": {"Pad", "Shapes"}, "FootprintAttribute": {"Text"},
    "FootprintImage": {"Board", "Source"}, "FootprintLine": {"Shape"},
    "FootprintRegion": {"Shape"}, "FootprintText": {"Text"},
    "LayerPadShape": {"AntiPad", "RegularPad", "ThermalPad"}, "Pad": {"PadStack"},
    "PadShape": {"Shape"}, "Pin": {"Attribute", "PinName", "PinNumber"},
    "Polycurve2D": {"Curve"}, "Polygon2D": {"Hole", "Outline"}, "Stroke": {"Curve"},
    "SubPart": {"Shapes"}, "SymbolAttachment": {"Board"}, "SymbolAttribute": {"Text"},
    "SymbolShape": {"Shape"}, "SymbolText": {"Text"}, "Text2D": {"FontDefinition"},
}
TARGET_TYPES = {
    "Symbol": {"symbol"}, "Footprint": {"footprint"}, "Pin": {"pin"},
    "SymbolShape": {"circle", "rectangle", "polyline", "arc", "bezier"},
    "SymbolAttribute": {"property", "name", "number", "text"}, "SymbolText": {"text"},
    "FootprintAttribute": {"property", "fp_text"}, "FootprintText": {"fp_text"},
    "FootprintLine": {"fp_line", "fp_arc", "fp_circle", "fp_poly"}, "FootprintRegion": {"keepout", "zone", "fp_line", "fp_poly"},
    "FootprintImage": {"zone", "fp_poly"},
    "PadStack": {"gpadstack"}, "PadShape": {"regularpad", "theramlpad", "antipad", "circle", "rectangle", "square", "oval", "chamferedrect", "custom"},
}


def _children(node, key):
    return [n for n in node if isinstance(n, list) and n and n[0] == key]


def _one(node, key):
    found = _children(node, key)
    if len(found) != 1:
        raise ValueError("原生归属节点字段缺失或重复: " + key)
    return found[0]


def _objects(source_root):
    result = {}
    for node in source_root:
        identity = (node.findtext("ID") or "").strip()
        if identity:
            if identity in result:
                raise ValueError("源对象 ID 重复")
            result[identity] = node
    return result


def _active_objects(source_root, source_owner):
    objects = _objects(source_root)
    pending = [source_owner]
    if source_owner.tag == "Symbol" and not source_owner.findall("SubPart"):
        pending += [node for node in source_root if node.tag not in ("Symbol", "Footprint")]
    active = {}
    while pending:
        node = pending.pop()
        identity = (node.findtext("ID") or "").strip()
        if not identity:
            raise ValueError("活动源对象缺少 ID")
        if identity in active:
            continue
        active[identity] = node
        for declaration in node.iter():
            for field in REFERENCES.get(declaration.tag, ()):
                for reference in declaration.findall(field):
                    target = (reference.text or "").strip()
                    if target not in objects:
                        raise ValueError("活动语义对象的引用缺失: " + target)
                    pending.append(objects[target])
    return active, objects


def semantic_property_prefix(source_root, source_owner):
    active, _ = _active_objects(source_root, source_owner)
    keys = {node.findtext("Key", "") for node in active.values()
            if node.tag in ("SymbolAttribute", "FootprintAttribute")}
    prefix = PREFIX
    while any(key == prefix or key.startswith(prefix + "/") for key in keys):
        prefix += "_"
    return prefix


def _resolve_path(target, path):
    if not re.fullmatch(r"\$(?:/(?:0|[1-9][0-9]*))*", path):
        raise ValueError("语义 Target 路径编码非法")
    node = target
    for part in path.split("/")[1:]:
        index = int(part)
        if not isinstance(node, list) or index >= len(node):
            raise ValueError("语义 Target 路径不存在")
        node = node[index]
    if not isinstance(node, list) or not node:
        raise ValueError("语义 Target 必须指向原生节点")
    return node


def _point(source, field):
    return tuple(float(source.findtext(field + "/" + axis, "0")) for axis in ("X", "Y"))


def _close_values(actual, expected, label, tolerance=0.0000011):
    if len(actual) != len(expected) or any(not math.isfinite(float(a)) or abs(float(a) - b) > tolerance for a, b in zip(actual, expected)):
        raise ValueError("语义 Target 绑定了其它对象的" + label)


def _hidden(source):
    if source.tag == "SymbolShape":
        stroke = source.findtext("LineVisible", "true").strip() in ("false", "0") or source.findtext("LineColor", "").upper().endswith("00")
        fill = source.findtext("FillVisible", "true").strip() in ("false", "0") or source.findtext("FillStyle", "None") == "None" or source.findtext("FillColor", "").upper().endswith("00")
        return stroke and fill
    if source.tag in ("SymbolAttribute", "FootprintAttribute"):
        return source.findtext("ValueVisible", "true").strip() in ("false", "0") and source.findtext("KeyVisible", "false").strip() in ("false", "0")
    return source.tag == "SymbolText" and source.findtext("FillColor", "").upper().endswith("00")


def _empty_paste_shape(source, active, objects):
    if source.tag != "PadShape" or len(source.findall("Shape")) != 1:
        return False
    geometry = objects.get((source.findtext("Shape") or "").strip())
    if geometry is None or geometry.tag != "Rectangle":
        return False
    width, height = _number(geometry.findtext("Width", "0")), _number(geometry.findtext("Height", "0"))
    if width < 0 or height < 0 or (width != 0 and height != 0):
        return False
    used = False
    for node in active.values():
        for declaration in node.iter():
            for field in REFERENCES.get(declaration.tag, ()):
                for ref in declaration.findall(field):
                    if (ref.text or "").strip() != (source.findtext("ID") or "").strip():
                        continue
                    used = True
                    if declaration.tag != "LayerPadShape" or field != "RegularPad" or declaration.findtext("Layer") not in ("TopPasteMaskLayer", "BottomPasteMaskLayer"):
                        return False
    return used


def _bind_geometry(target, source, objects, cache):
    from verify_compatibility import verify_point_disk
    if verify_point_disk(target, source, objects):
        return
    geometry = objects.get(source.findtext("Shape"))
    if geometry is None:
        raise ValueError("语义 Target 的源几何缺失")
    if source.tag == "FootprintLine" and _linear_curve(geometry, objects):
        from verify_fidelity_fields import _source_outline
        if target[0] != "fp_line":
            raise ValueError("线段的 Target 类型错误")
        if geometry not in cache:
            points = _source_outline(source.findtext("Shape"), objects)
            segments = [(a[0], -a[1], b[0], -b[1]) for a, b in zip(points, points[1:])]
            cache[geometry] = segments, {tuple(round(v * 1000000) for v in segment) for segment in segments}
        segments, fast = cache[geometry]
        start, end = _one(target, "start")[1:], _one(target, "end")[1:]
        values = [float(v) for v in start + end]
        if len(values) != 4 or any(not math.isfinite(v) for v in values):
            raise ValueError("语义 Target 的线段坐标非法")
        if tuple(round(v * 1000000) for v in values) not in fast and not any(
                all(abs(actual - value) <= 0.0000011 for actual, value in zip(values, segment)) for segment in segments):
            raise ValueError("语义 Target 绑定了其它对象的线段")
    elif source.tag == "SymbolShape":
        if geometry.tag == "Circle2D":
            if target[0] != "circle":
                raise ValueError("圆的 Target 类型错误")
            _close_values(_one(target, "center")[1:], _point(geometry, "CenterPoint"), "圆心")
            _close_values(_one(target, "radius")[1:], (float(geometry.findtext("Radius")),), "半径")
        elif geometry.tag == "LineSegment2D":
            points = _children(_one(target, "pts"), "xy")
            if target[0] != "polyline" or len(points) != 2:
                raise ValueError("线段的 Target 类型或顶点数量错误")
            for point, field in zip(points, ("StartPoint", "EndPoint")):
                _close_values(point[1:], _point(geometry, field), "线段坐标")
        elif geometry.tag == "Rectangle" and target[0] == "rectangle":
            x, y = _point(geometry, "Position")
            start, end = _one(target, "start")[1:], _one(target, "end")[1:]
            if len(start) != 2 or len(end) != 2 or any(not math.isfinite(float(v)) for v in start + end):
                raise ValueError("矩形的 Target 坐标非法")
            a, b = [float(v) for v in start], [float(v) for v in end]
            _close_values((min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])),
                          (x, y - float(geometry.findtext("Height")), x + float(geometry.findtext("Width")), y), "矩形边界")


def _linear_curve(geometry, objects, depth=0, memo=None):
    if geometry is None or depth >= 128:
        return False
    if memo is None:
        memo = {}
    if geometry in memo:
        return memo[geometry]
    memo[geometry] = False
    if geometry.tag == "Polycurve2D":
        memo[geometry] = all(_linear_curve(objects.get((ref.text or "").strip()), objects, depth + 1, memo) for ref in geometry.findall("Curve"))
    elif geometry.tag == "Rectangle":
        from verify_rectangle_geometry import rectangle_curved
        memo[geometry] = not rectangle_curved(geometry)
    else:
        memo[geometry] = geometry.tag in ("LineSegment2D", "Rectangle", "NGON")
    return memo[geometry]


def _binding_count(source_owner, source, objects):
    from verify_symbol_fill import patterned
    if patterned(source):
        return None
    if source.tag in ('SymbolText', 'FootprintText'):
        from verify_embedded_fonts import subset_for
        if subset_for(objects.get(source.findtext('Text')), objects) is not None:
            return None
    if source.tag in ("Symbol", "Footprint", "PadStack"):
        return 1
    if source.tag in ("FootprintRegion", "PadShape"):
        return None
    if source.tag in ("Pin", "SymbolShape", "SymbolText"):
        parts = source_owner.findall("SubPart")
        return sum((ref.text or "").strip() == source.findtext("ID") for part in parts for ref in part.findall("Shapes")) if parts else 1
    if source.tag in ("FootprintText", "FootprintRegion", "FootprintLine"):
        count = sum((ref.text or "").strip() == source.findtext("ID") for ref in source_owner.findall("Shapes"))
        geometry = objects.get(source.findtext("Shape"))
        if source.tag == "FootprintLine":
            from verify_compatibility import point_curve_center
            if point_curve_center(source.findtext("Shape"), objects) is not None:
                width = float(source.findtext('LineWidth', '0'))
                if not math.isfinite(width) or width <= 0:
                    raise ValueError('点笔画必须有正有限线宽')
                return count
        if source.tag == "FootprintLine" and _linear_curve(geometry, objects):
            from functools import lru_cache
            @lru_cache(maxsize=None)
            def segments(node):
                if node.tag == "Polycurve2D":
                    return sum(segments(objects[(ref.text or "").strip()]) for ref in node.findall("Curve"))
                if node.tag == "Rectangle":
                    from verify_rectangle_geometry import rectangle_outline
                    return len(rectangle_outline(node)) - 1
                if node.tag == "LineSegment2D":
                    return int(_point(node, "StartPoint") != _point(node, "EndPoint"))
                return int(node.findtext("Sides")) if node.tag == "NGON" else 1
            total = count * segments(geometry)
            if not total:
                raise ValueError("活动线图形不能仅由源零长Line组成")
            return total
        return count if source.tag != "FootprintLine" else None
    return None


def _bind_target(target, source, objects, current_target, geometry_cache=None,
                 pin_name_attributes=(), pin_number_attributes=()):
    from verify_pin_names import expected_pin_name
    if target[0] not in TARGET_TYPES.get(source.tag, set()):
        raise ValueError("语义 Target 节点类型与源对象不一致: " + source.tag)
    if source.tag in ("Symbol", "Footprint"):
        if target is not current_target:
            raise ValueError("根语义不能绑定到子单元或其它根")
    elif source.tag == "Pin":
        for field, native in (("PinName", "name"), ("PinNumber", "number")):
            value = objects[source.findtext(field)].findtext("Value", "")
            if _one(target, native)[1] != (expected_pin_name(value) if native == "name" else value):
                raise ValueError("语义 Target 绑定了其它引脚标签")
        x, y = _point(source, "Location")
        at = _one(target, "at")[1:]
        _close_values(at[:2], (x, y), "引脚坐标")
        _close_values(at[2:], (float(source.findtext("Rotation", "0")) * 180 / math.pi,), "引脚角度", 0.00011)
    elif source.tag in ("SymbolAttribute", "FootprintAttribute"):
        if target[0] == "property":
            if target[1:3] != [source.findtext("Key", ""), source.findtext("Value", "")]:
                raise ValueError("语义 Target 绑定了其它属性")
        elif target[0] in ("name", "number"):
            value = source.findtext("Value", "")
            if target[1] != (expected_pin_name(value) if target[0] == "name" else value):
                raise ValueError("语义 Target 绑定了其它引脚属性")
        else:
            values = None
            if source.tag == "SymbolAttribute" and source.findtext("ID") in pin_name_attributes:
                value = source.findtext("Value", "")
                values = {expected_pin_name(value)}
                if source.findtext("ID") in pin_number_attributes:
                    values.add(value)
            _bind_text(target, source, objects, values)
    elif source.tag in ("SymbolText", "FootprintText"):
        _bind_text(target, source, objects)
    elif source.tag in ("SymbolShape", "FootprintLine"):
        _bind_geometry(target, source, objects, geometry_cache if geometry_cache is not None else {})
    elif source.tag == "PadStack":
        if _one(target, "name")[1] != (source.findtext("Name") or source.findtext("ID")):
            raise ValueError("语义 Target 绑定了其它焊盘栈")
    elif source.tag in ("FootprintRegion", "FootprintImage"):
        pass  # 区域可拆为多片，必须在完整Target集合上核对覆盖，不能逐片冒充完整源面。
    elif source.tag == "PadShape":
        from verify_pad_fields import pad_shape_targets
        if id(target) not in pad_shape_targets(current_target, source, objects):
            raise ValueError("焊盘形状Target绑定了其它栈、层或正负片角色")


def _bind_text(target, source, objects, values=None):
    text = objects.get(source.findtext("Text"))
    value = source.findtext("Value", "") if source.tag == "SymbolAttribute" else text.findtext("Text", "") if text is not None else ""
    if source.tag == "FootprintAttribute":
        from verify_footprint_attributes import footprint_text_value
        value = footprint_text_value(source, target[1], objects)
    if target[2 if target[0] == "fp_text" else 1] not in (values if values is not None else {value}):
        raise ValueError("语义 Target 绑定了其它文字内容")
    if text is not None:
        x, y = _point(text, "OriginPoint")
        angle = float(text.findtext("Rotation", "0")) * 180 / math.pi
        expected = (x, -y, angle) if target[0] == "fp_text" else (x, y, angle * 10)
        at = _one(target, "at")[1:]
        _close_values(at[:2], expected[:2], "文字坐标")
        _close_values(at[2:], expected[2:], "文字角度", 0.00011)


def verify_semantic_properties(target, source_root, source_owner):
    active, objects = _active_objects(source_root, source_owner)
    pin_name_attributes = {p.findtext("PinName") for p in active.values() if p.tag == "Pin"}
    pin_number_attributes = {p.findtext("PinNumber") for p in active.values() if p.tag == "Pin"}
    prefix = semantic_property_prefix(source_root, source_owner)
    fields, owners = _expected_fields(active, objects)
    expected_keys = {prefix + "/" + field for field in fields}
    expected_keys.update(prefix + "/" + stem + "/Target" for stem in owners)
    if fields:
        expected_keys.add(prefix + "/Version")
    found = {}
    business_keys = {node.findtext("Key", "") for node in active.values()
                     if node.tag in ("SymbolAttribute", "FootprintAttribute")}
    for prop in _children(target, "property"):
        if len(prop) < 3 or not isinstance(prop[1], str):
            raise ValueError("原生 property 缺少键值")
        if prop[1] != prefix and not prop[1].startswith(prefix + "/"):
            if re.match(r"^DISA\.Semantics_*/", prop[1]) and prop[1] not in business_keys:
                raise ValueError("语义 property 使用了其它根或错误碰撞前缀")
            continue
        if prop[1] in found or not isinstance(prop[2], str):
            raise ValueError("语义 property 键重复或值非法")
        if target[0] == "symbol" and "hide" not in _one(prop, "effects"):
            raise ValueError("GSYM 语义 property 必须隐藏")
        found[prop[1]] = prop[2]
    if set(found) != expected_keys:
        raise ValueError("逐根语义字段缺失、多余或对象归属被改变")
    if not fields:
        return prefix
    if found[prefix + "/Version"] != "1":
        raise ValueError("语义 property 版本非法")
    for field, (kind, expected) in fields.items():
        value = found[prefix + "/" + field]
        if kind == "number":
            if _number(value).hex() != expected.hex():
                raise ValueError("语义 property 数值被改变: " + field)
        elif kind == "subpart_target":
            from verify_structure_semantics import verify_subpart_target
            verify_subpart_target(value, expected, target, objects, _resolve_path)
        elif value != expected:
            raise ValueError("语义 property 值被改变: " + field)
    geometry_cache = {}
    for stem, source in owners.items():
        value = found[prefix + "/" + stem + "/Target"]
        if value == "-":
            if source.tag in ('SymbolAttribute', 'FootprintAttribute'):
                raise ValueError('隐藏属性仍须绑定承载其值的目标对象')
            from verify_compatibility import empty_graphic_fill
            if not _hidden(source) and not _empty_paste_shape(source, active, objects) and not empty_graphic_fill(source, objects):
                raise ValueError("可见或电气制造对象不能省略 Target 归属")
            continue
        paths = value.split(" ")
        if not paths or any(not path for path in paths) or len(set(paths)) != len(paths):
            raise ValueError("语义 Target 为空、重复或分隔符非法")
        count = _binding_count(source_owner, source, objects)
        if count is not None and len(paths) != count:
            raise ValueError("语义 Target 丢失或增加源对象的使用位置")
        natives = [_resolve_path(target, path) for path in paths]
        from verify_symbol_fill import patterned, verify_pattern_uses
        if patterned(source):
            verify_pattern_uses(target, natives, source_owner, source, objects)
            continue
        if source.tag in ('SymbolText', 'FootprintText', 'SymbolAttribute', 'FootprintAttribute'):
            from verify_embedded_fonts import subset_for, verify_glyph_uses
            if subset_for(objects.get(source.findtext('Text')), objects) is not None:
                verify_glyph_uses(target, natives, source_owner, source, objects)
                for native in natives:
                    if native[0] in ('text', 'fp_text'):
                        if source.tag in ('SymbolText', 'FootprintText'):
                            _bind_text(native, source, objects)
                if source.tag in ('SymbolText', 'FootprintText'):
                    continue
                paths = [path for path, native in zip(paths, natives) if native[0] in ('property', 'text', 'fp_text', 'name', 'number')]
        if source.tag == "FootprintRegion":
            from verify_region_fields import verify_region_group
            verify_region_group(natives, source, objects)
        elif source.tag == "FootprintImage":
            from verify_image_fields import verify_image_group
            verify_image_group(natives, source, objects)
        elif source.tag == "PadShape":
            from verify_pad_fields import pad_shape_targets
            if {id(node) for node in natives} != pad_shape_targets(target, source, objects):
                raise ValueError("焊盘形状Target遗漏或增加制造层使用位置")
        elif source.tag in ("FootprintLine", "SymbolShape"):
            from verify_rectangle_geometry import verify_rectangle_targets
            uses = sum((ref.text or "").strip() == source.findtext("ID") for ref in
                       (source_owner.findall("Shapes") if source.tag == "FootprintLine" else
                        [ref for part in source_owner.findall("SubPart") for ref in part.findall("Shapes")]))
            verify_rectangle_targets(natives, source, objects, uses or 1)
        for path in paths:
            native = _resolve_path(target, path)
            _bind_target(native, source, objects, target, geometry_cache, pin_name_attributes, pin_number_attributes)
            if source.tag == "FootprintAttribute" and native[0] == "fp_text":
                from verify_text_styles import footprint_text_roles
                kinds = {kind for owner, kind in footprint_text_roles(source_owner, objects)
                         if owner.findtext("ID") == source.findtext("ID")}
                if native[1] not in kinds:
                    raise ValueError("封装属性 Target 绑定了错误的标准或 user 文字角色")
            if source.tag == "SymbolAttribute" and native[0] in ("name", "number"):
                parent = _resolve_path(target, path.rsplit("/", 1)[0])
                field = "PinName" if native[0] == "name" else "PinNumber"
                candidates = [p for p in active.values() if p.tag == "Pin" and p.findtext(field) == source.findtext("ID")]
                matched = False
                for pin in candidates:
                    try:
                        _bind_target(parent, pin, objects, target)
                        matched = True
                    except ValueError:
                        pass
                if not matched:
                    raise ValueError("引脚属性 Target 归属到其它引脚或错误标签角色")
    if any('/EmbeddedFont/' in field or field.endswith('/FillStyle') for field in fields):
        from verify_embedded_fonts import verify_graphic_ownership
        verify_graphic_ownership(target, prefix, _resolve_path)
    return prefix
