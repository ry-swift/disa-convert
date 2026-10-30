"""独立核对源端点身份、实例闭合策略与目标网格拓扑。"""
import math
import sys
from fractions import Fraction
from verify_pad_fields import point


CLOSED_FOOTPRINT_LAYERS = frozenset((
    'ComponentBodyLayer', 'ComponentOutlineLayer', 'ComponentCavityLayer', 'PinSolderingLayer'))


def exact_turn(start, end):
    return abs(Fraction(end) - Fraction(start)) == Fraction(math.tau)


def _endpoint(reference, objects, first, budget, depth=0):
    budget[0] -= 1
    if budget[0] < 0 or depth >= 128 or reference not in objects:
        raise ValueError('独立曲线端点身份检查超过预算或引用缺失')
    node = objects[reference]
    if node.tag == 'Polycurve2D':
        refs = node.findall('Curve')
        if not refs:
            raise ValueError('源组合曲线不能为空')
        # 源尾零长Line仍是显式端点锚点，不能随参考采样的无操作段一起丢弃。
        child = refs[0 if first else -1]
        return _endpoint((child.text or '').strip(), objects, first, budget, depth + 1)
    if node.tag == 'LineSegment2D':
        return tuple(Fraction(v) for v in point(node, 'StartPoint' if first else 'EndPoint')), None, None
    if node.tag == 'BezierCurve2D':
        controls = node.findall('ControlPoint')
        if not controls:
            raise ValueError('源Bezier缺少端点')
        return tuple(Fraction(float(controls[0 if first else -1].findtext(axis))) for axis in ('X', 'Y')), None, None
    if node.tag in ('Arc2D', 'EllipticArc2D'):
        center = point(node, 'CenterPoint')
        angle = float(node.findtext('StartAngle' if first else 'EndAngle'))
        anchor = None
        if node.tag == 'Arc2D':
            radius = float(node.findtext('Radius'))
            parameters = node.tag, center, radius
            for quarter in range(-4, 5):
                if angle == quarter * (math.pi / 2):
                    unit = ((1, 0), (0, 1), (-1, 0), (0, -1))[quarter % 4]
                    # 分数精确加法防止中心±半径的舍入吞掉真实微隙。
                    exact = tuple(Fraction(c) + Fraction(radius) * sign for c, sign in zip(center, unit))
                    if all(Fraction(float(value)) == value for value in exact):
                        anchor = exact
                    break
        else:
            axis = point(node, 'AxisX') if node.find('AxisX') is not None else (1, 0)
            parameters = node.tag, center, float(node.findtext('RadiusX')), float(node.findtext('RadiusY')), axis
        return anchor, parameters, angle
    if node.tag in ('Circle2D', 'Ellipse2D', 'Rectangle', 'NGON'):
        return None, ('closed-object', reference), 0.0
    raise ValueError('独立闭环身份尚未支持: ' + node.tag)


def source_closed(reference, objects):
    first = _endpoint(reference, objects, True, [8000000])
    last = _endpoint(reference, objects, False, [8000000])
    if first[0] is not None and last[0] is not None and first[0] == last[0]:
        return True
    return (first[1] is not None and first[1] == last[1] and
            (first[2] == last[2] or exact_turn(first[2], last[2])))


def source_anchor(reference, objects, first, budget=None):
    endpoint = _endpoint(reference, objects, first, [8000000] if budget is None else budget)
    return tuple(float(value) for value in endpoint[0]) if endpoint[0] is not None else None


def endpoint_bound(scale):
    if scale is None or not math.isfinite(scale):
        return 0
    return min(1e-7, 64 * sys.float_info.epsilon * max(1.0, scale))


def normalize_reference(points, reference, objects, require_closed=False, auto_close=False):
    values = list(points)
    if len(values) < 2:
        if require_closed:
            raise ValueError('轮廓缺少有效闭合边')
        return values, False
    first = _endpoint(reference, objects, True, [8000000])
    last = _endpoint(reference, objects, False, [8000000])
    proven = source_closed(reference, objects)
    computed_closed = values[0] == values[-1]
    if not proven and not auto_close:
        if not require_closed and computed_closed and (first[1] is not None or last[1] is not None):
            raise ValueError('源端点未证明闭环但计算端点发生碰撞')
        if not require_closed:
            return values, False
    if first[0] is not None and last[0] is not None and first[0] != last[0]:
        if require_closed or auto_close:
            if first[1] is not None and first[1][0] == 'Arc2D':
                first = (None, first[1], first[2])
            if last[1] is not None and last[1][0] == 'Arc2D':
                last = (None, last[1], last[2])
        if first[0] is not None and last[0] is not None:
            if auto_close:
                return values, False
            if proven or require_closed:
                raise ValueError('精确源闭合锚点冲突，不能按距离吸附')
            return values, False
    from verify_curve_source import curve_endpoint_source
    scales = [curve_endpoint_source(reference, objects, start, [8000000])[0] for start in (True, False)]
    anchors = [endpoint[0] for endpoint in (first, last) if endpoint[0] is not None]
    anchor = tuple(float(value) for value in anchors[0]) if anchors else (
        values[0] if scales[1] is not None else values[-1])
    deltas = [math.dist(values[index], anchor) for index in (0, -1)]
    valid = sum(deltas) + 0.0009 + math.sqrt(2) * 0.5e-6 + 0.00002 <= 0.001
    for index, neighbor, scale, delta in zip((0, -1), (1, -2), scales, deltas):
        if delta and (scale is None or delta > endpoint_bound(scale) or values[neighbor] == anchor):
            valid = False
    if not valid:
        if auto_close:
            return values, False
        raise ValueError('闭合接缝超出计算端误差界或压塌非零邻边')
    values[0] = values[-1] = anchor
    return values, True


