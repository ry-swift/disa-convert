"""多Source图片按独立源面并集验收；相交面不能重复计入材料或填平源洞。"""
from verify_pad_fields import one
from verify_region_geometry import source_outline, native_polygon, verify_coverage
from verify_region_fields import FILL_LAYERS, POLYGON_FILL_LAYERS, _polygon_fill_boundary


def image_faces(image, objects):
    faces = []
    for reference in image.findall('Source'):
        source = objects[reference.text.strip()]
        if source.tag == 'Polygon2D':
            outer = source_outline(source.findtext('Outline'), objects, reference_error=.000005, explicit_closed=True)
            holes = [source_outline(h.text.strip(), objects, reference_error=.000005, explicit_closed=True) for h in source.findall('Hole')]
        elif source.tag == 'Donut':
            from verify_curve_source import donut_rings
            outer, inner = donut_rings(source, .000005)
            holes = [inner]
        elif source.tag == 'Stroke':
            from verify_stroke_face import stroke_faces
            faces.extend(stroke_faces(source, objects, .000005))
            continue
        else:
            raise ValueError('图片Source必须为合法Face2D')
        faces.append((outer, holes))
    return faces


def verify_image_union(targets, image, faces):
    polygons = []
    layer = image.findtext('Layer')
    for target in targets:
        if layer in POLYGON_FILL_LAYERS:
            boundary = _polygon_fill_boundary(target, layer)
        else:
            mapping = FILL_LAYERS.get(layer)
            if mapping is None or target[0] != 'zone' or one(target, 'type')[1] != 'static' or one(target, 'fill')[1] != 'yes':
                raise ValueError('图片填充类型或层错误')
            if one(target, 'subclass')[1:] != [str(v) for v in mapping[:2]] or one(target, 'subclass_des')[1:] != list(mapping[2:]):
                raise ValueError('图片填充层归属改变')
            boundary = one(target, 'boundary')
        polygons.append(native_polygon(boundary))
    verify_coverage(faces[0][0], faces[0][1], polygons, curved=True, curved_tolerance=.000995,
                    source_faces=faces, union_sources=True)
    from verify_embedded_fonts import verify_void_witnesses
    verify_void_witnesses(faces, None, polygons)
