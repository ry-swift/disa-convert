"""按源有序边界独立核对实心多边形焊盘，保留凹口而非仅比较凸包。"""
import math


def source_polygon(node, objects):
    from verify_region_geometry import source_outline, closed
    from verify_curve_topology import validate_target_ring
    if node.findall("Hole"):
        raise ValueError("首版多边形焊盘不支持内洞")
    reference = node.findtext("Outline", "").strip()
    budget = [8000000]

    def linear(ref, depth=0):
        budget[0] -= 1
        if depth >= 128 or budget[0] < 0:
            raise ValueError("多边形焊盘引用超过预算")
        value = objects[ref]
        if value.tag in ("LineSegment2D", "NGON"):
            return
        if value.tag == "Rectangle":
            from verify_rectangle_geometry import rectangle_parameters
            _, _, x, y, corners = rectangle_parameters(value)
            if x and y and "Elliptic" in corners:
                raise ValueError("首版不支持曲线边界")
            return
        if value.tag != "Polycurve2D":
            raise ValueError("首版不支持曲线边界")
        for child in value.findall("Curve"):
            linear((child.text or "").strip(), depth + 1)

    linear(reference)
    points = closed(source_outline(reference, objects, explicit_closed=True))
    validate_target_ring(points)
    return points


def native_polygon(node):
    from verify_pad_fields import one, children
    from verify_curve_topology import validate_target_ring
    allowed = {"name", "offsetX", "offsetY", "gr_line"}
    if node[0] != "custom" or any(not isinstance(v, list) or not v or v[0] not in allowed for v in node[1:]):
        raise ValueError("多边形焊盘原生字段非法")
    if not one(node, "name", 2)[1]:
        raise ValueError("多边形焊盘缺少名称")

    def raw(values):
        numbers = tuple(float(v) for v in values)
        if any(not math.isfinite(v) or not v.is_integer() or abs(v) > 2e15 for v in numbers):
            raise ValueError("多边形焊盘坐标必须为有限制造整数")
        return tuple(v / 1000000 for v in numbers)

    offset = raw((one(node, "offsetX", 2)[1], one(node, "offsetY", 2)[1]))
    points = []
    for edge in children(node, "gr_line"):
        if len(edge) != 4 or float(one(edge, "width", 2)[1]) != 0:
            raise ValueError("多边形焊盘边界必须为零宽线段")
        a, b = raw(one(edge, "start", 3)[1:]), raw(one(edge, "end", 3)[1:])
        a, b = (a[0], -a[1]), (b[0], -b[1])
        if points and points[-1] != a:
            raise ValueError("原生多边形边界断裂")
        points.extend((a, b) if not points else (b,))
    validate_target_ring(points)
    return [(x + offset[0], y - offset[1]) for x, y in points]


def compare_polygon(actual, expected, target_at, source_at):
    from verify_pad_fields import rotate
    if actual[0] != "custom" or expected[0] != "custom":
        raise ValueError("多边形焊盘被替换为其他形状")

    def placed(points, at):
        return [(at[0] + p[0], at[1] + p[1]) for p in (rotate(v, at[2]) for v in points[:-1])]

    target = placed(native_polygon(actual), target_at)
    source = placed(expected[1], source_at)
    if len(target) != len(source):
        raise ValueError("多边形焊盘边数改变")
    # 环起点和绕向可变；逐边对应限制整个凹多边形，不采用支撑函数的凸包等价。
    budget = 8000000
    for step in (1, -1):
        for start, point in enumerate(target):
            budget -= 1
            if budget < 0:
                raise ValueError("多边形回读超过工作预算")
            if math.dist(point, source[0]) > 0.001:
                continue
            for i, value in enumerate(source):
                budget -= 1
                if budget < 0:
                    raise ValueError("多边形回读超过工作预算")
                if math.dist(target[(start + step * i) % len(target)], value) > 0.001:
                    break
            else:
                return
    raise ValueError("多边形焊盘完整边界或凹口与源不一致")
