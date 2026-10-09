#!/usr/bin/env python3
"""独立核对目标语法、对象与端子数量；视觉一致性须另用编辑器验收。"""
from __future__ import annotations

import argparse
import json
import re
import math
from pathlib import Path
from collections import Counter
from xml.etree import ElementTree as ET

MAX_BYTES = 256 * 1024 * 1024
NS = "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage"


def read_tree(path: Path) -> list:
    if path.stat().st_size > MAX_BYTES:
        raise ValueError("输出超过 256 MiB")
    text = path.read_text(encoding="utf-8")
    stack, position = [[]], 0
    tokens = re.compile(r'\s+|;[^\n]*|"(?:\\.|[^"\\])*"|[()]|[^\s();"]+')
    for match in tokens.finditer(text):
        if match.start() != position:
            raise ValueError("非法 S-expression 字符串")
        position = match.end()
        token = match.group()
        if token.isspace() or token.startswith(";"):
            continue
        if token == "(":
            if len(stack) > 128:
                raise ValueError("输出深度超过 128")
            node = []
            stack[-1].append(node)
            stack.append(node)
        elif token == ")":
            if len(stack) == 1:
                raise ValueError("多余闭括号")
            stack.pop()
        elif token.startswith('"'):
            # 生产字符串协议使用 JSON 公共转义以及 ASCII \\xHH。
            escaped = re.sub(r'\\(?:x([0-7][0-9A-Fa-f])|[\\"nrt])',
                             lambda m: "\\u00" + m[1] if m[1] else m[0], token)
            stack[-1].append(json.loads(escaped))
        else:
            stack[-1].append(token)
    if position != len(text) or len(stack) != 1 or len(stack[0]) != 1 or not isinstance(stack[0][0], list):
        raise ValueError("S-expression 根或括号非法")
    return stack[0][0]


def children(node: list, key: str) -> list[list]:
    return [n for n in node if isinstance(n, list) and n and n[0] == key]


def one(node: list, key: str) -> list:
    found = children(node, key)
    if len(found) != 1:
        raise ValueError(f"协议节点 {key} 必须出现一次")
    return found[0]


def xml_root(source: Path):
    raw = source.read_bytes()
    if len(raw) > 5 * 1024 * 1024 or b"<!DOCTYPE" in raw.upper() or b"<!ENTITY" in raw.upper():
        raise ValueError("源 XML 超限或包含禁止声明")
    root = ET.fromstring(raw)
    if root.tag != f"{{{NS}}}root":
        raise ValueError("源 XML 命名空间错误")
    for node in root.iter():
        node.tag = node.tag.removeprefix(f"{{{NS}}}")
    return root


