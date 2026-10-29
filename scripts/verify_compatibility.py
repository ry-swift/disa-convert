"""从原始 XML 独立核对兼容语义，不依赖生产转换器的规范化树。"""
import math
import copy
from verify_pad_fields import one, point, close


def point_curve_center(reference, objects, budget=None, depth=0):
    budget = [8000000] if budget is None else budget
    budget[0] -= 1
    if budget[0] < 0 or depth >= 128 or reference not in objects:
        raise ValueError('点笔画引用缺失或超过预算')
    node = objects[reference]
    if node.tag == 'LineSegment2D':
        a, b = point(node, 'StartPoint'), point(node, 'EndPoint')
        return a if a == b and all(math.isfinite(v) for v in a) else None
    if node.tag != 'Polycurve2D' or not node.findall('Curve'):
        return None
    center = None
    for ref in node.findall('Curve'):
        value = point_curve_center((ref.text or '').strip(), objects, budget, depth + 1)
        if value is None or (center is not None and center != value):
            return None
        center = value
    return center


def verify_point_disk(target, source, objects):
    center = point_curve_center(source.findtext('Shape', '').strip(), objects)
    if center is None:
        return False
    width = float(source.findtext('LineWidth', '0'))
    if not math.isfinite(width) or width <= 0:
        raise ValueError('点笔画必须有明确的正线宽')
    footprint = source.tag == 'FootprintLine'
    if target[0] != ('fp_circle' if footprint else 'circle'):
        raise ValueError('点笔画未映射为真实圆盘')
    actual_center = one(target, 'center', 3)
    for value, expected in zip(actual_center[1:], (center[0], -center[1] if footprint else center[1])):
        close(value, expected, '点笔画中心', 0.0000011)
    if footprint:
        end = tuple(map(float, one(target, 'end', 3)[1:]))
        actual_radius = math.dist(tuple(map(float, actual_center[1:])), end)
        if one(target, 'fill', 2)[1] != 'solid' or float(one(target, 'width', 2)[1]) != 0:
            raise ValueError('点笔画必须实心且不能额外加粗边界')
    else:
        actual_radius = float(one(target, 'radius', 2)[1])
        stroke, fill = one(target, 'stroke'), one(target, 'fill')
        if float(one(stroke, 'width', 2)[1]) != 0 or one(fill, 'type', 2)[1] != 'outline':
            raise ValueError('符号点笔画的填充或边界不正确')
        color = source.findtext('LineColor')
        if color:
            rgba = [int(color[i:i+2], 16) for i in range(0, 8, 2)]
            rgba[3] /= 255
            for actual, expected in zip(one(fill, 'color', 5)[1:], rgba):
                close(actual, expected, '点笔画颜色', 0.000051)
    close(actual_radius, width / 2, '点笔画半径', 0.0000011)
    if actual_radius <= 0:
        raise ValueError('点笔画量化丢失面积')
    return True


def validate_hidden_zero_texts(root):
    for text in root.findall('Text2D'):
        if text.findtext('FontSize') is None or float(text.findtext('FontSize')) != 0:
            continue
        refs = [n for n in root if n.findtext('Text') == text.findtext('ID')]
        if not refs or any(n.tag not in ('SymbolAttribute', 'FootprintAttribute') or
                           any(n.findtext(f, '').strip() not in ('false', '0')
                               for f in ('KeyVisible', 'ValueVisible')) for n in refs):
            raise ValueError('零字号存在可见或不明确的消费者')


GRAPHIC_FILL_LAYERS = frozenset(('TopSilkscreenLayer', 'BottomSilkscreenLayer', 'TopAssemblyLayer', 'DocumentLayer'))


def empty_graphic_fill(source, objects):
    if source.tag != 'FootprintRegion' or source.findtext('RegionType') != 'Fill' or source.findtext('Layer') not in GRAPHIC_FILL_LAYERS:
        return False
    polygon = objects.get(source.findtext('Shape'))
    if polygon is None or polygon.tag != 'Polygon2D' or polygon.findall('Hole') or source.findall('ProhibitedOption'):
        return False
    curve = objects.get(polygon.findtext('Outline'))
    if curve is None or curve.tag != 'Polycurve2D' or not curve.findall('Curve'):
        return False
    points = []
    for ref in curve.findall('Curve'):
        line = objects[(ref.text or '').strip()]
        if line.tag != 'LineSegment2D':
            return False
        a, b = point(line, 'StartPoint'), point(line, 'EndPoint')
        if any(not math.isfinite(v) for v in (*a, *b)) or (points and points[-1] != a):
            return False
        points.extend((a, b))
    return points[0] == points[-1] and any(len({p[axis] for p in points}) == 1 for axis in (0, 1))


def compatible_region_objects(polygon, objects, graphic_fill=False):
    if polygon.tag != 'Polygon2D' or polygon.findall('Hole'):
        return objects
    curve = objects.get(polygon.findtext('Outline'))
    if curve is None or curve.tag != 'Polycurve2D':
        return objects
    refs = [(n.text or '').strip() for n in curve.findall('Curve')]
    if graphic_fill:
        pending = []
        for ref in refs:
            following = objects[ref]
            previous = objects[pending[-1]] if pending else None
            if previous is not None and previous.tag == following.tag == 'LineSegment2D' and (
                    point(previous, 'StartPoint') == point(following, 'EndPoint') and
                    point(previous, 'EndPoint') == point(following, 'StartPoint')):
                pending.pop()
            else:
                pending.append(ref)
        if 3 <= len(pending) < len(refs):
            normalized = copy.deepcopy(curve)
            for node in list(normalized.findall('Curve')):
                normalized.remove(node)
            from xml.etree.ElementTree import SubElement
            for ref in pending:
                SubElement(normalized, 'Curve').text = ref
            return {**objects, curve.findtext('ID'): normalized}
    if len(refs) < 4 or refs[-1] != refs[1]:
        return objects
    first, second = (objects[r] for r in refs[:2])
    if first.tag != 'LineSegment2D' or second.tag != 'LineSegment2D':
        return objects
    a, b = point(first, 'StartPoint'), point(first, 'EndPoint')
    if a == b or a != point(second, 'EndPoint') or b != point(second, 'StartPoint'):
        return objects
    normalized = copy.deepcopy(curve)
    for ref in normalized.findall('Curve')[:2]:
        normalized.remove(ref)
    return {**objects, curve.findtext('ID'): normalized}
