"""区域面的独立几何回读：源轮廓、原生边界与分片覆盖集合。"""
import math
from fractions import Fraction
from verify_pad_fields import children, one, close, point
from verify_rectangle_geometry import rectangle_outline, rectangle_curved, has_curved_rectangle
from verify_region_band import difference_intervals, verify_difference_strip, exact_intersection, exact_substrips
from verify_region_sweep import edge_pairs, PolygonProfiles, EdgeIndex


# 独立参考误差必须从0.001mm合同扣除，不能与目标误差相加后放宽验收。
REFERENCE_ERROR = 0.000025


def region_reference_error(polygon, objects):
    return 0.000005 if has_curved_rectangle(polygon, objects) else REFERENCE_ERROR


def source_outline(reference, objects, depth=0, budget=None, reference_error=None, explicit_closed=False,
                   closed_context=False):
    budget = [8000000] if budget is None else budget
    if explicit_closed:
        values = source_outline(reference, objects, depth, budget, reference_error, closed_context=True)
        from verify_curve_topology import normalize_reference
        return normalize_reference(values, reference, objects, auto_close=True)[0]
    budget[0] -= 1
    if budget[0] < 0 or depth >= 128 or reference not in objects:
        raise ValueError("独立区域轮廓展开超过预算或引用缺失")
    node = objects[reference]
    if node.tag == "LineSegment2D":
        from verify_curve_topology import validate_line_precision
        start, end = point(node, "StartPoint"), point(node, "EndPoint")
        validate_line_precision(start, end)
        return [start, end]
    if node.tag == "Rectangle":
        return rectangle_outline(node, reference_error or 0.00005)
    if node.tag == "NGON":
        count = int(node.findtext("Sides"))
        if not 3 <= count <= 100:
            raise ValueError("正多边形边数非法")
        radius, angle = float(node.findtext("Radius")), float(node.findtext("Rotation", "0"))
        if node.findtext("IsCircumscribed", "false").strip() in ("false", "0"):
            radius /= math.cos(math.pi / count)
        x, y = point(node, "CenterPoint")
        values = [(x + radius * math.cos(angle + 2 * math.pi * i / count), y + radius * math.sin(angle + 2 * math.pi * i / count)) for i in range(count)]
        return values + values[:1]
    if node.tag == "Polycurve2D":
        from verify_curve_source import curve_endpoint_source
        from verify_curve_topology import endpoint_bound, source_anchor
        values = []
        end_scale = None
        end_anchor = None
        for ref in node.findall("Curve"):
            child = (ref.text or "").strip()
            segment = source_outline(child, objects, depth + 1, budget, reference_error, closed_context=closed_context)
            source_noop = objects[child].tag == "LineSegment2D" and segment[0] == segment[-1]
            source_noop = source_noop or len(segment) == 1
            if values:
                next_scale, _ = curve_endpoint_source(child, objects, True, budget)
                next_anchor = source_anchor(child, objects, True, budget)
                if end_anchor is not None and next_anchor is not None and end_anchor != next_anchor:
                    if closed_context:
                        end_anchor = None if end_scale is not None else end_anchor
                        next_anchor = None if next_scale is not None else next_anchor
                    if end_anchor is not None and next_anchor is not None:
                        raise ValueError("有序曲线的可证精确源锚点冲突")
                anchor = end_anchor if end_anchor is not None else next_anchor
                if anchor is None:
                    anchor = values[-1] if next_scale is not None else segment[0]
                before, after = math.dist(values[-1], anchor), math.dist(segment[0], anchor)
                if before and (end_scale is None or before > endpoint_bound(end_scale)):
                    raise ValueError("前端点不能在自身计算误差界内对齐源锚")
                if after and (next_scale is None or after > endpoint_bound(next_scale)):
                    raise ValueError("后端点不能在自身计算误差界内对齐源锚")
                if before and len(values) > 1 and values[-2] == anchor:
                    raise ValueError("源接缝对齐会压塌前一非零边")
                if after and len(segment) > 1 and segment[1] == anchor:
                    raise ValueError("源接缝对齐会压塌后一非零边")
                values[-1] = anchor
            if source_noop:
                if not values:
                    values.append(segment[0])
                end_scale = None
                end_anchor = source_anchor(child, objects, False, budget)
                continue
            values.extend(segment[1:] if values else segment)
            end_scale, _ = curve_endpoint_source(child, objects, False, budget)
            end_anchor = source_anchor(child, objects, False, budget)
        if not values:
            raise ValueError("独立源组合曲线不能为空")
        return values
    from verify_curve_source import curved_outline
    return curved_outline(node, objects, budget, reference_error or 0.00005)