def check_symbol_units(target, symbol, objects):
    properties = children(target, "property")
    keys = [p[1] for p in properties]
    ids = [one(p, "id")[1] for p in properties]
    if len(set(keys)) != len(keys) or len(set(ids)) != len(ids):
        raise ValueError("父级属性键或编号重复")
    required = ("Reference", "Value", "Footprint", "Datasheet")
    for ordinal, key in enumerate(required):
        matched = [p for p in properties if p[1] == key]
        if len(matched) != 1 or one(matched[0], "id")[1] != str(ordinal):
            raise ValueError("父级必需属性缺失或编号错误")
    parts = symbol.findall("SubPart")
    units = children(target, "symbol")
    if len(parts) > 1 and [u[1] for u in units] != [f"{target[1]}_{i + 1}_1" for i in range(len(parts))]:
        raise ValueError("多部件单元名称或数量错误")
    if any(children(u, "property") for u in units):
        raise ValueError("子单元不能包含属性")
    references = [[objects[r.text.strip()] for r in part.findall("Shapes") if r.text] for part in parts]
    pin_attributes = {p.findtext(field) for p in objects.values() if p.tag == "Pin" for field in ("PinName", "PinNumber")}
    pins = [p for refs in references for p in refs if p.tag == "Pin"]

    def label(p, field):
        value = p.findtext(field, "")
        attribute = objects.get(value)
        return attribute, attribute.findtext("Value", "") if attribute is not None else value

    def visible(n):
        return n is None or n.findtext("ValueVisible", "true").lower() != "false"

    def positioned(field):
        labels = [label(p, field) for p in pins if p.findtext("PinVisible", "true").lower() != "false"]
        labels = [(a, text) for a, text in labels if text]
        return bool(labels) and all(a is not None and a.findtext("Text") in objects for a, _ in labels)

    modes = {field: positioned(field) for field in ("PinName", "PinNumber")}
    for field, head in (("PinName", "pin_names"), ("PinNumber", "pin_numbers")):
        options = children(target, head)
        if bool(options and "hide" in options[0]) != modes[field]:
            raise ValueError("引脚标签显示策略与源文本位置不一致")

    def pin_key(p, native=False):
        if native:
            return one(p, "name")[1], one(p, "number")[1]
        return label(p, "PinName")[1], label(p, "PinNumber")[1]

    def source_text(text, value, hidden=False):
        return (value, round(float(text.findtext("OriginPoint/X", "0")), 8),
                round(float(text.findtext("OriginPoint/Y", "0")), 8),
                round(float(text.findtext("Rotation", "0")) * 180 / math.pi, 8), hidden)

    def native_text(text):
        at = one(text, "at")
        effects = children(text, "effects")
        return (text[1], round(float(at[1]), 8), round(float(at[2]), 8),
                round(float(at[3]) / 10, 8), bool(effects and "hide" in effects[0]))

    # 单部件的公共图形/引脚拆分保持兼容；多部件逐单元核对，交换 A/B 也必须失败。
    all_metadata = {}
    canonical = {}
    for index, refs in enumerate(references):
        selected = [units[index]] if len(parts) > 1 else units
        source_pins = [r for r in refs if r.tag == "Pin"]
        native_pins = [p for u in selected for p in children(u, "pin")]
        if Counter(pin_key(p) for p in source_pins) != Counter(pin_key(p, True) for p in native_pins):
            raise ValueError("逐单元引脚名称或编号归属错误")
        if len(parts) <= 1:
            continue
        unit = selected[0]
        attributes = [r for r in refs if r.tag == "SymbolAttribute" and r.findtext("ID") not in pin_attributes]
        expected_metadata = {f"DISA.SubPart.{index + 1}.Name": parts[index].findtext("Name", "")}
        expected_texts = []
        for ordinal, attribute in enumerate(attributes, 1):
            prefix = f"DISA.SubPart.{index + 1}.Attribute.{ordinal}."
            expected_metadata[prefix + "Key"] = attribute.findtext("Key", "")
            expected_metadata[prefix + "Value"] = attribute.findtext("Value", "")
            if attribute.findtext("Key") in required:
                canonical.setdefault(attribute.findtext("Key"), attribute.findtext("Value", ""))
            text = objects.get(attribute.findtext("Text"))
            expected_texts.append(source_text(text if text is not None else ET.Element("Text2D"),
                                               attribute.findtext("Value", ""), not visible(attribute)))
        for obj in refs:
            if obj.tag in ("SymbolText", "Text2D"):
                text = objects[obj.findtext("Text")] if obj.tag == "SymbolText" else obj
                expected_texts.append(source_text(text, text.findtext("Text", "")))
        for p in source_pins:
            if p.findtext("PinVisible", "true").lower() == "false":
                continue
            for field in modes:
                attribute, value = label(p, field)
                if modes[field] and value and visible(attribute):
                    expected_texts.append(source_text(objects[attribute.findtext("Text")], value))
        if Counter(expected_texts) != Counter(native_text(t) for t in children(unit, "text")):
            raise ValueError("逐单元文本、位置或可见性归属错误")
        actual_metadata = {p[1]: p[2] for p in properties if p[1] in expected_metadata}
        if actual_metadata != expected_metadata:
            raise ValueError("部件名称或属性原始键值丢失")
        all_metadata.update(expected_metadata)
    if len(parts) > 1:
        if set(keys) != set(required) | set(all_metadata):
            raise ValueError("父级存在未归属的部件属性")
        defaults = {"Reference": "U", "Value": target[1], "Footprint": "", "Datasheet": ""}
        if any(p[2] != canonical.get(p[1], defaults[p[1]]) for p in properties if p[1] in required):
            raise ValueError("父级必需属性未按源部件顺序取首值")
    if len(parts) > 1 and any(not children(p, "effects") or "hide" not in one(p, "effects") for p in properties):
        raise ValueError("多部件父级属性必须隐藏")


