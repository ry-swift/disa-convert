"""独立验证来源DEFAULT字体的比例线粗、替代告警及拒绝边界。"""
import copy
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify

fixture = runpy.run_path(str(Path(__file__).with_name('test-numbered-fonts.py')))


def source():
    root = ET.fromstring(fixture['source']())
    for node in root.iter():
        node.tag = node.tag.rsplit('}', 1)[-1]
    root.set('xmlns', NS)
    for index, font in enumerate(root.findall('FontDefinition')[:9]):
        font.find('FontFamily').text = 'DEFAULT'
        font.find('Weight').text = ('.16666666666666666', '.2499992062509327', '.5', '1', '2', '700')[index % 6]
        font.find('CharSpace').text = font.find('LineSpace').text = '0'
    return root


def main():
    cli = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix='disa-default-font-') as temporary:
        work = Path(temporary)
        raw, output = work / 'fonts.dfoo', work / 'fonts.gftp'
        root = source()
        raw.write_text(ET.tostring(root, encoding='unicode'), encoding='utf-8')
        result = subprocess.run([cli, 'convert', '--input', str(raw), '--output', str(output)],
                                capture_output=True, text=True, timeout=60)
        report = json.loads(result.stdout)
        assert result.returncode == 0 and report['ok'], report
        assert sum(d['code'] == 'FOOTPRINT_FONT_SUBSTITUTED' for d in report['diagnostics']) == 9
        assert not any(d['code'] == 'FOOTPRINT_TEXT_SPACING_UNVERIFIED' for d in report['diagnostics'])
        assert verify(output, [raw])['ok']
        tree = read_tree(output)

        def font(target):
            text = next(n for n in children(target, 'fp_text') if n[2] == 'LABEL0')
            return one(one(text, 'effects'), 'font')

        mutations = [lambda t: one(font(t), 'thickness').__setitem__(1, '0.15'),
                     lambda t: font(t).append(['face', 'DEFAULT']),
                     lambda t: font(t).append(['bold', 'yes']),
                     lambda t: one(font(t), 'size').__setitem__(1, '3')]
        for mutate in mutations:
            changed = copy.deepcopy(tree)
            mutate(changed)
            altered = work / 'altered.gftp'
            altered.write_text(fixture['expression'](changed), encoding='utf-8')
            try:
                verify(altered, [raw])
            except (ValueError, AssertionError):
                pass
            else:
                raise AssertionError('独立回读未发现DEFAULT字体被篡改')

        rejected = 0
        for key, value in [('Weight', '-.1'), ('Weight', 'nan'), ('Weight', 'inf'),
                           ('Weight', '1e309'), ('Weight', '1e-200'), ('FontFamily', 'Unknown'),
                           ('CharSpace', '.25'), ('LineSpace', '1')]:
            invalid = source()
            invalid.find('FontDefinition/' + key).text = value
            raw.write_text(ET.tostring(invalid, encoding='unicode'), encoding='utf-8')
            original = raw.read_bytes()
            for protect in (False, True):
                destination = work / ('protected.gftp' if protect else 'missing.gftp')
                if protect:
                    destination.write_text('KEEP', encoding='utf-8')
                result = subprocess.run([cli, 'convert', '--input', str(raw), '--output', str(destination)],
                                        capture_output=True, text=True, timeout=60)
                status = json.loads(result.stdout)
                assert result.returncode == 1 and not status['ok'] and status['schemaVersion'] == '2.0', status
                assert destination.read_text() == 'KEEP' if protect else not destination.exists()
                assert raw.read_bytes() == original
            try:
                verify(output, [raw])
            except (ValueError, AssertionError):
                pass
            else:
                raise AssertionError('独立回读接受不支持的字体源')
            rejected += 1
        print(json.dumps({'passed': 1, 'rejected': rejected, 'mutations': len(mutations)}, ensure_ascii=False))


if __name__ == '__main__':
    main()
