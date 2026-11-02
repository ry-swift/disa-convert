"""从源几何独立核对焊盘全局轮廓；允许等价的栈锚点与局部角重基准。"""
import math
from verify_rectangle_geometry import rectangle_parameters
from verify_pad_layer_roles import merged_layer_roles
from verify_legacy_pad_origin import pad_source_shape
from verify_rounded_pad import compare_rounded

COPPER = {"TopLayer": ("BEGIN LAYER",), "BottomLayer": ("END LAYER",),
          "InnerLayer": ("DEFAULT INTERNAL",),
          "MultipleLayer": ("BEGIN LAYER", "DEFAULT INTERNAL", "END LAYER")}
MASK = {"TopSolderMaskLayer": "mask_solder_top", "BottomSolderMaskLayer": "mask_solder_bottom",
        "TopPasteMaskLayer": "mask_past_top", "BottomPasteMaskLayer": "mask_past_bottom"}
ROLES = {"RegularPad": "regularpad", "ThermalPad": "theramlpad", "AntiPad": "antipad"}


def children(node, key):
    return [n for n in node if isinstance(n, list) and n and n[0] == key]


def one(node, key, size=None):
    found = children(node, key)
    if len(found) != 1 or (size is not None and len(found[0]) != size):
        raise ValueError("制造字段缺失、重复或维度错误: " + key)
    return found[0]


def close(actual, expected, label, tolerance=0.00011):
    if not math.isfinite(float(actual)) or not math.isfinite(expected) or abs(float(actual) - expected) > tolerance:
        raise ValueError(label + "与源几何不一致")


def point(node, field):
    return tuple(float(node.findtext(field + "/" + axis, "0")) for axis in ("X", "Y"))


def rotate(vector, angle):
    x, y = vector
    return x * math.cos(angle) - y * math.sin(angle), x * math.sin(angle) + y * math.cos(angle)


def straight_extent(reference, objects, depth=0, budget=None):
    budget = [8000000] if budget is None else budget
    budget[0] -= 1
    if depth >= 128 or budget[0] < 0:
        raise ValueError("独立直线Stroke展开超过预算")
    node = objects[reference]
    if node.tag == "LineSegment2D":
        return point(node, "StartPoint"), point(node, "EndPoint")
    if node.tag != "Polycurve2D":
        raise ValueError("独立Stroke仅支持共线线段组合")
    points = []
    for ref in node.findall("Curve"):
        a, b = straight_extent((ref.text or "").strip(), objects, depth + 1, budget)
        if points and math.dist(points[-1], a) > 1e-9:
            raise ValueError("源Stroke线段不连续")
        points.extend((a, b) if not points else (b,))
    if not points:
        raise ValueError("源Stroke曲线为空")
    start = points[0]
    end = next((p for p in points[1:] if p != start), start)
    length = math.dist(start, end)
    if length == 0:
        raise ValueError("源Stroke退化为点")
    axis = (end[0] - start[0]) / length, (end[1] - start[1]) / length
    if any(abs((p[0] - start[0]) * axis[1] - (p[1] - start[1]) * axis[0]) > 1e-9 for p in points):
        raise ValueError("源Stroke不是共线组合")
    ordered = sorted(points, key=lambda p: (p[0] - start[0]) * axis[0] + (p[1] - start[1]) * axis[1])
    return ordered[0], ordered[-1]


