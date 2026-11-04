"""从原XML提取常规焊盘及孔的独立解析形状，不读取生产IR。"""
import math
from verify_rectangle_geometry import rectangle_parameters, rectangle_outline


def source_shape(node, objects, approximate_regular_pad=False):
    from verify_pad_fields import point, rotate, straight_extent
    if node.tag == "Polygon2D":
        from verify_polygon_pad import source_polygon
        return "custom", source_polygon(node, objects, approximate_regular_pad), (0, 0), 0.0
    if node.tag == "Circle2D":
        diameter = float(node.findtext("Radius")) * 2
        return "circle", (diameter, diameter), point(node, "CenterPoint"), 0.0
    if node.tag == "Rectangle":
        width, height, x, y, corners = rectangle_parameters(node)
        angle = float(node.findtext("Rotation", "0"))
        shift = rotate((width / 2, -height / 2), angle)
        origin = point(node, "Position")
        center = origin[0] + shift[0], origin[1] + shift[1]
        if x and y and any(corners):
            if x == y and corners == ("LineSgement",) * 4:
                return "chamferedrect", (width, height, x), center, angle
            if x == y == min(width, height) / 2 and corners == ("Elliptic",) * 4:
                return "circle" if width == height else "oval", (width, height), center, angle
            if approximate_regular_pad and x == y and corners == ("Elliptic",) * 4:
                return "rounded_rectangle", (width, height, x), center, angle
            if approximate_regular_pad:
                return "custom", rectangle_outline(node, 0.000005), (0, 0), 0.0
            raise ValueError("独立回读尚未实现此原生倒角焊盘")
        return "rectangle", (width, height), center, angle
    if node.tag == "Stroke":
        try:
            start, end = straight_extent(node.findtext("Curve", "").strip(), objects)
        except ValueError:
            if approximate_regular_pad:
                return "stroke_custom", (node, objects), (0, 0), 0.0
            raise
        width = float(node.findtext("Width"))
        length = math.dist(start, end)
        return ("oval", (length + width, width), ((start[0] + end[0]) / 2, (start[1] + end[1]) / 2),
                math.atan2(end[1] - start[1], end[0] - start[0]))
    raise ValueError("独立回读尚未实现此焊盘几何: " + node.tag)
