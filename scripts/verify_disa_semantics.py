#!/usr/bin/env python3
"""独立验收工具：读取完整 S-expression，与原始 XML 比较；不提供反向转换入口。"""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path
from xml.parsers import expat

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
            if len(stack) > 288:
                raise ValueError("输出深度超过 288")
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


def xml_model(source: Path) -> list:
    if source.stat().st_size > 5 * 1024 * 1024:
        raise ValueError("输入超过 5 MiB")
    parser = expat.ParserCreate()
    parser.ordered_attributes = True
    stack, roots = [], []

    def start(name, attrs):
        if len(stack) >= 128:
            raise ValueError("XML 深度超过 128")
        node = ["element", name, ["attributes"] + [attrs[i:i + 2] for i in range(0, len(attrs), 2)], ["children"]]
        (stack[-1][3] if stack else roots).append(node)
        stack.append(node)

    def text(value):
        if not stack or not value:
            return
        nodes = stack[-1][3]
        if len(nodes) > 1 and nodes[-1][0] == "text":
            nodes[-1][1] += value
        else:
            nodes.append(["text", value])

    def prohibited(*_):
        raise ValueError("XML 包含禁止的声明或指令")

    parser.StartElementHandler = start
    parser.EndElementHandler = lambda _: stack.pop()
    parser.CharacterDataHandler = text
    parser.StartDoctypeDeclHandler = prohibited
    parser.EntityDeclHandler = prohibited
    parser.ProcessingInstructionHandler = prohibited
    parser.Parse(source.read_bytes(), True)
    if len(roots) != 1:
        raise ValueError("XML 根数量非法")
    return roots[0]


def schema_inventory() -> tuple[dict, set]:
    text = (Path(__file__).resolve().parents[1] / "cpp/src/disa_standard_schema.inc").read_text(encoding="utf-8")
    fields = {}
    for owner, name, kind, _ in re.findall(r'\{"([^"]+)", "([^"]+)", "([^"]+)", (\d+)\}', text):
        fields.setdefault(owner, {})[name] = kind
    return fields, {name for _, name in re.findall(r'\{(22|23), "([^"]+)"\}', text)}


def expanded(node, bindings):
    bindings = dict(bindings)
    for name, value in node[2][1:]:
        if name == "xmlns" or name.startswith("xmlns:"):
            bindings[name.partition(":")[2]] = value
    prefix, sep, local = node[1].partition(":")
    if not sep:
        local, prefix = prefix, ""
    return bindings.get(prefix), local, bindings


def unknown_semantics(model: list) -> list[str]:
    fields, roots = schema_inventory()
    unknown = []

    def visit(node, bindings, owner, path):
        if len(node) != 4 or node[0] != "element" or node[2][0] != "attributes" or node[3][0] != "children":
            raise ValueError("完整模型 element 结构非法")
        uri, local, bindings = expanded(node, bindings)
        for name, _ in node[2][1:]:
            if name != "xmlns" and not name.startswith("xmlns:"):
                unknown.append(path + "/@" + name)
        standard = uri == NS
        kind = None
        if standard:
            if owner == "$document" and local == "root":
                kind = "$root"
            elif owner == "$root" and local in roots:
                kind = local
            else:
                kind = fields.get(owner, {}).get(local)
        if kind is None:
            unknown.append(path)
        for index, child in enumerate(node[3][1:]):
            if child[0] == "element":
                visit(child, bindings, kind, path + "/" + child[1] + f"[{index}]")
            elif len(child) != 2 or child[0] != "text" or not isinstance(child[1], str):
                raise ValueError("完整模型子节点非法")

    visit(model, {"xml": "http://www.w3.org/XML/1998/namespace"}, "$document", "/root")
    return unknown


def verify(output: Path, sources: list[Path]) -> dict:
    tree = read_tree(output)
    if tree[0] not in ("gsch_symbol_lib", "footprint"):
        raise ValueError("目标文件根类型非法")
    semantics = one(tree, "disa_semantics")
    def known(node, keys):
        if any(not isinstance(n, list) or not n or n[0] not in keys for n in node[1:]):
            raise ValueError("未知协议语义节点")
    known(semantics, {"version", "authority", "units", "coordinates", "document"})
    if one(semantics, "version") != ["version", "1"] or one(semantics, "authority") != ["authority", "full"]:
        raise ValueError("未知完整语义协议版本或 authority")
    if one(semantics, "units") != ["units", ["length", "mm"], ["angle", "rad"]] or one(semantics, "coordinates") != ["coordinates", "disa-2025"]:
        raise ValueError("未知单位或坐标约定")
    documents = children(semantics, "document")
    if len(documents) != len(sources):
        raise ValueError("文档作用域数量不一致")
    report = []
    for scope, (doc, source) in enumerate(zip(documents, sources), 1):
        known(doc, {"scope", "source", "kind", "standard", "native_view", "focus", "model"})
        kind = "dsym" if tree[0] == "gsch_symbol_lib" else "dfoo"
        if one(doc, "scope") != ["scope", str(scope)] or one(doc, "source") != ["source", source.name]:
            raise ValueError("作用域或源文件标识错误")
        if one(doc, "kind") != ["kind", kind] or one(doc, "standard") != ["standard", "T/DISA 4001." + ("22" if kind == "dsym" else "23") + "-2025"]:
            raise ValueError("家族或标准版本错误")
        if one(doc, "native_view") not in (["native_view", "legacy"], ["native_view", "absent"]):
            raise ValueError("未知兼容视图状态")
        model = one(doc, "model")
        expected = xml_model(source)
        if len(model) != 2 or model[1] != expected:
            raise ValueError(f"完整模型与源 XML 不一致: {source}")
        root_name = "Symbol" if kind == "dsym" else "Footprint"
        ids = []
        _, _, root_bindings = expanded(expected, {})
        for obj in expected[3][1:]:
            if obj[0] != "element":
                continue
            uri, local, bindings = expanded(obj, root_bindings)
            if uri != NS or local != root_name:
                continue
            for field in obj[3][1:]:
                if field[0] == "element" and expanded(field, bindings)[:2] == (NS, "ID"):
                    ids.append("".join(t[1] for t in field[3][1:] if t[0] == "text").strip())
        focus = one(doc, "focus")[1:]
        if (kind == "dsym" and focus != ids) or (kind == "dfoo" and (len(focus) != 1 or focus[0] not in ids)):
            raise ValueError("当前对象引用错误")
        report.append({"source": str(source), "scope": scope, "focus": focus,
                       "unknownSemantics": unknown_semantics(model[1])})
    return {"ok": True, "output": str(output), "documents": report}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("sources", type=Path, nargs="+")
    args = parser.parse_args()
    print(json.dumps(verify(args.output, args.sources), ensure_ascii=False))


if __name__ == "__main__":
    main()
