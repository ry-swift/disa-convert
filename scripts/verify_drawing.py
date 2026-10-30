"""独立核对特殊符号用途、Netflag 连接点及 Drawing 轮廓；目标软件行为另行验收。"""
import math
from copy import deepcopy
from xml.etree import ElementTree as ET

from verify_pad_fields import children, one, point
from verify_arc_graphics import GRAPHICS, REFERENCE_ERROR, _geometry, _single_arc, _verify_trace
from verify_curve_source import _bezier
from verify_curve_topology import normalize_reference, validate_source_curves, validate_target_ring
from verify_rectangle_geometry import verify_closed_contour
from verify_region_geometry import source_outline
from verify_semantic_properties import _hidden
from verify_text_styles import _close, _verify_color


def drawing_objects(symbol, objects):
    if symbol.findtext("Purpose") != "Drawing":
        return objects
    # 参考副本沿用既有缺省兼容；不改原树、原件或普通元件的判据。
    result = dict(objects)
    for identity, source in objects.items():
        if source.tag == "NGON" and source.find("IsCircumscribed") is None:
            node = deepcopy(source)
            ET.SubElement(node, "IsCircumscribed").text = "true"
            result[identity] = node
        elif source.tag == "SymbolShape" and source.find("FillStyle") is None and any(
                source.find(field) is not None for field in ("FillColor", "FillVisible")):
            node = deepcopy(source)
            ET.SubElement(node, "FillStyle").text = "Solid"
            result[identity] = node
    return result


def verify_line_style(native, source):
    style = source.findtext("LineStyle")
    expected = {"Solid": "solid", "Dash": "dash", "Dot": "dot", "DotDash": "dash_dot",
                "Phantom": "dash_dot_dot"}
    if style is not None and style not in expected:
        raise ValueError("源线型不在标准枚举中")
    types = children(one(native, "stroke"), "type")
    if len(types) != int(style is not None) or (types and types[0] != ["type", expected[style]]):
        raise ValueError("符号线型被改变")


def _verify_style(native, source):
    line_visible = source.findtext("LineVisible", "true").strip() not in ("false", "0")
    width = source.findtext("LineWidth")
    style = source.findtext("LineStyle")
    line_color = source.findtext("LineColor") if line_visible else "00000000"
    strokes = children(native, "stroke")
    expected_stroke = width is not None or style is not None or line_color is not None
    if len(strokes) != int(expected_stroke):
        raise ValueError("Drawing 轮廓样式缺失或新增")
    if strokes:
        stroke = strokes[0]
        widths = children(stroke, "width")
        expected_width = float(width) if line_visible and width is not None else 0 if not line_visible else None
        if len(widths) != int(expected_width is not None):
            raise ValueError("Drawing 线宽缺失或新增")
        if expected_width is not None:
            _close(one(stroke, "width", 2)[1], expected_width, "Drawing线宽")
        verify_line_style(native, source)
        role = ET.Element("SymbolShape")
        if line_color is not None:
            ET.SubElement(role, "FillColor").text = line_color
        _verify_color(stroke, role)
    fill_color = source.findtext("FillColor", "")
    filled = (source.findtext("FillStyle", "None") != "None" and
              source.findtext("FillVisible", "true").strip() not in ("false", "0") and
              not fill_color.upper().endswith("00"))
    from verify_symbol_fill import patterned
    if patterned(source):
        filled = False
    fill = one(native, "fill")
    if one(fill, "type", 2)[1] != ("outline" if filled else "none"):
        raise ValueError("Drawing 填充或可见性被改变")
    _verify_color(fill, source if filled else None)


