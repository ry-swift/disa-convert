"""独立核对已放置矢量图片的原生填充、画框约束和完整面覆盖。"""
import math
from xml.etree import ElementTree as ET

from verify_pad_fields import children, one, close, point
from verify_rectangle_geometry import rectangle_parameters
from verify_region_geometry import source_outline, region_reference_error


def verify_image_group(targets, image, objects):
    sources = image.findall("Source")
    if len(sources) != 1:
        raise ValueError("独立图片回读只支持唯一二维面Source")
    for field in ("Mirror", "KeepRatio"):
        values = image.findall(field)
        if len(values) != 1 or (values[0].text or "").strip() not in ("false", "0"):
            raise ValueError("图片控制字段不属于已取证的静态子集: " + field)
    polygon = objects[(sources[0].text or "").strip()]
    board = objects[image.findtext("Board", "").strip()]
    if polygon.tag != "Polygon2D" or board.tag != "Rectangle":
        raise ValueError("图片Source或Board不属于已取证的几何类型")
    width, height, x, y, corners = rectangle_parameters(board)
    angle = float(board.findtext("Rotation", "0"))
    origin = point(board, "Position")
    if (width <= 0 or height <= 0 or angle != 0 or not math.isfinite(angle) or
            any(not math.isfinite(value) for value in origin) or x and y and any(corners)):
        raise ValueError("图片画框尺寸、旋转或倒角超出静态子集")
    reference_error = region_reference_error(polygon, objects)
    rings = [source_outline(polygon.findtext("Outline", "").strip(), objects,
                            reference_error=reference_error, explicit_closed=True)]
    rings += [source_outline((hole.text or "").strip(), objects,
                             reference_error=reference_error, explicit_closed=True)
              for hole in polygon.findall("Hole")]
    coordinates = [p for ring in rings for p in ring]
    if not coordinates:
        raise ValueError("图片源面没有有效轮廓")
    bounds = (min(p[0] for p in coordinates), min(p[1] for p in coordinates),
              max(p[0] for p in coordinates), max(p[1] for p in coordinates))
    outer = rings[0]
    outer_bounds = [(min(p[axis] for p in outer), max(p[axis] for p in outer)) for axis in (0, 1)]
    if any(not outer_bounds[axis][0] <= value[axis] <= outer_bounds[axis][1]
           for ring in rings[1:] for value in ring for axis in (0, 1)):
        raise ValueError("图片源洞越出外轮廓范围，不能当作无影响轮廓丢弃")
    expected = origin[0], origin[1] - height, origin[0] + width, origin[1]
    for actual, wanted in zip(bounds, expected):
        close(actual, wanted, "图片源面与画框边界", 0.001)
    for target in targets:
        if target[0] != "zone":
            continue
        allowed = {"net", "net_name", "min_thickness", "type", "fill", "boundary",
                   "subclass", "subclass_des", "tstamp"}
        if any(not isinstance(field, list) or not field or field[0] not in allowed for field in target[1:]):
            raise ValueError("图片原生填充含未核验的额外变换或字段")
        close(one(target, "net", 2)[1], 0, "图片原生填充网络", 0)
        if one(target, "net_name", 2)[1] != "":
            raise ValueError("图片原生填充不得被指派网络")
        close(one(target, "min_thickness", 2)[1], 0, "图片原生填充附加线宽", 0)
        boundary = one(target, "boundary")
        shape = one(boundary, "shape", 2)[1]
        allowed = {"shape", "line"} if shape == "Polygon" else {"shape", "parameters", "arc"}
        if any(not isinstance(field, list) or not field or field[0] not in allowed
               for field in boundary[1:]):
            raise ValueError("图片面边界含未核验的附加几何")
    # 复用原生实心面的独立覆盖证明，图片Target仍绑定真实FootprintImage对象。
    from verify_region_fields import verify_region_group
    face = ET.Element("FootprintRegion")
    for field, value in (("RegionType", "Fill"), ("Layer", image.findtext("Layer", "")),
                         ("Shape", (sources[0].text or "").strip())):
        ET.SubElement(face, field).text = value
    verify_region_group(targets, face, objects)


def verify_image_fields(tree, footprint, objects):
    from verify_region_fields import region_targets
    images = [objects[(ref.text or "").strip()] for ref in footprint.findall("Shapes")
              if ref.text and objects[ref.text.strip()].tag == "FootprintImage"]
    consumed = set()
    roots = {id(node) for node in tree if isinstance(node, list)}
    for image in images:
        targets = region_targets(tree, image)
        if any(id(node) not in roots or id(node) in consumed for node in targets):
            raise ValueError("图片Target不是唯一归属的封装根级原生面")
        verify_image_group(targets, image, objects)
        consumed.update(id(node) for node in targets)
    return consumed