def source_shape(node, objects, approximate_regular_pad=False):
    if node.tag == "Polygon2D":
        from verify_polygon_pad import source_polygon
        return "custom", source_polygon(node, objects), (0, 0), 0.0
    if node.tag == "Circle2D":
        diameter = float(node.findtext("Radius")) * 2
        return "circle", (diameter, diameter), point(node, "CenterPoint"), 0.0
    if node.tag == "Rectangle":
        width, height, x, y, corners = rectangle_parameters(node)
        angle = float(node.findtext("Rotation", "0"))
        shift = rotate((width / 2, -height / 2), angle)
        origin = point(node, "Position")
        if x and y and any(corners):
            if x == y and corners == ("LineSgement",) * 4:
                return "chamferedrect", (width, height, x), (origin[0] + shift[0], origin[1] + shift[1]), angle
            if x == y == min(width, height) / 2 and corners == ("Elliptic",) * 4:
                return "circle" if width == height else "oval", (width, height), (origin[0] + shift[0], origin[1] + shift[1]), angle
            if approximate_regular_pad and x == y and corners == ("Elliptic",) * 4:
                return "rounded_rectangle", (width, height, x), (origin[0] + shift[0], origin[1] + shift[1]), angle
            raise ValueError("独立回读尚未实现此原生倒角焊盘")
        return "rectangle", (width, height), (origin[0] + shift[0], origin[1] + shift[1]), angle
    if node.tag == "Stroke":
        start, end = straight_extent(node.findtext("Curve", "").strip(), objects)
        width = float(node.findtext("Width"))
        length = math.dist(start, end)
        return "oval", (length + width, width), ((start[0] + end[0]) / 2, (start[1] + end[1]) / 2), math.atan2(end[1] - start[1], end[0] - start[0])
    raise ValueError("独立回读尚未实现此焊盘几何: " + node.tag)


def native_shape(node):
    kind = "rectangle" if node[0] == "square" else node[0]
    allowed = {"diameter", "offsetX", "offsetY"} if kind == "circle" else {"width", "height", "offsetX", "offsetY"}
    if kind == "chamferedrect":
        allowed |= {"radius", "tl", "tr", "bl", "br"}
    if any(not isinstance(field, list) or not field or field[0] not in allowed for field in node[1:]):
        raise ValueError("制造形状包含未验证的额外变换或几何字段")
    if kind == "circle":
        diameter = float(one(node, "diameter", 2)[1]) / 1000000
        size = diameter, diameter
    elif kind in ("rectangle", "oval", "chamferedrect"):
        size = tuple(float(one(node, field, 2)[1]) / 1000000 for field in ("width", "height"))
        if kind == "chamferedrect":
            radius = float(one(node, "radius", 2)[1]) / 1000000
            if any(one(node, corner, 2)[1] != "true" for corner in ("tl", "tr", "bl", "br")) or not 0 < radius <= min(size) / 2:
                raise ValueError("原生切角半径或四角标记不属于已核对的子集")
            size += radius,
    else:
        raise ValueError("目标制造形状未知")
    center = []
    for key, sign in (("offsetX", 1), ("offsetY", -1)):
        values = children(node, key)
        if len(values) > 1 or values and len(values[0]) != 2:
            raise ValueError("目标制造偏移重复或缺维度")
        center.append(sign * float(values[0][1]) / 1000000 if values else 0.0)
    if any(not math.isfinite(v) or v <= 0 for v in size) or any(not math.isfinite(v) for v in center):
        raise ValueError("目标制造几何非法")
    return kind, size, tuple(center), 0.0


def support(kind, size, angle, direction):
    axis = rotate(direction, -angle)
    if kind == "circle":
        return size[0] / 2
    if kind == "rectangle":
        return abs(axis[0]) * size[0] / 2 + abs(axis[1]) * size[1] / 2
    if kind == "rounded_rectangle":
        return abs(axis[0]) * (size[0] / 2 - size[2]) + abs(axis[1]) * (size[1] / 2 - size[2]) + size[2]
    if kind == "chamferedrect":
        return abs(axis[0]) * size[0] / 2 + abs(axis[1]) * size[1] / 2 - size[2] * min(map(abs, axis))
    radius = min(size) / 2
    return radius + (abs(axis[0]) * max(0, size[0] - size[1]) + abs(axis[1]) * max(0, size[1] - size[0])) / 2


def _support_terms(kind, size, angle):
    if kind == "circle":
        return [], size[0] / 2
    if kind == "rectangle":
        return [rotate((size[0] / 2, 0), angle), rotate((0, size[1] / 2), angle)], 0
    if kind == "rounded_rectangle":
        return [rotate((size[0] / 2 - size[2], 0), angle), rotate((0, size[1] / 2 - size[2]), angle)], size[2]
    if kind == "chamferedrect":
        radius = size[2]
        return [rotate(vector, angle) for vector in ((size[0] / 2 - radius, 0),
                (0, size[1] / 2 - radius), (radius / 2, radius / 2), (radius / 2, -radius / 2))], 0
    half_line = abs(size[0] - size[1]) / 2
    return [rotate((half_line, 0) if size[0] >= size[1] else (0, half_line), angle)], min(size) / 2