def closed(points):
    if len(points) < 3:
        raise ValueError("面边界缺少顶点")
    if points[-1] == points[0]:
        return points
    from verify_curve_topology import validate_line_precision
    validate_line_precision(points[-1], points[0])
    return points + points[:1]


def native_polygon(boundary):
    if one(boundary, "shape", 2)[1] != "Polygon" or children(boundary, "arc"):
        raise ValueError("目标多边形边界类型错误")
    lines = children(boundary, "line")
    if len(lines) < 3:
        raise ValueError("目标面缺少边")
    values = []
    for line in lines:
        a, b = one(line, "start", 3), one(line, "end", 3)
        start, end = (float(a[1]), -float(a[2])), (float(b[1]), -float(b[2]))
        if any(not math.isfinite(v) for v in (*start, *end)) or start == end:
            raise ValueError("目标面含非法或坍缩边")
        if values and start != values[-1]:
            raise ValueError("目标面边界不连续")
        if not values:
            values.append(start)
        values.append(end)
    if values[0] != values[-1]:
        raise ValueError("目标面边界未闭合")
    from verify_curve_topology import validate_target_ring
    validate_target_ring(values)
    return values


def verify_circle(boundary, source):
    if one(boundary, "shape", 2)[1] != "Circle" or children(boundary, "line"):
        raise ValueError("原生圆边界被改变")
    center, radius = point(source, "CenterPoint"), float(source.findtext("Radius"))
    parameters, arc = one(boundary, "parameters"), one(boundary, "arc")
    for actual, expected in zip(one(parameters, "at", 3)[1:], (center[0], -center[1])):
        close(actual, expected, "圆面中心")
    for actual in one(parameters, "size", 3)[1:]:
        close(actual, radius * 2, "圆面直径")
    close(one(parameters, "angle", 2)[1], 0, "圆面角度", 0)
    for field, expected in (("center", (center[0], -center[1])), ("start", (center[0] - radius, -center[1])), ("end", (center[0] - radius, -center[1]))):
        for actual, coordinate in zip(one(arc, field, 3)[1:], expected):
            close(actual, coordinate, "圆面" + field)
    close(one(arc, "radius", 2)[1], radius, "圆面半径")
    close(one(arc, "clockwise", 2)[1], 1, "整圆闭合方向", 0)


def ellipse_parameters(node):
    center = point(node, "CenterPoint")
    axis = point(node, "AxisX") if node.find("AxisX") is not None else (1, 0)
    length = math.hypot(*axis)
    if length == 0:
        raise ValueError("椭圆主轴方向为零")
    # AxisX是方向，两个半轴分别取显式RadiusX/RadiusY。
    radius_x, radius_y = float(node.findtext("RadiusX")), float(node.findtext("RadiusY"))
    return center, (axis[0] / length, axis[1] / length), radius_x, radius_y


def verify_ellipse(points, node):
    center, axis, radius_x, radius_y = ellipse_parameters(node)
    angles = []
    for x, y in points[:-1]:
        dx, dy = x - center[0], y - center[1]
        u, v = dx * axis[0] + dy * axis[1], -dx * axis[1] + dy * axis[0]
        angle = math.atan2(v / radius_y, u / radius_x)
        angles.append(angle)
    deltas = [(angles[(i + 1) % len(angles)] - a + math.pi) % (2 * math.pi) - math.pi for i, a in enumerate(angles)]
    if not deltas or not (all(v > 0 for v in deltas) or all(v < 0 for v in deltas)):
        raise ValueError("椭圆面绕行不连续或方向改变")
    close(abs(sum(deltas)), 2 * math.pi, "椭圆面整周覆盖", 1e-8)
    # 顶点偏移与弦误差必须合并计费；各自小于阈值不足以证明完整轮廓。
    from verify_arc_graphics import _directed
    from verify_curve_source import curved_outline
    expected = curved_outline(node, {}, [8000000], REFERENCE_ERROR)
    budget = [8000000]
    _directed(points, expected, budget, 0.001 - REFERENCE_ERROR)
    _directed(expected, points, budget, 0.001 - REFERENCE_ERROR)


def _edges(polygons):
    return [(a, b) for poly in polygons for a, b in zip(poly, poly[1:])]


