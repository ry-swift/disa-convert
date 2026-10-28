"""证明区域差异的整个线性条带位于源边界误差带，而非只抽查截面。"""
import math
from fractions import Fraction
from verify_curve_source import _distance


def exact_intersection(a, b, c, d):
    a, b, c, d = (tuple(Fraction(v) for v in p) for p in (a, b, c, d))
    ux, uy, vx, vy = b[0] - a[0], b[1] - a[1], d[0] - c[0], d[1] - c[1]
    determinant = ux * vy - uy * vx
    if determinant == 0:
        return None
    dx, dy = c[0] - a[0], c[1] - a[1]
    t, u = (dx * vy - dy * vx) / determinant, (dx * uy - dy * ux) / determinant
    return a[0] + t * ux if 0 < t < 1 and 0 < u < 1 else None


def exact_substrips(low, high, edges, budget):
    low, high = Fraction(low), Fraction(high)
    candidates = [(a, b) for a, b in edges if max(a[0], b[0]) >= low and min(a[0], b[0]) <= high]
    budget[0] -= len(candidates) * (len(candidates) - 1) // 2
    if budget[0] < 0:
        raise ValueError('独立窄条带精确求交超过工作预算')
    values = {low, high}
    for i, (a, b) in enumerate(candidates):
        for c, d in candidates[i + 1:]:
            x = exact_intersection(a, b, c, d)
            if x is not None and low < x < high:
                values.add(x)
    values = sorted(values)
    return list(zip(values, values[1:]))


def difference_intervals(expected, actual):
    events = sorted({v for interval in (*expected, *actual) for v in interval})
    result = []
    for a, b in zip(events, events[1:]):
        middle = (a + b) / 2
        wanted = any(u < middle < v for u, v in expected)
        present = any(u < middle < v for u, v in actual)
        if wanted != present:
            if result and result[-1][1] == a and result[-1][2] == wanted:
                result[-1] = result[-1][0], b, wanted
            else:
                result.append((a, b, wanted))
    return result


def _inside_band(vertices, edges, tolerance, budget):
    pending = [(vertices, edges)]
    while pending:
        points, candidates = pending.pop()
        budget[0] -= len(candidates)
        if budget[0] < 0:
            raise ValueError("独立曲面误差校验超过工作预算")
        bounds = [(min(p[i] for p in points) - tolerance, max(p[i] for p in points) + tolerance)
                  for i in (0, 1)]
        candidates = [(a, b) for a, b in candidates if all(
            max(a[i], b[i]) >= low and min(a[i], b[i]) <= high
            for i, (low, high) in enumerate(bounds))]
        if not candidates:
            raise ValueError("区域分片覆盖差异超出源边界误差带")
        # 单线段的等距邻域是凸集，三角形各顶点都在其中即可证明整个三角形。
        if any(all(_distance(p, a, b) <= tolerance for p in points) for a, b in candidates):
            continue
        center = tuple(math.fsum(p[i] for p in points) / 3 for i in (0, 1))
        distance = min(_distance(center, a, b) for a, b in candidates)
        if distance > tolerance or any(min(_distance(p, a, b) for a, b in candidates) > tolerance
                                       for p in points):
            raise ValueError("区域分片覆盖差异超出源边界误差带")
        radius = max(math.dist(center, p) for p in points)
        if distance + radius <= tolerance:
            continue
        index = max(range(3), key=lambda i: math.dist(points[i], points[(i + 1) % 3]))
        a, b, c = points[index], points[(index + 1) % 3], points[(index + 2) % 3]
        if math.dist(a, b) <= 1e-10:
            raise ValueError("区域差异无法在独立误差预算内确认")
        middle = tuple((a[i] + b[i]) / 2 for i in (0, 1))
        pending.extend((((a, middle, c), candidates), ((middle, b, c), candidates)))


def verify_difference_strip(low, high, first, second, edges, tolerance, budget):
    if len(first) != len(second):
        raise ValueError("区域条带覆盖拓扑无法独立确认")
    for (a, b, wanted), (c, d, following) in zip(first, second):
        if wanted != following:
            raise ValueError("区域条带覆盖方向改变")
        # 相交点和顶点已切分横坐标；两截面间的上下边均为线性，可精确外推到条带端点。
        points = ((low, 2 * a - c), (low, 2 * b - d),
                  (high, 2 * d - b), (high, 2 * c - a))
        _inside_band((points[0], points[1], points[2]), edges, tolerance, budget)
        _inside_band((points[0], points[2], points[3]), edges, tolerance, budget)