def contour_error(actual_kind, actual_size, actual_angle, source_kind, source_size, source_angle, delta):
    """支撑函数在轴法向之间为线性三角式；检验端点及解析驻点得到整周最坏误差。"""
    if any(not math.isfinite(value) for value in (*actual_size, actual_angle, *source_size, source_angle, *delta)):
        raise ValueError("制造轮廓或全局位置含非有限值")
    actual, ar = _support_terms(actual_kind, actual_size, actual_angle)
    expected, er = _support_terms(source_kind, source_size, source_angle)
    terms = [(v, 1) for v in actual] + [(v, -1) for v in expected]
    events = {0.0, 2 * math.pi}
    for (x, y), _ in terms:
        if x or y:
            angle = math.atan2(y, x) + math.pi / 2
            events.update((angle % (2 * math.pi), (angle + math.pi) % (2 * math.pi)))
    events = sorted(events)
    maximum = 0.0
    for low, high in zip(events, events[1:]):
        middle = (low + high) / 2
        vector = list(delta)
        for (x, y), weight in terms:
            sign = 1 if x * math.cos(middle) + y * math.sin(middle) >= 0 else -1
            vector[0] += sign * weight * x
            vector[1] += sign * weight * y
        candidates = [low, high]
        direction = math.atan2(vector[1], vector[0])
        for candidate in (direction % (2 * math.pi), (direction + math.pi) % (2 * math.pi)):
            if low <= candidate <= high:
                candidates.append(candidate)
        for angle in candidates:
            value = delta[0] * math.cos(angle) + delta[1] * math.sin(angle) + ar - er
            value += sum(weight * abs(x * math.cos(angle) + y * math.sin(angle)) for (x, y), weight in terms)
            maximum = max(maximum, abs(value))
    return maximum
def compare_shapes(actual, expected, target_at=(0, 0, 0), source_at=(0, 0, 0)):
    if expected[0] == "legacy_rounded_rectangle":
        return compare_rounded(actual, expected, target_at, source_at)
    if expected[0] == "thermal_custom":
        from verify_thermal_pad import compare_thermal
        return compare_thermal(actual, expected[1], target_at, source_at)
    if actual[0] == "custom" or expected[0] == "custom":
        from verify_polygon_pad import compare_polygon
        compare_polygon(actual, expected, target_at, source_at)
        return
    actual_kind, actual_size, actual_center, actual_angle = native_shape(actual)
    kind, size, center, angle = expected
    approximated = kind == "rounded_rectangle"
    expected_kind = ("circle" if size[0] == size[1] else "oval") if approximated else kind
    if actual_kind != expected_kind:
        raise ValueError("制造轮廓类型被改变")
    source_shift, target_shift = rotate(center, source_at[2]), rotate(actual_center, target_at[2])
    delta = tuple(target_at[axis] + target_shift[axis] - source_at[axis] - source_shift[axis] for axis in (0, 1))
    error = contour_error(actual_kind, actual_size, target_at[2] + actual_angle, kind, size, source_at[2] + angle, delta)
    close(error, 0, "制造整周轮廓最大误差", 0.005 if approximated else 0.001)
def shape_child(node):
    shapes = [n for n in node if isinstance(n, list) and n and n[0] in ("circle", "rectangle", "square", "oval", "chamferedrect", "custom")]
    if len(shapes) != 1:
        raise ValueError("制造角色缺少唯一形状")
    return shapes[0]


def unique_nodes(nodes, field):
    result = {}
    for node in nodes:
        key = one(node, field, 2)[1]
        if key in result:
            raise ValueError("制造对象或层名称重复")
        result[key] = node
    return result


