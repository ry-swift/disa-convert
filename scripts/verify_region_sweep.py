"""区域回读的保守活动边筛选，不改变精确求交与覆盖判据。"""
from collections import defaultdict
from fractions import Fraction
import math


def edge_pairs(edges, budget):
    ordered = sorted((min(a[0], b[0]), max(a[0], b[0]), min(a[1], b[1]),
                      max(a[1], b[1]), index, a, b)
                     for index, (a, b) in enumerate(edges))
    active = []
    for current in ordered:
        retained = []
        for previous in active:
            budget[0] -= 1
            if budget[0] < 0:
                raise ValueError("独立面活动边筛选超过8M工作预算")
            # 严格分离才排除；接触、共线和同X端点全部交给既有精确谓词。
            if previous[1] < current[0]:
                continue
            retained.append(previous)
            if previous[3] >= current[2] and current[3] >= previous[2]:
                yield (previous[5], previous[6]), (current[5], current[6])
        retained.append(current)
        active = retained


class PolygonProfiles:
    """顶点横坐标已切分条带，条带内部只有当前活动边能参与奇偶截面。"""

    def __init__(self, polygons):
        self.edges = [(owner, a, b) for owner, polygon in enumerate(polygons)
                      for a, b in zip(polygon, polygon[1:])]
        self.boundary = defaultdict(set)
        starts, ends = [], []
        for index, (_, a, b) in enumerate(self.edges):
            for x in {a[0], b[0]}:
                self.boundary[x].add(index)
            if a[0] != b[0]:
                starts.append((min(a[0], b[0]), index))
                ends.append((max(a[0], b[0]), index))
        self.starts, self.ends = sorted(starts), sorted(ends)
        self.start_index = self.end_index = 0
        self.active, self.coefficients = set(), {}

    def advance(self, low):
        while self.start_index < len(self.starts) and self.starts[self.start_index][0] <= low:
            self.active.add(self.starts[self.start_index][1])
            self.start_index += 1
        while self.end_index < len(self.ends) and self.ends[self.end_index][0] <= low:
            self.active.discard(self.ends[self.end_index][1])
            self.end_index += 1

    def intervals(self, x, budget):
        crossings = defaultdict(list)
        budget[0] -= len(self.active)
        if budget[0] < 0:
            raise ValueError("独立面精确截面超过8M工作预算")
        for index in self.active:
            owner, a, b = self.edges[index]
            if index not in self.coefficients:
                ax, ay, bx, by = (Fraction(value) for value in (*a, *b))
                slope = (by - ay) / (bx - ax)
                self.coefficients[index] = slope, ay - slope * ax
            slope, intercept = self.coefficients[index]
            crossings[owner].append(slope * x + intercept)
        result = []
        for owner in sorted(crossings):
            values = sorted(crossings[owner])
            if len(values) % 2:
                raise ValueError("面截面的奇偶交点数非法")
            result.extend(zip(values[::2], values[1::2]))
        return result

    def strip_edges(self, low, high):
        # 端点/竖边也纳入窄条带精确求交，宽阶段不略过同X接触证据。
        indices = self.active | self.boundary.get(low, set()) | self.boundary.get(high, set())
        return [(self.edges[index][1], self.edges[index][2]) for index in indices]


class EdgeIndex:
    """静态边包围盒树，只排除与完整误差三角形严格分离的源边。"""

    def __init__(self, edges):
        entries = []
        for a, b in edges:
            if any(not math.isfinite(value) for value in (*a, *b)):
                raise ValueError("独立源面边坐标必须有限")
            entries.append(((min(a[0], b[0]), max(a[0], b[0]), min(a[1], b[1]),
                             max(a[1], b[1])), (a, b)))
        self.root = self._build(entries)
        self.last_query = None
        self.covering_edge = None
        self.covering_hints = {}
        self.hint_low = self.root[0][2] if self.root is not None else 0
        height = self.root[0][3] - self.hint_low if self.root is not None else 0
        self.hint_scale = height / 256 if height > 0 and math.isfinite(height) else None

    @classmethod
    def _build(cls, entries):
        if not entries:
            return None
        bounds = (min(v[0][0] for v in entries), max(v[0][1] for v in entries),
                  min(v[0][2] for v in entries), max(v[0][3] for v in entries))
        if len(entries) <= 8:
            return bounds, None, None, entries
        axis = 0 if bounds[1] - bounds[0] >= bounds[3] - bounds[2] else 2
        entries.sort(key=lambda value: (value[0][axis] + value[0][axis + 1]) / 2)
        middle = len(entries) // 2
        return bounds, cls._build(entries[:middle]), cls._build(entries[middle:]), None

    def query(self, bounds, budget):
        key = tuple(tuple(bound) for bound in bounds)
        budget[0] -= 1
        if budget[0] < 0:
            raise ValueError("独立源面空间查询超过8M工作预算")
        if self.last_query is not None and key == self.last_query[0]:
            cached = self.last_query[1]
            budget[0] -= len(cached)
            if budget[0] < 0:
                raise ValueError("独立源面空间查询超过8M工作预算")
            return list(cached)
        result = self._query(bounds, budget)
        budget[0] -= len(result)
        if budget[0] < 0:
            raise ValueError("独立源面空间查询超过8M工作预算")
        self.last_query = key, tuple(result)
        return result

    def hint_key(self, y):
        # 空间格只选择待重新验证的源边，不参与几何误差判定。
        try:
            value = (float(y) - self.hint_low) / self.hint_scale if self.hint_scale else 0
        except OverflowError:
            return None
        return math.floor(value) if math.isfinite(value) else None

    def _query(self, bounds, budget):
        def overlaps(box):
            return all(box[2 * axis + 1] >= low and box[2 * axis] <= high
                       for axis, (low, high) in enumerate(bounds))
        result, pending = [], [self.root] if self.root is not None else []
        while pending:
            box, first, second, entries = pending.pop()
            budget[0] -= 1
            if budget[0] < 0:
                raise ValueError("独立源面空间查询超过8M工作预算")
            if not overlaps(box):
                continue
            if entries is None:
                pending.extend((first, second))
            else:
                budget[0] -= len(entries)
                if budget[0] < 0:
                    raise ValueError("独立源面空间查询超过8M工作预算")
                result.extend(edge for edge_box, edge in entries if overlaps(edge_box))
        return result
