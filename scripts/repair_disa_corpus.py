#!/usr/bin/env python3
"""只修副本中可证明等价的两类导出错误，原件和未取证数值始终保留。"""
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import math
import os
import re
import stat
import tempfile
from decimal import Decimal, InvalidOperation, localcontext
from fractions import Fraction
from pathlib import Path
from xml.etree import ElementTree as ET
from xml.sax.saxutils import escape as xml_escape

NS = "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage"
CORNERS = ("ChamferUL", "ChamferUR", "ChamferLR", "ChamferLL")
MAX_SOURCE_BYTES = 32 * 1024 * 1024


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def read_source(path):
    with path.open('rb') as stream:
        raw = stream.read(MAX_SOURCE_BYTES + 1)
    if len(raw) > MAX_SOURCE_BYTES:
        raise ValueError("源XML超过32MiB读取预算")
    return raw


def safe_write(path, raw, preimages):
    if path.is_symlink():
        raise ValueError('输出不得是符号链接: ' + str(path))
    if path.exists():
        info = path.stat()
        if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
            raise ValueError('输出不得是硬链接或非普通文件: ' + str(path))
        existing = read_source(path)
        if existing not in preimages:
            raise ValueError('输出已有其它内容，拒绝覆盖: ' + str(path))
        if existing == raw:
            return
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix='.disa-repair-', delete=False) as stream:
        temporary = Path(stream.name)
        stream.write(raw)
    try:
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def parse(raw):
    if len(raw) > MAX_SOURCE_BYTES:
        raise ValueError("源XML超过32MiB读取预算")
    text = raw.decode("utf-8")
    if re.search(r"<!\s*(?:DOCTYPE|ENTITY)\b", text, re.I):
        raise ValueError("副本修复禁止DOCTYPE和ENTITY声明")
    declaration = re.match(r"\ufeff?\s*<\?xml\b([^?]*)\?>", text, re.I)
    encoding = re.search(r"encoding\s*=\s*(['\"])([^'\"]+)\1", declaration[1], re.I) if declaration else None
    if encoding and encoding[2].lower() not in ("utf-8", "utf8"):
        raise ValueError("源XML只允许UTF-8编码声明")
    root = ET.fromstring(text)
    if root.tag != "{" + NS + "}root":
        raise ValueError("副本修复只接受已取证的DISA命名空间与root")
    if any(not node.tag.startswith("{" + NS + "}") for node in root.iter()):
        raise ValueError("存在其它命名空间，不能按标准对象猜测修复")
    for node in root.iter():
        node.tag = node.tag.rsplit("}", 1)[-1]
    return root


def number(node, field):
    text = node.findtext(field)
    value = Decimal(text.strip() or "0") if text is not None else Decimal(0)
    if not value.is_finite():
        raise ValueError("非有限源数值不得参与等价修复")
    if (not -340 <= value.as_tuple().exponent <= 308 or len(value.as_tuple().digits) > 700 or
            not math.isfinite(float(value)) or (value and float(value) == 0)):
        raise ValueError("数值超出有界精确修复范围，保留源值")
    return value


def object_span(text, kind, identifier):
    pattern = rf"<{kind}(?:\s[^>]*)?>.*?</{kind}>"
    found = [match for match in re.finditer(pattern, text, re.S)
             if re.search(r"<ID>\s*" + re.escape(identifier) + r"\s*</ID>", match.group())]
    if len(found) != 1:
        raise ValueError("对象文本无法唯一绑定，保留源文件")
    return found[0]


def coordinates(point):
    return "".join(f"<{axis}>{value}</{axis}>" for axis, value in zip(("X", "Y"), point))