def layer_pairs(source_stack, native_stack, objects):
    native_layers = unique_nodes(children(native_stack, "design_layer"), "name")
    masks = unique_nodes(children(native_stack, "mask_layer"), "type")
    for name, node in native_layers.items():
        metadata = {"BEGIN LAYER": (0, "TOP", 0), "DEFAULT INTERNAL": (1, "", -1), "END LAYER": (2, "BOTTOM", 127)}
        if name not in metadata:
            raise ValueError("目标制造铜层未知")
        layer, mapped_name, mapped_layer = metadata[name]
        close(one(node, "layer", 2)[1], layer, "制造铜层序号", 0)
        close(one(node, "mappedlayer", 2)[1], mapped_layer, "制造映射层", 0)
        if one(node, "mappedname", 2)[1] != mapped_name:
            raise ValueError("制造映射层名称被改变")
    expected_layers, expected_masks, result = set(), set(), []
    for name, source_roles in merged_layer_roles(source_stack, ROLES, COPPER):
        native = [native_layers.get(key) for key in COPPER.get(name, ())]
        if name in COPPER:
            expected_layers.update(COPPER[name])
        elif name in MASK:
            if any(role != "RegularPad" for role in source_roles):
                raise ValueError("非铜层热焊或隔离角色尚无独立回读映射")
            native = [masks.get(MASK[name])]
        else:
            raise ValueError("源制造层没有独立回读映射")
        expected_roles = set()
        empty_paste = False
        for source_role, target_role in ROLES.items():
            ref = source_roles.get(source_role, "")
            if not ref:
                continue
            shape = objects[ref]
            geometries = shape.findall("Shape")
            if source_role == "ThermalPad" and geometries and all(objects[(g.text or "").strip()].tag == "Polygon2D" for g in geometries):
                from verify_thermal_pad import source_thermal
                expected = ("thermal_custom", source_thermal(shape, objects), (0, 0), 0)
            elif len(geometries) != 1:
                raise ValueError("独立回读尚未实现复合焊盘")
            else:
                geometry = objects[(geometries[0].text or "").strip()]
                expected = pad_source_shape(source_stack, geometry, objects, source_role == "RegularPad")
            if expected[0] != "custom" and name in ("TopPasteMaskLayer", "BottomPasteMaskLayer") and min(expected[1]) == 0:
                empty_paste = True
                continue
            expected_roles.add(target_role)
            if name in MASK:
                expected_masks.add(MASK[name])
            if any(n is None for n in native):
                raise ValueError("焊盘制造层丢失")
            for native_layer in native:
                owner = native_layer if name in MASK else one(native_layer, target_role)
                result.append((shape, shape_child(owner), owner, expected))
        if name in COPPER:
            for native_layer in native:
                if native_layer is None:
                    raise ValueError("铜层丢失")
                roles = {key for key in ROLES.values() if children(native_layer, key)}
                if "regularpad" not in expected_roles:
                    if one(native_layer, "regularpad") != ["regularpad", ["none"]]:
                        raise ValueError("无常规焊盘的源层被增加正片形状")
                    roles.remove("regularpad")
                if roles != expected_roles:
                    raise ValueError("制造层正负片角色被增加或删除")
        elif empty_paste and masks.get(MASK[name]) is not None:
            raise ValueError("空锡膏开口被增加")
    if set(native_layers) != expected_layers:
        raise ValueError("制造铜层被增加或删除")
    if set(masks) != expected_masks:
        raise ValueError("制造掩膜层被增加或删除")
    return result


def source_pad_at(pad):
    return *point(pad, "Location"), float(pad.findtext("Rotation", "0"))


def target_pad_at(pad):
    at = one(pad, "at", 4)
    result = float(at[1]), -float(at[2]), math.radians(float(at[3]))
    if any(not math.isfinite(value) for value in result):
        raise ValueError("目标焊盘位置必须有限")
    return result


