"""按逐对象Target关联区域，独立检查原生规则、静态填充与全部分片。"""
import math
import re
from verify_pad_fields import children, one, close
from verify_region_geometry import source_outline, closed, verify_face, verify_coverage


FILL_LAYERS = {"TopLayer": (4, 0, "Etch", "TOP"),
               "TopPasteMaskLayer": (7, 195, "Package Geometry", "Pastemask_Top"),
               "TopAssemblyLayer": (7, 209, "", "Assembly_Top"),
               "TopSilkscreenLayer": (7, 197, "Package Geometry", "Silkscreen_Top"),
               "BottomSilkscreenLayer": (7, 196, "Package Geometry", "Silkscreen_Bottom")}
POLYGON_FILL_LAYERS = {"PinSolderingLayer", "DocumentLayer", "ComponentBodyLayer",
                       "MultipleLayer", "TopSolderMaskLayer", "BottomSolderMaskLayer"}
KEEP_LAYERS = {"TopLayer": (0, "TOP"), "BottomLayer": (127, "BOTTOM"), "MultipleLayer": (-3, "All")}
FLAGS = {"Route": "tracks", "Via": "vias", "Pad": "pads", "Pour": "copperpour"}


def region_targets(tree, region):
    identity = region.findtext("ID", "").replace("~", "~0").replace("/", "~1")
    suffix = "/" + region.tag + "/" + identity + "/Target"
    values = [prop[2] for prop in children(tree, "property") if len(prop) >= 3 and prop[1].endswith(suffix)]
    if len(values) != 1:
        raise ValueError("区域缺少唯一的逐对象Target归属")
    if values[0] == '-':
        return []
    paths = values[0].split(" ")
    if len(set(paths)) != len(paths):
        raise ValueError("区域Target重复")
    result = []
    for path in paths:
        if not re.fullmatch(r"\$(?:/(?:0|[1-9][0-9]*))+", path):
            raise ValueError("区域Target路径非法")
        node = tree
        for component in path.split("/")[1:]:
            index = int(component)
            if not isinstance(node, list) or index >= len(node):
                raise ValueError("区域Target路径不存在")
            node = node[index]
        if not isinstance(node, list) or not node:
            raise ValueError("区域Target必须指向真实节点")
        result.append(node)
    return result


def _polygon_fill_boundary(target, layer):
    if target[0] != "fp_poly" or one(target, "layer", 2)[1] != layer:
        raise ValueError("实心多边形的原生类型或源层名被改变")
    allowed = {"pts", "stroke", "fill", "layer", "tstamp"}
    if any(not isinstance(field, list) or not field or field[0] not in allowed for field in target[1:]):
        raise ValueError("实心多边形含未支持的附加变换或字段")
    if one(target, "fill", 2)[1] != "yes":
        raise ValueError("实心多边形填充被关闭")
    stroke = one(target, "stroke", 3)
    close(one(stroke, "width", 2)[1], 0, "实心多边形轮廓宽度", 0)
    if one(stroke, "type", 2)[1] != "solid":
        raise ValueError("实心多边形轮廓类型被改变")
    points = []
    for value in one(target, "pts")[1:]:
        if not isinstance(value, list) or len(value) != 3 or value[0] != "xy":
            raise ValueError("实心多边形顶点类型或维度错误")
        point = float(value[1]), -float(value[2])
        if any(not math.isfinite(coordinate) for coordinate in point):
            raise ValueError("实心多边形顶点必须有限")
        points.append(point)
    points = closed(points)
    if len(set(points[:-1])) != len(points) - 1:
        raise ValueError("实心多边形包含重复顶点或坍缩边")
    # 将原生pts归一成现有边界读取结构，继续复用完整面及孔洞覆盖检查。
    return ["boundary", ["shape", "Polygon"], *[
        ["line", ["start", a[0], -a[1]], ["end", b[0], -b[1]]]
        for a, b in zip(points, points[1:])]]


