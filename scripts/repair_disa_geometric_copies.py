#!/usr/bin/env python3
"""按DISA笔画定义和重复回走不变量修复副本，绝不猜闭环或修改输入。"""
from __future__ import annotations

import argparse
import copy
import json
import re
import subprocess
import sys
import tempfile
from decimal import Decimal, InvalidOperation, localcontext
from fractions import Fraction
from pathlib import Path
from xml.etree import ElementTree as ET
from xml.sax.saxutils import escape

sys.dont_write_bytecode = True
from repair_disa_corpus import NS, digest, number, object_span, parse, read_source, safe_write


def objects(root):
    nodes = [node for node in root if node.find('ID') is not None]
    result = {node.findtext('ID'): node for node in nodes}
    if len(result) != len(nodes):
        raise ValueError('重复ID不能参与几何规范化')
    return result


def consumers(root, identity):
    return [(owner, field) for owner in root for field in owner
            if field.tag != 'ID' and (field.text or '').strip() == identity]


def line_points(line):
    for field in ('StartPoint', 'EndPoint'):
        positions = line.findall(field)
        if len(positions) != 1 or sorted(child.tag for child in positions[0]) != ['X', 'Y']:
            raise ValueError('线段必须显式声明唯一的二维起终点')
        if positions[0].attrib or any(child.attrib or len(child) or not (child.text or '').strip()
                                     for child in positions[0]):
            raise ValueError('线段坐标必须是明确的标准数值标量，不能猜缺省零')
    return tuple(tuple(Fraction(number(line, field + '/' + axis)) for axis in ('X', 'Y'))
                 for field in ('StartPoint', 'EndPoint'))


def decimal_text(value):
    with localcontext() as context:
        context.prec = 700
        result = Decimal(value.numerator) / Decimal(value.denominator)
    if Fraction(result) != value:
        raise ValueError('精确圆盘参数超过有界十进制表达')
    return str(result)


def point_curve(reference, records, visiting=None, work=None):
    visiting, work = set() if visiting is None else visiting, [8000000] if work is None else work
    work[0] -= 1
    if work[0] < 0 or len(visiting) >= 128 or reference in visiting:
        raise ValueError('同点曲线证明超过预算或存在循环')
    node = records.get(reference)
    if node is None:
        return None
    if node.tag == 'LineSegment2D':
        start, end = line_points(node)
        return start if start == end else None
    if node.tag != 'Polycurve2D':
        return None
    refs = node.findall('Curve')
    if not refs:
        return None
    visiting.add(reference)
    values = [point_curve((ref.text or '').strip(), records, visiting, work) for ref in refs]
    visiting.remove(reference)
    return values[0] if values[0] is not None and all(p == values[0] for p in values) else None


def structure(node):
    return node.tag, tuple(sorted(node.attrib.items())), (node.text or '').strip(), tuple(map(structure, node))


