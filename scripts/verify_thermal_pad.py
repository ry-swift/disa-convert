"""从解析圆弧独立生成高精度参考，核对多片热焊的边界与完整差异条带。"""
import math
from fractions import Fraction

REFERENCE_ERROR = 0.000025
JOIN_ERROR = 0.0001
FINAL_ERROR = 0.001 - REFERENCE_ERROR - JOIN_ERROR


def _parts(reference, objects, budget, depth=0):
    from verify_pad_fields import point
    from verify_curve_source import curved_outline
    budget[0] -= 1
    if budget[0] < 0 or depth >= 128 or reference not in objects:
        raise ValueError('独立热焊曲线展开超过预算或引用缺失')
    node = objects[reference]
    if node.tag == 'Polycurve2D':
        result = []
        for child in node.findall('Curve'):
            result.extend(_parts((child.text or '').strip(), objects, budget, depth + 1))
        return result
    if node.tag == 'LineSegment2D':
        values = [point(node, key) for key in ('StartPoint', 'EndPoint')]
        if values[0] == values[1] or any(not math.isfinite(v) for p in values for v in p):
            raise ValueError('热焊源直线含退化或非有限端点')
    elif node.tag == 'Arc2D':
        values = curved_outline(node, objects, budget, REFERENCE_ERROR)
    else:
        raise ValueError('热焊兼容仅支持有序直线与圆弧轮廓')
    budget[0] -= len(values)
    if budget[0] < 0:
        raise ValueError('独立热焊参考顶点超过预算')
    return [(node.tag, values)]


def _connects(left, right):
    distance = math.dist(left[1][-1], right[1][0])
    if left[0] == right[0] == 'LineSegment2D':
        return distance == 0
    return distance <= JOIN_ERROR * (2 if left[0] == right[0] == 'Arc2D' else 1)


def _clearance(ring):
    from verify_region_sweep import EdgeIndex
    edges = list(zip(ring, ring[1:]))
    indices = {edge: i for i, edge in enumerate(edges)}
    index, budget = EdgeIndex(edges), [8000000]
    margin = 2 * (REFERENCE_ERROR + JOIN_ERROR)
    limit = Fraction(str(margin)) ** 2

    def squared_distance(p, a, b):
        vector = b[0] - a[0], b[1] - a[1]
        delta = p[0] - a[0], p[1] - a[1]
        length = sum(v * v for v in vector)
        dot = sum(x * y for x, y in zip(delta, vector))
        if dot <= 0:
            return sum(v * v for v in delta)
        if dot >= length:
            return sum((p[k] - b[k]) ** 2 for k in (0, 1))
        return (delta[0] * vector[1] - delta[1] * vector[0]) ** 2 / length

    def cross(a, b, p):
        return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])

    for i, first in enumerate(edges):
        bounds = [(min(p[k] for p in first) - margin, max(p[k] for p in first) + margin) for k in (0, 1)]
        for second in index.query(bounds, budget):
            j = indices[second]
            if j <= i or j == i + 1 or (i == 0 and j == len(edges) - 1):
                continue
            a, b, c, d = (tuple(map(Fraction, p)) for p in (*first, *second))
            overlap = all(max(a[k], b[k]) >= min(c[k], d[k]) and max(c[k], d[k]) >= min(a[k], b[k]) for k in (0, 1))
            intersects = overlap and cross(a, b, c) * cross(a, b, d) <= 0 and cross(c, d, a) * cross(c, d, b) <= 0
            # 参考弦和接缝移动均有误差；误差带相接时不能用采样产生的假间隙证明源面简单。
            if intersects or min(squared_distance(p, u, v) for p, u, v in
                                 ((a, c, d), (b, c, d), (c, a, b), (d, a, b))) <= limit:
                raise ValueError('热焊源同环非相邻边的误差带相接，无法排除自接触')


def _ring(parts):
    from verify_curve_topology import validate_target_ring
    if not parts:
        raise ValueError('热焊源轮廓为空')
    solutions = {}
    for reverse in (False, True):
        chain = [(parts[0][0], list(reversed(parts[0][1])) if reverse else list(parts[0][1]))]
        for kind, values in parts[1:]:
            candidates = [(kind, list(values)), (kind, list(reversed(values)))]
            candidates = [candidate for candidate in candidates if _connects(chain[-1], candidate)]
            if len(candidates) != 1:
                break
            chain.append(candidates[0])
        if len(chain) != len(parts) or not _connects(chain[-1], chain[0]):
            continue
        for index, left in enumerate(chain):
            right = chain[(index + 1) % len(chain)]
            if left[0] == 'LineSegment2D':
                anchor = left[1][-1]
            elif right[0] == 'LineSegment2D':
                anchor = right[1][0]
            else:
                anchor = tuple((a + b) / 2 for a, b in zip(left[1][-1], right[1][0]))
            left[1][-1] = right[1][0] = anchor
        values = [point for _, points in chain for point in points[:-1]]
        values.append(values[0])
        validate_target_ring(values)
        # 单一合法圆弧由解析参数保证简单性，不能因误差带宽于微小整圆而误拒。
        if len(parts) > 1 and any(kind == 'Arc2D' for kind, _ in parts):
            _clearance(values)
        # 两种起始方向若只改变环绕向，仍是同一个确定的源面。
        keys = []
        for direction in (values[:-1], list(reversed(values[:-1]))):
            start = min(range(len(direction)), key=direction.__getitem__)
            keys.append(tuple(direction[start:] + direction[:start]))
        solutions[min(keys)] = values
    if len(solutions) != 1:
        raise ValueError('热焊源轮廓端点不能唯一连接成闭环')
    return next(iter(solutions.values()))