def _intervals(polygons, x):
    result = []
    for points in polygons:
        crossings = []
        for a, b in zip(points, points[1:]):
            if min(a[0], b[0]) < x < max(a[0], b[0]):
                if isinstance(x, Fraction):
                    ax, ay, bx, by = (Fraction(value) for value in (*a, *b))
                    crossings.append(ay + (x - ax) * (by - ay) / (bx - ax))
                else:
                    crossings.append(a[1] + (x - a[0]) * (b[1] - a[1]) / (b[0] - a[0]))
        crossings.sort()
        if len(crossings) % 2:
            raise ValueError("面扫描线交点不是偶数")
        result.extend(zip(crossings[::2], crossings[1::2]))
    return result


def _union(intervals):
    result = []
    for low, high in sorted(intervals):
        if result and low <= result[-1][1] + 1e-10:
            result[-1] = result[-1][0], max(result[-1][1], high)
        else:
            result.append((low, high))
    return result


def _subtract(outer, holes):
    result = outer
    for low, high in _union(holes):
        next_result = []
        for a, b in result:
            if high <= a or low >= b:
                next_result.append((a, b))
            else:
                if a < low:
                    next_result.append((a, low))
                if high < b:
                    next_result.append((high, b))
        result = next_result
    return result


def verify_coverage(outer, holes, targets, curved=False, curved_tolerance=0.001 - REFERENCE_ERROR,
                    source_faces=None, xor_ring=None, union_sources=False, intersection_rings=None):
    """顶点和交点切成线性条带后比较区间并集，检测漏片、补洞和重叠。"""
    faces = source_faces or [(outer, holes)]
    rings = [ring for outside, inside in faces for ring in (outside, *inside)]
    rings.extend(intersection_rings or [])
    if xor_ring is not None:
        rings.append(xor_ring)
    edges = _edges([*rings, *targets])
    xs = {p[0] for edge in edges for p in edge}
    for (a, b), (c, d) in edge_pairs(edges, [8000000]):
        ux, uy, vx, vy = b[0] - a[0], b[1] - a[1], d[0] - c[0], d[1] - c[1]
        determinant = ux * vy - uy * vx
        if abs(determinant) < 1e-14:
            x = exact_intersection(a, b, c, d)
            if x is not None:
                xs.add(x)
            continue
        dx, dy = c[0] - a[0], c[1] - a[1]
        t, u = (dx * vy - dy * vx) / determinant, (dx * uy - dy * ux) / determinant
        if 0 < t < 1 and 0 < u < 1:
            xs.add(a[0] + t * ux)
    source_edges = _edges(rings)
    source_index = EdgeIndex(source_edges)
    budget = [8000000]
    sources = [(PolygonProfiles([outside]), PolygonProfiles(inside)) for outside, inside in faces]
    if union_sources and all(not inside for _, inside in faces):
        sources = [(PolygonProfiles([outside for outside, _ in faces]), PolygonProfiles([]))]
    xor_profiles = PolygonProfiles([xor_ring] if xor_ring is not None else [])
    mask_profiles = PolygonProfiles(intersection_rings or [])
    target_profiles = PolygonProfiles(targets)
    values = sorted(xs)
    def profiles_for(low, high):
        profiles = []
        # 极薄差异可能在浮点截面交替消失，导致错配相隔很远的条带；全部截面精确保留区间身份。
        positions = [Fraction(low) + (Fraction(high) - Fraction(low)) * fraction / 3 for fraction in (1, 2)]
        for x in positions:
            source_intervals = [interval for outside, inside in sources
                                for interval in _subtract(outside.intervals(x, budget), inside.intervals(x, budget))]
            expected = _union(source_intervals)
            if intersection_rings is not None:
                expected = _subtract(expected, _subtract(expected, mask_profiles.intervals(x, budget)))
            if xor_ring is not None:
                rectangle = xor_profiles.intervals(x, budget)
                expected = _union(_subtract(expected, rectangle) + _subtract(rectangle, expected))
            intervals = target_profiles.intervals(x, budget)
            actual = _union(intervals)
            profiles.append(difference_intervals(expected, actual))
            source_overlap = sum(b - a for a, b in source_intervals) - sum(b - a for a, b in expected)
            if union_sources or xor_ring is not None or intersection_rings is not None:
                source_overlap = 0
            if abs(sum(b - a for a, b in intervals) - sum(b - a for a, b in actual) - source_overlap) > 0.0003:
                raise ValueError("区域分片相互重叠")
        return profiles
    for low, high in zip(values, values[1:]):
        for index in (*[p for pair in sources for p in pair], xor_profiles, mask_profiles, target_profiles):
            index.advance(low)
        profiles = profiles_for(low, high) if high - low >= 1e-9 else None
        if profiles is None or [row[2] for row in profiles[0]] != [row[2] for row in profiles[1]]:
            # 极窄条带或浮点截面出现拓扑歧义时，精确重算局部交点与截面，不略过任何面积。
            candidates = [edge for index in (*[p for pair in sources for p in pair], xor_profiles, mask_profiles, target_profiles)
                          for edge in index.strip_edges(low, high)]
            for a, b in exact_substrips(low, high, candidates, budget):
                verify_difference_strip(a, b, *profiles_for(a, b), source_index,
                                        curved_tolerance if curved else 0.00011, budget)
        else:
            verify_difference_strip(low, high, *profiles, source_index,
                                    curved_tolerance if curved else 0.00011, budget)
    for hole in ([] if source_faces else holes):
        hole_x = sorted({p[0] for p in hole})
        candidates = [(b - a, (a + b) / 2) for a, b in zip(hole_x, hole_x[1:])]
        if not candidates:
            raise ValueError("源面洞退化")
        x = max(candidates)[1]
        intervals = _intervals([hole], x)
        if not intervals or not any(not any(a < (u + v) / 2 < b for a, b in _union(_intervals(targets, x))) for u, v in intervals):
            raise ValueError("源面洞被目标分片填平")


