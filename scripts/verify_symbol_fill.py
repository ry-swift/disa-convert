"""按独立细采样与区间交集核对样式填充，不复用生产布尔分片。"""
import copy
import math
from collections import Counter
from verify_pad_fields import children, one, close
from verify_region_geometry import source_outline, closed, verify_coverage

STYLES = {'Grid', 'DiagonalGrid', 'LeftSlash', 'RightSlash', 'TransverseLine', 'VerticalLine'}


def patterned(source):
    return source.tag == 'SymbolShape' and source.findtext('FillStyle') in STYLES


def pattern_rings(source, outline):
    width = float(source.findtext('FillLineWidth', source.findtext('LineWidth', '.254')))
    if not math.isfinite(width) or width <= 0:
        raise ValueError('填充线宽不合法')
    step = max(1., 4 * width)
    directions = {'TransverseLine': (0,), 'VerticalLine': (math.pi / 2,), 'Grid': (0, math.pi / 2),
                  'LeftSlash': (-math.pi / 4,), 'RightSlash': (math.pi / 4,),
                  'DiagonalGrid': (-math.pi / 4, math.pi / 4)}
    result = []
    for angle in directions[source.findtext('FillStyle')]:
        t, n = (math.cos(angle), math.sin(angle)), (-math.sin(angle), math.cos(angle))
        offsets = [x * n[0] + y * n[1] for x, y in outline]
        along = [x * t[0] + y * t[1] for x, y in outline]
        begin, end = min(along) - step, max(along) + step
        first, last = math.ceil((min(offsets) - width / 2) / step), math.floor((max(offsets) + width / 2) / step)
        if last - first > 1048576:
            raise ValueError('独立填充检查超过条带预算')
        for index in range(first, last + 1):
            low, high = index * step - width / 2, index * step + width / 2
            if high <= min(offsets) or low >= max(offsets):
                continue
            result.append(closed([(t[0] * a + n[0] * b, t[1] * a + n[1] * b)
                                  for a, b in ((begin, low), (end, low), (end, high), (begin, high))]))
    return result


def _verify_group(targets, source, objects, uses):
    from verify_arc_graphics import _verify_symbol_graphic, _verify_trace
    from verify_curve_source import _bezier
    from verify_curve_topology import normalize_reference
    from verify_drawing import _verify_style, _verify_color
    bases = [node for node in targets if one(one(node, 'fill'), 'type')[1] == 'none']
    if len(bases) != uses:
        raise ValueError('样式填充的源轮廓使用次数改变')
    outline_source = copy.deepcopy(source)
    outline_source.find('FillStyle').text = 'None'
    reference = source.findtext('Shape').strip()
    for base in bases:
        _verify_style(base, outline_source)
        if base[0] == 'bezier':
            expected, loop = normalize_reference(source_outline(reference, objects, reference_error=.000005), reference, objects)
            actual = _bezier([tuple(map(float, p[1:])) for p in one(base, 'pts')[1:]], [8000000], error=.000005)
            _verify_trace(actual, expected, native_error=.000005, closed=loop)
        else:
            _verify_symbol_graphic(base, reference, objects)
    polygons = []
    for node in targets:
        if any(node is base for base in bases):
            continue
        if node[0] != 'polyline' or one(one(node, 'fill'), 'type')[1] != 'outline':
            raise ValueError('样式填充分片必须是实心多边形')
        close(one(one(node, 'stroke'), 'width')[1], 0, '填充分片边框', 0)
        color = list(map(float, one(one(node, 'stroke'), 'color')[1:]))
        if len(color) != 4 or color[3] != 0 or not any(color[:3]):
            raise ValueError('样式填充分片轮廓必须透明')
        _verify_color(one(node, 'fill'), source)
        polygons.append(closed([tuple(map(float, p[1:])) for p in one(node, 'pts')[1:]]))
    if uses > 1:
        counts = Counter(tuple(ring) for ring in polygons)
        if any(count % uses for count in counts.values()):
            raise ValueError('重复填充缺少部分分片')
        polygons = [list(ring) for ring, count in counts.items() for _ in range(count // uses)]
    if source.findtext('FillVisible', 'true').strip() in ('false', '0') or source.findtext('FillColor', '').upper().endswith('00'):
        if polygons:
            raise ValueError('隐藏填充发布了可见面')
        return
    outline = closed(source_outline(reference, objects, reference_error=.000005, explicit_closed=True))
    masks = pattern_rings(source, outline)
    verify_coverage(outline, [], polygons, curved=True, curved_tolerance=.000995, intersection_rings=masks)


def verify_pattern_uses(target, targets, owner, source, objects):
    parts, units = owner.findall('SubPart'), children(target, 'symbol')
    identity = source.findtext('ID')
    seen = 0
    for index, unit in enumerate(units):
        group = [node for node in targets if any(node is child for child in unit)]
        part = parts[index] if len(parts) > 1 else parts[0] if parts else None
        uses = sum((ref.text or '').strip() == identity for ref in part.findall('Shapes')) if part is not None else 1
        if len(parts) <= 1 and not group:
            continue
        if not uses or not group:
            if group or uses:
                raise ValueError('填充的子件归属改变')
        else:
            _verify_group(group, source, objects, uses)
        seen += len(group)
    if seen != len(targets):
        raise ValueError('填充必须属于当前符号的直属单元')


def geometry_view(target, objects, prefix):
    """传统轮廓检查使用相同原生节点；填充/字形分片另在完整绑定集合中验收。"""
    from verify_semantic_properties import _resolve_path
    removed = set()
    for source in objects.values():
        from verify_embedded_fonts import embedded_fields
        if not patterned(source) and not embedded_fields(source, objects):
            continue
        stem = source.findtext('ID').replace('~', '~0').replace('/', '~1')
        key = prefix + '/' + source.tag + '/' + stem + '/Target'
        props = [p for p in children(target, 'property') if p[1] == key]
        if not props:
            continue
        if len(props) != 1:
            raise ValueError('填充缺少唯一来源绑定')
        if props[0][2] == '-':
            continue
        for path in props[0][2].split(' '):
            node = _resolve_path(target, path)
            if node[0] == 'polyline' and one(one(node, 'fill'), 'type')[1] == 'outline':
                removed.add(id(node))
    return [[node for node in item if id(node) not in removed] if isinstance(item, list) and item and item[0] == 'symbol'
            else item for item in target]
