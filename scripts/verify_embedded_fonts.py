"""按源字形和目标填充集合独立回读；不依赖生产采样、三角化或分片算法。"""
import math
from verify_pad_fields import children, one, close
from verify_region_geometry import source_outline, closed, native_polygon, verify_coverage
from verify_footprint_attributes import key_display


def verify_void_witnesses(faces, rectangle, polygons):
    """误差带不能吞掉整个小孔；在源内洞及反相字形内部选取独立见证点。"""
    from verify_region_geometry import _intervals
    def contains(ring, x, y):
        return any(a < y < b for a, b in _intervals([ring], x))
    candidates = [hole for _, holes in faces for hole in holes]
    if rectangle is not None:
        candidates += [outer for outer, _ in faces]
    for ring in candidates:
        xs = sorted({p[0] for p in ring})
        if len(xs) < 2:
            raise ValueError('字形空隙退化')
        _, x = max((b - a, (a + b) / 2) for a, b in zip(xs, xs[1:]))
        for low, high in _intervals([ring], x):
            y = (low + high) / 2
            expected = any(contains(outer, x, y) and not any(contains(h, x, y) for h in holes)
                           for outer, holes in faces)
            if rectangle is not None:
                expected ^= contains(rectangle, x, y)
            if not expected and any(contains(p, x, y) for p in polygons):
                raise ValueError('源字形内洞或反相空隙被填平')


def subset_for(text, objects):
    if text is None:
        return None
    matches = [n for n in objects.values() if n.tag == 'FontSubsetting' and
               n.findtext('Text', '') == text.findtext('Text', '') and
               n.findtext('FontDefinition', '') == text.findtext('FontDefinition', '')]
    if len(matches) > 1:
        raise ValueError('内嵌字形匹配不唯一')
    return matches[0] if matches else None


def embedded_fields(source, objects):
    if source.tag not in ('SymbolText', 'FootprintText', 'SymbolAttribute', 'FootprintAttribute'):
        return {}
    text = objects.get(source.findtext('Text'))
    subset = subset_for(text, objects)
    if subset is None:
        return {}
    result = {}
    for prefix, node in (('Text2D/', text), ('FontDefinition/', objects[text.findtext('FontDefinition')]),
                         ('FontSubsetting/', subset)):
        counts = {}
        for field in node:
            key = 'EmbeddedFont/' + prefix + field.tag
            if field.tag in ('FontShape', 'InvertedExpansion'):
                key += '/' + str(counts.get(field.tag, 0))
                counts[field.tag] = counts.get(field.tag, 0) + 1
            if field.tag == 'OriginPoint':
                for axis in ('X', 'Y'):
                    result[key + '/' + axis] = ('string', field.findtext(axis, '0'))
            else:
                result[key] = ('string', field.text or '')
    return result


