"""独立回读数字字体兼容，并拒绝文字块、引用、尺寸和间距篡改。"""
import copy
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, read_tree, verify
from verify_numbered_fonts import read_text_blocks


def children(node, key):
    return [n for n in node if isinstance(n, list) and n and n[0] == key]


def one(node, key):
    result = children(node, key)
    assert len(result) == 1, (key, result)
    return result[0]


def expression(node):
    if isinstance(node, list):
        return '(' + ' '.join(expression(n) for n in node) + ')'
    return json.dumps(str(node), ensure_ascii=False)


def field(node, key, value):
    ET.SubElement(node, key).text = str(value)


def source():
    root = ET.Element('root', xmlns=NS)
    aligns = ('Center', 'CenterLeft', 'CenterRight', 'TopLeft', 'TopCenter',
              'TopRight', 'BottomLeft', 'BottomCenter', 'BottomRight')
    for i, align in enumerate(aligns):
        font = ET.SubElement(root, 'FontDefinition')
        for key, value in {'ID': f'f{i}', 'FontFamily': ('1', '2', '3', '4', '6', '001')[i % 6],
                           'Weight': ('.1', '.125', '.15748', '.25')[i % 4], 'Width': '.7',
                           'CharSpace': '.25', 'LineSpace': '1.25', 'Align': align,
                           'Italic': 'true' if i % 2 else 'false'}.items():
            field(font, key, value)
    ordinary = ET.SubElement(root, 'FontDefinition')
    for key, value in {'ID': 'named', 'FontFamily': 'Arial', 'Weight': '700', 'Width': '.7'}.items():
        field(ordinary, key, value)
    owner = ET.SubElement(root, 'Footprint')
    field(owner, 'ID', 'fp'); field(owner, 'Name', 'numbered-fonts')
    specs = [(f'f{i}', 2) for i in range(9)] + [('f0', 1), ('f0', 2), ('f0', 3),
                                                   ('f0', 2), ('f0', 2), ('named', 2)]
    for i, (font_id, size) in enumerate(specs):
        text = ET.SubElement(root, 'Text2D')
        for key, value in {'ID': f't{i}', 'FontDefinition': font_id, 'FontSize': size,
                           'Text': f'LABEL{i}', 'Mirror': 'true' if i % 2 else 'false',
                           'Rotation': '1.5707963267948966' if i % 2 else '0'}.items():
            field(text, key, value)
        origin = ET.SubElement(text, 'OriginPoint'); field(origin, 'X', i); field(origin, 'Y', 2)
        role = ET.SubElement(root, 'FootprintAttribute' if i in (12, 13) else 'FootprintText')
        for key, value in {'ID': f's{i}', 'Text': f't{i}', 'Layer': 'TopSilkscreenLayer'}.items():
            field(role, key, value)
        if i in (12, 13):
            field(role, 'Key', 'Hidden' if i == 12 else 'Designator')
            field(role, 'Value', f'LABEL{i}')
            field(role, 'ValueVisible', 'false' if i == 12 else 'true')
            field(role, 'KeyVisible', 'false')
        field(owner, 'Shapes', f's{i}')
    return ET.tostring(root, encoding='unicode')