def verify_symbol_purpose(target, symbol, parts, objects):
    purpose = symbol.findtext("Purpose")
    for key in ("in_bom", "on_board"):
        if one(target, key, 2)[1] != ("no" if purpose in ("Drawing", "Netflag", "Netport", "NoneElectric") else "yes"):
            raise ValueError("符号 BOM/上板开关与源用途不一致")
    if purpose in ("Netflag", "Netport"):
        pins = [objects[(ref.text or "").strip()] for part in parts for ref in part.findall("Shapes")]
        pins = [pin for pin in pins if pin.tag == "Pin"]
        native_pins = [pin for unit in children(target, "symbol") for pin in children(unit, "pin")]
        if len(pins) != len(native_pins):
            raise ValueError("Netflag 引脚数量改变")
        for source, native in zip(pins, native_pins):
            expected = (*point(source, "Location"), float(source.findtext("Rotation", "0")) * 180 / math.pi,
                        float(source.findtext("PinLength", "0")))
            actual = (*one(native, "at", 4)[1:], one(native, "length", 2)[1])
            if any(not math.isfinite(float(a)) or not math.isfinite(e) or abs(float(a) - e) > tolerance
                   for a, e, tolerance in zip(actual, expected, (0.0000011, 0.0000011, 0.00011, 0.0000011))):
                raise ValueError("Netflag 引脚连接点、角度或长度改变")
    if purpose != "Drawing":
        return
    units = children(target, "symbol")
    for index, part in enumerate(parts):
        sources = [objects[(ref.text or "").strip()] for ref in part.findall("Shapes")]
        sources = [node for node in sources if node.tag == "SymbolShape" and not _hidden(node)]
        selected = units if len(parts) == 1 else units[index:index + 1]
        natives = [node for unit in selected for node in unit if isinstance(node, list) and node and node[0] in GRAPHICS]
        if len(natives) != len(sources):
            raise ValueError("Drawing 图形数量或子件归属改变")
        for native, source in zip(natives, sources):
            _verify_style(native, source)
            reference = (source.findtext("Shape") or "").strip()
            validate_source_curves(reference, objects)
            if _geometry(source, objects):
                continue  # 圆弧的方向、原始角和完整轨迹由既有回读器核对。
            geometry = objects[reference]
            if native[0] == "circle":
                geometry = _single_arc(reference, objects)
                if geometry.tag not in ("Circle2D", "Ellipse2D"):
                    raise ValueError("Drawing 非圆源图形被替换为圆")
                radius = float(one(native, "radius", 2)[1])
                radii = [float(geometry.findtext(field)) for field in
                         (("Radius",) if geometry.tag == "Circle2D" else ("RadiusX", "RadiusY"))]
                error = math.dist(tuple(float(v) for v in one(native, "center", 3)[1:]), point(geometry, "CenterPoint"))
                if (not math.isfinite(radius) or radius <= 0 or not math.isfinite(error) or
                        any(not math.isfinite(r) or r <= 0 for r in radii) or error + max(abs(radius - r) for r in radii) > 0.001):
                    raise ValueError("Drawing 圆轮廓超过0.001mm误差预算")
                continue
            if native[0] == "rectangle":
                start, end = one(native, "start", 3), one(native, "end", 3)
                x1, y1, x2, y2 = map(float, (*start[1:], *end[1:]))
                points = [(x1, y1), (x2, y1), (x2, y2), (x1, y2), (x1, y1)]
                validate_target_ring(points)
                verify_closed_contour(points, source_outline(reference, objects, reference_error=REFERENCE_ERROR),
                                      0.001 - REFERENCE_ERROR)
                continue
            elif native[0] in ("polyline", "bezier"):
                points = [tuple(float(v) for v in p[1:]) for p in children(one(native, "pts"), "xy")]
            else:
                raise ValueError("Drawing 原生图形类型与源轮廓不一致")
            actual = _bezier(points, [8000000], error=REFERENCE_ERROR) if native[0] == "bezier" else points
            expected = source_outline(reference, objects, reference_error=REFERENCE_ERROR)
            expected, closed = normalize_reference(expected, reference, objects)
            if geometry.tag == "Rectangle" and (float(geometry.findtext("Width")) == 0 or float(geometry.findtext("Height")) == 0):
                expected, closed = list(dict.fromkeys(expected)), False
            if geometry.tag in ("Ellipse2D", "Rectangle", "NGON") and closed:
                validate_target_ring(actual)
            _verify_trace(actual, expected, REFERENCE_ERROR if native[0] == "bezier" else 0,
                          closed=closed)