def verify_region_group(targets, region, objects):
    from verify_compatibility import empty_graphic_fill, GRAPHIC_FILL_LAYERS
    if empty_graphic_fill(region, objects):
        if targets:
            raise ValueError('零面积图形填充不能生成虚构面积')
        return
    kind, layer = region.findtext("RegionType", ""), region.findtext("Layer", "")
    options = [node.text or "" for node in region.findall("ProhibitedOption")]
    # 兼容层按源 XML 原值匹配，只有原生规则的预期范围改为全层。
    if kind == "Keepout" and layer == "KEEPOUT":
        if FLAGS.keys().isdisjoint(options):
            raise ValueError("KEEPOUT 禁布区缺少可执行的原生禁止项")
        layer = "MultipleLayer"
    else:
        kind, layer = kind.strip(), layer.strip()
        options = [option.strip() for option in options]
    polygon = objects[region.findtext("Shape", "").strip()]
    if kind == "Keepin":
        verify_neutral_boundary(targets, polygon, objects, layer)
        return
    boundaries, polygon_signatures = [], set()
    polygon_fill = kind == "Fill" and layer in POLYGON_FILL_LAYERS
    for target in targets:
        if polygon_fill:
            if options:
                raise ValueError("Fill区域不能携带禁止选项")
            boundary = _polygon_fill_boundary(target, layer)
            signature = frozenset(frozenset((tuple(one(edge, "start", 3)[1:]),
                                            tuple(one(edge, "end", 3)[1:])))
                                  for edge in children(boundary, "line"))
            if signature in polygon_signatures:
                raise ValueError("实心多边形区域分片重复")
            polygon_signatures.add(signature)
            boundaries.append(boundary)
            continue
        if kind == "Keepout":
            if target[0] != "keepout" or layer not in KEEP_LAYERS or set(options) - (FLAGS.keys() | {"Text", "Region", "Outline", "Image"}):
                raise ValueError("禁布原生类型、层或禁止项不属于已证明子集")
            for option, native_flag in (*FLAGS.items(), (None, "footprints")):
                expected = "not_allowed" if option in options else "allowed"
                if one(target, native_flag, 2) != [native_flag, expected]:
                    raise ValueError("禁布规则被增加、删除或改变")
            expected_subclass = 19, KEEP_LAYERS[layer][0]
            expected_description = "Route Keepout", KEEP_LAYERS[layer][1]
        elif kind == "Fill":
            if target[0] != "zone" or layer not in FILL_LAYERS:
                raise ValueError("填充面缺少已证明的原生zone或制造层")
            expected_subclass = FILL_LAYERS[layer][:2]
            expected_description = FILL_LAYERS[layer][2:]
            # 静态填充必须有原生面，不能仅靠property或轮廓代表实际材料。
            if one(target, "type", 2)[1] != "static" or one(target, "fill", 2)[1] != "yes":
                raise ValueError("原生填充面被关闭或改为动态规则")
        else:
            raise ValueError("独立回读不认识区域类型")
        subclass = one(target, "subclass", 3)
        for value, expected in zip(subclass[1:], expected_subclass):
            close(value, expected, "区域层", 0)
        if one(target, "subclass_des", 3)[1:] != list(expected_description):
            raise ValueError("区域层说明与原生层不一致")
        boundaries.append(one(target, "boundary"))
    if not boundaries:
        raise ValueError("活动区域没有原生几何")
    if kind == 'Fill':
        from verify_compatibility import compatible_region_objects
        objects = compatible_region_objects(polygon, objects, layer in GRAPHIC_FILL_LAYERS)
    verify_face(boundaries, polygon, objects, polygon_fill=polygon_fill)