def verify(output: Path, sources: list[Path]) -> dict:
    tree = read_tree(output)
    if tree[0] not in ("gsch_symbol_lib", "footprint"):
        raise ValueError("目标文件根类型非法")
    pending = [tree]
    while pending:
        node = pending.pop()
        if node and node[0] == "disa_semantics":
            raise ValueError("输出含已移除的自定义扩展")
        if node and node[0] == "fill" and one(node, "type")[1] == "none" and children(node, "color"):
            raise ValueError("无填充节点仍带颜色")
        pending.extend(n for n in node if isinstance(n, list))
    roots = [xml_root(source) for source in sources]
    if tree[0] == "gsch_symbol_lib":
        expected = [(root, symbol) for root in roots for symbol in root.findall("Symbol")]
        actual = children(tree, "symbol")
        if len(actual) != len(expected):
            raise ValueError("源与目标符号数量不一致")
        for target, (root, symbol) in zip(actual, expected):
            if target[1] != (symbol.findtext("Name") or symbol.findtext("ID")):
                raise ValueError("源与目标符号名称不一致")
            objects = {n.findtext("ID"): n for n in root if n.findtext("ID")}
            pins = [objects[ref.text.strip()] for part in symbol.findall("SubPart") for ref in part.findall("Shapes")
                    if ref.text and objects[ref.text.strip()].tag == "Pin"]
            native_pins = [p for unit in children(target, "symbol") for p in children(unit, "pin")]
            if len(pins) != len(native_pins):
                raise ValueError("源与目标引脚数量不一致")
            numbers = [objects[p.findtext("PinNumber")].findtext("Value", "") for p in pins if p.findtext("PinNumber")]
            if len(numbers) == len(pins) and Counter(numbers) != Counter(one(p, "number")[1] for p in native_pins):
                raise ValueError("源与目标引脚编号不一致")
            check_symbol_units(target, symbol, objects)
    else:
        if len(roots) != 1:
            raise ValueError("每份 GFTP 应对应一份源文件")
        footprints = roots[0].findall("Footprint")
        index = re.search(r"__fp_(\d+)\.gftp$", output.name) if len(footprints) > 1 else None
        if len(footprints) > 1 and not index:
            raise ValueError("多封装输出缺少序号")
        footprint = footprints[int(index[1]) - 1 if index else 0]
        if tree[1] != (footprint.findtext("Name") or footprint.findtext("ID")):
            raise ValueError("源与目标封装名称不一致")
        objects = {n.findtext("ID"): n for n in roots[0] if n.findtext("ID")}
        numbers = [objects[ref.text.strip()].findtext("PadNumber", "") for ref in footprint.findall("Pad")]
        pads = children(tree, "pad")
        if Counter(numbers) != Counter(p[2] for p in pads):
            raise ValueError("源与目标焊盘数量或编号不一致")
        stacks = {one(stack, "name")[1] for stack in children(tree, "gpadstack")}
        if any(one(pad, "padstack_name")[1] not in stacks for pad in pads):
            raise ValueError("目标焊盘缺少焊盘栈")
    return {"ok": True, "output": str(output), "sources": [str(p) for p in sources],
            "checks": "native syntax, no extension, fill encoding, per-unit pins/text/properties, unique property keys", "visualVerified": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("sources", type=Path, nargs="+")
    args = parser.parse_args()
    print(json.dumps(verify(args.output, args.sources), ensure_ascii=False))


if __name__ == "__main__":
    main()