def _verify_circle_polygon(points, source):
    from verify_curve_source import _distance
    center, radius = point(source, "CenterPoint"), float(source.findtext("Radius"))
    if not math.isfinite(radius) or radius <= 0:
        raise ValueError("源圆填充半径非法")
    angles = [math.atan2(y - center[1], x - center[0]) for x, y in points[:-1]]
    deltas = [(angles[(i + 1) % len(angles)] - angle + math.pi) % math.tau - math.pi
              for i, angle in enumerate(angles)]
    if not deltas or not (all(value > 0 for value in deltas) or all(value < 0 for value in deltas)):
        raise ValueError("圆形实心多边形绕行不连续或方向改变")
    close(abs(math.fsum(deltas)), math.tau, "圆形实心多边形整周覆盖", 1e-8)
    for a, b in zip(points, points[1:]):
        error = max(abs(math.dist(center, a) - radius), abs(math.dist(center, b) - radius),
                    abs(_distance(center, a, b) - radius))
        if not math.isfinite(error) or error > 0.001:
            raise ValueError("圆形实心多边形完整边界误差超过0.001mm")


def verify_face(boundaries, polygon, objects, polygon_fill=False):
    reference_error = region_reference_error(polygon, objects)
    if polygon.tag == "Donut":
        from verify_curve_source import donut_rings
        outer, inner = donut_rings(polygon, error=reference_error)
        verify_coverage(outer, [inner], [native_polygon(boundary) for boundary in boundaries],
                        curved=True, curved_tolerance=0.001 - reference_error)
        return
    if polygon.tag == "Stroke":
        from verify_stroke_face import stroke_faces
        faces = stroke_faces(polygon, objects, reference_error)
        verify_coverage(faces[0][0], faces[0][1], [native_polygon(boundary) for boundary in boundaries],
                        curved=True, curved_tolerance=0.001 - reference_error,
                        source_faces=faces if len(faces) > 1 else None, union_sources=len(faces) > 1)
        return
    if polygon.tag != "Polygon2D":
        raise ValueError("独立回读尚未实现此二维面")
    source = objects[polygon.findtext("Outline", "").strip()]
    holes = [closed(source_outline((ref.text or "").strip(), objects, reference_error=reference_error,
                                   explicit_closed=True)) for ref in polygon.findall("Hole")]
    if source.tag == "Circle2D" and not holes:
        if len(boundaries) != 1:
            raise ValueError("整圆区域不应拆成多个重复圆")
        if polygon_fill:
            _verify_circle_polygon(native_polygon(boundaries[0]), source)
        else:
            verify_circle(boundaries[0], source)
        return
    targets = [native_polygon(boundary) for boundary in boundaries]
    if source.tag == "Ellipse2D" and not holes:
        if len(targets) != 1:
            raise ValueError("椭圆区域分片尚缺独立覆盖证明")
        verify_ellipse(targets[0], source)
        return
    outer = closed(source_outline(polygon.findtext("Outline", "").strip(), objects, reference_error=reference_error,
                                  explicit_closed=True))
    def curved(node):
        if node.tag == "Rectangle":
            return rectangle_curved(node)
        return any(curved(objects[(ref.text or "").strip()]) for ref in node.findall("Curve")) if node.tag == "Polycurve2D" else node.tag not in ("LineSegment2D", "NGON")
    approximated = curved(source) or any(curved(objects[(ref.text or "").strip()]) for ref in polygon.findall("Hole"))
    verify_coverage(outer, holes, targets, approximated, 0.001 - reference_error)