def plan_repairs(raw):
    root = parse(raw)
    text = raw.decode("utf-8")
    records = {node.findtext("ID"): node for node in root if node.find("ID") is not None}
    if len(records) != sum(node.find("ID") is not None for node in root):
        raise ValueError("ID重复时不能安全重写引用")
    known = set(records)
    edits, additions, changes = [], [], []
    for curve in root.findall("Polycurve2D"):
        references = curve.findall("Curve")
        if len(references) != 1:
            continue
        rectangle = records.get((references[0].text or "").strip())
        if rectangle is None or rectangle.tag != "Rectangle":
            continue
        ident, rectangle_id = curve.findtext("ID"), rectangle.findtext("ID")
        consumers = [(owner.tag, field.tag) for owner in root for field in owner
                     if field.tag != "ID" and (field.text or "").strip() == ident]
        # 仅已取证的单一闭合轮廓/封装线消费者；不猜测其它曲线角色。
        if consumers not in ([("Polygon2D", "Outline")], [("FootprintLine", "Shape")]):
            continue
        if (any(rectangle.find(corner) is not None for corner in CORNERS) or
                number(rectangle, "Rotation") != 0 or
                any(number(rectangle, field) != 0 for field in ("ChamferX", "ChamferY")) or
                rectangle.find("Position/X") is None or rectangle.find("Position/Y") is None):
            continue
        width, height = number(rectangle, "Width"), number(rectangle, "Height")
        if width <= 0 or height <= 0:
            continue
        x, y = number(rectangle, "Position/X"), number(rectangle, "Position/Y")
        precision = max(v.adjusted() for v in (x, y, width, height)) - min(v.as_tuple().exponent for v in (x, y, width, height)) + 3
        if precision > 700:
            continue
        with localcontext() as context:
            context.prec = max(28, precision)
            points = [(x, y), (x + width, y), (x + width, y - height), (x, y - height), (x, y)]
        if any(tuple(map(float, a)) == tuple(map(float, b)) for a, b in zip(points, points[1:])):
            continue
        edges = []
        for index in range(4):
            edge = f"repair_{ident}_edge_{index + 1}"
            while edge in known:
                edge += "_"
            known.add(edge)
            edges.append(edge)
            additions.append(f"  <LineSegment2D><ID>{xml_escape(edge)}</ID><StartPoint>" +
                             coordinates(points[index]) + "</StartPoint><EndPoint>" +
                             coordinates(points[index + 1]) + "</EndPoint></LineSegment2D>\n")
        block = object_span(text, "Polycurve2D", ident)
        current = block.group()
        replacement_text = "".join(f"<Curve>{xml_escape(edge)}</Curve>" for edge in edges)
        replacement, count = re.subn(r"<Curve>\s*" + re.escape(rectangle_id) + r"\s*</Curve>",
                                    lambda _: replacement_text, current)
        if count != 1:
            raise ValueError("矩形引用文本无法唯一绑定")
        edits.append((block.start(), block.end(), replacement))
        changes.append({"rule": "sharp_rectangle_curve_to_four_segments", "objectId": ident,
                        "old": {"Curve": rectangle_id}, "new": {"Curve": edges},
                        "evidence": {"rectangleId": rectangle_id, "rectangle": ET.tostring(rectangle, encoding="unicode"),
                                     "consumers": consumers, "vertices": [[str(v) for v in p] for p in points]},
                        "reason": "单一无倒角零旋转矩形的有向闭环精确展开；不放宽Curve2D引用种类"})
    for rectangle in root.findall("Rectangle"):
        if (number(rectangle, "Width") != 0 or number(rectangle, "Height") != 0 or
                any(rectangle.find(corner) is not None for corner in CORNERS)):
            continue
        negative = [field for field in ("ChamferX", "ChamferY") if number(rectangle, field) < 0]
        if not negative:
            continue
        ident = rectangle.findtext("ID")
        block = object_span(text, "Rectangle", ident)
        replacement = block.group()
        before = {field: rectangle.findtext(field) for field in negative}
        for field in negative:
            replacement, count = re.subn(rf"(<{field}>)[^<]*(</{field}>)", r"\g<1>0\g<2>", replacement)
            if count != 1:
                raise ValueError("负倒角文本无法唯一绑定")
        edits.append((block.start(), block.end(), replacement))
        changes.append({"rule": "inactive_zero_rectangle_chamfer_default", "objectId": ident,
                        "old": before, "new": {field: "0" for field in negative},
                        "evidence": {"width": "0", "height": "0", "cornerDeclarations": [],
                                     "standard": "DISA 4001.11—2025 表14：倒角尺寸缺省0且非负"},
                        "reason": "零尺寸且四角缺省Sharp，倒角未参与几何，规范化为标准缺省值"})
    for start, end, replacement in sorted(edits, reverse=True):
        text = text[:start] + replacement + text[end:]
    if additions:
        close = re.search(r"</root>\s*$", text)
        if not close:
            raise ValueError("根结束标签无法唯一绑定")
        text = text[:close.start()] + "".join(additions) + text[close.start():]
    result = text.encode("utf-8")
    validate_equivalence(root, parse(result), changes)
    return result, changes


