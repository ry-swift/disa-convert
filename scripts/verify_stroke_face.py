"""从圆弧的法向偏移与端点半圆独立构造细参考；完整一周保留内洞。"""
import math
from verify_pad_fields import point
from verify_curve_source import _arc, straight_extent


def stroke_rings(stroke, objects, error=.000025):
    curve = objects[stroke.findtext('Curve').strip()]
    half = float(stroke.findtext('Width')) / 2
    if not math.isfinite(half) or half <= 0:
        raise ValueError('Stroke宽度非法')
    if curve.tag != 'Arc2D':
        start, end = straight_extent(stroke.findtext('Curve').strip(), objects)
        if start == end:
            return _arc(start, half, half, 0, 0, math.tau, error), []
        angle = math.atan2(end[1] - start[1], end[0] - start[0])
        ring = _arc(end, half, half, 0, angle - math.pi / 2, angle + math.pi / 2, error)
        ring += _arc(start, half, half, 0, angle + math.pi / 2, angle + 3 * math.pi / 2, error)
        return ring + ring[:1], []
    center, radius = point(curve, 'CenterPoint'), float(curve.findtext('Radius'))
    a, b = float(curve.findtext('StartAngle')), float(curve.findtext('EndAngle'))
    sweep = abs(b - a)
    if not 0 < half < radius or sweep <= 0 or sweep > math.tau:
        raise ValueError('Stroke偏移或扫角超出已验证范围')
    if sweep == math.tau:
        return _arc(center, radius + half, radius + half, 0, 0, math.tau, error), [_arc(center, radius - half, radius - half, 0, 0, math.tau, error)]
    if sweep > math.pi:
        raise ValueError('开放Stroke端帽交叠尚未验证')
    begin, end = min(a, b), max(a, b)
    at = lambda angle: (center[0] + radius * math.cos(angle), center[1] + radius * math.sin(angle))
    curves = [_arc(center, radius + half, radius + half, 0, begin, end, error),
              _arc(at(end), half, half, 0, end, end + math.pi, error),
              _arc(center, radius - half, radius - half, 0, end, begin, error),
              _arc(at(begin), half, half, 0, begin + math.pi, begin + math.tau, error)]
    ring = curves[0]
    for segment in curves[1:]: ring += segment[1:]
    ring[-1] = ring[0]
    return ring, []
