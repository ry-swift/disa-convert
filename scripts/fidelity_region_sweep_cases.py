"""大面回读优化的保守筛选、精确截面和完整覆盖回归。"""
from fractions import Fraction

from verify_region_geometry import _intervals, verify_coverage
from verify_region_sweep import EdgeIndex, PolygonProfiles, edge_pairs
from verify_region_band import _inside_band


def run_region_sweep_cases():
    def rectangle(x, y, width=1, height=1):
        return [(x, y), (x + width, y), (x + width, y + height), (x, y + height), (x, y)]
    points = ((-1, -1), (-1, 0), (0, 0), (0, 1), (1, 0), (1, 1))
    edges = [(a, b) for index, a in enumerate(points) for b in points[index + 1:]]
    def pair_key(pair):
        return tuple(sorted(tuple(sorted(edge)) for edge in pair))
    expected = [(first, second) for index, first in enumerate(edges) for second in edges[index + 1:]
                if all(max(min(first[0][axis], first[1][axis]), min(second[0][axis], second[1][axis])) <=
                       min(max(first[0][axis], first[1][axis]), max(second[0][axis], second[1][axis]))
                       for axis in (0, 1))]
    assert sorted(map(pair_key, edge_pairs(edges, [8000000]))) == sorted(map(pair_key, expected)), \
        '接触、共线和同X边不得被宽阶段省略'
    index = EdgeIndex(edges)
    for bounds in ([(0, 0), (0, 0)], [(0, 1), (0, 1)], [(-0.5, 0.5), (-0.5, 0.5)]):
        expected = [(a, b) for a, b in edges if all(max(a[axis], b[axis]) >= low and
                    min(a[axis], b[axis]) <= high for axis, (low, high) in enumerate(bounds))]
        assert sorted(index.query(bounds, [8000000])) == sorted(expected)
    bounds = [[0, 0], [0, 0]]
    expected = index.query(bounds, [8000000])
    returned = index.query(bounds, [len(expected) + 1])
    returned.clear()
    assert index.query(bounds, [len(expected) + 1]) == expected, '返回值修改不能污染静态查询缓存'
    bounds[0][:] = [1, 1]
    assert sorted(index.query(bounds, [8000000])) == sorted(
        (a, b) for a, b in edges if all(max(a[axis], b[axis]) >= low and min(a[axis], b[axis]) <= high
        for axis, (low, high) in enumerate(bounds))), '缓存键必须冻结完整查询框'
    try:
        index.query(bounds, [0])
    except ValueError:
        pass
    else:
        raise AssertionError('缓存命中不得绕过8M预算')
    band = EdgeIndex([((0, 0), (1, 0))])
    _inside_band(((0.1, 0), (0.2, 0.00001), (0.3, 0)), band, 0.0001, [8000000])
    budget = [4]
    _inside_band(((0.4, 0), (0.5, 0.00001), (0.6, 0)), band, 0.0001, budget)
    assert budget == [0], '复用源边仍须逐个核验新顶点并计费'
    for triangle in (((0.4, 0), (0.5, 0.0002), (0.6, 0)),
                     ((1.00009, 0.00009), (1.00008, 0.00009), (1.00009, 0.00008))):
        try:
            _inside_band(triangle, band, 0.0001, [8000000])
        except ValueError:
            pass
        else:
            raise AssertionError('源边缓存不能放过新顶点或圆帽外侧')
    try:
        _inside_band(((0.1, 0), (0.2, 0.00001), (0.3, 0)),
                     EdgeIndex([((0, 2), (1, 2))]), 0.0001, [8000000])
    except ValueError:
        pass
    else:
        raise AssertionError('源边证明不能跨源索引复用')
    _inside_band(((0.85, 0), (1, 0.15), (1, 0)),
                 EdgeIndex([((0, 0), (1, 0)), ((1, 0), (1, 1))]), 0.1, [8000000])
    try:
        _inside_band(((0.85, 0), (1, 0.15), (1, 0)),
                     EdgeIndex([((0, 0), (1, 0)), ((1, 0), (1, 1))]), 0.1, [20])
    except ValueError as error:
        assert '工作预算' in str(error)
    else:
        raise AssertionError('查询后的实际源边距离也必须受8M预算约束')
    polygons = [rectangle(0.1, 0.2, 3.1, 2.8), [(0.3, 0.4), (2.7, 0.5), (1.6, 2.1), (0.3, 0.4)]]
    profiles = PolygonProfiles(polygons)
    xs = sorted({p[0] for polygon in polygons for p in polygon})
    for low, high in zip(xs, xs[1:]):
        profiles.advance(low)
        for fraction in (Fraction(1, 3), Fraction(2, 3)):
            x = Fraction(low) + (Fraction(high) - Fraction(low)) * fraction
            assert profiles.intervals(x, [8000000]) == _intervals(polygons, x), \
                '活动边截面必须与原有全边Fraction计算精确一致'
    outer, hole = rectangle(0, 0, 32, 32), rectangle(16, 16)
    targets = [rectangle(x, y) for x in range(32) for y in range(32) if (x, y) != (16, 16)]
    assert sum(len(p) - 1 for p in targets) > 4000, '大面用例应覆盖原全边对预算瓶颈'
    verify_coverage(outer, [hole], targets)
    changed = [list(poly) for poly in targets]
    changed[0] = [(x + 0.02, y) for x, y in changed[0]]
    for corrupt in (targets[1:], targets + [hole], changed):
        try:
            verify_coverage(outer, [hole], corrupt)
        except ValueError:
            pass
        else:
            raise AssertionError('大面删片、补洞或移位未被连续覆盖回读拒绝')
    print('独立大面回读通过保守空间筛选、精确Fraction截面及1023片删片/补洞/移位篡改')
