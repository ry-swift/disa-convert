#!/usr/bin/env python3
"""独立核对目标语法、对象与端子数量；视觉一致性须另用编辑器验收。"""
from __future__ import annotations

import argparse
import json
import re
import math
import sys
sys.dont_write_bytecode = True
from pathlib import Path
from collections import Counter
from verify_pin_names import expected_pin_name
from verify_symbol_properties import projected_subpart_properties
from verify_embedded_fonts import subset_for
from xml.etree import ElementTree as ET

MAX_BYTES = 256 * 1024 * 1024
DEFAULT_MAX_SOURCE_BYTES = 32 * 1024 * 1024
NS = "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage"


def _check_byte_budget(max_bytes):
    if type(max_bytes) is not int or not 0 <= max_bytes <= 2 * sys.maxsize + 1:
        raise ValueError("--max-bytes 必须是本机size_t范围内的非负整数")


def _read_bounded(path: Path, max_bytes: int, label: str) -> bytes:
    _check_byte_budget(max_bytes)
    raw = bytearray()
    with path.open("rb") as stream:
        while True:
            chunk = stream.read(min(65536, max_bytes - len(raw) + 1))
            if not chunk:
                break
            if len(chunk) > max_bytes - len(raw):
                raise ValueError(label + "超过实际字节读取预算")
            raw.extend(chunk)
    return bytes(raw)


def read_tree(path: Path) -> list:
    text = _read_bounded(path, MAX_BYTES, "目标输出256MiB").decode("utf-8")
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


def _parse_xml_root(raw: bytes):
    if b"<!DOCTYPE" in raw.upper() or b"<!ENTITY" in raw.upper():
        raise ValueError("源 XML 包含禁止声明")
    root = ET.fromstring(raw)
    if root.tag != f"{{{NS}}}root":
        raise ValueError("源 XML 命名空间错误")
    for node in root.iter():
        node.tag = node.tag.removeprefix(f"{{{NS}}}")
    from verify_semantic_properties import REFERENCES
    for node in root.iter():
        for field in {"ID"} | REFERENCES.get(node.tag, set()):
            for identity in node.findall(field):
                identity.text = (identity.text or "").strip()
    return root


def xml_root(source: Path, max_bytes: int = DEFAULT_MAX_SOURCE_BYTES):
    return _parse_xml_root(_read_bounded(source, max_bytes, "源 XML"))


def symbol_parts(symbol, objects):
    parts = symbol.findall("SubPart")
    if parts:
        return parts
    # 缺省部件按各类对象源序组成引用，裸 Text2D 不会自动成为图形。
    part = ET.Element("SubPart")
    for kind in ("SymbolShape", "SymbolText", "Pin", "SymbolAttribute"):
        for identity, obj in objects.items():
            if obj.tag == kind:
                ET.SubElement(part, "Shapes").text = identity
    return [part]


