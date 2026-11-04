"""独立核对全部符号图形与封装线的完整轨迹、方向和对象归属。"""
import math
from collections import Counter
from verify_pad_fields import children, one, close, point
from verify_curve_source import _arc, _distance
from verify_region_geometry import source_outline
from verify_chamfer_graphics import _uuid
from verify_curve_topology import (exact_turn, normalize_reference, footprint_reference,
                                   CLOSED_FOOTPRINT_LAYERS, grid_point,
                                   validate_source_curves, validate_target_ring)


REFERENCE_ERROR = 0.000005
TOLERANCE = 0.001 - REFERENCE_ERROR
GRAPHICS = {'circle', 'rectangle', 'polyline', 'arc', 'bezier'}
NATURAL = {'Circle2D', 'Ellipse2D', 'Rectangle', 'NGON'}


def _has_arc(reference, objects, depth=0, budget=None):
    budget = [8000000] if budget is None else budget
    budget[0] -= 1
    if depth >= 128 or budget[0] < 0 or reference not in objects:
        raise ValueError('独立圆弧引用检查超过预算或引用缺失')
    node = objects[reference]
    return node.tag in ('Arc2D', 'EllipticArc2D') or any(
        _has_arc((ref.text or '').strip(), objects, depth + 1, budget) for ref in node.findall('Curve'))


def _geometry(source, objects):
    reference = (source.findtext('Shape') or '').strip()
    return reference if _has_arc(reference, objects) else None


def _coordinates(node, key, flip=False):
    value = tuple(float(v) for v in one(node, key, 3)[1:])
    if any(not math.isfinite(v) for v in value):
        raise ValueError('圆弧原生坐标必须有限')
    return (value[0], -value[1]) if flip else value


def _native_arc(node):
    start, middle, end = (_coordinates(node, key) for key in ('start', 'mid', 'end'))
    ax, ay = middle[0] - start[0], middle[1] - start[1]
    bx, by = end[0] - start[0], end[1] - start[1]
    denominator = 2 * (ax * by - ay * bx)
    if denominator == 0 or not math.isfinite(denominator):
        raise ValueError('原生三点圆弧坍缩或不有限')
    a2, b2 = ax * ax + ay * ay, bx * bx + by * by
    center = (start[0] + (by * a2 - ay * b2) / denominator,
              start[1] + (ax * b2 - bx * a2) / denominator)
    angles = [math.atan2(p[1] - center[1], p[0] - center[0]) for p in (start, middle, end)]
    sweep, mid_sweep = (angles[2] - angles[0]) % math.tau, (angles[1] - angles[0]) % math.tau
    if not 0 < mid_sweep < sweep:
        sweep -= math.tau
    return _arc(center, math.dist(center, start), math.dist(center, start), 0,
                angles[0], angles[0] + sweep, REFERENCE_ERROR), (start, middle, end)


def _directed(points, reference, budget, tolerance):
    edges = list(zip(reference, reference[1:]))
    pending = [(a, b, edges) for a, b in zip(points, points[1:])]
    while pending:
        a, b, candidates = pending.pop()
        if a == b:
            raise ValueError('圆弧轨迹含坍缩或重复段')
        budget[0] -= len(candidates)
        if budget[0] < 0:
            raise ValueError('独立圆弧轮廓核对超过8M工作预算')
        bounds = tuple((min(a[axis], b[axis]) - tolerance, max(a[axis], b[axis]) + tolerance)
                       for axis in (0, 1))
        candidates = [(u, v) for u, v in candidates if all(
            max(u[axis], v[axis]) >= lower and min(u[axis], v[axis]) <= upper
            for axis, (lower, upper) in enumerate(bounds))]
        if not candidates:
            raise ValueError('圆弧完整轨迹误差超过0.001mm')
        if any(max(_distance(a, u, v), _distance(b, u, v)) <= tolerance for u, v in candidates):
            continue
        middle = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        distance = min(_distance(middle, u, v) for u, v in candidates)
        if distance > tolerance:
            raise ValueError('圆弧完整轨迹误差超过0.001mm')
        if distance + math.dist(a, b) / 2 > tolerance:
            if math.dist(a, b) <= 1e-10:
                raise ValueError('圆弧轨迹无法在误差预算内确认')
            pending.extend(((a, middle, candidates), (middle, b, candidates)))


