"""从已下载正式标准的文本提取字段基线；不作为运行时 XML 验证器。"""
from pathlib import Path
import argparse
import re
import xml.etree.ElementTree as ET

NS = {"x": "http://www.w3.org/2001/XMLSchema"}


def read_schema(path):
    text = path.read_text(encoding="utf-8")
    text = text[text.index("<xs:schema"):text.index("</xs:schema>") + 12]
    text = re.sub(r"--- PDF PAGE \d+ ---", "", text)
    text = re.sub(r"\n\s*(?:DISA[^\n]*|\d+)\s*\n", "\n", text)
    text = re.sub(r"<xs:schema.*?>", '<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema">',
                  text, flags=re.S)
    text = "".join(re.sub(r"\s*\n\s*", "", tag) for tag in re.findall(r"<[^>]+>", text, re.S))
    text = re.sub(r'"(?=\w+=)', '" ', text)
    return ET.fromstring(text)


def inventory(root):
    types = {node.get("name"): node for node in root.findall("x:complexType", NS)}

    def fields(name):
        node = types[name]
        extension = node.find(".//x:extension", NS)
        result = fields(extension.get("base")) if extension is not None else []
        for field in node.findall(".//x:element", NS):
            restriction = field.find(".//x:restriction", NS)
            kind = field.get("type") or (restriction.get("base") if restriction is not None else "xs:string")
            maximum = field.get("maxOccurs", "1")
            result.append((name, field.get("name"), kind, maximum))
        return [(name, field, kind, maximum) for _, field, kind, maximum in result]

    return [item for name in types if name != "root" for item in fields(name)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("text_directory", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    rows = {}
    enums = {}
    roots = {}
    for part in (22, 23):
        root = read_schema(args.text_directory / f"DISA-4001.{part}-2025.txt")
        for owner, field, kind, maximum in inventory(root):
            key = (owner, field)
            value = (kind, maximum)
            if key in rows and rows[key] != value:
                raise ValueError(f"两部分字段定义冲突: {key}")
            rows[key] = value
        for node in root.findall("x:simpleType", NS):
            values = [v.get("value") for v in node.findall(".//x:enumeration", NS)]
            if values:
                name = node.get("name")
                if name in enums and set(enums[name]) != set(values):
                    raise ValueError(f"两部分枚举定义冲突: {name}")
                enums[name] = values
        node = next(n for n in root.findall("x:complexType", NS) if n.get("name") == "root")
        roots[part] = [e.get("name") for e in node.findall(".//x:element", NS)]
    lines = ["// 由 scripts/extract-disa-standard-schema.py 从 DISA 4001.22—2025 §6.1 / 23—2025 §7.1 生成。",
             "// 仅字段/枚举清单；正文与 XSD 的必选项差异不作为运行时硬门禁。",
             "constexpr SchemaField kStandardFields[] = {"]
    for (owner, field), (kind, maximum) in sorted(rows.items()):
        count = "0" if maximum == "unbounded" else maximum
        lines.append(f'    {{"{owner}", "{field}", "{kind}", {count}}},')
    lines.extend(["};", "constexpr SchemaEnum kStandardEnums[] = {"])
    for name, values in sorted(enums.items()):
        lines.append(f'    {{"{name}", "{"|".join(values)}"}},')
    lines.extend(["};", "constexpr SchemaRoot kStandardRoots[] = {"])
    for part, names in roots.items():
        for name in names:
            lines.append(f'    {{{part}, "{name}"}},')
    lines.append("};")
    args.output.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"fields={len(rows)} enums={len(enums)} roots={sum(map(len, roots.values()))}")


if __name__ == "__main__":
    main()
