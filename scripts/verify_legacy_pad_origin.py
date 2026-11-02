"""独立识别用户确认的历史矩形焊盘原点写法，不放宽一般几何规则。"""
import math
import sys

from verify_rectangle_geometry import rectangle_parameters


def legacy_rectangle(stack, objects):
    if stack.findtext('Name', '') or stack.findtext('PadStackType', '') != 'BlindBuriedVia':
        return None
    layers = stack.findall('LayerPadShape')
    shared = None
    for layer in layers:
        if any((layer.findtext(role, '') or '').strip() for role in ('ThermalPad', 'AntiPad')):
            return None
        shape = objects.get((layer.findtext('RegularPad', '') or '').strip())
        if shape is None or shape.tag != 'PadShape' or len(shape.findall('Shape')) != 1:
            return None
        rectangle = objects.get(shape.findtext('Shape', '').strip())
        if rectangle is None or rectangle.tag != 'Rectangle' or shared is not None and rectangle is not shared:
            return None
        shared = rectangle
    if shared is None:
        return None
    width, height, chamfer_x, chamfer_y, corners = rectangle_parameters(shared)
    x, y = (float(shared.findtext('Position/' + axis, '0')) for axis in ('X', 'Y'))
    if (min(width, height) <= 0 or any(corners) or
            float(shared.findtext('Rotation', '0')) != 0 or not all(map(math.isfinite, (x, y)))):
        return None
    tolerance = min(1e-7, 64 * sys.float_info.epsilon * max(1, abs(x), abs(y), width, height))
    if abs(x - width / 2) > tolerance or abs(y + height / 2) > tolerance:
        return None
    drill = stack.find('Drill')
    if drill is None:
        return shared, False
    # 原始七条必须唯一；合并重复层或抵消两处孔偏移会误认真实偏心。
    names = [layer.findtext('Layer', '') for layer in layers]
    if len(names) != 7 or set(names) != {
            'TopLayer', 'InnerLayer', 'BottomLayer', 'TopSolderMaskLayer',
            'BottomSolderMaskLayer', 'TopPasteMaskLayer', 'BottomPasteMaskLayer'}:
        return None
    hole = objects.get((drill.findtext('HoleShape', '') or '').strip())
    positions = drill.findall('DrillArray')
    if (hole is None or hole.tag != 'Circle2D' or len(positions) != 1 or
            drill.findtext('Plated', 'true').strip() not in ('true', '1')):
        return None
    center = [float(hole.findtext('CenterPoint/' + axis, '0')) for axis in ('X', 'Y')]
    placement = [float(positions[0].findtext(axis, '0')) for axis in ('X', 'Y')]
    radius = float(hole.findtext('Radius', '0'))
    if any(v != 0 for v in center + placement) or not 0 < 2 * radius < min(width, height):
        return None
    if chamfer_x == chamfer_y == 0:
        return shared, False
    rounded = (chamfer_x > 0 and chamfer_y > 0 and abs(width - height) <= tolerance and
               abs(chamfer_x - width / 2) <= tolerance and abs(chamfer_y - width / 2) <= tolerance)
    return (shared, True) if rounded else None


def pad_source_shape(stack, geometry, objects, approximate_regular_pad):
    from verify_pad_fields import source_shape
    expected = source_shape(geometry, objects, approximate_regular_pad)
    legacy = legacy_rectangle(stack, objects) if approximate_regular_pad else None
    if legacy and legacy[0] is geometry:
        if legacy[1]:
            diameter = float(geometry.findtext('Width'))
            return 'circle', (diameter, diameter), (0, 0), 0
        return expected[0], expected[1], (0, 0), expected[3]
    return expected
