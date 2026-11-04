"""从圆弧的法向偏移与端点半圆独立构造细参考；完整一周保留内洞。"""
import math
from verify_pad_fields import point
from verify_curve_source import _arc, straight_extent


def stroke_rings(stroke, objects, error=.000025):
    curve = objects[stroke.findtext('Curve').strip()]
    half = float(stroke.findtext('Width')) / 2
    if not math.isfinite(half) or half <= 0:
        raise ValueError('Stroke宽度非法')
    if curve.tag != 'Arc2D':
        start, end = straight_extent(stroke.findtext('Curve').strip(), objects)
        if start == end:
            return _arc(start, half, half, 0, 0, math.tau, error), []
        angle = math.atan2(end[1] - start[1], end[0] - start[0])
        ring = _arc(end, half, half, 0, angle - math.pi / 2, angle + math.pi / 2, error)
        ring += _arc(start, half, half, 0, angle + math.pi / 2, angle + 3 * math.pi / 2, error)
        return ring + ring[:1], []
    center, radius = point(curve, 'CenterPoint'), float(curve.findtext('Radius'))
    a, b = float(curve.findtext('StartAngle')), float(curve.findtext('EndAngle'))
    sweep = abs(b - a)
    if not 0 < half or sweep <= 0 or sweep > math.tau:
        raise ValueError('Stroke偏移或扫角超出已验证范围')
    if sweep == math.tau:
        holes = [_arc(center, radius - half, radius - half, 0, 0, math.tau, error)] if half < radius else []
        return _arc(center, radius + half, radius + half, 0, 0, math.tau, error), holes
    begin, end = min(a, b), max(a, b)
    at = lambda angle: (center[0] + radius * math.cos(angle), center[1] + radius * math.sin(angle))
    if half >= radius or (sweep > math.pi and math.dist(at(begin), at(end)) <= 2 * half):
        midpoint = tuple((x + y) / 2 for x, y in zip(at(begin), at(end)))
        direction = ((at(end)[1] - at(begin)[1]) / math.dist(at(begin), at(end)),
                     (at(begin)[0] - at(end)[0]) / math.dist(at(begin), at(end)))
        height = math.sqrt(max(0, half * half - math.dist(at(begin), at(end)) ** 2 / 4))
        meeting = tuple(midpoint[i] - height * direction[i] for i in (0, 1))
        # 两端圆相交后，源中心所在方向的相反交点构成未扫过一侧的边界。
        first = math.atan2(meeting[1] - at(begin)[1], meeting[0] - at(begin)[0])
        last = math.atan2(meeting[1] - at(end)[1], meeting[0] - at(end)[0])
        last = end + (last - end) % math.tau
        first = begin + (first - begin) % math.tau
        ring = _arc(center, radius + half, radius + half, 0, begin, end, error)
        ring += _arc(at(end), half, half, 0, end, last, error)[1:]
        ring += _arc(at(begin), half, half, 0, first, begin + math.tau, error)[1:]
        ring[-1] = ring[0]
        holes = []
        if half < radius:
            inside = tuple(midpoint[i] + height * direction[i] for i in (0, 1))
            first = math.atan2(inside[1] - at(begin)[1], inside[0] - at(begin)[0])
            last = math.atan2(inside[1] - at(end)[1], inside[0] - at(end)[0])
            last = end + (last - end) % math.tau
            first = begin + math.pi + (first - begin - math.pi) % math.tau
            hole = _arc(center, radius - half, radius - half, 0, begin, end, error)
            hole += _arc(at(end), half, half, 0, end + math.pi, last, error)[1:]
            hole += _arc(at(begin), half, half, 0, first, begin + math.pi, error)[1:]
            hole[-1] = hole[0]
            holes.append(hole)
        return ring, holes
    curves = [_arc(center, radius + half, radius + half, 0, begin, end, error),
              _arc(at(end), half, half, 0, end, end + math.pi, error),
              _arc(center, radius - half, radius - half, 0, end, begin, error),
              _arc(at(begin), half, half, 0, begin + math.pi, begin + math.tau, error)]
    ring = curves[0]
    for segment in curves[1:]: ring += segment[1:]
    ring[-1] = ring[0]
    return ring, []


