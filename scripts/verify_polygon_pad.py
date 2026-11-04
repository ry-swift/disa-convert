"""按源有序边界独立核对实心多边形焊盘，保留凹口而非仅比较凸包。"""
import math


def source_polygon(node, objects, allow_curves=False):
    from verify_region_geometry import source_outline, closed
    from verify_curve_topology import validate_target_ring
    if node.findall("Hole"):
        raise ValueError("常规多边形焊盘尚无已验证的内洞表达")
    reference = node.findtext("Outline", "").strip()
    if not allow_curves:
        pending, visited = [reference], 0
        while pending:
            value = objects[pending.pop()]
            visited += 1
            if visited > 8000000:
                raise ValueError('负片轮廓引用超过预算')
            if value.tag == 'Polycurve2D':
                pending.extend((r.text or '').strip() for r in value.findall('Curve'))
            elif value.tag == 'Rectangle':
                from verify_rectangle_geometry import rectangle_curved
                if rectangle_curved(value):
                    raise ValueError('曲边负片尚无已验证表达')
            elif value.tag not in ('LineSegment2D', 'NGON'):
                raise ValueError('曲边负片尚无已验证表达')
    points = closed(source_outline(reference, objects, reference_error=0.000005, explicit_closed=True))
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


def expected_outline(expected):
    from xml.etree.ElementTree import Element, SubElement
    from verify_rectangle_geometry import rectangle_outline
    from verify_pad_fields import rotate
    kind, size, center, angle = expected
    if kind == "custom":
        points = size
    elif kind in ("rectangle", "circle", "oval", "rounded_rectangle", "chamferedrect"):
        width, height = size[:2]
        node = Element('Rectangle')
        for key, value in (('Width', width), ('Height', height)):
            SubElement(node, key).text = str(value)
        origin = SubElement(node, 'Position')
        SubElement(origin, 'X').text = str(-width / 2)
        SubElement(origin, 'Y').text = str(height / 2)
        if kind != 'rectangle':
            radius = size[2] if len(size) == 3 else min(width, height) / 2
            for key in ('ChamferX', 'ChamferY'):
                SubElement(node, key).text = str(radius)
            for key in ('ChamferUL', 'ChamferUR', 'ChamferLR', 'ChamferLL'):
                SubElement(node, key).text = 'LineSgement' if kind == 'chamferedrect' else 'Elliptic'
        points = rectangle_outline(node, 0.000005)
    else:
        raise ValueError('常规焊盘缺少独立轮廓: ' + kind)
    return [(center[0] + p[0], center[1] + p[1]) for p in (rotate(v, angle) for v in points)]


def compare_polygon(actual, expected, target_at, source_at):
    from verify_pad_fields import rotate
    from verify_region_geometry import verify_coverage
    if actual[0] != 'custom':
        raise ValueError('多边形焊盘被替换为其他形状')

    def placed(points, at):
        return [(at[0] + p[0], at[1] + p[1]) for p in (rotate(v, at[2]) for v in points)]

    target = placed(native_polygon(actual), target_at)
    source = placed(expected_outline(expected), source_at)
    # 独立细采样后比较完整差异条带；曲边分段数不同仍须保持凹口、边界和面覆盖。
    verify_coverage(source, [], [target], curved=True, curved_tolerance=0.001 - 0.000005)


def compare_stroke_polygon(actual, source, target_at, source_at):
    from verify_pad_fields import rotate
    from verify_stroke_face import stroke_faces
    from verify_region_geometry import verify_coverage
    if actual[0] != 'custom':
        raise ValueError('弯曲Stroke焊盘被替换为其他形状')

    def placed(points, at):
        return [(at[0] + p[0], at[1] + p[1]) for p in (rotate(v, at[2]) for v in points)]

    reference_error = .000025
    faces = [(placed(outline, source_at), [placed(hole, source_at) for hole in holes])
             for outline, holes in stroke_faces(*source, reference_error)]
    target = placed(native_polygon(actual), target_at)
    verify_coverage([], [], [target], curved=True, curved_tolerance=.001 - reference_error,
                    source_faces=faces, union_sources=True)
