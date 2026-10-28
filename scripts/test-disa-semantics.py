"""真实 CLI 验证原生输出、独立回读、失败不写盘与目录隔离。"""
import copy
import json
import os
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

sys.dont_write_bytecode = True
from verify_disa_semantics import children, one, read_tree, verify

REPO = Path(__file__).resolve().parents[1]


def fidelity_dual_source(historical):
    root = ET.fromstring(historical)
    for node in root.iter():
        node.tag = node.tag.rsplit("}", 1)[-1]
    root.set("xmlns", "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage")
    objects = {node.findtext("ID"): node for node in root}
    for identity, key, value in (("refA", "Reference", "D?A"), ("refB", "Reference", "D?A"),
                                  ("valueA", "Value", "COMMON_VALUE"), ("valueB", "Value", "COMMON_VALUE"),
                                  ("footprint", "Footprint", "FP"), ("datasheet", "Datasheet", "DATA")):
        attribute = objects.get(identity)
        if attribute is None:
            attribute = ET.SubElement(root, "SymbolAttribute")
            ET.SubElement(attribute, "ID").text = identity
        for field, content in (("Key", key), ("Value", value), ("ValueVisible", "false")):
            child = attribute.find(field)
            if child is None:
                child = ET.SubElement(attribute, field)
            child.text = content
    for index, part in enumerate(root.find("Symbol").findall("SubPart")):
        for ref in list(part.findall("Shapes")):
            if ref.text in ("secretA", "shared", "custom"):
                part.remove(ref)
        for identity in ("footprint", "datasheet", f"caption{index}"):
            ET.SubElement(part, "Shapes").text = identity
        text = ET.SubElement(root, "Text2D")
        ET.SubElement(text, "ID").text = f"captionText{index}"
        ET.SubElement(text, "FontSize").text = "1"
        origin = ET.SubElement(text, "OriginPoint")
        ET.SubElement(origin, "X").text = str(index * 10 + 2)
        ET.SubElement(origin, "Y").text = "3"
        ET.SubElement(text, "Rotation").text = "1.5707963267948966" if index == 0 else "0"
        ET.SubElement(text, "Text").text = "LABEL_A" if index == 0 else "LABEL_B"
        graphic = ET.SubElement(root, "SymbolText")
        ET.SubElement(graphic, "ID").text = f"caption{index}"
        ET.SubElement(graphic, "Text").text = f"captionText{index}"
    return ET.tostring(root, encoding="unicode")