def _inner_loops(ring, orientation):
    """偏移内环可在尖角产生反向局部回环；按有向交点分环，保留真实正绕向孔。"""
    from verify_curve_topology import validate_target_ring
    from verify_region_sweep import edge_pairs
    pending, result, budget = [ring], [], [8000000]
    while pending:
        current = pending.pop()
        signed = math.fsum(a[0] * b[1] - b[0] * a[1] for a, b in zip(current, current[1:]))
        if signed * orientation <= 0:
            continue
        edges = list(zip(current, current[1:]))
        indices = {edge: i for i, edge in enumerate(edges)}
        split = None
        for first, second in edge_pairs(edges, budget):
            i, j = sorted((indices[first], indices[second]))
            if (i - j) % len(edges) in (1, len(edges) - 1):
                continue
            a, b = edges[i]; c, d = edges[j]
            ux, uy, vx, vy = b[0] - a[0], b[1] - a[1], d[0] - c[0], d[1] - c[1]
            determinant = ux * vy - uy * vx
            if not determinant:
                continue
            dx, dy = c[0] - a[0], c[1] - a[1]
            t, u = (dx * vy - dy * vx) / determinant, (dx * uy - dy * ux) / determinant
            if 0 < t < 1 and 0 < u < 1:
                split = i, j, (a[0] + t * ux, a[1] + t * uy)
                break
        if split is None:
            validate_target_ring(current)
            result.append(current)
        else:
            i, j, p = split
            pending.append([p] + current[i + 1:j + 1] + [p])
            pending.append([p] + current[j + 1:-1] + current[:i + 1] + [p])
    return result


def _curve_paths(points):
    """在源轨迹交点处分成简单路径，保留所有正反向分支后分别取距离集。"""
    from verify_region_sweep import edge_pairs
    pending, result, budget = [points], [], [8000000]
    while pending:
        path = pending.pop()
        seen, repeated = {}, None
        for i, p in enumerate(path):
            if p in seen and i - seen[p] > 1 and not (seen[p] == 0 and i == len(path) - 1):
                repeated = seen[p], i
                break
            seen[p] = i
        if repeated:
            i, j = repeated
            pending.extend((path[i:j + 1], path[:i + 1] + path[j + 1:]))
            continue
        edges = list(zip(path, path[1:])); indices = {edge: i for i, edge in enumerate(edges)}
        split = None
        for first, second in edge_pairs(edges, budget):
            i, j = sorted((indices[first], indices[second]))
            if j == i + 1 or (path[0] == path[-1] and i == 0 and j == len(edges) - 1):
                continue
            a, b = edges[i]; c, d = edges[j]
            ux, uy, vx, vy = b[0] - a[0], b[1] - a[1], d[0] - c[0], d[1] - c[1]
            determinant = ux * vy - uy * vx
            if not determinant: continue
            dx, dy = c[0] - a[0], c[1] - a[1]
            t, u = (dx * vy - dy * vx) / determinant, (dx * uy - dy * ux) / determinant
            if 0 < t < 1 and 0 < u < 1:
                split = i, j, (a[0] + t * ux, a[1] + t * uy)
                break
        if split:
            i, j, p = split
            pending.extend(([p] + path[i + 1:j + 1] + [p], path[:i + 1] + [p] + path[j + 1:]))
        elif len(path) > 1:
            result.append(path)
    return result


