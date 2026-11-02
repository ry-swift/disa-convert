"""独立用解析支撑函数核对历史圆角焊盘的完整凸轮廓。"""
import math


def rounded_contour_error(points, size):
    """在边法向和坐标轴之间求解析极值，不依赖生产采样角或点数。"""
    width, height, radius = size
    if (not all(math.isfinite(v) for v in size) or
            not 0 < radius <= min(width, height) / 2):
        raise ValueError('解析圆角尺寸非法')
    half_x, half_y = width / 2 - radius, height / 2 - radius
    tau = 2 * math.pi
    transitions = {}
    for index, a in enumerate(points):
        b = points[(index + 1) % len(points)]
        normal = math.atan2(a[0] - b[0], b[1] - a[1]) % tau
        transitions[normal] = (index + 1) % len(points)
    events = sorted({0.0, math.pi / 2, math.pi, 3 * math.pi / 2, tau, *transitions})
    active = None
    maximum = 0.0
    for low, high in zip(events, events[1:]):
        middle = (low + high) / 2
        if active is None:
            active = max(range(len(points)), key=lambda i:
                         points[i][0] * math.cos(middle) + points[i][1] * math.sin(middle))
        else:
            active = transitions.get(low, active)
        x, y = points[active]
        x -= math.copysign(half_x, math.cos(middle))
        y -= math.copysign(half_y, math.sin(middle))
        candidates = [low, high]
        direction = math.atan2(y, x)
        for candidate in (direction % tau, (direction + math.pi) % tau):
            if low <= candidate <= high:
                candidates.append(candidate)
        maximum = max(maximum, *(abs(x * math.cos(a) + y * math.sin(a) - radius)
                                 for a in candidates))
    return maximum


def compare_rounded(actual, expected, target_at=(0, 0, 0), source_at=(0, 0, 0)):
    from verify_curve_topology import grid_point
    from verify_pad_fields import rotate
    from verify_polygon_pad import native_polygon
    if actual[0] != 'custom':
        raise ValueError('历史圆角焊盘被替换为其他形状')
    points = native_polygon(actual)[:-1]
    grid = [grid_point(p) for p in points]
    turns = []
    for i, b in enumerate(grid):
        a, c = grid[i - 1], grid[(i + 1) % len(grid)]
        turns.append((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]))
    signs = {1 if value > 0 else -1 for value in turns if value}
    if len(signs) != 1:
        raise ValueError('圆角焊盘出现凹陷或退化，不能仅按凸包验收')
    # 去掉严格共线点后，法向扫过每条边只切换一次支撑顶点。
    points = [p for p, turn in zip(points, turns) if turn]
    if -1 in signs:
        points.reverse()
    _, size, center, angle = expected
    source_shift = rotate(center, source_at[2])
    delta = (target_at[0] - source_at[0] - source_shift[0],
             target_at[1] - source_at[1] - source_shift[1])
    relative = source_at[2] + angle
    points = [rotate((p[0] + delta[0], p[1] + delta[1]), -relative)
              for p in (rotate(p, target_at[2]) for p in points)]
    if any(not math.isfinite(v) for point in points for v in point):
        raise ValueError('圆角焊盘全局位置非法')
    error = rounded_contour_error(points, size)
    if not math.isfinite(error) or error > 0.001:
        raise ValueError('历史圆角完整轮廓误差超过0.001mm: ' + str(error))
    return error