def plan_repairs(raw):
    root, text = parse(raw), raw.decode('utf-8')
    records = objects(root)
    known, edits, additions, changes = set(records), [], [], []
    def new_id(stem):
        while stem in known:
            stem += '_'
        known.add(stem)
        return stem
    for line in root.findall('FootprintLine'):
        identity = line.findtext('ID')
        fields = [node.tag for node in line]
        if (set(fields) != {'ID', 'Depth', 'Layer', 'LineWidth', 'Shape'} or len(fields) != 5 or
                line.attrib or any(node.attrib or len(node) for node in line) or
                line.findtext('Layer') != 'TopSilkscreenLayer'):
            continue
        users = consumers(root, identity)
        if not users or any(owner.tag != 'Footprint' or field.tag != 'Shapes' for owner, field in users):
            continue
        point = point_curve(line.findtext('Shape', '').strip(), records)
        width = number(line, 'LineWidth')
        if point is None or width <= 0:
            continue
        radius = decimal_text(Fraction(width) / 2)
        if Fraction(radius) < Fraction(1, 2000000):
            continue
        circle, polygon = new_id('repair_disk_' + identity), new_id('repair_face_' + identity)
        center = [decimal_text(value) for value in point]
        additions += [f'<Circle2D><ID>{escape(circle)}</ID><CenterPoint><X>{center[0]}</X><Y>{center[1]}</Y></CenterPoint>'
                      f'<Radius>{radius}</Radius></Circle2D>',
                      f'<Polygon2D><ID>{escape(polygon)}</ID><Outline>{escape(circle)}</Outline></Polygon2D>']
        replacement = '<FootprintRegion>' + ''.join(f'<{key}>{escape(line.findtext(key, ""))}</{key}>'
                      for key in ('ID', 'Depth', 'Layer')) + f'<RegionType>Fill</RegionType><Shape>{escape(polygon)}</Shape></FootprintRegion>'
        span = object_span(text, 'FootprintLine', identity)
        edits.append((span.start(), span.end(), replacement))
        changes.append({'rule': 'strict_point_stroke_to_filled_disk', 'objectId': identity,
                        'old': {'type': 'FootprintLine', 'Shape': line.findtext('Shape'), 'LineWidth': str(width)},
                        'new': {'type': 'FootprintRegion', 'Shape': polygon, 'circle': circle},
                        'evidence': {'center': center, 'radius': str(radius), 'width': str(width),
                                     'Layer': line.findtext('Layer'), 'Depth': line.findtext('Depth'),
                                     'standard': 'DISA4001.11-2025 4.6.1/4.6.2.4; DISA4001.23-2025 4.1.2.3'}})
    for curve in root.findall('Polycurve2D'):
        refs = [(ref.text or '').strip() for ref in curve.findall('Curve')]
        if len(refs) < 4 or not all(refs) or refs[-1] != refs[1]:
            continue
        first, reverse = records.get(refs[0]), records.get(refs[1])
        if first is None or reverse is None or first.tag != 'LineSegment2D' or reverse.tag != 'LineSegment2D':
            continue
        a, b = line_points(first)
        if a == b or line_points(reverse) != (b, a):
            continue
        users = consumers(root, curve.findtext('ID'))
        if len(users) != 1 or users[0][0].tag != 'Polygon2D' or users[0][1].tag != 'Outline':
            continue
        polygon = users[0][0]
        regions = consumers(root, polygon.findtext('ID'))
        if (polygon.findall('Hole') or len(regions) != 1 or regions[0][0].tag != 'FootprintRegion' or
                regions[0][1].tag != 'Shape' or regions[0][0].findtext('RegionType') != 'Fill'):
            continue
        region = regions[0][0]
        region_users = consumers(root, region.findtext('ID'))
        if not region_users or any(owner.tag != 'Footprint' or field.tag != 'Shapes' for owner, field in region_users):
            continue
        span = object_span(text, 'Polycurve2D', curve.findtext('ID'))
        fields = list(re.finditer(r'<Curve>\s*([^<]+?)\s*</Curve>', span.group()))
        if len(fields) != len(refs) or [match[1].strip() for match in fields] != refs:
            continue
        replacement = span.group()
        for field in reversed(fields[:2]):
            replacement = replacement[:field.start()] + replacement[field.end():]
        edits.append((span.start(), span.end(), replacement))
        changes.append({'rule': 'covered_inverse_prefix_cancellation', 'objectId': curve.findtext('ID'),
                        'old': {'Curve': refs}, 'new': {'Curve': refs[2:]},
                        'evidence': {'removed': refs[:2], 'retainedCoverage': refs[-1],
                                     'edge': [[str(v) for v in p] for p in (a, b)],
                                     'polygon': polygon.findtext('ID'), 'region': region.findtext('ID'),
                                     'standard': 'DISA4001.11-2025 4.6.3.3 表19；保留同一Jordan边界，写入前验证简单闭环'}})
    for start, end, replacement in sorted(edits, reverse=True):
        text = text[:start] + replacement + text[end:]
    if additions:
        closing = re.search(r'</root>\s*$', text)
        if closing is None:
            raise ValueError('根结束标签不能安全定位')
        text = text[:closing.start()] + '\n'.join(additions) + '\n' + text[closing.start():]
    result = text.encode('utf-8')
    validate_equivalence(root, parse(result), changes)
    return result, changes


def validate_equivalence(before, after, changes):
    old, new = objects(before), objects(after)
    assert set(old) <= set(new), '不能删除原对象ID'
    changed = {change['objectId']: change for change in changes}
    for identity, node in old.items():
        change = changed.get(identity)
        if change and change['rule'] == 'strict_point_stroke_to_filled_disk':
            owner, circle = new[identity], new[change['new']['circle']]
            assert owner.tag == 'FootprintRegion' and owner.findtext('RegionType') == 'Fill'
            assert circle.tag == 'Circle2D'
            assert all(owner.findtext(field) == node.findtext(field) for field in ('ID', 'Depth', 'Layer'))
            point = point_curve(node.findtext('Shape').strip(), old)
            assert tuple(Fraction(number(circle, 'CenterPoint/' + axis)) for axis in ('X', 'Y')) == point
            assert Fraction(number(circle, 'Radius')) * 2 == Fraction(number(node, 'LineWidth'))
            face = new[owner.findtext('Shape')]
            assert face.tag == 'Polygon2D' and not face.findall('Hole') and face.findtext('Outline') == circle.findtext('ID')
        else:
            expected = copy.deepcopy(node)
            if change:
                refs = expected.findall('Curve')
                expected.remove(refs[0]); expected.remove(refs[1])
                assert change['old']['Curve'][-1] == change['old']['Curve'][1]
                first, second = (old[ref] for ref in change['old']['Curve'][:2])
                assert line_points(first) == tuple(reversed(line_points(second)))
            assert structure(expected) == structure(new[identity]), '未授权字段改变: ' + identity