def _simple_offset(points, radius, error):
    """用解析偏移交点和外侧圆角生成独立参考；复杂自交距离集另由面并集检查。"""
    from verify_curve_topology import validate_target_ring
    directions = [math.atan2(b[1] - a[1], b[0] - a[0]) for a, b in zip(points, points[1:])]
    closed = points[0] == points[-1]
    chains = []
    for sign in (1, -1):
        chain = []
        if not closed:
            a = directions[0] + sign * math.pi / 2
            chain.append((points[0][0] + radius * math.cos(a), points[0][1] + radius * math.sin(a)))
        for i in range(0 if closed else 1, len(directions)):
            before, after = directions[i - 1], directions[i]
            turn = math.remainder(after - before, math.tau)
            center = points[i]
            start = before + sign * math.pi / 2
            if sign * turn < 0:
                chain.extend(_arc(center, radius, radius, 0, start, start + turn, error / 2))
            else:
                divisor = math.cos(turn / 2)
                if abs(divisor) < 1e-12:
                    raise ValueError('回走笔画需要面并集参考')
                angle = start + turn / 2
                chain.append((center[0] + radius * math.cos(angle) / divisor,
                              center[1] + radius * math.sin(angle) / divisor))
        if not closed:
            a = directions[-1] + sign * math.pi / 2
            chain.append((points[-1][0] + radius * math.cos(a), points[-1][1] + radius * math.sin(a)))
        chains.append(chain)
    if closed:
        rings = [chain + chain[:1] for chain in chains]
        signed = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:]))
        outer, inner = (rings[1], rings[0]) if signed > 0 else (rings[0], rings[1])
        validate_target_ring(outer)
        return outer, _inner_loops(inner, 1 if signed > 0 else -1)
    ring = chains[0]
    ring += _arc(points[-1], radius, radius, 0, directions[-1] + math.pi / 2,
                 directions[-1] - math.pi / 2, error / 2)[1:]
    ring += list(reversed(chains[1]))[1:]
    ring += _arc(points[0], radius, radius, 0, directions[0] - math.pi / 2,
                 directions[0] - 3 * math.pi / 2, error / 2)[1:]
    ring[-1] = ring[0]
    validate_target_ring(ring)
    return ring, []


def stroke_faces(stroke, objects, error=.000025):
    """独立细分中心轨迹，以线段矩形和圆扇形的并集核对距离集，不拼生产轮廓。"""
    curve = objects[stroke.findtext('Curve').strip()]
    radius = float(stroke.findtext('Width')) / 2
    if not math.isfinite(radius) or radius <= 0:
        raise ValueError('Stroke宽度非法')
    if curve.tag == 'LineSegment2D':
        return [stroke_rings(stroke, objects, error)]
    if curve.tag == 'Arc2D':
        return [stroke_rings(stroke, objects, error)]
    from verify_region_geometry import source_outline
    points = source_outline(stroke.findtext('Curve').strip(), objects, reference_error=error / 2)
    points = [p for i, p in enumerate(points) if not i or p != points[i - 1]]
    if len(points) == 1:
        return [(_arc(points[0], radius, radius, 0, 0, math.tau, error), [])]
    dx, dy = points[1][0] - points[0][0], points[1][1] - points[0][1]
    if all((p[0] - points[0][0]) * dy == (p[1] - points[0][1]) * dx for p in points):
        ordered = sorted(points, key=lambda p: p[0] * dx + p[1] * dy)
        return [_simple_offset([ordered[0], ordered[-1]], radius, error)]
    try:
        return [_simple_offset(path, radius, error) for path in _curve_paths(points)]
    except ValueError:
        pass
    closed = points[0] == points[-1]
    faces, directions = [], []
    for a, b in zip(points, points[1:]):
        direction = math.atan2(b[1] - a[1], b[0] - a[0])
        directions.append(direction)
        normal = (-radius * math.sin(direction), radius * math.cos(direction))
        ring = [(a[0] + normal[0], a[1] + normal[1]), (a[0] - normal[0], a[1] - normal[1]),
                (b[0] - normal[0], b[1] - normal[1]), (b[0] + normal[0], b[1] + normal[1])]
        faces.append((ring + ring[:1], []))
    def sector(center, start, end):
        arc = _arc(center, radius, radius, 0, start, end, error / 2)
        faces.append(([center] + arc + [center], []))
    if not closed:
        sector(points[0], directions[0] + math.pi / 2, directions[0] + 3 * math.pi / 2)
        sector(points[-1], directions[-1] - math.pi / 2, directions[-1] + math.pi / 2)
    for i in range(0 if closed else 1, len(directions)):
        before, after = directions[i - 1], directions[i]
        turn = math.remainder(after - before, math.tau)
        if turn:
            start = before + (-math.pi / 2 if turn > 0 else math.pi / 2)
            sector(points[i], start, start + turn)
    return faces