def verify_glyph_group(targets, source, objects, uses=1):
    text = objects[source.findtext('Text')]
    subset = subset_for(text, objects)
    if subset is None:
        raise ValueError('源文字没有内嵌字形')
    native_texts = [n for n in targets if n[0] in ('text', 'fp_text', 'property')]
    if uses < 1 or len(native_texts) != uses:
        raise ValueError('每次源字形使用必须绑定一个隐藏的原文节点')
    for native in native_texts:
        hidden = 'hide' in native if native[0] == 'fp_text' else 'hide' in one(native, 'effects')
        if not hidden:
            raise ValueError('内嵌字形的系统文字未隐藏，可能重复绘制')
    polygons = []
    for target in targets:
        if any(target is n for n in native_texts):
            continue
        if source.tag in ('SymbolText', 'SymbolAttribute'):
            if target[0] != 'polyline' or one(one(target, 'fill'), 'type')[1] != 'outline':
                raise ValueError('字形必须输出实心多边形')
            close(one(one(target, 'stroke'), 'width')[1], 0, '字形轮廓宽度', 0)
            stroke_color = [float(v) for v in one(one(target, 'stroke'), 'color')[1:]]
            if len(stroke_color) != 4 or stroke_color[3] != 0 or not any(stroke_color[:3]):
                raise ValueError('字形轮廓必须透明')
            rgba = source.findtext('FillColor')
            color = children(one(target, 'fill'), 'color')
            if rgba:
                if rgba[-2:].upper() == '00':
                    raise ValueError('透明字形应不发布可见面')
                expected = [int(rgba[i:i+2], 16) for i in (0, 2, 4)] + [int(rgba[6:8], 16) / 255]
                if len(color) != 1:
                    raise ValueError('字形颜色缺失')
                for a, b in zip(color[0][1:], expected):
                    close(a, b, '字形颜色')
            elif color:
                raise ValueError('字形增加了源未声明的颜色')
            polygons.append(closed([tuple(float(v) for v in p[1:]) for p in one(target, 'pts')[1:]]))
        else:
            from verify_region_fields import FILL_LAYERS, POLYGON_FILL_LAYERS, _polygon_fill_boundary
            layer = source.findtext('Layer')
            if layer in POLYGON_FILL_LAYERS:
                polygons.append(native_polygon(_polygon_fill_boundary(target, layer)))
            else:
                mapping = FILL_LAYERS.get(layer)
                if mapping is None or target[0] != 'zone' or one(target, 'type')[1] != 'static' or one(target, 'fill')[1] != 'yes':
                    raise ValueError('字形填充类型或层错误')
                if one(target, 'subclass')[1:] != [str(v) for v in mapping[:2]] or one(target, 'subclass_des')[1:] != list(mapping[2:]):
                    raise ValueError('字形层归属改变')
                polygons.append(native_polygon(one(target, 'boundary')))
    if (source.tag in ('SymbolText', 'SymbolAttribute') and source.findtext('FillColor', '').upper().endswith('00') or
            source.tag.endswith('Attribute') and not key_display(source) and
            source.findtext('ValueVisible', 'true').strip() in ('false', '0')):
        if polygons:
            raise ValueError('透明字形不应发布可见面')
        return
    if uses > 1:
        from collections import Counter
        repeated = Counter(tuple(ring) for ring in polygons)
        if any(count % uses for count in repeated.values()):
            raise ValueError('复用字形缺少或增加了某次使用的分片')
        polygons = [list(ring) for ring, count in repeated.items() for _ in range(count // uses)]
    if not polygons and not text.findall('InvertedExpansion'):
        raise ValueError('内嵌字形缺少实际面')
    size = float(text.findtext('FontSize', '1'))
    width, height = float(subset.findtext('Width')) * size, float(subset.findtext('Height')) * size
    font = objects[text.findtext('FontDefinition')]
    align = font.findtext('Align', 'Center')
    shift = (0 if align.endswith('Left') else -width if align.endswith('Right') else -width / 2,
             0 if align.startswith('Bottom') else -height if align.startswith('Top') else -height / 2)
    origin = tuple(float(text.findtext('OriginPoint/' + axis, '0')) for axis in ('X', 'Y'))
    angle = float(text.findtext('Rotation', '0'))
    mirror = -1 if text.findtext('Mirror', 'false').strip() in ('true', '1') else 1
    def transform(points):
        result = []
        for x, y in points:
            x, y = (x * size + shift[0]) * mirror, y * size + shift[1]
            result.append((origin[0] + x * math.cos(angle) - y * math.sin(angle),
                           origin[1] + x * math.sin(angle) + y * math.cos(angle)))
        return closed(result)
    faces = []
    for ref in subset.findall('FontShape'):
        face = objects[ref.text.strip()]
        error = 0.000005 / size
        if face.tag == 'Polygon2D':
            outer = source_outline(face.findtext('Outline').strip(), objects, reference_error=error, explicit_closed=True)
            holes = [source_outline(h.text.strip(), objects, reference_error=error, explicit_closed=True) for h in face.findall('Hole')]
        elif face.tag == 'Donut':
            from verify_curve_source import donut_rings
            outer, hole = donut_rings(face, error=error)
            holes = [hole]
        elif face.tag == 'Stroke':
            from verify_stroke_face import stroke_faces
            faces.extend((transform(outer), [transform(h) for h in holes])
                         for outer, holes in stroke_faces(face, objects, error))
            continue
        else:
            raise ValueError('字形引用不是Face2D')
        faces.append((transform(outer), [transform(h) for h in holes]))
    rectangle = None
    expansions = [float(n.text) for n in text.findall('InvertedExpansion')]
    if expansions:
        if len(expansions) != 4:
            raise ValueError('反相扩展必须提供四项')
        top, right, bottom, left = [v / size for v in expansions]
        w, h = width / size, height / size
        rectangle = transform([(-left, -bottom), (w + right, -bottom), (w + right, h + top), (-left, h + top)])
    verify_coverage(faces[0][0], faces[0][1], polygons, curved=True,
                    curved_tolerance=0.000995, source_faces=faces, xor_ring=rectangle, union_sources=True)
    verify_void_witnesses(faces, rectangle, polygons)


def verify_glyph_uses(target, targets, owner, source, objects):
    """逐单元核对复用次数，防止字形面被挪到其它子件。"""
    identity = source.findtext('ID')
    if source.tag in ('FootprintText', 'FootprintAttribute'):
        uses = sum((r.text or '').strip() == identity for r in owner.findall('Shapes'))
        glyph_targets = [n for n in targets if n[0] != 'property' and not
                         (key_display(source) and n[0] == 'fp_text' and n[1] in ('reference', 'value'))]
        verify_glyph_group(glyph_targets, source, objects, uses)
        return
    if source.tag == 'SymbolAttribute':
        from verify_attribute_glyphs import verify_attribute_glyphs
        verify_attribute_glyphs(target, targets, owner, source, objects)
        return
    parts = owner.findall('SubPart')
    units = children(target, 'symbol')
    if len(parts) > 1:
        groups = [(unit, sum((r.text or '').strip() == identity for r in part.findall('Shapes')))
                  for unit, part in zip(units, parts)]
    else:
        uses = sum((r.text or '').strip() == identity for r in parts[0].findall('Shapes')) if parts else 1
        groups = [(unit, uses if any(n is t for n in unit for t in targets) else 0) for unit in units]
    seen = 0
    for unit, uses in groups:
        group = [n for n in targets if any(n is child for child in unit)]
        if uses:
            verify_glyph_group(group, source, objects, uses)
        elif group:
            raise ValueError('字形绑定到了没有该源对象的单元')
        seen += len(group)
    if seen != len(targets):
        raise ValueError('字形必须属于当前符号的直属单元')


def verify_graphic_ownership(target, prefix, resolve):
    graphic_types = {'polyline', 'rectangle', 'circle', 'arc', 'bezier'} if target[0] == 'symbol' else {'zone', 'keepout', 'fp_poly', 'fp_line', 'fp_arc', 'fp_circle'}
    containers = children(target, 'symbol') if target[0] == 'symbol' else [target]
    actual = {id(node) for container in containers for node in container if isinstance(node, list) and node[0] in graphic_types}
    bound = set()
    for prop in children(target, 'property'):
        if prop[1].startswith(prefix + '/') and prop[1].endswith('/Target') and prop[2] != '-':
            for path in prop[2].split(' '):
                node = resolve(target, path)
                if node[0] in graphic_types:
                    bound.add(id(node))
    if actual != bound:
        raise ValueError('含内嵌字形的输出存在无归属或重复图形')
