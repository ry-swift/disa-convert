"""按源端点身份判断闭环，不把绘图容差或三角函数残差当成闭合依据。"""
import math
from fractions import Fraction
from verify_pad_fields import point


def exact_turn(start, end):
    return abs(Fraction(end) - Fraction(start)) == Fraction(math.tau)


def _endpoint(reference, objects, first, budget, depth=0):
    budget[0] -= 1
    if budget[0] < 0 or depth >= 128 or reference not in objects:
        raise ValueError('独立曲线端点身份检查超过预算或引用缺失')
    node = objects[reference]
    if node.tag == 'Polycurve2D':
        refs = node.findall('Curve')
        if not refs:
            raise ValueError('源组合曲线不能为空')
        # 源尾零长Line仍是显式端点锚点，不能随参考采样的无操作段一起丢弃。
        child = refs[0 if first else -1]
        return _endpoint((child.text or '').strip(), objects, first, budget, depth + 1)
    if node.tag == 'LineSegment2D':
        return tuple(Fraction(v) for v in point(node, 'StartPoint' if first else 'EndPoint')), None, None
    if node.tag == 'BezierCurve2D':
        controls = node.findall('ControlPoint')
        if not controls:
            raise ValueError('源Bezier缺少端点')
        return tuple(Fraction(float(controls[0 if first else -1].findtext(axis))) for axis in ('X', 'Y')), None, None
    if node.tag in ('Arc2D', 'EllipticArc2D'):
        center = point(node, 'CenterPoint')
        angle = float(node.findtext('StartAngle' if first else 'EndAngle'))
        anchor = None
        if node.tag == 'Arc2D':
            radius = float(node.findtext('Radius'))
            parameters = node.tag, center, radius
            for quarter in range(-4, 5):
                if angle == quarter * (math.pi / 2):
                    unit = ((1, 0), (0, 1), (-1, 0), (0, -1))[quarter % 4]
                    # 分数精确加法防止中心±半径的舍入吞掉真实微隙。
                    anchor = tuple(Fraction(c) + Fraction(radius) * sign for c, sign in zip(center, unit))
                    break
        else:
            axis = point(node, 'AxisX') if node.find('AxisX') is not None else (1, 0)
            parameters = node.tag, center, float(node.findtext('RadiusX')), float(node.findtext('RadiusY')), axis
        return anchor, parameters, angle
    if node.tag in ('Circle2D', 'Ellipse2D', 'Rectangle', 'NGON'):
        return None, ('closed-object', reference), 0.0
    raise ValueError('独立闭环身份尚未支持: ' + node.tag)


def source_closed(reference, objects):
    first = _endpoint(reference, objects, True, [8000000])
    last = _endpoint(reference, objects, False, [8000000])
    if first[0] is not None and last[0] is not None and first[0] == last[0]:
        return True
    return (first[1] is not None and first[1] == last[1] and
            (first[2] == last[2] or exact_turn(first[2], last[2])))