def verify_neutral_boundary(targets, polygon, objects, layer):
    from verify_region_geometry import region_reference_error
    reference_error = region_reference_error(polygon, objects)
    if polygon.tag == "Polygon2D":
        outlines = [closed(source_outline(polygon.findtext("Outline", "").strip(), objects, reference_error=reference_error,
                                         explicit_closed=True))]
        outlines.extend(closed(source_outline((hole.text or "").strip(), objects, reference_error=reference_error,
                                             explicit_closed=True)) for hole in polygon.findall("Hole"))
    elif polygon.tag == "Donut":
        from verify_curve_source import donut_rings
        outlines = list(donut_rings(polygon, error=reference_error))
    elif polygon.tag == "Stroke":
        outlines = [source_outline(polygon.findtext("ID"), objects, reference_error=reference_error)]
    else:
        raise ValueError("中性区域边界只接受已支持二维面")
    actual, edges = [], []
    for target in targets:
        if target[0] != "fp_line":
            raise ValueError("Keepin不得伪装成执行相反规则的禁布或填充")
        if one(target, "layer", 2)[1] != layer:
            raise ValueError("Keepin中性边界层被改变")
        for value, expected in zip(one(target, "subclass", 3)[1:], (0, 197)):
            close(value, expected, "Keepin中性边界层", 0)
        if one(target, "subclass_des", 3)[1:] != ["Board Geometry", layer]:
            raise ValueError("Keepin中性边界层说明被改变")
        close(one(target, "width", 2)[1], 0, "Keepin中性边界线宽", 0)
        a, b = one(target, "start", 3), one(target, "end", 3)
        start, end = (float(a[1]), -float(a[2])), (float(b[1]), -float(b[2]))
        edges.append((start, end))
    if len({tuple(sorted(edge)) for edge in edges}) != len(edges):
        raise ValueError("Keepin中性边界重复")
    while edges:
        start, end = edges.pop()
        pending = [start, end]
        while pending[-1] != pending[0]:
            connected = [(index, b if a == pending[-1] else a) for index, (a, b) in enumerate(edges) if pending[-1] in (a, b)]
            if len(connected) != 1:
                raise ValueError("Keepin中性边界不连续或分叉")
            index, following = connected[0]
            edges.pop(index)
            pending.append(following)
        actual.append(pending)
    if len(actual) != len(outlines):
        raise ValueError("Keepin中性边界缺边、重复或闭环数改变")
    for expected in outlines:
        for index, outline in enumerate(actual):
            try:
                verify_coverage(expected, [], [outline], curved=True,
                                curved_tolerance=0.001 - reference_error)
                actual.pop(index)
                break
            except ValueError:
                continue
        else:
            raise ValueError("Keepin中性边界几何被改变")


def verify_keepout_fields(tree, footprint, objects):
    regions = [objects[(ref.text or "").strip()] for ref in footprint.findall("Shapes")
               if ref.text and objects[ref.text.strip()].tag == "FootprintRegion"]
    from verify_image_fields import verify_image_fields
    consumed = verify_image_fields(tree, footprint, objects)
    root_nodes = {id(node) for node in tree if isinstance(node, list)}
    from verify_embedded_fonts import subset_for
    glyph_sources = set()
    for ref in footprint.findall('Shapes'):
        source = objects[ref.text.strip()]
        if source.tag in ('FootprintText', 'FootprintAttribute') and subset_for(objects.get(source.findtext('Text')), objects) is not None:
            if source.findtext('ID') in glyph_sources:
                continue
            glyph_sources.add(source.findtext('ID'))
            targets = region_targets(tree, source)
            if any(id(node) not in root_nodes or id(node) in consumed for node in targets):
                raise ValueError('字形Target不是独立的根节点')
            consumed.update(id(node) for node in targets)
    for region in regions:
        targets = region_targets(tree, region)
        if any(id(node) not in root_nodes for node in targets):
            raise ValueError("区域Target必须指向封装根节点的真实几何")
        if any(id(node) in consumed for node in targets):
            raise ValueError("不同区域错误共用原生Target")
        verify_region_group(targets, region, objects)
        consumed.update(id(node) for node in targets)
    actual = {id(node) for key in ("zone", "keepout", "fp_poly") for node in children(tree, key)}
    if actual - consumed:
        raise ValueError("目标增加了无源区域或未绑定分片")


def _source_outline(reference, objects, depth=0, _budget=None):
    return source_outline(reference, objects, depth, _budget)