def check_symbol_units(target, symbol, objects):
    non_component = symbol.findtext("Purpose") in ("Drawing", "Netflag", "Netport", "NoneElectric")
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
    parts = symbol_parts(symbol, objects)
    units = children(target, "symbol")
    if len(parts) > 1 and [u[1] for u in units] != [f"{target[1]}_{i + 1}_1" for i in range(len(parts))]:
        raise ValueError("多部件单元名称或数量错误")
    if any(children(u, "property") for u in units):
        raise ValueError("子单元不能包含属性")
    references = [[objects[r.text.strip()] for r in part.findall("Shapes") if r.text] for part in parts]
    if len(parts) == 1:
        name = parts[0].findtext('Name', '1')
        if name.startswith(target[1] + '_'):
            expected_units = [name]
        else:
            from verify_semantic_properties import _hidden
            has_pins = any(n.tag == 'Pin' for n in references[0])
            has_graphics = any(n.tag not in ('Pin', 'SymbolAttribute') and
                               not (n.tag == 'SymbolShape' and _hidden(n)) for n in references[0])
            expected_units = ([target[1] + '_0_1'] if has_graphics or not has_pins else [])
            if has_pins: expected_units.append(target[1] + '_1_1')
        if [unit[1] for unit in units] != expected_units:
            raise ValueError('单部件原生单元名称、数量或顺序错误')
    pins = [p for refs in references for p in refs if p.tag == "Pin"]
    purpose = symbol.findtext("Purpose", "").strip()
    if any(p.findtext("ElectricalType") == "Ground" and
           (purpose not in ("", "Component") or p.findtext("PinVisible", "true").strip() not in ("true", "1"))
           for p in pins):
        raise ValueError("Ground 兼容导出仅适用于普通元件的可见引脚")
    pin_attributes = {p.findtext(field) for p in pins for field in ("PinName", "PinNumber")}
    pin_attributes.update(r.text.strip() for p in pins for r in p.findall('Attribute'))

    def label(p, field):
        value = p.findtext(field, "")
        attribute = objects.get(value)
        value = attribute.findtext("Value", "") if attribute is not None else value
        return attribute, expected_pin_name(value) if field == "PinName" else value

    def visible(n):
        return n is None or n.findtext("ValueVisible", "true").strip() not in ("false", "0")

    def all_hidden(field):
        labels = [label(p, field) for p in pins if p.findtext("PinVisible", "true").strip() not in ("false", "0")]
        labels = [(a, text) for a, text in labels if text]
        return bool(labels) and all(not visible(a) for a, _ in labels)

    modes = {field: all_hidden(field) for field in ("PinName", "PinNumber")}
    for field, head in (("PinName", "pin_names"), ("PinNumber", "pin_numbers")):
        options = children(target, head)
        if bool(options and "hide" in options[0]) != modes[field]:
            raise ValueError("引脚标签全局显示策略与源显隐不一致")

    def pin_key(p, native=False):
        if native:
            return one(p, "name")[1], one(p, "number")[1]
        return label(p, "PinName")[1], label(p, "PinNumber")[1]

    def quantize(value, scale):
        fraction, integral = math.modf(abs(value) * scale)
        return math.copysign(integral + (fraction >= 0.5), value) / scale

    def source_text(text, value, hidden=False):
        x = quantize(float(text.findtext("OriginPoint/X", "0")), 1000000)
        y = quantize(float(text.findtext("OriginPoint/Y", "0")), 1000000)
        angle = float(text.findtext("Rotation", "0")) * 180 / math.pi * 10
        return (value, round(x, 8), round(y, 8), round(quantize(angle, 10000) / 10, 8), hidden)

    def native_text(text):
        at = one(text, "at")
        effects = children(text, "effects")
        return (text[1], round(float(at[1]), 8), round(float(at[2]), 8),
                round(float(at[3]) / 10, 8), bool(effects and "hide" in effects[0]))

    # 单部件的公共图形/引脚拆分保持兼容；多部件逐单元核对，交换 A/B 也必须失败。
    canonical, projected = {}, projected_subpart_properties(symbol, objects)
    if len(parts) > 1:
        for refs in references:
            for attribute in refs:
                if attribute.tag == 'SymbolAttribute' and attribute.findtext('ID') not in pin_attributes and attribute.findtext('Key') in required:
                    canonical.setdefault(attribute.findtext('Key'), attribute.findtext('Value', ''))
        canonical.update({key: value for key, (_, value) in projected.items()})
    for index, refs in enumerate(references):
        selected = [units[index]] if len(parts) > 1 else units
        source_pins = [r for r in refs if r.tag == "Pin"]
        native_pins = [p for u in selected for p in children(u, "pin")]
        if Counter(pin_key(p) for p in source_pins) != Counter(pin_key(p, True) for p in native_pins):
            raise ValueError("逐单元引脚名称或编号归属错误")
        if len(parts) <= 1:
            attributes = [r for r in refs if r.tag == "SymbolAttribute" and r.findtext("ID") not in pin_attributes]
            expected = {"Reference": "", "Value": target[1], "Footprint": "", "Datasheet": ""}
            source_properties = {a.findtext("Key", ""): a for a in attributes}
            expected.update({key: a.findtext("Value", "") for key, a in source_properties.items()})
            if set(keys) != set(expected) or any(p[2] != expected[p[1]] for p in properties):
                raise ValueError("单部件属性键或值与源属性不一致")
            for p in properties:
                attribute = source_properties.get(p[1])
                expected_hidden = not visible(attribute) if attribute is not None else non_component or p[1] in ("Reference", "Footprint", "Datasheet")
                if attribute is not None and subset_for(objects.get(attribute.findtext('Text')), objects) is not None:
                    expected_hidden = True
                effects = children(p, "effects")
                if bool(effects and "hide" in effects[0]) != expected_hidden:
                    raise ValueError("单部件属性可见性与源属性或默认值不一致")
            continue
        unit = selected[0]
        attributes = [r for r in refs if r.tag == "SymbolAttribute" and r.findtext("ID") not in pin_attributes]
        expected_texts = []
        for attribute in attributes:
            if attribute.findtext('Key') in projected:
                continue
            value = attribute.findtext("Value", "")
            text = objects.get(attribute.findtext('Text'))
            if text is None:
                expected_texts.append((value, 0.0, 0.0, 0.0, not visible(attribute)))
            else:
                expected_texts.append(source_text(text, value, not visible(attribute) or subset_for(text, objects) is not None))
        for obj in refs:
            if obj.tag in ("SymbolText", "Text2D"):
                text = objects[obj.findtext("Text")] if obj.tag == "SymbolText" else obj
                expected_texts.append(source_text(text, text.findtext("Text", ""), subset_for(text, objects) is not None))
        for p in source_pins:
            for reference in p.findall('Attribute'):
                attribute = objects[reference.text.strip()]
                text = objects.get(attribute.findtext('Text'))
                expected_texts.append(source_text(text, attribute.findtext('Value', ''), not visible(attribute) or subset_for(text, objects) is not None)
                                      if text is not None else (attribute.findtext('Value', ''), 0., 0., 0., not visible(attribute)))
        if Counter(expected_texts) != Counter(native_text(t) for t in children(unit, "text")):
            raise ValueError("逐单元文本、位置或可见性归属错误")
    if len(parts) > 1:
        if set(keys) != set(required):
            raise ValueError("多部件父级只能保留四个标准属性")
        defaults = {"Reference": "", "Value": target[1], "Footprint": "", "Datasheet": ""}
        if any(p[2] != canonical.get(p[1], defaults[p[1]]) for p in properties if p[1] in required):
            raise ValueError("父级必需属性未按源部件顺序取首值")
        for p in properties:
            attribute = projected.get(p[1], (None, ''))[0]
            expected_hidden = ((not visible(attribute) or
                                subset_for(objects.get(attribute.findtext('Text')), objects) is not None)
                               if attribute is not None else
                               non_component or p[1] in canonical or p[1] in ("Reference", "Footprint", "Datasheet"))
            if bool(children(p, "effects") and "hide" in one(p, "effects")) != expected_hidden:
                raise ValueError("多部件父级属性隐藏策略与源投影或默认值不一致")