def _ordered(actual, expected, budget):
    # 有序投影防止同一闭环反向或回走；双向轮廓检查另防止跳过几何段。
    edges, length = [], 0.0
    for a, b in zip(expected, expected[1:]):
        distance = math.dist(a, b)
        if distance:
            edges.append((a, b, length, distance))
            length += distance
    progress = 0.0
    for p in actual[1:-1]:
        candidates = []
        budget[0] -= len(edges)
        if budget[0] < 0:
            raise ValueError('独立圆弧顺序核对超过8M工作预算')
        for a, b, offset, distance in edges:
            t = max(0, min(1, ((p[0] - a[0]) * (b[0] - a[0]) +
                               (p[1] - a[1]) * (b[1] - a[1])) / distance ** 2))
            along = offset + t * distance
            if along + TOLERANCE >= progress and _distance(p, a, b) <= TOLERANCE:
                candidates.append(along)
        if not candidates:
            raise ValueError('圆弧方向、顺序或对象归属与源不一致')
        progress = max(progress, min(candidates))


def _verify_trace(actual, expected, native_error=0, closed=None):
    if len(actual) < 2 or len(expected) < 2 or any(
            len(p) != 2 or any(not math.isfinite(v) for v in p) for p in actual):
        raise ValueError('圆弧原生轨迹非法')
    expected_closed = expected[0] == expected[-1] if closed is None else closed
    if (actual[0] == actual[-1]) != expected_closed:
        raise ValueError('源与目标曲线的开放或闭环身份改变')
    for actual_point, expected_point in ((actual[0], expected[0]), (actual[-1], expected[-1])):
        if math.dist(actual_point, expected_point) > TOLERANCE:
            raise ValueError('圆弧首尾位置或方向与源不一致')
    budget = [8000000]
    _ordered(actual, expected, budget)
    _ordered(expected, actual, budget)
    _directed(actual, expected, budget, TOLERANCE - native_error)
    _directed(expected, actual, budget, TOLERANCE - native_error)


def _single_arc(reference, objects):
    for _ in range(128):
        node = objects[reference]
        if node.tag != 'Polycurve2D' or len(node.findall('Curve')) != 1:
            return node
        reference = (node.findtext('Curve') or '').strip()
    raise ValueError('独立单圆弧引用超过深度预算')


def _verify_direction(actual, source):
    if source.tag not in ('Arc2D', 'EllipticArc2D'):
        return
    if len(actual) < 2 or any(len(p) != 2 or any(not math.isfinite(v) for v in p) for p in actual):
        raise ValueError('圆弧方向核对缺少有限原生点')
    from verify_curve_source import curved_outline
    sweep = float(source.findtext('EndAngle')) - float(source.findtext('StartAngle'))
    expected = curved_outline(source, {}, [8000000], REFERENCE_ERROR)
    closed = exact_turn(float(source.findtext('StartAngle')), float(source.findtext('EndAngle')))
    if not closed:
        a = tuple(expected[-1][axis] - expected[0][axis] for axis in (0, 1))
        b = tuple(actual[-1][axis] - actual[0][axis] for axis in (0, 1))
        if math.fsum(x * y for x, y in zip(a, b)) <= 0:
            raise ValueError('开放圆弧的首尾弦方向与源相反或坍缩')
    origin = actual[0]
    local = [(p[0] - origin[0], p[1] - origin[1]) for p in actual]
    products = [(a[0] * b[1], a[1] * b[0]) for a, b in zip(local, local[1:])]
    area = math.fsum(a - b for a, b in products)
    uncertainty = 64 * math.ulp(1.0) * math.fsum(abs(a) + abs(b) for a, b in products)
    # 方向不能借用绝对绘图容差；开放弧量化成直线时仍由首尾弦及完整轨迹约束。
    if (closed and abs(area) <= uncertainty) or (abs(area) > uncertainty and area * sweep <= 0):
        raise ValueError('圆弧的有向曲率或闭环绕向与源不一致')


