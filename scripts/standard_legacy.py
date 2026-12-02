"""将既有缺口工厂显式补成严格源夹具；只用于维护，不在测试中修改仓库。"""
import argparse
import hashlib
import json

from standard_cases import load
from standard_samples import add, complete_fixture, parse, serialize
from standard_schema import FIXTURES, parse_xml, schemas


def classification(name):
    if name == 'Ground':
        return 'Pin.ElectricalType', '4001.22 §4.2.8', '可见Ground按power_in兼容，目标接网和ERC待验'
    if name == 'Terminator':
        return 'Pin.ElectricalType', '4001.22 §4.2.8', '目标电气类型尚未证实'
    if name in ('Block', 'DifferentialPairs', 'Netflag', 'Netport', 'OffPageConnector', 'Short'):
        return 'Symbol.Purpose', '4001.22 §4.2.1', '目标原生用途与连接语义尚未证实'
    if name == 'shape-mirror':
        return 'SymbolShape.Mirror', '4001.22 §4.2.4', '镜像基准及目标显示解释未闭合'
    if name in ('symbol-key', 'repeated-symbol-key'):
        return 'SymbolAttribute', '4001.22 §4.2.6', '键值显示布局或重复键归属尚未证实'
    if name == 'footprint-key-and-value':
        return 'FootprintAttribute', '4001.23 §4.1.2.3', '键值同时可见的布局规则未闭合'
    if name.startswith('unmatched-') or name in ('inverted-degenerate', 'glyph-unmapped-layer'):
        return 'Text2D/FontDefinition/FontSubsetting', '4001.11 §5.2', '字体资源、反相边界或目标字形层仍有缺口'
    if name == 'bezier-stroke':
        return 'Stroke/FootprintRegion', '4001.11 §4.6 / 4001.23 §4.1.2.6', '一般曲线偏移面需要几何证明'
    if name.startswith('image-'):
        return 'FootprintImage', '4001.23 §4.1.2.7', '图片拟合、镜像与Board变换约定未闭合'
    if name.endswith('unmapped-layer'):
        return 'FootprintRegion.Layer', '4001.23 §4.1.2.6', '缺少对应目标区域层映射'
    if name in ('multi-drill', 'Elliptic-hole', 'LineSgement-hole'):
        return 'Drill', '4001.23 §4.2.2.4', '多孔或一般圆角切角制造孔尚无目标证据'
    if name in ('mechanical-stack', 'negative-stack'):
        return 'PadStack/LayerPadShape', '4001.23 §4.2.2', '全栈无正铜的制造表达尚无目标证据'
    return 'PadShape/LayerPadShape', '4001.23 §4.2.2', '制造轮廓、负片或层姿态表达需独立验证'


def generate():
    rows = []
    for name, original, footprint in load('test-standard-blockers').variants():
        raw, choices = complete_fixture(original, footprint)
        if name == 'mechanical-stack':
            root = parse(raw)
            add(root.find('PadStack'), 'LayerPadShape', {'Layer': 'TopLayer'})
            raw = serialize(root, True)
            choices.append('PadStack.LayerPadShape: 声明空角色层，保留无正铜且满足至少一个层声明')
        schemas()[23 if footprint else 22].assertValid(parse_xml(raw))
        role, clause, limitation = classification(name)
        relative = 'legacy/' + name + ('.dfoo' if footprint else '.dsym')
        path = FIXTURES / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(raw)
        rows.append({'id': name, 'file': relative, 'footprint': footprint, 'role': role,
                     'clause': clause, 'limitation': limitation, 'explicitFixtureFields': choices,
                     'sourceSha256': hashlib.sha256(raw).hexdigest()})
    (FIXTURES / 'legacy-cases.json').write_text(json.dumps(rows, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    return len(rows)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--regenerate', action='store_true', required=True)
    parser.parse_args()
    print(json.dumps({'strictLegacyCases': generate()}))