def validate_equivalence(before, after, changes):
    old = {node.findtext("ID"): node for node in before if node.find("ID") is not None}
    new = {node.findtext("ID"): node for node in after if node.find("ID") is not None}
    assert set(old) <= set(new), "旧对象或ID不能丢失"
    changed = {change["objectId"]: change for change in changes}
    for ident, node in old.items():
        expected = copy.deepcopy(node)
        change = changed.get(ident)
        if change and change["rule"] == "sharp_rectangle_curve_to_four_segments":
            rectangle = old[change['old']['Curve']]
            x, y, width, height = (Fraction(number(rectangle, field)) for field in
                                   ('Position/X', 'Position/Y', 'Width', 'Height'))
            exact = ((x, y), (x + width, y), (x + width, y - height), (x, y - height), (x, y))
            field = expected.find("Curve")
            position = list(expected).index(field)
            expected.remove(field)
            for offset, edge in enumerate(change["new"]["Curve"]):
                reference = ET.Element("Curve")
                reference.text = edge
                expected.insert(position + offset, reference)
                segment = new[edge]
                for point, values in zip(("StartPoint", "EndPoint"), change["evidence"]["vertices"][offset:offset + 2]):
                    assert [number(segment, point + "/" + axis) for axis in ("X", "Y")] == [Decimal(v) for v in values]
                actual = [tuple(Fraction(number(segment, point + '/' + axis)) for axis in ('X', 'Y'))
                          for point in ('StartPoint', 'EndPoint')]
                assert actual == list(exact[offset:offset + 2]), '生成边必须与原矩形有理数几何独立相等'
                assert tuple(map(float, actual[0])) != tuple(map(float, actual[1])), '不能吞掉正边'
        elif change:
            for field, value in change["new"].items():
                expected.find(field).text = value
        def structure(current):
            return current.tag, tuple(sorted(current.attrib.items())), (current.text or "").strip(), tuple(structure(child) for child in current)
        assert structure(expected) == structure(new[ident]), "未授权源字段发生变化: " + ident


