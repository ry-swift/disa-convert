"""通过真实 CLI 和独立 Expat/S-expression 读取器验证全语义合同。"""
import copy
import json
import re
import subprocess
import sys
import tempfile
import os
from pathlib import Path
from xml.sax.saxutils import escape

REPO = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(REPO / "scripts"))
from verify_disa_semantics import NS, children, one, read_tree, schema_inventory, verify


def field(name, value):
    return f"<{name}>{value}</{name}>"


def root(body):
    return f'<root xmlns="{NS}">{body}</root>'


def main():
    cli = Path(sys.argv[1]).resolve()
    fields, _ = schema_inventory()
    inventory = (REPO / "cpp/src/disa_standard_schema.inc").read_text(encoding="utf-8")
    enums = {k: v.split("|") for k, v in re.findall(r'\{"(Enum[^"]+)", "([^"]+)"\}', inventory)}
    roots = re.findall(r'\{(22|23), "([^"]+)"\}', inventory)
    assert sum(map(len, fields.values())) == 211 and len(enums) == 13 and len(roots) == 45
    checked = set()
    with tempfile.TemporaryDirectory(prefix="disa-semantic-contract-") as temporary:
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
            assert result["ok"] == success, (sequence, result)
            outputs = sorted(output.glob("*.g*"))
            if success:
                assert completed.returncode == 0 and outputs
                for path in outputs:
                    verify(path, [source])
            else:
                assert completed.returncode != 0 and not outputs
            return source, outputs, result

        def sample(owner, overrides=None):
            helpers = {}
            overrides = overrides or {}

            def reference(owner, name):
                kind = ("FontDefinition" if name == "FontDefinition" else "Rectangle" if name == "Board" else
                        "SymbolAttribute" if owner == "Pin" else "Text2D" if name == "Text" else
                        "SymbolShape" if owner == "SubPart" else "FootprintLine" if owner == "Footprint" and name == "Shapes" else
                        "Pad" if owner == "Footprint" else "PadStack" if owner == "Pad" else
                        "PadShape" if owner == "LayerPadShape" else "Polygon2D" if owner == "FootprintRegion" or name == "Source" else "Circle2D")
                identity = "ref_" + kind
                if kind not in helpers:
                    helpers[kind] = field(kind, field("ID", identity) +
                        ("<Width>2</Width><Height>1</Height>" if kind == "Rectangle" else
                         "<Radius>1</Radius>" if kind == "Circle2D" else ""))
                return identity

            def values(kind):
                body = ""
                for name, value_type in fields[kind].items():
                    checked.add((kind, name))
                    if (kind, name) in overrides:
                        value = overrides[kind, name]
                    elif value_type in fields:
                        value = values(value_type)
                    elif value_type == "xs:IDREF":
                        value = reference(kind, name)
                    elif value_type == "xs:ID":
                        value = "test"
                    elif value_type in enums:
                        value = "ThroughPad" if name == "PadStackType" else enums[value_type][0]
                    elif value_type == "RGBA":
                        value = "ABCDEF80"
                    elif value_type == "xs:boolean":
                        value = "true"
                    elif value_type in ("xs:int", "xs:integer", "xs:positiveInteger"):
                        value = "6"
                    elif value_type in ("xs:double", "xs:float"):
                        value = "2.000000000000001" if name == "OuterRadius" else "1.000000000000001"
                    elif value_type == "BLOB":
                        value = "data:image/png;base64,AA=="
                    else:
                        value = "测试 &amp; &lt; &gt; &quot; \\path"
                    body += field(name, value)
                    if (kind, name) in (("Drill", "DrillArray"), ("PadShape", "Shape"), ("FootprintRegion", "ProhibitedOption")):
                        body += field(name, value)
                return body

            body = field(owner, values(owner))
            family = "Footprint" if owner.startswith("Footprint") or owner in ("Pad", "PadStack", "PadShape") else "Symbol"
            if owner != family:
                body += field(family, "<ID>active</ID><Name>active</Name>")
            return root(body + "".join(helpers.values())), "dfoo" if family == "Footprint" else "dsym"

        for part, owner in roots:
            text, kind = sample(owner)
            # 根声明在各自家族均验收，未引用库对象也不得丢失。
            if part == "23" and kind == "dsym":
                text = text.replace("<Symbol>", "<Footprint>").replace("</Symbol>", "</Footprint>")
                kind = "dfoo"
            convert(text, kind)
        # XSD 基类字段由对应具体类型继承，不生成非法抽象根。
        inherited = {"Curve2D": "Circle2D", "EntRoot": "Symbol", "Face2D": "Rectangle", "Loop2D": "Circle2D",
                     "SymbolBase": "SymbolShape", "FootprintBase": "FootprintLine"}
        for base, derived in inherited.items():
            for name, kind in fields[base].items():
                assert fields[derived][name] == kind and (derived, name) in checked
                checked.add((base, name))
        assert len(checked) == 211, set((o, n) for o in fields for n in fields[o]) - checked
        for value in ('+0006', '9' * 400):
            text, kind = sample('NGON', {('NGON', 'Sides'): value})
            convert(text, kind)
        for value in ('1.5', '1e3', 'bad'):
            text, kind = sample('NGON', {('NGON', 'Sides'): value})
            convert(text, kind, False)
        for enum, values in enums.items():
            owner, name = next((o, n) for o in fields for n, t in fields[o].items() if t == enum)
            if owner == "DrillFigure":
                outer = "PadStack"
            elif owner == "ZeroDomain":
                outer = "Symbol"
            else:
                outer = owner
            for value in values:
                text, kind = sample(outer, {(owner, name): value})
                # SMDPad 没有 Drill；其余类型保留孔阵列与公差。
                if value == "SMDPad":
                    text = re.sub(r"<Drill>.*?</Drill>", "", text)
                convert(text, kind)
            text, kind = sample(outer, {(owner, name): "invalid-enum"})
            convert(text, kind, False)

        rich = root('<Symbol><ID>s</ID><Name>元件</Name><SubPart><Shapes>p</Shapes></SubPart></Symbol>'
                    '<Pin><ID>p</ID><ElectricalType>Ground</ElectricalType></Pin>'
                    '<Circle2D><ID>orphan</ID><Radius>1.123456789012345678901234567890</Radius></Circle2D>'
                    '<x:data xmlns:x="urn:customer" x:flag="yes" empty=""><x:repeat/>'
                    '<x:repeat>0</x:repeat> a<![CDATA[<&\\\"]]>b<!--ignored-->c\n</x:data>')
        source, outputs, result = convert(rich)
        assert any(d["code"] == "DISA_EXTENSION_PRESERVED" for d in result["diagnostics"])
        assert verify(outputs[0], [source])["documents"][0]["unknownSemantics"]
        convert(root('<Symbol><ID>s</ID></Symbol><x:Symbol xmlns:x="urn:foreign"><x:ID>foreign</x:ID></x:Symbol>'))
        convert(f'<d:root xmlns:d="{NS}" data-uri="http://www.w3.org/XML/1998/namespace"><d:Symbol><d:ID>s</d:ID></d:Symbol></d:root>')
        tree = read_tree(outputs[0])
        model = one(one(one(tree, "disa_semantics"), "document"), "model")[1]
        # 独立回读必须发现删字段、改数值、变顺序、改属性、改引用。
        def dump(node):
            return "(" + " ".join(dump(x) if isinstance(x, list) else json.dumps(x, ensure_ascii=False) for x in node) + ")"

        def rejected(mutated):
            output = work / "tampered.gsym"
            output.write_text(dump(mutated), encoding="utf-8")
            try:
                verify(output, [source])
            except ValueError:
                return
            raise AssertionError("篡改未检出")

        for action in range(5):
            mutation = copy.deepcopy(tree)
            m = one(one(one(mutation, "disa_semantics"), "document"), "model")[1]
            objects = m[3]
            if action == 0:
                objects.pop(3)
            elif action == 1:
                objects[3][3][2][3][1][1] = "2"
            elif action == 2:
                objects[1], objects[2] = objects[2], objects[1]
            elif action == 3:
                objects[4][2][2][1] = "no"
            else:
                objects[1][3][3][3][1][3][1][1] = "missing"
            rejected(mutation)
        assert model[3][3][3][2][3][1][1] == "1.123456789012345678901234567890"
        for bad in [rich.replace("<ID>p</ID>", "<ID>s</ID>"), rich.replace("<Shapes>p</Shapes>", "<Shapes>missing</Shapes>"),
                    rich.replace("<ElectricalType>Ground", "<ElectricalType>bad"), rich.replace("<Radius>1.", "<Radius>bad"),
                    rich.replace("</root>", ""), '<!DOCTYPE root [<!ENTITY x SYSTEM "file:///test">]>' + rich,
                    rich.replace('xmlns:x="urn:customer"', ''), rich.replace(" a<![CDATA[", "&undefined; a<![CDATA["),
                    rich + "junk", rich.replace(" a<![CDATA[", "&#0; a<![CDATA[")]:
            convert(bad, success=False)
        multi = root('<Footprint><ID>first</ID><Name>A</Name></Footprint><Footprint><ID>second</ID><Name>B</Name></Footprint>')
        source, outputs, _ = convert(multi, "dfoo")
        assert [p.name for p in outputs] == [source.stem + "__fp_1.gftp", source.stem + "__fp_2.gftp"]
        assert [verify(p, [source])["documents"][0]["focus"] for p in outputs] == [["first"], ["second"]]
        # 历史锡膏占位允许单边为零；倒角字段是原始参数，不增加标准没有的正值约束。
        paste = (REPO / "cpp/tests/fixtures/standard-smd.dfoo").read_text(encoding="utf-8")
        paste = paste.replace('</PadStack>', '<LayerPadShape><Layer>TopPasteMaskLayer</Layer><RegularPad>empty</RegularPad></LayerPadShape></PadStack>', 1)
        paste = paste.replace('</root>', '<Rectangle><ID>zero</ID><Width>1</Width><Height>0</Height><ChamferX>-1</ChamferX></Rectangle>'
                              '<PadShape><ID>empty</ID><Shape>zero</Shape></PadShape></root>')
        convert(paste, "dfoo")
        convert(paste.replace('TopPasteMaskLayer', 'BottomLayer'), "dfoo", False)
        # 同一活动引用图内组合图片、镜像、混合曲线、禁布规则、复合焊盘、多孔、公差和自定义层。
        composite = (REPO / "cpp/tests/fixtures/standard-smd.dfoo").read_text(encoding="utf-8")
        composite = composite.replace('SMDPad', 'ThroughPad').replace('<Shape>r</Shape>', '<Shape>r</Shape><Shape>disk</Shape>')
        composite = composite.replace('<RegularPad>shape</RegularPad>', '<RegularPad>shape</RegularPad><ThermalPad>shape</ThermalPad><AntiPad>shape</AntiPad>')
        composite = composite.replace('</PadStack>', '<Drill><HoleShape>disk</HoleShape><DrillArray><X>0</X><Y>0</Y></DrillArray>'
                                      '<DrillArray><X>1</X><Y>0</Y></DrillArray><HoleTolerance><X>0.01</X><Y>0.02</Y></HoleTolerance>'
                                      '</Drill></PadStack>', 1).replace('TopLayer', 'CustomerCopper')
        composite = composite.replace('<Curve>l</Curve>', '<Curve>l</Curve><Curve>arc</Curve>')
        composite = composite.replace('</Footprint>', '<Shapes>image</Shapes><Shapes>region</Shapes></Footprint>')
        composite = composite.replace('</root>', '<Circle2D><ID>disk</ID><Radius>0.1</Radius></Circle2D>'
                                      '<Arc2D><ID>arc</ID><CenterPoint><X>2</X><Y>1</Y></CenterPoint><Radius>1</Radius>'
                                      '<StartAngle>-1.5707963267948966</StartAngle><EndAngle>0</EndAngle></Arc2D>'
                                      '<FootprintImage><ID>image</ID><Board>r</Board><Source>area</Source><Mirror>true</Mirror></FootprintImage>'
                                      '<Polygon2D><ID>area</ID><Outline>disk</Outline></Polygon2D>'
                                      '<FootprintRegion><ID>region</ID><Shape>area</Shape><RegionType>Keepout</RegionType>'
                                      '<ProhibitedOption>Pad</ProhibitedOption><ProhibitedOption>Via</ProhibitedOption></FootprintRegion>'
                                      '<x:rules xmlns:x="urn:custom"><x:clearance>0.0000000001</x:clearance></x:rules></root>')
        convert(composite, 'dfoo')
        batch = work / "batch"
        batch.mkdir()
        for name in ("a.dsym", "b.dsym"):
            (batch / name).write_text(rich, encoding="utf-8")
        out = work / "merged.gsym"
        completed = subprocess.run([str(cli), "convert", "--input", str(batch), "--output", str(out)], capture_output=True)
        assert completed.returncode == 0
        verify(out, [batch / "a.dsym", batch / "b.dsym"])
        collision = work / "collision"
        collision.mkdir()
        (collision / "same.dfoo").write_text(multi, encoding="utf-8")
        (collision / "SAME__fp_1.xml.dfoo").write_text(root('<Footprint><ID>s</ID></Footprint>'), encoding="utf-8")
        target = work / "collision-output"
        completed = subprocess.run([str(cli), "convert", "--input", str(collision), "--output", str(target)], capture_output=True)
        assert completed.returncode != 0 and not target.exists(), "所有文件名须在写入首份输出前检查冲突"
        if os.name == 'nt':
            unicode_names = work / 'unicode-collision'
            unicode_names.mkdir()
            for name in ('Ä.xml.dfoo', 'ä.dfoo'):
                (unicode_names / name).write_text(root('<Footprint><ID>s</ID></Footprint>'), encoding='utf-8')
            completed = subprocess.run([str(cli), 'convert', '--input', str(unicode_names), '--output', str(target)], capture_output=True)
            assert completed.returncode != 0 and not target.exists(), 'Windows Unicode 文件名冲突须在写盘前阻断'
        # 单字段大于旧 atom 上限，转义展开后超过旧 5 MiB，总体仍在新有界预算内。
        convert(root('<Symbol><ID>s</ID><Blob>' + 'x' * 1100000 + '</Blob>' + '<x/>' * 150000 + '</Symbol>'))
        convert(root('<Symbol><ID>s</ID>' + '<x>' * 120 + 'deep' + '</x>' * 120 + '</Symbol>'))
        convert(root('<Symbol><ID>s</ID>' + '<x>' * 129 + '</x>' * 129 + '</Symbol>'), success=False)
        print(f"semantic contract passed: fields=211 enums=13 roots=45 cliCases={sequence}; mutations=5; scoped batch=2")


if __name__ == "__main__":
    main()