def main():
    cli = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix='disa-numbered-fonts-') as tmp:
        directory = Path(tmp)
        raw = directory / 'fonts.dfoo'
        output = directory / 'fonts.gftp'
        raw.write_text(source(), encoding='utf-8')

        def convert(src, dst):
            run = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(dst)],
                                 capture_output=True, text=True)
            report = json.loads(run.stdout)
            assert run.returncode == 0 and report['ok'], report
            assert verify(dst, [src])['ok']
            return report

        report = convert(raw, output)
        for code in ('FOOTPRINT_FONT_SUBSTITUTED', 'FOOTPRINT_TEXT_SPACING_UNVERIFIED'):
            assert sum(d['code'] == code for d in report['diagnostics']) == 9, report
        tree = read_tree(output)
        blocks = read_text_blocks(tree)
        assert len(blocks) == 6, blocks
        texts = {n[2]: n for n in children(tree, 'fp_text')}
        base = one(texts['LABEL0'], 'textblk')[1]
        assert all(one(texts[f'LABEL{i}'], 'textblk')[1] == base for i in (10, 12, 13))
        assert len({base, one(texts['LABEL9'], 'textblk')[1], one(texts['LABEL11'], 'textblk')[1]}) == 3
        assert not children(texts['LABEL14'], 'textblk')
        assert not children(one(one(texts['LABEL0'], 'effects'), 'font'), 'face')

        mutations = 0

        def reject(mutate):
            nonlocal mutations
            altered = copy.deepcopy(tree)
            mutate(altered)
            target = directory / 'altered.gftp'
            target.write_text(expression(altered), encoding='utf-8')
            try:
                verify(target, [raw])
            except (ValueError, AssertionError):
                mutations += 1
                return
            raise AssertionError('独立回读错误接受篡改')

        def table(t):
            return one(t, 'textblksettings')

        def block(t):
            return children(table(t), 'textsetupsetting')[0]

        def text(t):
            return next(n for n in children(t, 'fp_text') if n[2] == 'LABEL0')

        for key in ('textheight', 'textwidth', 'textphotowidth', 'textcharspace', 'textlinespace'):
            reject(lambda t, key=key: one(block(t), key).__setitem__(1, '123'))
            reject(lambda t, key=key: block(t).remove(one(block(t), key)))
        reject(lambda t: table(t).remove(block(t)))
        reject(lambda t: table(t).append(copy.deepcopy(block(t))))
        reject(lambda t: t.remove(table(t)))
        reject(lambda t: t.append(copy.deepcopy(table(t))))
        reject(lambda t: one(text(t), 'textblk').__setitem__(1, '999'))
        reject(lambda t: one(text(t), 'textblk').__setitem__(1, '2'))
        reject(lambda t: text(t).remove(one(text(t), 'textblk')))
        reject(lambda t: text(t).append(copy.deepcopy(one(text(t), 'textblk'))))
        reject(lambda t: one(block(t), 'textname').__setitem__(1, '3'))

        def font(t):
            return one(one(text(t), 'effects'), 'font')

        reject(lambda t: one(font(t), 'line_spacing').__setitem__(1, '2.5'))
        reject(lambda t: one(font(t), 'line_spacing').__setitem__(1, '1250000'))
        reject(lambda t: font(t).remove(one(font(t), 'line_spacing')))
        reject(lambda t: font(t).append(copy.deepcopy(one(font(t), 'line_spacing'))))
        reject(lambda t: one(font(t), 'thickness').__setitem__(1, '0.01'))
        reject(lambda t: font(t).append(['face', '1']))

        # 数字标识不能抢占已有内嵌字形的最终排版。
        path = Path(__file__).with_name('test-embedded-fonts.py')
        spec = importlib.util.spec_from_file_location('embedded_fixture', path)
        embedded = importlib.util.module_from_spec(spec); spec.loader.exec_module(embedded)
        raw = directory / 'embedded.dfoo'; output = directory / 'embedded.gftp'
        raw.write_text(embedded.source(True, styles='<FontFamily>3</FontFamily><Weight>.25</Weight>'
                       '<CharSpace>.25</CharSpace><LineSpace>1.25</LineSpace>'), encoding='utf-8')
        report = convert(raw, output)
        assert not any(d['code'] in ('FOOTPRINT_FONT_SUBSTITUTED', 'FOOTPRINT_TEXT_SPACING_UNVERIFIED')
                       for d in report['diagnostics']), report
        assert not children(read_tree(output), 'textblksettings')
        print(json.dumps({'ok': True, 'tamperRejections': mutations, 'embeddedPriority': True}, ensure_ascii=False))


if __name__ == '__main__':
    main()
