"""历史缺口回归：已实现能力必须成功回读，其余能力明确阻断且不发布产物。"""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from fidelity_manufacturing_cases import pad_source, region_source
from fidelity_text_cases import footprint_attribute_source
from fidelity_image_cases import image_source
from verify_disa_semantics import verify

REPO = Path(__file__).resolve().parent.parent
SUPPORTED_CASES = {'Ground', 'Netflag', 'Netport', 'noncoaxial-layer-pad', 'curve-polygon-pad',
                   'elliptic-pad-corners', 'asymmetric-pad-corners', 'bezier-stroke'}


def load(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(name + '.py'))
    module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
    return module


def variants():
    enums = load('test-standard-enums')
    yield 'Ground', *enums.specimen('EnumElectricalType', 'Ground')
    for enum, values in enums.GAPS.items():
        # 已支持的网络用途仍保留为历史回归样本。
        if enum == 'EnumSymbolPurpose':
            values = values | {'Netflag', 'Netport'}
        for value in sorted(values): yield value, *enums.specimen(enum, value)
    symbol = (REPO / 'cpp/tests/fixtures/standard-symbol.dsym').read_text(encoding='utf-8')
    yield 'shape-mirror', symbol.replace('<Shape>l</Shape>', '<Shape>l</Shape><Mirror>true</Mirror>'), False
    yield 'symbol-key', symbol.replace('<Key>Pin Name</Key>', '<Key>Pin Name</Key><KeyVisible>true</KeyVisible>'), False
    yield 'footprint-key-and-value', footprint_attribute_source().replace('<KeyVisible> false </KeyVisible>', '<KeyVisible>true</KeyVisible>'), True
    repeated = symbol.replace('</root>', '<SymbolAttribute><ID>a</ID><Key>X</Key><Value>A</Value></SymbolAttribute><SymbolAttribute><ID>b</ID><Key>X</Key><Value>B</Value></SymbolAttribute></root>')
    yield 'repeated-symbol-key', repeated.replace('<Shapes>sh</Shapes>', '<Shapes>sh</Shapes><Shapes>a</Shapes><Shapes>b</Shapes>'), False
    fonts = load('test-embedded-fonts')
    for tag in ('CharSpace', 'LineSpace', 'Underline', 'Overline', 'Strikenout', 'Weight'):
        value = 'true' if tag in ('Underline', 'Overline', 'Strikenout') else '523' if tag == 'Weight' else '.2'
        raw = fonts.source(styles=f'<{tag}>{value}</{tag}>')
        raw = raw.replace('<Text>字形 A</Text><FontDefinition>f</FontDefinition><Width>1.5</Width>', '<Text>unused</Text><FontDefinition>f</FontDefinition><Width>1.5</Width>')
        if tag == 'LineSpace': raw = raw.replace('<Text>字形 A</Text>', '<Text>字形 A&#10;第二行</Text>')
        yield 'unmatched-font-' + tag, raw, False
    yield 'unmatched-text-mirror', fonts.source(mirror=True).replace('<Text>字形 A</Text><FontDefinition>f</FontDefinition><Width>1.5</Width>', '<Text>unused</Text><FontDefinition>f</FontDefinition><Width>1.5</Width>'), False
    yield 'inverted-degenerate', fonts.source(expansion=(-10, -10, -10, -10)), False
    yield 'glyph-unmapped-layer', fonts.source(True).replace('TopSilkscreenLayer', 'BottomPasteMaskLayer'), True
    bezier = '<BezierCurve2D><ID>b</ID><ControlPoint><X>0</X><Y>0</Y></ControlPoint><ControlPoint><X>1</X><Y>1</Y></ControlPoint><ControlPoint><X>2</X><Y>0</Y></ControlPoint></BezierCurve2D>'
    curve = region_source().replace('<Shape>face</Shape>', '<Shape>stroke</Shape>').replace('</root>', bezier + '<Stroke><ID>stroke</ID><Curve>b</Curve><Width>.2</Width></Stroke></root>')
    yield 'bezier-stroke', curve, True
    smd = (REPO / 'cpp/tests/fixtures/standard-smd.dfoo').read_text(encoding='utf-8')
    yield 'multi-shape-pad', smd.replace('<Shape>r</Shape>', '<Shape>r</Shape><Shape>r</Shape>'), True
    other = '<Rectangle><ID>r2</ID><Position><X>-1</X><Y>.5</Y></Position><Width>2</Width><Height>1</Height><Rotation>.4</Rotation></Rectangle><PadShape><ID>s2</ID><Shape>r2</Shape></PadShape>'
    rotated = smd.replace('</root>', other + '</root>').replace('</PadStack>', '<LayerPadShape><Layer>TopSolderMaskLayer</Layer><RegularPad>s2</RegularPad></LayerPadShape></PadStack>', 1)
    yield 'noncoaxial-layer-pad', rotated, True
    yield 'unmapped-pad-layer', smd.replace('<Layer>TopLayer</Layer>', '<Layer>MidLayer16</Layer>'), True
    for kind in ('hole', 'curve'):
        raw = smd.replace('<Shape>r</Shape>', '<Shape>face</Shape>')
        geometry = '<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>.2</Radius></Circle2D>'
        geometry += '<Polygon2D><ID>face</ID><Outline>' + ('r</Outline><Hole>c</Hole>' if kind == 'hole' else 'c</Outline>') + '</Polygon2D>'
        yield kind + '-polygon-pad', raw.replace('</root>', geometry + '</root>'), True
        if kind == 'hole':
            yield 'thermal-holed-shape', raw.replace('</root>', geometry + '</root>').replace('<RegularPad>shape</RegularPad>', '<RegularPad>shape</RegularPad><ThermalPad>shape</ThermalPad>'), True
    for kind in ('elliptic', 'asymmetric'):
        corners = '<ChamferX>.2</ChamferX><ChamferY>.1</ChamferY>'
        corners += ''.join(f'<Chamfer{corner}>{"Elliptic" if kind == "elliptic" else "LineSgement"}</Chamfer{corner}>' for corner in (('UL', 'UR', 'LL', 'LR') if kind == 'elliptic' else ('UL',)))
        yield kind + '-pad-corners', smd.replace('</Rectangle>', corners + '</Rectangle>'), True
    drilled = pad_source('circle', True)
    yield 'multi-drill', drilled.replace('</Drill>', '<DrillArray><X>1</X><Y>1</Y></DrillArray></Drill>'), True
    for kind in ('Elliptic', 'LineSgement'):
        raw = drilled.replace('<Circle2D><ID>hole</ID><CenterPoint><X>0.1</X><Y>-0.3</Y></CenterPoint><Radius>0.25</Radius></Circle2D>',
            '<Rectangle><ID>hole</ID><Position><X>0</X><Y>0</Y></Position><Width>.4</Width><Height>.6</Height><ChamferX>.1</ChamferX><ChamferY>.1</ChamferY>' + ''.join(f'<Chamfer{c}>{kind}</Chamfer{c}>' for c in ('UL', 'UR', 'LL', 'LR')) + '</Rectangle>')
        yield kind + '-hole', raw, True
    for kind in ('mechanical', 'negative'):
        raw = drilled
        root = ET.fromstring(raw)
        for node in root.iter(): node.tag = node.tag.split('}')[-1]
        stack = root.find('PadStack')
        for layer in stack.findall('LayerPadShape'):
            if kind == 'mechanical': stack.remove(layer)
            else: layer.find('RegularPad').tag = 'AntiPad'
        root.set('xmlns', 'http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage')
        yield kind + '-stack', ET.tostring(root, encoding='unicode'), True
    for kind in ('Fill', 'Keepout'):
        yield kind + '-unmapped-layer', region_source(kind=kind, layer='BottomPasteMaskLayer'), True
    for field in ('Mirror', 'KeepRatio'):
        yield 'image-' + field, image_source().replace(f'<{field}>false</{field}>', f'<{field}>true</{field}>'), True
    yield 'image-board-transform', image_source().replace('<ID>board</ID>', '<ID>board</ID><Rotation>.3</Rotation>'), True


