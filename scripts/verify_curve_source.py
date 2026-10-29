"""独立解析源曲线；按解析式或Bezier控制多边形约束产生回读参考。"""
import math
from verify_pad_fields import point, rotate, straight_extent
from verify_curve_topology import exact_turn


ERROR = 0.00005


def curve_endpoint_source(reference, objects, first, budget, depth=0):
    budget[0] -= 1
    if budget[0] < 0 or depth >= 128 or reference not in objects:
        raise ValueError("独立闭环端点来源检查超过预算或引用缺失")
    node = objects[reference]
    if node.tag in ("Arc2D", "EllipticArc2D"):
        center = point(node, "CenterPoint")
        radius = float(node.findtext("Radius")) if node.tag == "Arc2D" else max(
            float(node.findtext("RadiusX")), float(node.findtext("RadiusY")))
        angles = (float(node.findtext("StartAngle")), float(node.findtext("EndAngle")))
        return max(1.0, *(abs(v) for v in center), radius * max(1.0, *(abs(v) for v in angles))), False
    if node.tag == "LineSegment2D":
        return None, point(node, "StartPoint") == point(node, "EndPoint")
    if node.tag == "Polycurve2D":
        references = [(ref.text or "").strip() for ref in node.findall("Curve")]
        if references:
            scale, source_noop = curve_endpoint_source(references[0 if first else -1], objects, first, budget, depth + 1)
            if source_noop:
                source_noop = all(curve_endpoint_source(ref, objects, first, budget, depth + 1)[1]
                                  for ref in references)
            # 尾零长Line现在锚定实际末点；身份与有效端点来源不能相互替代。
            return scale, source_noop
        return None, False
    return None, False


def validate_arc_parameters(center, rx, ry, angle, start, end):
    sweep = end - start
    if (any(not math.isfinite(value) for value in (*center, rx, ry, angle, start, end, sweep)) or
            min(rx, ry) <= 0 or sweep == 0 or abs(sweep) > math.tau + 1e-12):
        raise ValueError("源圆弧参数非法或扫角超过一周")
    full = exact_turn(start, end)
    if not full and abs(abs(sweep) - math.tau) <= 1e-12:
        raise ValueError("源端角不能严格证明整周，不能把微开口闭合")
    endpoints = [rotate((rx * math.cos(value), ry * math.sin(value)), angle) for value in (start, end)]
    endpoints = [tuple(center[axis] + p[axis] for axis in (0, 1)) for p in endpoints]
    if not full and endpoints[0] == endpoints[-1]:
        raise ValueError("源非整周圆弧的计算端点发生碰撞")
    return full


def _arc(center, rx, ry, angle, start, end, error=ERROR):
    radius = max(rx, ry)
    full = validate_arc_parameters(center, rx, ry, angle, start, end)
    step = 2 * math.acos(max(-1, 1 - error / radius)) if radius > error else math.pi / 4
    count = max(4, math.ceil(abs(end - start) / min(step, math.pi / 4)))
    if count > 65536:
        raise ValueError("独立曲线参考超过分段预算")
    result = []
    for index in range(count + 1):
        t = start + (end - start) * index / count
        x, y = rotate((rx * math.cos(t), ry * math.sin(t)), angle)
        result.append((center[0] + x, center[1] + y))
    if full:
        result[-1] = result[0]
    elif result[0] == result[-1]:
        raise ValueError("源非整周圆弧的计算端点发生碰撞")
    return result


def _distance(p, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    length = dx * dx + dy * dy
    t = max(0, min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / length)) if length else 0
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)


def _bezier(controls, budget, depth=0, error=ERROR):
    budget[0] -= len(controls) * len(controls)
    if budget[0] < 0 or depth > 32:
        raise ValueError("独立Bezier回读超过工作预算")
    chord = tuple(controls[-1][i] - controls[0][i] for i in (0, 1))
    projections = [math.fsum((p[i] - controls[0][i]) * chord[i] for i in (0, 1)) for p in controls]
    monotone = all(a <= b for a, b in zip(projections, projections[1:]))
    nonzero = any(chord)
    all_same = all(p == controls[0] for p in controls)
    # 距弦很近仍可能沿弦折返；控制多边形投影单调才允许用一条有向弦替代。
    if max(_distance(p, controls[0], controls[-1]) for p in controls) <= error and (
            (nonzero and monotone) or all_same):
        return [controls[0], controls[-1]]
    levels, row = [controls], controls
    while len(row) > 1:
        row = [((a[0] + b[0]) / 2, (a[1] + b[1]) / 2) for a, b in zip(row, row[1:])]
        levels.append(row)
    left = _bezier([row[0] for row in levels], budget, depth + 1, error)
    right = _bezier([row[-1] for row in reversed(levels)], budget, depth + 1, error)
    return left[:-1] + right


def curved_outline(node, objects, budget, error=ERROR):
    tag = node.tag
    if tag in ("Circle2D", "Arc2D", "Ellipse2D", "EllipticArc2D"):
        if tag in ("Circle2D", "Arc2D"):
            rx = ry = float(node.findtext("Radius"))
            angle = 0
        else:
            rx, ry = float(node.findtext("RadiusX")), float(node.findtext("RadiusY"))
            axis = point(node, "AxisX") if node.find("AxisX") is not None else (1, 0)
            if math.hypot(*axis) == 0:
                raise ValueError("独立椭圆主轴为零")
            angle = math.atan2(axis[1], axis[0])
        start = float(node.findtext("StartAngle", "0"))
        end = float(node.findtext("EndAngle", str(2 * math.pi)))
        return _arc(point(node, "CenterPoint"), rx, ry, angle, start, end, error)
    if tag == "BezierCurve2D":
        controls = [(float(p.findtext("X")), float(p.findtext("Y"))) for p in node.findall("ControlPoint")]
        if len(controls) < 2:
            raise ValueError("Bezier控制点不足")
        return _bezier(controls, budget, error=error)
    if tag == "Stroke":
        start, end = straight_extent(node.findtext("Curve", "").strip(), objects)
        radius = float(node.findtext("Width")) / 2
        if start == end:
            return _arc(start, radius, radius, 0, 0, math.tau, error)
        angle = math.atan2(end[1] - start[1], end[0] - start[0])
        first = _arc(end, radius, radius, 0, angle - math.pi / 2, angle + math.pi / 2, error)
        last = _arc(start, radius, radius, 0, angle + math.pi / 2, angle + 3 * math.pi / 2, error)
        result = first + last
        return result + result[:1]
    raise ValueError("独立源曲线尚未支持: " + tag)


def donut_rings(node, error=ERROR):
    center = point(node, "CenterPoint")
    return tuple(_arc(center, radius, radius, 0, 0, 2 * math.pi, error)
                 for radius in (float(node.findtext("OuterRadius")), float(node.findtext("InnerRadius"))))
