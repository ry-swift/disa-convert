"""独立识别用户确认的历史矩形焊盘原点写法，不放宽一般几何规则。"""
import math
import sys

from verify_rectangle_geometry import rectangle_parameters


def separate_mask_shift(stack, objects):
    if (stack.findtext('Name', '') or stack.findtext('PadStackType', '') != 'BlindBuriedVia' or
            stack.find('Drill') is not None):
        return None
    entries = stack.findall('LayerPadShape')
    names = [entry.findtext('Layer', '') for entry in entries]
    if len(names) != 3 or set(names) != {'TopLayer', 'TopSolderMaskLayer', 'TopPasteMaskLayer'}:
        return None
    layers = {}
    for entry, name in zip(entries, names):
        if any((entry.findtext(role, '') or '').strip() for role in ('ThermalPad', 'AntiPad')):
            return None
        shape = objects.get((entry.findtext('RegularPad', '') or '').strip())
        if shape is None or shape.tag != 'PadShape' or len(shape.findall('Shape')) != 1:
            return None
        rectangle = objects.get(shape.findtext('Shape', '').strip())
        if rectangle is None or rectangle.tag != 'Rectangle':
            return None
        layers[name] = rectangle
    copper, mask = layers['TopLayer'], layers['TopSolderMaskLayer']
    if copper is not layers['TopPasteMaskLayer'] or copper is mask:
        return None
    dimensions = []
    for rectangle in (copper, mask):
        width, height, _, _, corners = rectangle_parameters(rectangle)
        x, y = (float(rectangle.findtext('Position/' + axis, '0')) for axis in ('X', 'Y'))
        if (not all(map(math.isfinite, (width, height, x, y))) or min(width, height) <= 0 or
                any(corners) or float(rectangle.findtext('Rotation', '0')) != 0):
            return None
        dimensions.append((width, height, x, y))
    width, height, x, y = dimensions[0]
    mask_width, mask_height, mask_x, mask_y = dimensions[1]
    tolerance = min(1e-7, 64 * sys.float_info.epsilon * max(1, *(abs(v) for row in dimensions for v in row)))
    delta = mask_width - width
    if (abs(x - width / 2) > tolerance or abs(y + height / 2) > tolerance or
            delta <= 0 or mask_height <= height or abs(mask_height - height - delta) > tolerance or
            abs(mask_x - (x - delta)) > tolerance or abs(mask_y - (y - delta)) > tolerance):
        return None
    # 独立回读按铜中心整体平移，各层之间的差值必须仍由原生偏移表达。
    shift = x + width / 2, y - height / 2
    return shift if all(map(math.isfinite, shift)) else None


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
        width, height, x, y, _ = rectangle_parameters(geometry)
        layers = [layer.findtext('Layer', '') for layer in stack.findall('LayerPadShape')]
        if (stack.find('Drill') is None and len(layers) == 3 and
                set(layers) == {'TopLayer', 'TopSolderMaskLayer', 'TopPasteMaskLayer'} and
                x == y and min(width, height) / 2 < x <= 100):
            return 'legacy_rounded_rectangle', (width, height, min(width, height) * x / 200), (0, 0), 0
        if legacy[1]:
            diameter = float(geometry.findtext('Width'))
            return 'circle', (diameter, diameter), (0, 0), 0
        return expected[0], expected[1], (0, 0), expected[3]
    shift = separate_mask_shift(stack, objects) if approximate_regular_pad else None
    if shift is not None:
        center = expected[2][0] - shift[0], expected[2][1] - shift[1]
        return expected[0], expected[1], center, expected[3]
    return expected