def validate_source_pins(root):
    from verify_compatibility import validate_hidden_zero_texts
    validate_hidden_zero_texts(root)
    # 验证入口复核显式标准约束；通用 XML 解析仍可用于失败语料的事实盘点。
    for pin in root.findall("Pin"):
        label = "源 Pin[" + pin.findtext("ID", "?") + "]."
        for field in ("ElectricalType", "Location", "PinLength", "Rotation"):
            elements = pin.findall(field)
            if len(elements) != 1 or (field != "Location" and (not elements[0].text or len(elements[0]))):
                raise ValueError(label + field + " 必须显式且唯一，标量不能为空或包含子元素")
        if pin.findtext("ElectricalType") not in ("Input", "Output", "Bidirectional", "ThreeState", "Passive",
                "Undefined", "Power", "OpenCollector", "OpenEmitter", "Ground", "Terminator"):
            raise ValueError(label + "ElectricalType 不符合标准枚举")
        if {node.tag for node in pin.find("Location")} != {"X", "Y"}:
            raise ValueError(label + "Location 必须明确给出 X 和 Y")
        for field in ("Location/X", "Location/Y", "PinLength", "Rotation"):
            elements = pin.findall(field)
            if len(elements) != 1 or len(elements[0]):
                raise ValueError(label + field + " 必须是唯一数值")
            raw = (elements[0].text or "").strip()
            if not re.fullmatch(r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?", raw):
                raise ValueError(label + field + " 必须是合法数值")
            value = float(raw)
            if not math.isfinite(value) or (field == "PinLength" and value < 0) or (field == "Rotation" and abs(value) > math.tau):
                raise ValueError(label + field + " 不符合有限数值、非负长度或正负2pi范围约束")


def verify(output: Path, sources: list[Path], *, max_bytes: int = DEFAULT_MAX_SOURCE_BYTES) -> dict:
    from verify_fidelity_fields import (verify_keepout_fields, verify_padstack_fields,
                                        verify_pin_types, verify_symbol_font_thickness, verify_semantic_properties,
                                        verify_footprint_text_styles)
    _check_byte_budget(max_bytes)
    tree = read_tree(output)
    if tree[0] not in ("gsch_symbol_lib", "footprint"):
        raise ValueError("目标文件根类型非法")
    pending = [tree]
    while pending:
        node = pending.pop()
        if node and node[0] == "disa_semantics":
            raise ValueError("输出含已移除的自定义扩展")
        if node and node[0] == "fill" and children(node, "type") and one(node, "type")[1] == "none" and children(node, "color"):
            raise ValueError("无填充节点仍带颜色")
        pending.extend(n for n in node if isinstance(n, list))
    roots, remaining = [], max_bytes
    for source in sources:
        raw = _read_bounded(source, remaining, "源 XML 累计输入")
        remaining -= len(raw)
        root = _parse_xml_root(raw)
        validate_source_pins(root)
        roots.append(root)
    if tree[0] == "gsch_symbol_lib":
        expected = [(root, symbol) for root in roots for symbol in root.findall("Symbol")]
        actual = children(tree, "symbol")
        if len(actual) != len(expected):
            raise ValueError("源与目标符号数量不一致")
        for target, (root, symbol) in zip(actual, expected):
            if target[1] != (symbol.findtext("Name") or symbol.findtext("ID")):
                raise ValueError("源与目标符号名称不一致")
            objects = {n.findtext("ID"): n for n in root if n.findtext("ID")}
            from verify_drawing import drawing_objects, verify_symbol_purpose
            objects = drawing_objects(symbol, objects)
            from verify_symbol_native import verify_symbol_native
            geometry_target = verify_symbol_native(target, symbol, objects)
            verify_symbol_purpose(geometry_target, symbol, symbol_parts(symbol, objects), objects)
            from verify_chamfer_graphics import verify_symbol_chamfers
            verify_symbol_chamfers(geometry_target, symbol_parts(symbol, objects), objects)
            from verify_arc_graphics import verify_symbol_arcs
            verify_symbol_arcs(geometry_target, symbol_parts(symbol, objects), objects)
            pins = [objects[ref.text.strip()] for part in symbol_parts(symbol, objects) for ref in part.findall("Shapes")
                    if ref.text and objects[ref.text.strip()].tag == "Pin"]
            native_pins = [p for unit in children(target, "symbol") for p in children(unit, "pin")]
            if len(pins) != len(native_pins):
                raise ValueError("源与目标引脚数量不一致")
            numbers = [objects[p.findtext("PinNumber")].findtext("Value", "") for p in pins if p.findtext("PinNumber")]
            if len(numbers) == len(pins) and Counter(numbers) != Counter(one(p, "number")[1] for p in native_pins):
                raise ValueError("源与目标引脚编号不一致")
            verify_pin_types(pins, native_pins, objects)
            verify_symbol_font_thickness(target, symbol, objects)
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
        if any(len(pad) < 3 or not isinstance(pad[2], str) for pad in pads):
            raise ValueError("目标焊盘缺少标量编号")
        if Counter(numbers) != Counter(p[2] for p in pads):
            raise ValueError("源与目标焊盘数量或编号不一致")
        stacks = {one(stack, "name")[1] for stack in children(tree, "gpadstack")}
        if any(one(pad, "padstack_name")[1] not in stacks for pad in pads):
            raise ValueError("目标焊盘缺少焊盘栈")
        verify_padstack_fields(tree, footprint, objects)
        from verify_chamfer_graphics import verify_footprint_chamfers
        verify_footprint_chamfers(tree, footprint, objects)
        from verify_arc_graphics import verify_footprint_graphics
        verify_footprint_graphics(tree, footprint, objects)
        verify_semantic_properties(tree, roots[0], footprint)
        verify_footprint_text_styles(tree, footprint, objects)
        verify_keepout_fields(tree, footprint, objects)
    return {"ok": True, "output": str(output), "sources": [str(p) for p in sources],
            "checks": "native syntax, source pin constraints, no extension, per-unit pins/text/properties, electrical type, complete footprint line traces/layers/widths/ownership, global pad contours/anchors/roles, drill centers/plating, manufacturing properties, region rules/layers/fragment coverage and stroke font thickness", "visualVerified": False}


def main():
    def byte_budget(value):
        if not value or any(character < "0" or character > "9" for character in value):
            raise argparse.ArgumentTypeError("--max-bytes 必须是非负整数")
        digits = value.lstrip("0") or "0"
        if len(digits) > len(str(2 * sys.maxsize + 1)):
            raise argparse.ArgumentTypeError("--max-bytes 超过本机size_t范围")
        parsed = int(digits)
        try:
            _check_byte_budget(parsed)
        except ValueError as error:
            raise argparse.ArgumentTypeError(str(error)) from error
        return parsed
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("sources", type=Path, nargs="+")
    parser.add_argument("--max-bytes", type=byte_budget, default=DEFAULT_MAX_SOURCE_BYTES)
    args = parser.parse_args()
    print(json.dumps(verify(args.output, args.sources, max_bytes=args.max_bytes), ensure_ascii=False))


if __name__ == "__main__":
    main()