def _verify_natural_graphic(target, reference, source, objects):
    if target[0] == 'circle':
        if source.tag not in ('Circle2D', 'Ellipse2D'):
            raise ValueError('非圆源图形被替换为原生圆')
        radii = [float(source.findtext(field)) for field in
                 (('Radius',) if source.tag == 'Circle2D' else ('RadiusX', 'RadiusY'))]
        if max(radii) - min(radii) > 1e-9 or any(grid_point((radius, 0))[0] <= 0 for radius in radii):
            raise ValueError('源圆不能保持非零二维拓扑')
        radius = float(one(target, 'radius', 2)[1])
        center = _coordinates(target, 'center')
        error = math.dist(center, point(source, 'CenterPoint')) + max(abs(radius - value) for value in radii)
        if not math.isfinite(radius) or radius <= 0 or not math.isfinite(error) or error > 0.001:
            raise ValueError('自然圆轮廓超出误差预算或半径非法')
        return
    expected = source_outline(reference, objects, reference_error=REFERENCE_ERROR)
    if target[0] == 'rectangle':
        if source.tag != 'Rectangle':
            raise ValueError('非矩形源图形被替换为矩形')
        a, b = _coordinates(target, 'start'), _coordinates(target, 'end')
        left, right = sorted((a[0], b[0]))
        bottom, top = sorted((a[1], b[1]))
        actual = [(left, top), (right, top), (right, bottom), (left, bottom), (left, top)]
    elif target[0] == 'polyline':
        actual = [tuple(float(value) for value in item[1:]) for item in children(one(target, 'pts'), 'xy')]
    else:
        raise ValueError('自然图形的目标原生类型不一致')
    if source.tag == 'Rectangle' and (float(source.findtext('Width', '0')) == 0 or float(source.findtext('Height', '0')) == 0):
        _verify_trace(actual, list(dict.fromkeys(expected)), closed=False)
        return
    orientation = validate_target_ring(actual)
    if source.tag == 'NGON' and len(actual) != int(source.findtext('Sides')) + 1:
        raise ValueError('正多边形的真实边数被改变')
    origin = expected[0]
    area = math.fsum((a[0] - origin[0]) * (b[1] - origin[1]) -
                     (a[1] - origin[1]) * (b[0] - origin[0]) for a, b in zip(expected, expected[1:]))
    if not math.isfinite(area) or area * orientation <= 0:
        raise ValueError('自然图形源轮廓退化或目标绕向被改变')
    _verify_trace(actual, expected, closed=True)


def _verify_symbol_graphic(target, reference, objects):
    source = _single_arc(reference, objects)
    if source.tag in NATURAL:
        _verify_natural_graphic(target, reference, source, objects)
        return
    if target[0] == 'bezier':
        actual = [tuple(float(v) for v in p[1:]) for p in children(one(target, 'pts'), 'xy')]
        expected = [tuple(float(p.findtext(axis, '0')) for axis in ('X', 'Y'))
                    for p in source.findall('ControlPoint')]
        if source.tag != 'BezierCurve2D' or len(actual) != 4 or len(expected) != 4:
            raise ValueError('原生Bezier必须对应源四控制点曲线')
        # 同阶Bezier对控制点的凸组合不放大误差，逐点核对也能检出顺序和控制点篡改。
        if any(len(a) != 2 or any(not math.isfinite(v) for v in a) or math.dist(a, b) > .0000011
               for a, b in zip(actual, expected)):
            raise ValueError('Bezier控制点坐标或顺序与源不一致')
        return
    if target[0] == 'circle':
        if source.tag != 'Arc2D' or not exact_turn(float(source.findtext('StartAngle')),
                                                  float(source.findtext('EndAngle'))):
            raise ValueError('非整圆圆弧被替换为原生圆')
        radius, source_radius = float(one(target, 'radius', 2)[1]), float(source.findtext('Radius'))
        error = math.dist(_coordinates(target, 'center'), point(source, 'CenterPoint')) + abs(radius - source_radius)
        if any(not math.isfinite(value) or value <= 0 for value in (radius, source_radius)) or not math.isfinite(error) or error > 0.001:
            raise ValueError('整圆弧中心与半径的组合轮廓误差超过0.001mm或半径非法')
        return
    expected = source_outline(reference, objects, reference_error=REFERENCE_ERROR)
    expected, closed = normalize_reference(expected, reference, objects)
    if target[0] == 'arc':
        if source.tag != 'Arc2D':
            raise ValueError('非单圆弧被替换为原生三点圆弧')
        actual, points = _native_arc(target)
        start, end = float(source.findtext('StartAngle')), float(source.findtext('EndAngle'))
        cx, cy = point(source, 'CenterPoint')
        radius = float(source.findtext('Radius'))
        for p, angle in zip(points, (start, (start + end) / 2, end)):
            if math.dist(p, (cx + radius * math.cos(angle), cy + radius * math.sin(angle))) > 0.00011:
                raise ValueError('圆弧端点或中点与原始有向角不一致')
    elif target[0] == 'polyline':
        actual = [tuple(float(v) for v in p[1:]) for p in children(one(target, 'pts'), 'xy')]
    else:
        raise ValueError('含圆弧图形的原生类型错误')
    _verify_direction(actual, source)
    _verify_trace(actual, expected, REFERENCE_ERROR if target[0] == 'arc' else 0,
                  closed=closed)


