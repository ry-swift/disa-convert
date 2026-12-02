"""逐一执行2025标准的全部枚举；合法未支持值与非法枚举分开验收。"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import verify

REPO = Path(__file__).resolve().parent.parent
GAPS = {'EnumElectricalType': {'Terminator'},
        'EnumSymbolPurpose': {'DifferentialPairs', 'OffPageConnector', 'Short', 'Block', 'Netflag', 'Netport'}}


def field(node, name, value):
    child = node.find(name)
    if child is None:
        child = ET.SubElement(node, name)
    child.text = str(value)
    return child


def point(node, name, x=0, y=0):
    child = node.find(name)
    if child is None:
        child = ET.SubElement(node, name)
    field(child, 'X', x)
    field(child, 'Y', y)


def specimen(enum, value):
    fp = enum in {'EnumFootprintPurpose', 'EnumPadStackType', 'EnumDrillFigureType', 'EnumProhibitedOption', 'EnumRegionType'}
    raw = (REPO / 'cpp/tests/fixtures' / ('standard-smd.dfoo' if fp else 'standard-symbol.dsym')).read_text(encoding='utf-8')
    root = ET.fromstring(raw)
    namespace = root.tag[1:].split('}')[0]
    for node in root.iter(): node.tag = node.tag.split('}')[-1]
    root.set('xmlns', namespace)
    if fp:
        owner = root.find('Footprint')
        field(owner, 'Purpose', value if enum == 'EnumFootprintPurpose' else 'Component')
        stack = root.find('PadStack')
        if enum == 'EnumPadStackType': field(stack, 'PadStackType', value)
        if enum == 'EnumDrillFigureType' or enum == 'EnumPadStackType' and value not in ('SMDPad', 'Fiducial', 'TestPoint', '__INVALID__'):
            if enum == 'EnumDrillFigureType': field(stack, 'PadStackType', 'ThroughPad')
            circle = ET.SubElement(root, 'Circle2D')
            field(circle, 'ID', 'hole'); point(circle, 'CenterPoint'); field(circle, 'Radius', '.2')
            drill = ET.SubElement(stack, 'Drill')
            field(drill, 'HoleShape', 'hole'); field(drill, 'Plated', 'true'); point(drill, 'DrillArray')
            if enum == 'EnumDrillFigureType':
                figure = ET.SubElement(drill, 'DrillFigure')
                for key, data in [('DrillFigureType', value), ('Characters', 'X'), ('Width', '.1'), ('Height', '.1')]: field(figure, key, data)
        if enum in ('EnumProhibitedOption', 'EnumRegionType'):
            face = ET.SubElement(root, 'Polygon2D'); field(face, 'ID', 'face'); field(face, 'Outline', 'r')
            region = ET.SubElement(root, 'FootprintRegion')
            for key, data in [('ID', 'region'), ('Shape', 'face'), ('Layer', 'TopLayer'), ('Depth', '0'),
                              ('RegionType', value if enum == 'EnumRegionType' else 'Keepout')]: field(region, key, data)
            if enum == 'EnumProhibitedOption': field(region, 'ProhibitedOption', value)
            ET.SubElement(owner, 'Shapes').text = 'region'
    else:
        owner, shape, pin = root.find('Symbol'), root.find('SymbolShape'), root.find('Pin')
        field(owner, 'Purpose', value if enum == 'EnumSymbolPurpose' else 'Component'); field(owner, 'IsHomogeneous', 'false')
        for key, data in [('Depth', '0'), ('Mirror', 'false'), ('LineVisible', 'true'), ('FillVisible', 'true'),
                          ('FillColor', '334455FF'), ('LineColor', '112233FF'), ('FillLineWidth', '.1')]: field(shape, key, data)
        for key, data in [('Depth', '0'), ('PinVisible', 'true'), ('PinColor', '000000FF'), ('PinShape', 'Line')]: field(pin, key, data)
        for a in root.findall('SymbolAttribute'):
            field(a, 'Depth', '0'); field(a, 'FillColor', '112233FF'); field(a, 'KeyVisible', 'false'); field(a, 'ValueVisible', 'true')
        if enum == 'EnumElectricalType': field(pin, 'ElectricalType', value)
        if enum == 'EnumPinShape': field(pin, 'PinShape', value)
        if enum == 'EnumLineStyle': field(shape, 'LineStyle', value)
        if enum in ('EnumFillStyle', 'EnumChamferType'):
            rectangle = ET.SubElement(root, 'Rectangle')
            field(rectangle, 'ID', 'r'); point(rectangle, 'Position', -2, 1)
            field(rectangle, 'Width', '4'); field(rectangle, 'Height', '2'); field(rectangle, 'Rotation', '0')
            field(shape, 'Shape', 'r')
            if enum == 'EnumFillStyle': field(shape, 'FillStyle', value)
            else:
                field(rectangle, 'ChamferX', '.2'); field(rectangle, 'ChamferY', '.1')
                for corner in ('UL', 'UR', 'LL', 'LR'): field(rectangle, 'Chamfer' + corner, value)
        if enum == 'EnumTextAlign':
            font = ET.SubElement(root, 'FontDefinition')
            for key, data in [('ID', 'font'), ('Align', value), ('FontFamily', 'default'), ('Weight', '0'), ('Width', '0'),
                              ('CharSpace', '0'), ('LineSpace', '0'), ('Italic', 'false'), ('Overline', 'false'), ('Underline', 'false'), ('Strikenout', 'false')]: field(font, key, data)
            text = ET.SubElement(root, 'Text2D')
            for key, data in [('ID', 'text'), ('FontDefinition', 'font'), ('Text', 'enum'), ('FontSize', '1'), ('Rotation', '0'), ('Mirror', 'false')]: field(text, key, data)
            point(text, 'OriginPoint', 2, 1)
            role = ET.SubElement(root, 'SymbolText')
            for key, data in [('ID', 'label'), ('Text', 'text'), ('FillColor', '000000FF'), ('Depth', '0')]: field(role, key, data)
            ET.SubElement(owner.find('SubPart'), 'Shapes').text = 'label'
        if enum == 'EnumToleranceType':
            tolerance = ET.SubElement(owner, 'Tolerance')
            for key, data in [('ToleranceType', value), ('IsZero', 'false'), ('LimitsValue', '.001')]: field(tolerance, key, data)
    return ET.tostring(root, encoding='unicode'), fp


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cli', type=Path)
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    schema = (REPO / 'cpp/src/disa_standard_schema.inc').read_text(encoding='utf-8')
    enums = dict(re.findall(r'\{"(Enum\w+)", "([^"]+)"\}', schema))
    if len(enums) != 13: raise AssertionError('标准枚举清单发生变化，须人工审查测试工厂')
    results = []
    with tempfile.TemporaryDirectory(prefix='disa-standard-enums-') as tmp:
        for enum, values in enums.items():
            for value in values.split('|') + ['__INVALID__']:
                raw, fp = specimen(enum, value)
                source = Path(tmp) / ('a.dfoo' if fp else 'a.dsym')
                output = Path(tmp) / ('a.gftp' if fp else 'a.gsym')
                source.write_text(raw, encoding='utf-8'); output.unlink(missing_ok=True)
                run = subprocess.run([str(args.cli.resolve()), 'convert', '--input', str(source), '--output', str(output)], capture_output=True, encoding='utf-8')
                status = json.loads(run.stdout)
                unsupported, invalid = value in GAPS.get(enum, set()), value == '__INVALID__'
                if unsupported or invalid:
                    code = 'INVALID_DISA_ENUM' if invalid else 'TARGET_SEMANTICS_UNCONFIRMED'
                    assert run.returncode != 0 and not status['ok'] and not output.exists(), (enum, value, status)
                    assert any(d['code'] == code for d in status['diagnostics']), (enum, value, status)
                else:
                    assert run.returncode == 0 and status['ok'] and verify(output, [source])['ok'], (enum, value, status)
                    if value == 'Ground':
                        assert sum(d['severity'] == 'warning' and d['code'] == 'GSYM_GROUND_MAPPED_TO_POWER_IN'
                                   for d in status['diagnostics']) == 1, status
                results.append({'enum': enum, 'value': value, 'status': '非法源拒绝' if invalid else '未完成且明确阻断' if unsupported else '生成并独立回读通过'})
    if args.report: args.report.write_text(json.dumps(results, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({key: sum(r['status'] == key for r in results) for key in {r['status'] for r in results}}, ensure_ascii=False))


if __name__ == '__main__': main()
