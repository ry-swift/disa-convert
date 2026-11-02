"""独立识别用户确认的历史矩形焊盘原点写法，不放宽一般几何规则。"""
import math
import sys

from verify_rectangle_geometry import rectangle_parameters


def legacy_rectangle(stack, objects):
    if (stack.find('Drill') is not None or stack.findtext('Name', '') or
            stack.findtext('PadStackType', '') != 'BlindBuriedVia'):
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
    width, height, _, _, corners = rectangle_parameters(shared)
    x, y = (float(shared.findtext('Position/' + axis, '0')) for axis in ('X', 'Y'))
    if (min(width, height) <= 0 or any(corners) or
            float(shared.findtext('Rotation', '0')) != 0 or not all(map(math.isfinite, (x, y)))):
        return None
    tolerance = min(1e-7, 64 * sys.float_info.epsilon * max(1, abs(x), abs(y), width, height))
    return shared if abs(x - width / 2) <= tolerance and abs(y + height / 2) <= tolerance else None


def pad_source_shape(stack, geometry, objects, approximate_regular_pad):
    from verify_pad_fields import source_shape
    expected = source_shape(geometry, objects, approximate_regular_pad)
    if approximate_regular_pad and legacy_rectangle(stack, objects) is geometry:
        return expected[0], expected[1], (0, 0), expected[3]
    return expected
