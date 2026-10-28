"""固定性能样本及临时生成的转换差分边界。"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import re


NAMESPACE = "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage"
REAL_ROOT = Path("E:/ry/disa/DISA_XML/DISA_XML/video")


@dataclass(frozen=True)
class Case:
    name: str
    source: Path
    family: str
    performance: bool = False
    real: bool = False
    readback: bool = True
    success: bool = True
    max_bytes: int | None = None


def root(body: str) -> str:
    return f'<root xmlns="{NAMESPACE}">{body}</root>'


def point(name: str, x: float, y: float) -> str:
    return f"<{name}><X>{x}</X><Y>{y}</Y></{name}>"


def symbol(objects: str, refs: list[str], *, fallback: bool = False) -> str:
    part = "" if fallback else "<SubPart><Name>1</Name>" + "".join(
        f"<Shapes>{ref}</Shapes>" for ref in refs) + "</SubPart>"
    return root(objects + f"<Symbol><ID>s</ID><Name>perf-symbol</Name>{part}</Symbol>")


def geometry(count: int, kind: str) -> str:
    objects, refs = [], []
    for i in range(count):
        if kind == "ellipse":
            item = f"<Ellipse2D><ID>g{i}</ID>" + point("CenterPoint", i, 0) + (
                "<RadiusX>20</RadiusX><RadiusY>10</RadiusY></Ellipse2D>")
        else:
            item = f"<LineSegment2D><ID>g{i}</ID>" + point("StartPoint", i, 0) + (
                point("EndPoint", i + 1, 0) + "</LineSegment2D>")
        objects.append(item + f"<SymbolShape><ID>sh{i}</ID><Shape>g{i}</Shape>"
                       "<LineWidth>0.1</LineWidth></SymbolShape>")
        refs.append(f"sh{i}")
    return symbol("".join(objects), refs)


def pads(count: int, unique: bool) -> str:
    objects = ["<Rectangle><ID>rect</ID><Position><X>-1</X><Y>0.5</Y></Position>"
               "<Width>2</Width><Height>1</Height></Rectangle>"
               "<PadShape><ID>shape</ID><Shape>rect</Shape></PadShape>"]
    for i in range(count if unique else 1):
        objects.append(f"<PadStack><ID>stack{i}</ID><Name>stack-name-{i}</Name>"
                       "<PadStackType>SMDPad</PadStackType><LayerPadShape><Layer>TopLayer</Layer>"
                       "<RegularPad>shape</RegularPad></LayerPadShape></PadStack>")
    refs = []
    for i in range(count):
        objects.append(f"<Pad><ID>pad{i}</ID><PadStack>stack{i if unique else 0}</PadStack>"
                       f"<PadNumber>{i + 1}</PadNumber>" + point("Location", i, 0) + "</Pad>")
        refs.append(f"<Pad>pad{i}</Pad>")
    return root("".join(objects) + "<Footprint><ID>fp</ID><Name>perf-footprint</Name>" +
                "".join(refs) + "</Footprint>")


def make_cases(directory: Path, repo: Path) -> list[Case]:
    directory.mkdir(parents=True, exist_ok=False)
    cases = [
        Case("real-logo", REAL_ROOT / "footprint/footprint/footprints/LOGO-OB.xml.dfoo",
             "disa-xml-dfoo", real=True, readback=False, success=False),
        Case("real-tqfp100", REAL_ROOT / "footprint/footprint/footprints/"
             "TQFP-100_L14.0-W14.0-P0.50-LS16.0-BL.xml.dfoo", "disa-xml-dfoo",
             real=True, readback=False, success=False),
        Case("real-160pin", REAL_ROOT / "symbols/video_schlib_S5933_PQ160.xml.dsym",
             "disa-xml-dsym", real=True, readback=False, success=False),
    ]

    def add(name: str, text: str, family: str = "dsym", **flags) -> None:
        path = directory / f"{name}.{family}"
        path.write_text(text, encoding="utf-8", newline="")
        cases.append(Case(name, path, f"disa-xml-{family}", **flags))

    for count in (500, 2000, 4000):
        for unique in (False, True):
            add(f"pads-{'unique' if unique else 'shared'}-{count}", pads(count, unique),
                "dfoo", performance=True)
    add("lines-300", geometry(300, "line"), performance=True)
    add("ellipses-300", geometry(300, "ellipse"), performance=True)
    # 略过 5 MiB 的目标文本验证扩展回读预算，不逼近 256 MiB 导致测试自身耗尽内存。
    add("large-symbol-output", geometry(620, "ellipse"))

    ellipse = "<Ellipse2D><ID>e</ID><RadiusX>3</RadiusX><RadiusY>4</RadiusY></Ellipse2D>"
    shape = "<SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape>"
    add("repeated-reference", symbol(ellipse + shape, ["sh", "sh"]))
    add("no-subpart", symbol(ellipse + shape, [], fallback=True))
    add("hidden-invalid", symbol(ellipse.replace("<RadiusX>3", "<RadiusX>-3") +
        shape.replace("</SymbolShape>", "<LineVisible>false</LineVisible>"
                      "<FillVisible>false</FillVisible></SymbolShape>"), ["sh"]), success=False)
    bezier = "<BezierCurve2D><ID>b</ID>" + "".join(point("ControlPoint", x, y)
        for x, y in ((0, 0), (1, 2), (2, 0))) + "</BezierCurve2D>"
    line = "<LineSegment2D><ID>l</ID>" + point("StartPoint", 2, 0) + (
        point("EndPoint", 3, 0) + "</LineSegment2D>")
    add("bezier-polycurve", symbol(bezier + line + "<Polycurve2D><ID>c</ID>"
        "<Curve>b</Curve><Curve>l</Curve></Polycurve2D>" +
        shape.replace("<Shape>e", "<Shape>c"), ["sh"]))

    source = (repo / "cpp/tests/fixtures/standard-symbol.dsym").read_text(encoding="utf-8")
    prefixed = re.sub(r"(<\/?)([A-Za-z][A-Za-z0-9]*)", r"\1d:\2", source).replace(
        "xmlns=", "xmlns:d=")
    add("namespace-prefix", prefixed)
    add("namespace-redeclaration", prefixed.replace("<d:LineSegment2D>",
        f'<d:LineSegment2D xmlns:d="{NAMESPACE}">'))
    add("namespace-mismatch", prefixed.replace("http://disa.org.cn", "http://invalid.example"),
        success=False)
    add("inactive-dangling", source.replace("</root>",
        "<SymbolShape><ID>unused</ID><Shape>absent</Shape></SymbolShape></root>"), success=False)
    add("multi-symbol", source.replace("</root>",
        "<Symbol><ID>s2</ID><Name>second</Name><SubPart><Name>1</Name>"
        "<Shapes>sh</Shapes></SubPart></Symbol></root>"))
    footprint = (repo / "cpp/tests/fixtures/standard-smd.dfoo").read_text(encoding="utf-8")
    add("multi-footprint", footprint.replace("</root>",
        "<Footprint><ID>fp2</ID><Name>second</Name><Pad>p</Pad></Footprint></root>"), "dfoo")
    add("duplicate-stack-name", pads(2, True).replace("stack-name-1", "stack-name-0"),
        "dfoo", success=False)
    add("stack-name-id-overlap", pads(2, True).replace("stack-name-0", "stack1"), "dfoo")
    # 用空白填满容量边界，避免巨大对象图使测试本身占据无界内存。
    boundary = root("<Symbol><ID>s</ID><Name>boundary</Name></Symbol>")
    add("input-limit", boundary + " " * (5 * 1024 * 1024 - len(boundary)), max_bytes=5 * 1024 * 1024)
    add("input-over-limit", boundary + " " * (5 * 1024 * 1024 + 1 - len(boundary)),
        readback=False, success=False, max_bytes=5 * 1024 * 1024)
    for family, fixture in (("dsym", source), ("dfoo", footprint)):
        batch = directory / f"batch-{family}"
        batch.mkdir()
        for name in ("a", "b"):
            (batch / f"{name}.{family}").write_text(fixture, encoding="utf-8", newline="")
        cases.append(Case(f"batch-{family}", batch, f"disa-xml-{family}"))
    for case in cases:
        if not case.source.exists():
            raise FileNotFoundError(f"固定样本不存在：{case.source}")
    return cases