def native_check(raw, cli):
    from verify_disa_semantics import verify
    with tempfile.TemporaryDirectory(prefix='disa-geometric-proof-') as directory:
        source, output = Path(directory) / 'candidate.xml.dfoo', Path(directory) / 'candidate.gftp'
        safe_write(source, raw, (raw,))
        run = subprocess.run([str(cli), 'convert', '--input', str(source), '--format', 'auto',
                              '--output', str(output)], capture_output=True, text=True, timeout=60)
        doc = json.loads(run.stdout)
        if run.returncode != 0 or not doc.get('ok'):
            raise ValueError('剩余轮廓未通过转换器简单面校验: ' + str(doc.get('diagnostics', [])))
        proof = verify(output, [source])
        return {'exitCode': run.returncode, 'verified': proof['ok']}


def self_test():
    def doc(body):
        return (f'<root xmlns="{NS}">' + body + '</root>').encode()
    line = '<LineSegment2D><ID>l</ID><StartPoint><X>1</X><Y>2</Y></StartPoint><EndPoint><X>1</X><Y>2</Y></EndPoint></LineSegment2D>'
    owner = '<FootprintLine><ID>f</ID><Depth>3</Depth><Layer>TopSilkscreenLayer</Layer><LineWidth>0.254</LineWidth><Shape>p</Shape></FootprintLine>'
    curve = '<Polycurve2D><ID>p</ID><Curve>l</Curve></Polycurve2D>'
    footprint = '<Footprint><ID>fp</ID><Name>point</Name><Shapes>f</Shapes></Footprint>'
    raw = doc(line + curve + owner + footprint)
    repaired, changes = plan_repairs(raw)
    assert len(changes) == 1 and parse(repaired).find('Circle2D/Radius').text == '0.127'
    assert plan_repairs(repaired) == (repaired, [])
    assert len(plan_repairs(raw.replace(b'<LineWidth>0.254', b'<LineWidth>1e308'))[1]) == 1
    assert plan_repairs(doc('<Polycurve2D><ID>empty</ID><Curve/></Polycurve2D>'))[1] == []
    for modified in (raw.replace(b'<EndPoint><X>1</X>', b'<EndPoint><X>1.000001</X>'),
                     raw.replace(b'TopSilkscreenLayer', b'BottomSilkscreenLayer'),
                     raw.replace(b'<LineWidth>0.254', b'<LineWidth>0'),
                     raw.replace(b'</FootprintLine>', b'<Extra>active</Extra></FootprintLine>')):
        assert plan_repairs(modified) == (modified, [])
    for broken in (raw.replace(b'<StartPoint><X>1</X>', b'<StartPoint>'),
                   raw.replace(b'<X>1</X>', b'<X/>'),
                   raw.replace(b'<X>1</X>', b'<X><Value>99</Value></X>')):
        try:
            plan_repairs(broken)
        except ValueError:
            pass
        else:
            raise AssertionError('不能把缺失、空值或非标量坐标猜成零')
    edges = ''.join(f'<LineSegment2D><ID>{ident}</ID><StartPoint><X>{a[0]}</X><Y>{a[1]}</Y></StartPoint>'
                    f'<EndPoint><X>{b[0]}</X><Y>{b[1]}</Y></EndPoint></LineSegment2D>'
                    for ident, a, b in (('a', (0, 0), (1, 0)), ('b', (1, 0), (0, 0)),
                                       ('c', (0, 0), (0, 1)), ('d', (0, 1), (1, 0))))
    retrace = '<Polycurve2D><ID>p</ID>' + ''.join(f'<Curve>{ref}</Curve>' for ref in ('a', 'b', 'c', 'd', 'b')) + '</Polycurve2D>'
    fill = '<Polygon2D><ID>q</ID><Outline>p</Outline></Polygon2D><FootprintRegion><ID>f</ID><Layer>TopSilkscreenLayer</Layer><RegionType>Fill</RegionType><Shape>q</Shape></FootprintRegion>'
    raw = doc(edges + retrace + fill + footprint)
    updated, changes = plan_repairs(raw)
    assert len(changes) == 1 and [n.text for n in parse(updated).findall('Polycurve2D/Curve')] == ['c', 'd', 'b']
    for bad in (raw.replace(b'<Curve>b</Curve></Polycurve2D>', b'<Curve>a</Curve></Polycurve2D>'),
                raw.replace(b'<RegionType>Fill', b'<RegionType>Keepout'),
                raw.replace(b'</Polygon2D>', b'<Hole>p</Hole></Polygon2D>')):
        assert plan_repairs(bad) == (bad, [])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('source_root', 'destination_root', 'baseline_report', 'report_dir'):
        parser.add_argument(name, nargs='?', type=Path)
    parser.add_argument('--cli', type=Path, help='回走候选写入前的简单面及独立回读门禁')
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    self_test()
    if args.self_test:
        print('几何副本自检通过：圆盘代数、边界保全、拒绝不安全候选')
        return
    if any(getattr(args, name) is None for name in ('source_root', 'destination_root', 'baseline_report', 'report_dir')):
        parser.error('需要输入根目录、副本根目录、全量基线结果和审核目录')
    source, destination, reports = (path.resolve() for path in (args.source_root, args.destination_root, args.report_dir))
    if source == destination or source in destination.parents or destination in source.parents or source == reports or source in reports.parents:
        parser.error('输入目录与输出/审核目录不能重叠')
    if args.cli is not None and not args.cli.resolve().is_file():
        parser.error('--cli路径不存在')
    baseline = {row['source']: row for row in json.loads(args.baseline_report.read_text())}
    paths = sorted(p for p in source.rglob('*') if p.is_file() and p.suffix.lower() in ('.dsym', '.dfoo'))
    assert {p.relative_to(source).as_posix() for p in paths} == set(baseline), '需要与输入一一对应的全量基线'
    manifest, repairs, pending = [], [], []
    for path in paths:
        if path.is_symlink() or not path.resolve().is_relative_to(source):
            raise ValueError('输入链接逃出根目录，拒绝复制')
        relative, raw = path.relative_to(source).as_posix(), read_source(path)
        updated, changes = raw, []
        if path.suffix.lower() == '.dfoo' and baseline[relative]['status'] != 'verified':
            try:
                updated, changes = plan_repairs(raw)
                if any(c['rule'] == 'covered_inverse_prefix_cancellation' for c in changes):
                    if args.cli is None:
                        raise ValueError('回走候选需要--cli验证剩余简单闭环，暂不写入')
                    proof = native_check(updated, args.cli.resolve())
                    for change in changes:
                        change['nativeGate'] = proof
            except (ValueError, InvalidOperation, ET.ParseError, UnicodeError, OSError, subprocess.SubprocessError) as error:
                updated, changes = raw, []
                pending.append({'source': relative, 'reason': str(error)})
        target = destination / relative
        if target.is_symlink() or not target.resolve().is_relative_to(destination):
            raise ValueError('目标经符号链接逃出副本目录')
        target.parent.mkdir(parents=True, exist_ok=True)
        safe_write(target, updated, (raw, updated))
        manifest.append({'source': relative, 'inputSha256': digest(raw), 'copySha256': digest(updated),
                         'baselineVerified': baseline[relative]['status'] == 'verified'})
        if changes:
            repairs.append({'source': relative, 'inputSha256': digest(raw), 'copySha256': digest(updated), 'changes': changes})
    assert all(digest(read_source(source / m['source'])) == m['inputSha256'] for m in manifest)
    assert all(m['inputSha256'] == m['copySha256'] for m in manifest if m['baselineVerified'])
    assert {p.relative_to(source).as_posix() for p in source.rglob('*')
            if p.is_file() and p.suffix.lower() in ('.dsym', '.dfoo')} == set(baseline)
    reports.mkdir(parents=True, exist_ok=True)
    for name, data in (('copy-manifest.json', manifest), ('repairs.json', repairs), ('pending-geometric-repairs.json', pending)):
        payload = json.dumps(data, ensure_ascii=False, indent=2).encode()
        safe_write(reports / name, payload, (payload,))
    print(json.dumps({'files': len(manifest), 'repairedFiles': len(repairs),
                      'changes': sum(len(r['changes']) for r in repairs), 'inputUnchanged': True,
                      'baselineVerifiedUnchanged': True}, ensure_ascii=False))


if __name__ == '__main__':
    main()