def footprint_reference(source, objects, points):
    reference = (source.findtext('Shape') or '').strip()
    layer = source.findtext('Layer') or ''
    values, closed = normalize_reference(points, reference, objects, require_closed=layer in CLOSED_FOOTPRINT_LAYERS)
    width = float(source.findtext('LineWidth', '0'))
    if (closed or layer not in ('TopSilkscreenLayer', 'BottomSilkscreenLayer', 'F.SilkS', 'B.SilkS') or
            not math.isfinite(width) or width <= 0 or len(values) < 3 or objects[reference].tag != 'Polycurve2D'):
        return values, closed
    gap = math.dist(values[0], values[-1])
    if gap == 0 or gap >= width / 2 or grid_point(values[0]) != grid_point(values[-1]):
        return values, False
    from verify_curve_source import curve_endpoint_source
    scales = [curve_endpoint_source(reference, objects, start, [8000000])[0] for start in (True, False)]
    if (scales[0] is None) == (scales[1] is None):
        return values, False
    moving, fixed, neighbor = (0, -1, 1) if scales[0] is not None else (-1, 0, -2)
    anchor = source_anchor(reference, objects, fixed == 0)
    if (anchor != values[fixed] or gap > endpoint_bound(scales[0 if moving == 0 else 1]) or
            gap + 0.0009 + math.sqrt(2) * 0.5e-6 + 0.00002 > 0.001 or
            (values[moving] != values[neighbor] and anchor == values[neighbor])):
        return values, False
    # 独立按源端点身份和有宽丝印区域核对，不从目标闭合状态推断源资格。
    values[moving] = anchor
    return values, True


def footprint_source_closed(source, objects, points):
    return footprint_reference(source, objects, points)[1]


def grid_point(value):
    result = []
    for coordinate in value:
        scaled = abs(coordinate * 1000000)
        if not math.isfinite(scaled):
            raise ValueError('目标六位网格坐标必须有限')
        integer = math.floor(scaled)
        integer += scaled - integer >= 0.5
        result.append(-integer if coordinate < 0 else integer)
    return tuple(result)


def validate_line_precision(start, end):
    first, last = grid_point(start), grid_point(end)
    if start != end and first == last:
        raise ValueError('源非零直线边被六位量化吞掉')


def validate_source_curves(reference, objects, budget=None, depth=0):
    budget = [8000000] if budget is None else budget
    budget[0] -= 1
    if budget[0] < 0 or depth >= 128 or reference not in objects:
        raise ValueError('独立源曲线约束检查超过预算或引用缺失')
    node = objects[reference]
    if node.tag == 'LineSegment2D':
        validate_line_precision(point(node, 'StartPoint'), point(node, 'EndPoint'))
    elif node.tag in ('Arc2D', 'EllipticArc2D'):
        from verify_curve_source import validate_arc_parameters
        radii = (float(node.findtext('Radius')), ) * 2 if node.tag == 'Arc2D' else (
            float(node.findtext('RadiusX')), float(node.findtext('RadiusY')))
        axis = point(node, 'AxisX') if node.find('AxisX') is not None else (1, 0)
        if any(not math.isfinite(value) for value in axis) or axis == (0, 0):
            raise ValueError('源椭圆弧方向向量非法')
        validate_arc_parameters(point(node, 'CenterPoint'), *radii, math.atan2(axis[1], axis[0]),
                                float(node.findtext('StartAngle')), float(node.findtext('EndAngle')))
    for ref in node.findall('Curve'):
        validate_source_curves((ref.text or '').strip(), objects, budget, depth + 1)


def validate_target_ring(points):
    if len(points) < 4 or points[0] != points[-1]:
        raise ValueError('二维自然图形缺少严格闭合轮廓')
    values = [grid_point(value) for value in points]
    if len(set(values[:-1])) != len(values) - 1:
        raise ValueError('二维自然图形量化后含重复顶点或坍缩边')
    def cross(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    area = sum(cross(values[0], a, b) for a, b in zip(values, values[1:]))
    if area == 0:
        raise ValueError('二维自然图形量化后退化为线或点')
    edges = list(zip(values, values[1:]))
    indices = {edge: index for index, edge in enumerate(edges)}
    for index, (a, b) in enumerate(edges):
        c = values[(index + 2) % len(edges)]
        if cross(a, b, c) == 0 and sum((b[k] - a[k]) * (c[k] - b[k]) for k in (0, 1)) < 0:
            raise ValueError('二维自然图形相邻边回折或重叠')
    from verify_region_sweep import edge_pairs
    for first, last in edge_pairs(edges, [8000000]):
        i, j = indices[first], indices[last]
        if (i - j) % len(edges) in (1, len(edges) - 1):
            continue
        a, b = first
        c, d = last
        if cross(a, b, c) * cross(a, b, d) <= 0 and cross(c, d, a) * cross(c, d, b) <= 0:
            raise ValueError('二维自然图形量化后自交或接触')
    return 1 if area > 0 else -1