def main():
    cli = Path(sys.argv[1]).resolve()
    rows = []
    with tempfile.TemporaryDirectory(prefix='disa-standard-blockers-') as tmp:
        for name, raw, fp in variants():
            src = Path(tmp) / (name + ('.dfoo' if fp else '.dsym'))
            out = Path(tmp) / (name + ('.gftp' if fp else '.gsym'))
            src.write_text(raw, encoding='utf-8')
            run = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)], capture_output=True, encoding='utf-8')
            status = json.loads(run.stdout)
            codes = sorted({d['code'] for d in status['diagnostics'] if d['severity'] == 'blocking'})
            supported = name in SUPPORTED_CASES
            if supported:
                assert run.returncode == 0 and status['ok'] and out.is_file() and not codes, (name, status)
                assert verify(out, [src])['ok'], name
            else:
                assert run.returncode != 0 and not status['ok'] and not out.exists(), (name, status)
                assert codes and not any(c.startswith('INVALID_') or c == 'MISSING_OBJECT_REFERENCE' for c in codes), (name, status)
            rows.append(dict(case=name, supported=supported, blockingCodes=codes))
    if len(sys.argv) > 2: Path(sys.argv[2]).write_text(json.dumps(rows, ensure_ascii=False, indent=2), encoding='utf-8')
    supported = sum(row['supported'] for row in rows)
    print(json.dumps(dict(legalSupported=supported, legalBlocked=len(rows) - supported,
                         artifactsPublished=supported)))


if __name__ == '__main__': main()