def _inside(point, ring):
    x, y = map(Fraction, point)
    result = False
    for start, end in zip(ring, ring[1:]):
        ax, ay, bx, by = (Fraction(v) for v in (*start, *end))
        if (ay > y) != (by > y) and x < ax + (y - ay) * (bx - ax) / (by - ay):
            result = not result
    return result


def _disjoint(rings):
    from verify_region_sweep import edge_pairs
    budget = [8000000]
    bounds = [(min(p[0] for p in r), max(p[0] for p in r), min(p[1] for p in r), max(p[1] for p in r)) for r in rings]
    for index, first in enumerate(rings):
        for j in range(index):
            budget[0] -= 1
            if budget[0] < 0:
                raise ValueError('独立热焊分片关系超过预算')
            if any(bounds[index][axis + 1] < bounds[j][axis] or bounds[j][axis + 1] < bounds[index][axis] for axis in (0, 2)):
                continue
            second = rings[j]
            left, right = set(zip(first, first[1:])), set(zip(second, second[1:]))
            if left & right:
                raise ValueError('热焊分片重复或共边')
            for a, b in edge_pairs([*left, *right], budget):
                if (a in left) == (b in left):
                    continue
                def cross(p, q, r):
                    p, q, r = (tuple(map(Fraction, point)) for point in (p, q, r))
                    return (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])
                if cross(*a, b[0]) * cross(*a, b[1]) <= 0 and cross(*b, a[0]) * cross(*b, a[1]) <= 0:
                    raise ValueError('热焊分片相交或接触')
            if _inside(first[0], second) or _inside(second[0], first):
                raise ValueError('热焊分片交叠或形成未支持的内洞')


def source_thermal(shape, objects):
    rings, budget = [], [8000000]
    for reference in shape.findall('Shape'):
        polygon = objects[(reference.text or '').strip()]
        if polygon.tag != 'Polygon2D' or polygon.findall('Hole'):
            raise ValueError('热焊兼容仅支持无洞多边形分片')
        outline = polygon.findtext('Outline', '').strip()
        if objects[outline].tag in ('Polycurve2D', 'LineSegment2D', 'Arc2D'):
            rings.append(_ring(_parts(outline, objects, budget)))
        else:
            from verify_polygon_pad import source_polygon
            rings.append(source_polygon(polygon, objects))
    if not rings:
        raise ValueError('热焊缺少源分片')
    _disjoint(rings)
    return rings


def native_thermal(node):
    from verify_pad_fields import children, one
    from verify_curve_topology import validate_target_ring
    allowed = {'name', 'offsetX', 'offsetY', 'gr_line'}
    if node[0] != 'custom' or any(not isinstance(n, list) or not n or n[0] not in allowed for n in node[1:]):
        raise ValueError('热焊原生形状字段非法')
    if not one(node, 'name', 2)[1] or any(float(one(node, key, 2)[1]) != 0 for key in ('offsetX', 'offsetY')):
        raise ValueError('热焊custom必须有名称且不附加偏移')

    def position(values):
        coordinates = tuple(float(v) for v in values)
        if any(not math.isfinite(v) or not v.is_integer() or abs(v) > 2e15 for v in coordinates):
            raise ValueError('热焊坐标必须是有限制造整数')
        return coordinates[0] / 1000000, -coordinates[1] / 1000000

    rings, pending = [], []
    for line in children(node, 'gr_line'):
        if len(line) != 4 or float(one(line, 'width', 2)[1]) != 0:
            raise ValueError('热焊边界必须为零宽线段')
        start, end = position(one(line, 'start', 3)[1:]), position(one(line, 'end', 3)[1:])
        if pending and pending[-1] != start:
            raise ValueError('热焊分片未闭合便开始下一段')
        pending.extend((start, end) if not pending else (end,))
        if pending[-1] == pending[0]:
            validate_target_ring(pending)
            rings.append(pending); pending = []
    if pending or not rings:
        raise ValueError('热焊分片缺少完整闭环')
    _disjoint(rings)
    return rings


def compare_thermal(actual, expected, target_at, source_at):
    from verify_pad_fields import rotate
    from verify_arc_graphics import _directed
    from verify_region_geometry import verify_coverage
    def placed(ring, at):
        return [(at[0] + p[0], at[1] + p[1]) for p in (rotate(point, at[2]) for point in ring)]
    target = [placed(ring, target_at) for ring in native_thermal(actual)]
    source = [placed(ring, source_at) for ring in expected]
    if len(target) != len(source):
        raise ValueError('热焊分片数量被增加或删除')
    unmatched, budget = list(target), [8000000]
    for wanted in source:
        for index, candidate in enumerate(unmatched):
            try:
                _directed(candidate, wanted, budget, FINAL_ERROR)
                _directed(wanted, candidate, budget, FINAL_ERROR)
            except ValueError:
                continue
            unmatched.pop(index)
            break
        else:
            raise ValueError('热焊完整边界或归属与源不一致')
    verify_coverage(source[0], [], target, curved=True, curved_tolerance=FINAL_ERROR,
                    source_faces=[(ring, []) for ring in source])