def verify_symbol_arcs(target, parts, objects):
    from verify_semantic_properties import _hidden
    units = children(target, 'symbol')
    for index, part in enumerate(parts):
        shapes = [objects[(ref.text or '').strip()] for ref in part.findall('Shapes')]
        shapes = [source for source in shapes if source.tag == 'SymbolShape' and not _hidden(source)]
        for source in shapes:
            validate_source_curves((source.findtext('Shape') or '').strip(), objects)
        active = [(source.findtext('Shape') or '').strip() for source in shapes]
        if not active:
            continue
        selected = units if len(parts) == 1 else units[index:index + 1]
        native = [item for unit in selected for item in unit if isinstance(item, list) and item and item[0] in GRAPHICS]
        if len(native) != len(shapes):
            raise ValueError('含圆弧子件的图形数量或共享使用次数改变')
        for item, reference, owner in zip(native, active, shapes):
            from verify_compatibility import verify_point_disk
            if verify_point_disk(item, owner, objects):
                continue
            if owner.find("LineStyle") is not None:
                from verify_drawing import verify_line_style
                verify_line_style(item, owner)
            if reference:
                _verify_symbol_graphic(item, reference, objects)


def verify_footprint_graphics(target, footprint, objects):
    shapes = [objects[(ref.text or '').strip()] for ref in footprint.findall('Shapes')]
    sources = [source for source in shapes if source.tag == 'FootprintLine']
    regions = {source for source in shapes if source.tag == 'FootprintRegion'}
    has_keepin = any((source.findtext('RegionType') or '').strip() == 'Keepin' for source in regions)
    # 普通线、闭合曲线及仅含 Keepin 的封装同样必须逐段消费，不能由圆弧存在性开关控制。
    name = footprint.findtext('Name') or footprint.findtext('ID')
    def stamp(source):
        return next((source.findtext(field) for field in ('uuid', 'UUID', 'Uuid') if source.findtext(field)),
                    _uuid(name + '|line|' + source.findtext('ID')))
    expected_uses = Counter(stamp(source) for source in sources)
    native = [n for n in target if isinstance(n, list) and n and n[0] in ('fp_line', 'fp_circle')]
    stamps = [one(node, 'tstamp', 2)[1] for node in native]
    positions = {}
    for index, value in enumerate(stamps):
        positions.setdefault(value, []).append(index)
    groups, all_consumed = {}, set()
    for owner, uses in expected_uses.items():
        if len(owner.encode('utf-8')) * len(native) > 8000000:
            raise ValueError('封装线来源身份核对超过8M预算')
        # 纯线封装最终逐段消费即可证明完整归属；仅Keepin混合场景保留未来派生身份的排他检查。
        derived = [_uuid(owner + '|' + str(index)) for index in range(len(native))] if has_keepin else []
        derived_set = set(derived) if has_keepin else None
        def segment_stamp(index):
            while len(derived) <= index:
                derived.append(_uuid(owner + '|' + str(len(derived))))
            return derived[index]
        starts = positions.get(segment_stamp(0), [])
        if len(starts) != uses:
            raise ValueError('封装线来源、数量或共享使用次数改变')
        groups[owner], consumed = [], set()
        for start in starts:
            end = start
            while end < len(native) and stamps[end] == segment_stamp(end - start):
                consumed.add(end)
                end += 1
            groups[owner].append(native[start:end])
        if derived_set is not None and any(index not in consumed and value in derived_set for index, value in enumerate(stamps)):
            raise ValueError('封装线来源包含缺段、乱序或额外分段')
        if all_consumed & consumed:
            raise ValueError('不同源图形错误共用原生分段')
        all_consumed.update(consumed)
    from verify_region_fields import region_targets, verify_region_group
    root_lines = {id(node): index for index, node in enumerate(native)}
    for region in regions:
        if (region.findtext('RegionType') or '').strip() != 'Keepin':
            continue
        targets = region_targets(target, region)
        verify_region_group(targets, region, objects)
        for node in targets:
            index = root_lines.get(id(node))
            if index is None or index in all_consumed:
                raise ValueError('Keepin边界错误共用图形Target或不在封装根节点')
            all_consumed.add(index)
    if len(all_consumed) != len(native):
        raise ValueError('封装增加了无源或未消费的原生线段')
    layer_names = {'TopSilkscreenLayer': 'SILKTOP', 'BottomSilkscreenLayer': 'Silkscreen_Bottom',
                   'TopAssemblyLayer': 'Assembly_Top', 'BottomAssemblyLayer': 'Assembly_Bottom',
                   'F.SilkS': 'SILKTOP', 'B.SilkS': 'Silkscreen_Bottom', 'F.Fab': 'Assembly_Top',
                   'B.Fab': 'Assembly_Bottom', 'F.Cu': 'TopLayer', 'B.Cu': 'BottomLayer',
                   'F.Mask': 'TopSolderMaskLayer', 'B.Mask': 'BottomSolderMaskLayer',
                   'F.Paste': 'TopPasteMaskLayer', 'B.Paste': 'BottomPasteMaskLayer',
                   'Dwgs.User': 'DocumentLayer', 'Edge.Cuts': 'BoardOutlineLayer', '*.Cu': 'InnerLayer'}
    for source in sources:
        reference = (source.findtext('Shape') or '').strip()
        from verify_compatibility import point_curve_center, verify_point_disk
        if point_curve_center(reference, objects) is not None:
            available = groups[stamp(source)]
            if not available or len(available[0]) != 1:
                raise ValueError('点笔画数量或来源不一致')
            node = available.pop(0)[0]
            verify_point_disk(node, source, objects)
            if one(node, 'layer', 2)[1] != layer_names.get(source.findtext('Layer'), source.findtext('Layer')):
                raise ValueError('点笔画图层被改变')
            continue
        validate_source_curves(reference, objects)
        expected = source_outline(reference, objects, reference_error=REFERENCE_ERROR,
            closed_context=(source.findtext('Layer') or '') in CLOSED_FOOTPRINT_LAYERS)
        expected, expected_closed = footprint_reference(source, objects, expected)
        available = groups[stamp(source)]
        for index, group in enumerate(available):
            try:
                points = []
                for node in group:
                    a, b = _coordinates(node, 'start', True), _coordinates(node, 'end', True)
                    if points and a != points[-1]:
                        raise ValueError('封装线原生分段不连续')
                    if not points:
                        points.append(a)
                    points.append(b)
                    if one(node, 'layer', 2)[1] != layer_names.get(source.findtext('Layer'), source.findtext('Layer')):
                        raise ValueError('封装线图层被改变')
                    close(one(node, 'width', 2)[1], float(source.findtext('LineWidth', '0')), '封装线宽')
                _verify_direction(points, _single_arc(reference, objects))
                primitive = _single_arc(reference, objects)
                if primitive.tag in NATURAL and not (primitive.tag == 'Rectangle' and
                        (float(primitive.findtext('Width', '0')) == 0 or float(primitive.findtext('Height', '0')) == 0)):
                    validate_target_ring(points)
                    if primitive.tag == 'NGON' and len(points) != int(primitive.findtext('Sides')) + 1:
                        raise ValueError('正多边形的真实边数被改变')
                _verify_trace(points, expected, closed=expected_closed)
                available.pop(index)
                break
            except ValueError:
                continue
        else:
            raise ValueError('封装线分段轨迹、方向、层或来源归属与源不一致')