def main():
    cli = Path(sys.argv[1]).resolve()
    symbol = (REPO / "cpp/tests/fixtures/standard-symbol.dsym").read_text(encoding="utf-8")
    footprint = (REPO / "cpp/tests/fixtures/standard-smd.dfoo").read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory(prefix="disa-native-contract-") as temporary:
        work = Path(temporary)
        sequence = 0

        def convert(text, kind="dsym", success=True):
            nonlocal sequence
            sequence += 1
            source = work / f"case{sequence}.{kind}"
            source.write_text(text, encoding="utf-8")
            output = work / f"out{sequence}"
            output.mkdir()
            completed = subprocess.run([str(cli), "convert", "--input", str(source), "--output", str(output)],
                                       capture_output=True, text=True, encoding="utf-8")
            result = json.loads(completed.stdout)
            assert result["schemaVersion"] == "2.0" and result["ok"] == success, (sequence, result)
            outputs = sorted(output.glob("*.g*"))
            if success:
                assert completed.returncode == 0 and outputs
                for path in outputs:
                    verify(path, [source])
            else:
                assert completed.returncode != 0 and not list(output.iterdir()), (sequence, result)
            return source, outputs

        source, outputs = convert(symbol)
        convert(footprint, "dfoo")
        # 回读器须发现额外协议、引脚丢失、编号篡改和无填充颜色歧义。
        tree = read_tree(outputs[0])

        def dump(node):
            return "(" + " ".join(dump(x) if isinstance(x, list) else json.dumps(x) for x in node) + ")"

        for mutation in range(4):
            changed = copy.deepcopy(tree)
            unit = next(u for u in children(children(changed, "symbol")[0], "symbol") if children(u, "pin"))
            if mutation == 0:
                changed.append(["disa_semantics", ["version", "1"]])
            elif mutation == 1:
                unit.remove(children(unit, "pin")[0])
            elif mutation == 2:
                one(children(unit, "pin")[0], "number")[1] = "wrong"
            else:
                unit.append(["circle", ["fill", ["type", "none"], ["color", "1", "2", "3", "0"]]])
            tampered = work / "tampered.gsym"
            tampered.write_text(dump(changed), encoding="utf-8")
            try:
                verify(tampered, [source])
            except ValueError:
                continue
            raise AssertionError("独立回读未发现篡改")

        historical_dual = (REPO / "cpp/tests/fixtures/subparts.dsym").read_text(encoding="utf-8")
        convert(historical_dual, success=False)
        dual = fidelity_dual_source(historical_dual)
        dual_source, dual_outputs = convert(dual)
        dual_tree = read_tree(dual_outputs[0])
        for mutation in range(10):
            changed = copy.deepcopy(dual_tree)
            parent = children(changed, "symbol")[0]
            units = children(parent, "symbol")
            if mutation == 0:
                # 全库引脚数与编号不变，但 A/B 引脚被交换。
                pa, pb = children(units[0], "pin")[0], children(units[1], "pin")[0]
                units[0].remove(pa)
                units[1].remove(pb)
                units[0].append(pb)
                units[1].append(pa)
            elif mutation == 1:
                units[0].append(copy.deepcopy(children(units[1], "text")[0]))
            elif mutation == 2:
                parent.append(copy.deepcopy(children(parent, "property")[0]))
            elif mutation == 3:
                # 额外隐藏字段即使有唯一编号，也不能被重新带入原点。
                extra = copy.deepcopy(children(parent, "property")[0])
                extra[1] = "DISA.SubPart.2.Attribute.1.Value"
                one(extra, "id")[1] = "4"
                one(extra, "at")[1:] = ["0", "0", "0"]
                parent.append(extra)
            elif mutation == 4:
                next(p for p in children(parent, "property") if p[1] == "Reference")[2] = "D?B"
            elif mutation == 5:
                # 90 度的普通文本误写成 90 时，目标解释为 9 度。
                one(next(t for t in children(units[0], "text") if t[1] == "LABEL_A"), "at")[3] = "90"
            elif mutation == 6:
                one(next(p for p in children(parent, "property") if p[1] == "Reference"), "effects").remove("hide")
            elif mutation == 7:
                one(next(t for t in children(units[0], "text") if t[1] == "LABEL_A"), "effects").append("hide")
            elif mutation == 8:
                next(t for t in children(units[1], "text") if t[1] == "LABEL_B")[1] = "WRONG_B"
            else:
                parent.remove(next(p for p in children(parent, "property") if p[1] == "Reference"))
            tampered = work / "tampered-unit.gsym"
            tampered.write_text(dump(changed), encoding="utf-8")
            try:
                verify(tampered, [dual_source])
            except ValueError:
                continue
            raise AssertionError("独立回读未发现子单元篡改")
        convert(dual.replace("<Text>pn1t</Text>", ""), success=False)
        convert(dual.replace("<Text>nn1t</Text>", ""), success=False)

        for missing in range(1, 4):
            xml = dual
            for bit, ids in ((1, ("refA", "refB")), (2, ("valueA", "valueB"))):
                if missing & bit:
                    for attribute_id in ids:
                        xml = xml.replace(f"<Shapes>{attribute_id}</Shapes>", "")
            default_source, default_outputs = convert(xml)
            default_tree = read_tree(default_outputs[0])
            for key in ("Reference", "Value", "Footprint", "Datasheet"):
                changed = copy.deepcopy(default_tree)
                parent = children(changed, "symbol")[0]
                effects = one(next(p for p in children(parent, "property") if p[1] == key), "effects")
                if "hide" in effects:
                    effects.remove("hide")
                else:
                    effects.append("hide")
                tampered = work / "tampered-default.gsym"
                tampered.write_text(dump(changed), encoding="utf-8")
                try:
                    verify(tampered, [default_source])
                except ValueError:
                    continue
                raise AssertionError("独立回读未发现父级副本或默认属性的可见性篡改")

        for bad in [symbol.replace("<ID>p</ID>", "<ID>s</ID>"),
                    symbol.replace("<Shapes>p</Shapes>", "<Shapes>missing</Shapes>"),
                    symbol.replace("<ElectricalType>Input", "<ElectricalType>Ground"),
                    symbol.replace("<ElectricalType>Input", "<ElectricalType>invalid"),
                    symbol.replace("<PinLength>1", "<PinLength>bad"),
                    symbol.replace("</root>", ""), symbol + "junk",
                    '<!DOCTYPE root [<!ENTITY x SYSTEM "file:///test">]>' + symbol,
                    symbol.replace("</root>", '<x:data xmlns:x="urn:test"/></root>'),
                    symbol.replace("<Shapes>sh", "<Future>1</Future><Shapes>sh")]:
            convert(bad, success=False)
        convert(footprint.replace("<Width>2", "<Width>1e308"), "dfoo", False)
        convert(footprint.replace("<RegularPad>shape</RegularPad>",
                                  "<RegularPad>shape</RegularPad><AntiPad>shape</AntiPad>"), "dfoo")
        multi = footprint.replace("</root>", "<Footprint><ID>second</ID><Name>B</Name></Footprint></root>")
        _, split = convert(multi, "dfoo")
        assert len(split) == 2 and all("__fp_" in p.name for p in split)
        batch = work / "batch"
        batch.mkdir()
        for name in ("a.dsym", "b.dsym"):
            (batch / name).write_text(symbol, encoding="utf-8")
        out = work / "merged.gsym"
        completed = subprocess.run([str(cli), "convert", "--input", str(batch), "--output", str(out)], capture_output=True)
        assert completed.returncode == 0
        verify(out, [batch / "a.dsym", batch / "b.dsym"])
        (batch / "b.dsym").write_text(symbol.replace("<ElectricalType>Input", "<ElectricalType>Ground"), encoding="utf-8")
        before = out.read_bytes()
        completed = subprocess.run([str(cli), "convert", "--input", str(batch), "--output", str(out)], capture_output=True)
        assert completed.returncode != 0 and out.read_bytes() == before, "失败批次不能覆盖已有产物"
        for names in [("same.dfoo", "SAME__fp_1.xml.dfoo")] + ([("Ä.xml.dfoo", "ä.dfoo")] if os.name == "nt" else []):
            collision = work / names[0]
            collision.mkdir()
            (collision / names[0]).write_text(multi if names[0] == "same.dfoo" else footprint, encoding="utf-8")
            (collision / names[1]).write_text(footprint, encoding="utf-8")
            target = work / "collision-output"
            completed = subprocess.run([str(cli), "convert", "--input", str(collision), "--output", str(target)], capture_output=True)
            assert completed.returncode != 0 and not target.exists(), "文件名冲突必须在写入首份输出前拒绝"
        def expect_io_error(source, target):
            completed = subprocess.run([str(cli), "convert", "--input", str(source), "--output", str(target)],
                                       capture_output=True)
            result = json.loads(completed.stdout)
            assert completed.returncode == result["exitCode"] == 3 and not result["ok"], result
            assert result["diagnostics"][0]["code"] == "CLI_IO_ERROR", result

        protected = work / "protected.dsym"
        protected.write_text(symbol, encoding="utf-8")
        original = protected.read_bytes()
        expect_io_error(protected, protected)
        alias = work / "protected-link.gsym"
        os.link(protected, alias)
        expect_io_error(protected, alias)
        if os.name == "nt":
            expect_io_error(protected, str(protected) + "::$DATA")
            expect_io_error(protected, str(protected) + ":new-output")
            expect_io_error(protected, "\\\\?\\" + str(protected))
        assert protected.read_bytes() == alias.read_bytes() == original

        source_dir, target_dir = work / "io-sources", work / "io-outputs"
        source_dir.mkdir()
        target_dir.mkdir()
        for name in ("a.dfoo", "b.dfoo"):
            (source_dir / name).write_text(footprint, encoding="utf-8")
        originals = {path: path.read_bytes() for path in source_dir.iterdir()}
        # 后面的目标指向另一份输入，必须在首份产物写入前拒绝。
        os.link(source_dir / "a.dfoo", target_dir / "b.gftp")
        expect_io_error(source_dir, target_dir)
        assert not (target_dir / "a.gftp").exists()
        assert all(path.read_bytes() == content for path, content in originals.items())
        blocked = work / "blocked-output"
        blocked.mkdir()
        (blocked / "protected.gsym").mkdir()
        expect_io_error(protected, blocked)
        print(f"native contract passed: cliCases={sequence}; mutations=26; ioCases={7 if os.name == 'nt' else 4}; per-unit visibility, defaults, ownership, text angles and atomic failures verified")


if __name__ == "__main__":
    main()
