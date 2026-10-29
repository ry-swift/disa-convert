"""独立按矩形角声明重建轮廓，不复用生产采样或目标几何。"""
import math


CORNERS = ("ChamferUL", "ChamferUR", "ChamferLR", "ChamferLL")


def rectangle_parameters(node):
    values = tuple(float((node.findtext(field, "0") or "0").strip() or "0") for field in
                   ("Width", "Height", "ChamferX", "ChamferY"))
    if values[:2] == (0, 0) and all(node.find(field) is None for field in CORNERS):
        values = values[:2] + tuple(0 if math.isfinite(v) and v < 0 else v for v in values[2:])
    if any(not math.isfinite(value) or value < 0 for value in values):
        raise ValueError("矩形尺寸或倒角尺寸非法")
    kinds = tuple({"0": "Elliptic", "1": "LineSgement"}.get(
        (node.findtext(field, "") or "").strip(), (node.findtext(field, "") or "").strip()) for field in CORNERS)
    if any(kind not in ("", "Elliptic", "LineSgement") for kind in kinds):
        raise ValueError("矩形倒角类型非法")
    return *values, kinds


def rectangle_curved(node):
    _, _, x, y, kinds = rectangle_parameters(node)
    return x > 0 and y > 0 and "Elliptic" in kinds


def has_curved_rectangle(node, objects):
    pending, seen = [node], set()
    while pending:
        current = pending.pop()
        if id(current) in seen:
            continue
        seen.add(id(current))
        if len(seen) > 8000000:
            raise ValueError("独立倒角引用检查超过预算")
        if current.tag == 'Rectangle' and rectangle_curved(current):
            return True
        for field in ('Curve', 'Outline', 'Hole'):
            pending.extend(objects[(ref.text or '').strip()] for ref in current.findall(field))
    return False


def rectangle_outline(node, error=0.00005):
    width, height, a, b, kinds = rectangle_parameters(node)
    if a == 0 or b == 0:
        kinds = ("",) * 4
    corners = ((0, 0), (width, 0), (width, -height), (0, -height))
    centers = ((a, -b), (width - a, -b), (width - a, b - height), (a, b - height))
    entries = ((0, -b), (width - a, 0), (width, b - height), (a, -height))
    exits = ((a, 0), (width, -b), (width - a, -height), (0, b - height))
    local = []
    for index, kind in enumerate(kinds):
        if not kind:
            segment = [corners[index]]
        elif kind == "LineSgement":
            segment = [entries[index], exits[index]]
        else:
            radius = max(a, b)
            step = 2 * math.acos(max(-1, 1 - error / radius)) if radius > error else math.pi / 4
            count = max(4, math.ceil((math.pi / 2) / min(step, math.pi / 4)))
            if count > 65536:
                raise ValueError("独立倒角参考超过分段预算")
            start = math.pi - index * math.pi / 2
            cx, cy = centers[index]
            segment = [(cx + a * math.cos(start - math.pi * i / (2 * count)),
                        cy + b * math.sin(start - math.pi * i / (2 * count))) for i in range(count + 1)]
            segment[0], segment[-1] = entries[index], exits[index]
        for value in segment:
            if not local or value != local[-1]:
                local.append(value)
    if local and local[-1] != local[0]:
        local.append(local[0])
    angle = float(node.findtext("Rotation", "0"))
    origin = tuple(float(node.findtext("Position/" + axis, "0")) for axis in ("X", "Y"))
    if any(not math.isfinite(value) for value in (*origin, angle)):
        raise ValueError("矩形位置或角度非法")
    return [(origin[0] + x * math.cos(angle) - y * math.sin(angle),
             origin[1] + x * math.sin(angle) + y * math.cos(angle)) for x, y in local]


def verify_rectangle_targets(targets, source, objects, uses=1):
    geometry = objects.get((source.findtext("Shape") or "").strip())
    if geometry is None:
        raise ValueError("图形Target的活动源几何引用缺失")
    if geometry.tag != "Rectangle":
        return
    _, _, x, y, corners = rectangle_parameters(geometry)
    if not x or not y or not any(corners):
        return
    reference_error = 0.000005 if rectangle_curved(geometry) else 0
    expected = rectangle_outline(geometry, reference_error or 0.00005)
    from verify_pad_fields import children, one
    outlines = []
    if source.tag == "SymbolShape":
        for target in targets:
            if target[0] == "rectangle":
                width, height, a, b, kinds = rectangle_parameters(geometry)
                if a and b and any(kinds):
                    raise ValueError("倒角图形被替换为普通矩形")
                start, end = one(target, "start", 3), one(target, "end", 3)
                x1, y1, x2, y2 = map(float, (*start[1:], *end[1:]))
                outlines.append([(x1, y1), (x2, y1), (x2, y2), (x1, y2), (x1, y1)])
            elif target[0] == "polyline":
                outlines.append([tuple(map(float, p[1:])) for p in children(one(target, "pts"), "xy")])
            else:
                raise ValueError("矩形图形的原生类型错误")
    else:
        pending = []
        for target in targets:
            if target[0] != "fp_line":
                raise ValueError("矩形封装线缺少原生线段")
            a, b = one(target, "start", 3), one(target, "end", 3)
            start, end = (float(a[1]), -float(a[2])), (float(b[1]), -float(b[2]))
            if pending and start != pending[-1]:
                raise ValueError("倒角封装线不连续")
            if not pending:
                pending.append(start)
            pending.append(end)
            if pending[-1] == pending[0]:
                outlines.append(pending)
                pending = []
        if pending:
            raise ValueError("倒角封装线未闭合")
    if len(outlines) != uses:
        raise ValueError("倒角图形使用次数或轮廓闭合数量改变")
    for outline in outlines:
        verify_closed_contour(outline, expected, 0.001 - reference_error)


def verify_closed_contour(actual, expected, tolerance=0.001):
    from verify_curve_source import _distance
    if len(actual) < 4 or actual[0] != actual[-1] or any(
            len(p) != 2 or any(not math.isfinite(value) for value in p) for p in actual):
        raise ValueError("倒角原生轮廓非法或未闭合")
    def directed(points, reference):
        edges = list(zip(reference, reference[1:]))
        budget, pending = 8000000, list(zip(points, points[1:]))
        while pending:
            a, b = pending.pop()
            if a == b:
                raise ValueError("倒角轮廓含坍缩边")
            budget -= len(edges)
            if budget < 0:
                raise ValueError("独立倒角轮廓校验超过预算")
            if any(max(_distance(a, u, v), _distance(b, u, v)) <= tolerance for u, v in edges):
                continue
            middle = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            distance = min(_distance(middle, u, v) for u, v in edges)
            if distance > tolerance:
                raise ValueError("倒角原生轮廓与源误差超过0.001mm")
            if distance + math.dist(a, b) / 2 > tolerance and math.dist(a, b) > 1e-10:
                pending.extend(((a, middle), (middle, b)))
    directed(actual, expected)
    directed(expected, actual)