def verify_drill(stack, native, objects, source_at, target_at):
    drills = stack.findall("Drill")
    actuals = children(native, "drill")
    if len(drills) != len(actuals) or len(drills) > 1:
        raise ValueError("钻孔被增加、删除或重复")
    if not drills:
        if one(native, "type", 2)[1] != "smd":
            raise ValueError("无孔制造栈被改为有孔类型")
        return
    drill, actual = drills[0], actuals[0]
    positions = drill.findall("DrillArray")
    hole = objects[drill.findtext("HoleShape", "").strip()]
    if len(positions) != 1 or hole.tag not in ("Circle2D", "Rectangle"):
        raise ValueError("独立回读仅支持单个圆孔、长圆槽孔或矩形孔")
    kind, size, origin, angle = source_shape(hole, objects)
    types = {"circle": 0, "oval": 1, "rectangle": 3}
    if kind not in types or any(not math.isfinite(value) or value <= 0 for value in size):
        raise ValueError("钻孔不属于已取证的原生孔形")
    if one(native, "type", 2)[1] != ("through-pin" if kind == "circle" else "slot"):
        raise ValueError("有孔制造栈类型被改变")
    center = origin[0] + float(positions[0].findtext("X", "0")), origin[1] + float(positions[0].findtext("Y", "0"))
    shift = rotate(center, source_at[2])
    delta = tuple(target_at[axis] - source_at[axis] - shift[axis] for axis in (0, 1))
    raw_size = tuple(float(value) for value in one(actual, "size", 3)[1:])
    if any(not math.isfinite(value) or value <= 0 or not value.is_integer() for value in raw_size):
        raise ValueError("原生孔尺寸必须为正制造整数")
    actual_size = tuple(value / 1000000 for value in raw_size)
    if kind == "circle" and actual_size[0] != actual_size[1]:
        raise ValueError("原生圆孔必须等径")
    error = contour_error(kind, actual_size, target_at[2], kind, size, source_at[2] + angle, delta)
    close(error, 0, "钻孔中心、角度与尺寸总轮廓误差", 0.001)
    plated = 1 if drill.findtext("Plated", "true").strip() in ("false", "0") else 0
    close(one(actual, "plating", 2)[1], plated, "孔金属化", 0)
    close(one(actual, "type", 2)[1], types[kind], "钻孔类型", 0)
    for field in ("positive", "negative"):
        close(one(actual, field, 2)[1], 0, "钻孔附加补偿", 0)


def verify_padstack_fields(tree, footprint, objects):
    stacks = unique_nodes(children(tree, "gpadstack"), "name")
    pads = children(tree, "pad")
    references = footprint.findall("Pad")
    if len(pads) != len(references):
        raise ValueError("焊盘数量不一致")
    remaining = list(pads)
    used_stacks = set()
    for reference in references:
        source = objects[(reference.text or "").strip()]
        stack = objects[source.findtext("PadStack", "").strip()]
        name = stack.findtext("Name") or stack.findtext("ID")
        candidates = [pad for pad in remaining if len(pad) > 2 and pad[2] == source.findtext("PadNumber", "") and one(pad, "padstack_name", 2)[1] == name]
        matched = None
        for pad in candidates:
            native = stacks.get(name)
            if native is None:
                continue
            try:
                close(one(native, "units", 2)[1], 5, "制造栈单位", 0)
                a, b = source_pad_at(source), target_pad_at(pad)
                for _, actual, _, expected in layer_pairs(stack, native, objects):
                    compare_shapes(actual, expected, b, a)
                verify_drill(stack, native, objects, a, b)
                matched = pad
                break
            except ValueError:
                continue
        if matched is None:
            raise ValueError("焊盘锚点、旋转、制造轮廓、层或钻孔与源不一致")
        remaining.remove(matched)
        used_stacks.add(name)
    if remaining or set(stacks) != used_stacks:
        raise ValueError("额外焊盘或未使用制造栈")


def pad_shape_targets(tree, source_shape_node, objects):
    result = set()
    for stack in objects.values():
        if stack.tag != "PadStack":
            continue
        name = stack.findtext("Name") or stack.findtext("ID")
        native = next((s for s in children(tree, "gpadstack") if one(s, "name", 2)[1] == name), None)
        if native is None:
            continue
        for shape, actual, owner, _ in layer_pairs(stack, native, objects):
            if shape is source_shape_node:
                result.add(id(owner) if owner[0] in ROLES.values() else id(actual))
    return result


def verify_pad_shape(actual, source, objects=None):
    compare_shapes(actual, source_shape(source, objects or {}))