def self_test():
    def doc(body):
        return (f'<root xmlns="{NS}">' + body + '</root>').encode()
    rectangle = '<Rectangle><ID>r</ID><Position><X>0.1</X><Y>2</Y></Position><Width>0.2</Width><Height>0.3</Height></Rectangle>'
    consumer = '<FootprintLine><ID>f</ID><Shape>p</Shape></FootprintLine>'
    curve = '<Polycurve2D><ID>p</ID><Curve>r</Curve></Polycurve2D>'
    original = doc(rectangle + curve + consumer)
    repaired, changes = plan_repairs(original)
    tree = parse(repaired)
    assert len(changes) == 1 and len(tree.findall('LineSegment2D')) == 4
    assert [n.findtext('ID') for n in tree[:3]] == ['r', 'p', 'f']
    assert len(plan_repairs(original.replace(b'>p<', '>p汉字<'.encode('utf-8')))[1]) == 1
    empty_optional = rectangle.replace('</Rectangle>', '<ChamferX/><ChamferY/></Rectangle>')
    assert len(plan_repairs(doc(empty_optional + curve + consumer))[1]) == 1
    tiny = rectangle.replace('<X>0.1</X>', '<X>1</X>').replace('<Width>0.2</Width>', '<Width>1e-30</Width>')
    raw = doc(tiny + curve + consumer)
    assert plan_repairs(raw) == (raw, [])
    precise = rectangle.replace('<X>0.1</X>', '<X>0.12345678901234567890123456789012345</X>')
    assert len(plan_repairs(doc(precise + curve + consumer))[1]) == 1
    raw = doc(rectangle.replace('<X>0.1</X>', '<X>1e-999999</X>') + curve + consumer)
    try:
        plan_repairs(raw)
    except ValueError:
        pass
    else:
        raise AssertionError('极端指数不能扩大精确计算预算')
    for modified in (rectangle.replace('</Rectangle>', '<Rotation>0.1</Rotation></Rectangle>'),
                     rectangle.replace('</Rectangle>', '<ChamferUL>Elliptic</ChamferUL></Rectangle>')):
        raw = doc(modified + curve + consumer)
        assert plan_repairs(raw) == (raw, [])
    for extra in ('<Polygon2D><ID>q</ID><Outline>p</Outline></Polygon2D>', ''):
        raw = doc(rectangle + curve + (consumer + extra if extra else ''))
        assert plan_repairs(raw) == (raw, [])
    raw = doc(rectangle + curve.replace('</Polycurve2D>', '<Curve>r</Curve></Polycurve2D>') + consumer)
    assert plan_repairs(raw) == (raw, [])
    empty = '<Rectangle><ID>z</ID><Width>0</Width><Height>0</Height><ChamferX>-1</ChamferX><ChamferY>-2</ChamferY></Rectangle>'
    raw = doc(empty)
    repaired, changes = plan_repairs(raw)
    assert changes and parse(repaired).findtext('Rectangle/ChamferX') == '0'
    for unsafe in (empty.replace('<Width>0</Width>', '<Width>1</Width>'),
                   empty.replace('</Rectangle>', '<ChamferUL>Elliptic</ChamferUL></Rectangle>')):
        raw = doc(unsafe)
        assert plan_repairs(raw) == (raw, [])
    assert plan_repairs(repaired) == (repaired, [])
    malicious = (b'<!DOCTYPE root [<!ENTITY x "expanded">]>' + original,
                 b'<!ENTITY x "expanded">' + original, original + b'\xff',
                 b'<?xml version="1.0" encoding="UTF-16"?>' + original)
    for raw in malicious:
        with tempfile.TemporaryDirectory(prefix='disa-repair-security-') as directory:
            source, target = Path(directory) / 'source.dfoo', Path(directory) / 'copy.dfoo'
            source.write_bytes(raw)
            target.write_bytes(b'KEEP')
            before = (source.stat().st_mtime_ns, target.stat().st_mtime_ns)
            try:
                plan_repairs(source.read_bytes())
            except (ValueError, UnicodeError):
                pass
            else:
                raise AssertionError('不安全XML必须在解析前拒绝')
            assert source.read_bytes() == raw and target.read_bytes() == b'KEEP'
            assert before == (source.stat().st_mtime_ns, target.stat().st_mtime_ns)
    try:
        parse(b' ' * (MAX_SOURCE_BYTES + 1))
    except ValueError:
        pass
    else:
        raise AssertionError('超过32MiB的源XML必须拒绝')
    with tempfile.TemporaryDirectory(prefix='disa-repair-budget-') as directory:
        source = Path(directory) / 'large.dfoo'
        with source.open('wb') as stream:
            stream.truncate(MAX_SOURCE_BYTES + 1)
        before = source.stat().st_mtime_ns
        try:
            read_source(source)
        except ValueError:
            pass
        else:
            raise AssertionError('读取必须在32MiB边界停止')
        assert source.stat().st_mtime_ns == before
    with tempfile.TemporaryDirectory(prefix='disa-repair-links-') as directory:
        source, target = Path(directory) / 'original.dfoo', Path(directory) / 'output.json'
        source.write_bytes(original)
        for hardlink in (False, True):
            try:
                os.link(source, target) if hardlink else target.symlink_to(source)
            except OSError as error:
                if not hardlink and getattr(error, 'winerror', None) == 1314:
                    print('本机无符号链接权限，跳过实链符号链接用例；继续验证硬链接')
                    continue
                raise
            for preimages in ((original, b'CHANGED'), (b'CHANGED',)):
                try:
                    safe_write(target, b'CHANGED', preimages)
                except ValueError:
                    pass
                else:
                    raise AssertionError('副本及审核输出不能写穿链接')
                assert source.read_bytes() == original and target.read_bytes() == original
            target.unlink()
        target.write_bytes(b'KEEP')
        try:
            safe_write(target, b'CHANGED', (b'CHANGED',))
        except ValueError:
            pass
        else:
            raise AssertionError('审核输出不能覆盖其它已有内容')
        assert target.read_bytes() == b'KEEP' and source.read_bytes() == original


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source_root', nargs='?', type=Path)
    parser.add_argument('destination_root', nargs='?', type=Path)
    parser.add_argument('baseline_report', nargs='?', type=Path)
    parser.add_argument('report_dir', nargs='?', type=Path)
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    self_test()
    if args.self_test:
        print('副本修复自检通过：几何、ID、源值保全及不安全候选拒绝')
        return
    if any(value is None for value in (args.source_root, args.destination_root, args.baseline_report, args.report_dir)):
        parser.error('修复需要源根目录、副本根目录、基线失败报告和审核目录')
    source, destination = args.source_root.resolve(), args.destination_root.resolve()
    if source == destination or source in destination.parents or destination in source.parents:
        parser.error('源目录与副本目录不得重叠')
    if args.report_dir.resolve() == source or source in args.report_dir.resolve().parents:
        parser.error('审核报告不能写入原件目录')
    failed = json.loads(args.baseline_report.read_text(encoding='utf-8'))
    baseline = {row['source']: row for row in failed}
    candidates = {row['source'] for row in failed if any(d.get('severity') == 'blocking' and d['code'] in
                  ('INVALID_DISA_GEOMETRY', 'INVALID_DISA_REFERENCE_TYPE') for d in row.get('diagnostics', []))}
    manifest, repairs, pending = [], [], []
    for path in sorted(source.rglob('*')):
        if not path.is_file() or path.suffix.lower() not in ('.dsym', '.dfoo'):
            continue
        relative = path.relative_to(source).as_posix()
        raw = read_source(path)
        updated, changes = raw, []
        if relative in candidates:
            try:
                updated, changes = plan_repairs(raw)
            except (ValueError, InvalidOperation, ET.ParseError, UnicodeError) as error:
                pending.append({'source': relative, 'reason': str(error)})
            if not changes:
                pending.append({'source': relative, 'originalSha256': digest(raw),
                                'blocking': [d for d in baseline[relative].get('diagnostics', [])
                                             if d.get('severity') == 'blocking'],
                                'reason': '没有符合两条已取证等价规则的修复；禁止猜补引脚长度、字号或其它几何'})
        target = destination / relative
        if target.is_symlink() or not target.resolve().is_relative_to(destination):
            raise ValueError('副本路径经符号链接逃出目标目录，拒绝写入: ' + relative)
        target.parent.mkdir(parents=True, exist_ok=True)
        safe_write(target, updated, (raw, updated))
        manifest.append({'source': relative, 'originalSha256': digest(raw), 'copySha256': digest(updated)})
        if changes:
            repairs.append({'source': relative, 'originalSha256': digest(raw), 'copySha256': digest(updated), 'changes': changes})
    assert all(digest(read_source(source / item['source'])) == item['originalSha256'] for item in manifest)
    assert {item['source'] for item in manifest} == {
        p.relative_to(source).as_posix() for p in source.rglob('*')
        if p.is_file() and p.suffix.lower() in ('.dsym', '.dfoo')}, '原件集合在修复期间变化'
    args.report_dir.mkdir(parents=True, exist_ok=True)
    for name, value in (('copy-manifest.json', manifest), ('repairs.json', repairs), ('pending-source-repairs.json', pending)):
        payload = json.dumps(value, ensure_ascii=False, indent=2).encode('utf-8')
        safe_write(args.report_dir / name, payload, (payload,))
    print(json.dumps({'files': len(manifest), 'repairedFiles': len(repairs), 'repairs': sum(len(r['changes']) for r in repairs),
                      'pendingFiles': len({p['source'] for p in pending}), 'originalsUnchanged': True}, ensure_ascii=False))


if __name__ == '__main__':
    main()
