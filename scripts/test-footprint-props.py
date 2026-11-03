"""私有封装高度兼容：原字符串、碰撞、跨封装归属和失败写盘保护。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, read_tree, verify, xml_root
from verify_footprint_props import source_height_property


KEY = 'PACKAGE_HEIGHT_MAX'


def field(node, name, value):
    ET.SubElement(node, name).text = str(value)


def footprint(root, identity, value):
    fp = ET.SubElement(root, 'Footprint')
    field(fp, 'ID', identity); field(fp, 'Name', identity)
    if value is not None:
        field(ET.SubElement(fp, 'props'), KEY, value)
    return fp


def fixture(value=' 55.1181mil ', business=()):
    root = ET.Element('root', xmlns=NS)
    fp = footprint(root, 'first', value)
    for index, existing in enumerate(business):
        label = ET.SubElement(root, 'Text2D')
        for name, text in (('ID', f't{index}'), ('Text', f'height label {index}'), ('FontSize', 1)):
            field(label, name, text)
        origin = ET.SubElement(label, 'OriginPoint'); field(origin, 'X', index + 1); field(origin, 'Y', 2)
        attribute = ET.SubElement(root, 'FootprintAttribute')
        for name, text in (('ID', f'a{index}'), ('Key', KEY), ('Value', existing), ('Text', f't{index}'),
                            ('Layer', 'TopSilkscreenLayer'), ('KeyVisible', 'false'), ('ValueVisible', 'true')):
            field(attribute, name, text)
        field(fp, 'Shapes', f'a{index}')
    return root


def expression(value):
    return '(' + ' '.join(map(expression, value)) + ')' if isinstance(value, list) else json.dumps(str(value))


def main():
    cli = str(Path(sys.argv[1]).resolve())
    passed = rejected = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-footprint-props-') as temporary:
        work = Path(temporary)

        def write_source(name, root):
            path = work / (name + '.dfoo')
            path.write_text(root if isinstance(root, str) else ET.tostring(root, encoding='unicode'), encoding='utf-8')
            return path

        def invoke(source, output):
            original = source.read_bytes()
            process = subprocess.run([cli, 'convert', '--input', str(source), '--output', str(output)],
                                     capture_output=True, encoding='utf-8', timeout=60)
            status = json.loads(process.stdout)
            assert source.read_bytes() == original and status['schemaVersion'] == '2.0'
            assert status['exitCode'] == process.returncode
            return process, status

        def run(name, root, warnings=1):
            nonlocal passed
            source = write_source(name, root)
            output = work / name; output.mkdir()
            process, status = invoke(source, output)
            assert process.returncode == 0 and status['ok'], (name, status)
            assert sum(d['code'] == 'FOOTPRINT_PROPERTY_COMPATIBILITY' and d['severity'] == 'warning'
                       for d in status['diagnostics']) == warnings, status
            paths = [Path(path) for path in status['outputFiles']]
            for path in paths:
                assert verify(path, [source])['ok']
            passed += 1
            return source, paths

        def blocked(name, root, code=None):
            nonlocal rejected
            source = write_source(name, root)
            for protect in (False, True):
                output = work / (name + ('-protected' if protect else '-new') + '.gftp')
                if protect:
                    output.write_bytes(b'KEEP ORIGINAL\n')
                process, status = invoke(source, output)
                assert process.returncode == 1 and not status['ok'] and not status['outputFiles'], (name, status)
                if code:
                    assert any(d['code'] == code and d['severity'] == 'blocking' for d in status['diagnostics']), status
                assert output.read_bytes() == b'KEEP ORIGINAL\n' if protect else not output.exists()
            rejected += 1

        def tamper(source, output, change):
            nonlocal mutations
            tree = read_tree(output); change(tree)
            directory = work / ('mutation-' + str(mutations)); directory.mkdir()
            altered = directory / output.name
            altered.write_text(expression(tree), encoding='utf-8')
            try:
                verify(altered, [source])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('独立回读未检出高度属性篡改')

        for name, value in (('mil', ' 55.1181mil '), ('mm', '0.65mm'), ('empty', ''), ('escaped', 'x&y<z"')):
            source, paths = run(name, fixture(value))
            target = read_tree(paths[0])
            assert [p for p in children(target, 'property') if p[1] == KEY] == [['property', KEY, value]]
            assert not [t for t in children(target, 'fp_text') if t[1] == 'user']
            assert source_height_property(xml_root(source).find('Footprint')) == value
        prefixed = ET.tostring(fixture(), encoding='unicode').replace('<props>', '<d:props xmlns:d="' + NS + '">')
        run('prefixed', prefixed.replace('</props>', '</d:props>'))
        run('without-props', fixture(None), warnings=0)
        run('business-only', fixture(None, ['1mil']), warnings=0)
        source, paths = run('same-value', fixture('1mil', ['1mil', '1mil']))
        target = read_tree(paths[0])
        assert len([p for p in children(target, 'property') if p[1] == KEY]) == 1
        assert len([t for t in children(target, 'fp_text') if t[1] == 'user' and 'hide' not in t]) == 2
        height = lambda tree: next(p for p in children(tree, 'property') if p[1] == KEY)
        tamper(source, paths[0], lambda tree: tree.remove(height(tree)))
        tamper(source, paths[0], lambda tree: height(tree).__setitem__(2, '1mm'))
        tamper(source, paths[0], lambda tree: tree.append(copy.deepcopy(height(tree))))
        tamper(source, paths[0], lambda tree: tree.remove(next(t for t in children(tree, 'fp_text') if t[1] == 'user')))
        blocked('conflict', fixture('1mil', ['2mil']), 'CONFLICTING_FOOTPRINT_PROPERTY')

        root = fixture('1mil'); footprint(root, 'second', '2mil'); footprint(root, 'third', None)
        source, paths = run('owners', root, warnings=2)
        assert len(paths) == 3
        tamper(source, paths[0], lambda tree: height(tree).__setitem__(2, '2mil'))
        tamper(source, paths[1], lambda tree: height(tree).__setitem__(2, '1mil'))
        tamper(source, paths[2], lambda tree: tree.append(['property', KEY, '1mil']))

        valid = '<props><PACKAGE_HEIGHT_MAX>1mil</PACKAGE_HEIGHT_MAX></props>'
        invalid = [valid + valid, '<props/>', valid.replace('</props>', '<PACKAGE_HEIGHT_MAX>1mil</PACKAGE_HEIGHT_MAX></props>'),
                   '<props><OTHER>1mil</OTHER></props>', valid.replace('1mil', '<X>1</X>'),
                   valid.replace('<props>', '<props extra="1">'),
                   valid.replace('<PACKAGE_HEIGHT_MAX>', '<PACKAGE_HEIGHT_MAX extra="1">'),
                   valid.replace('<props>', '<props xmlns="urn:other">'),
                   valid.replace('<PACKAGE_HEIGHT_MAX>', '<PACKAGE_HEIGHT_MAX xmlns="urn:other">'),
                   valid.replace('<props>', '<props>extra'), valid.replace('</props>', 'extra</props>')]
        base = ET.tostring(fixture('1mil'), encoding='unicode')
        for index, subtree in enumerate(invalid):
            text = base.replace(valid, subtree)
            assert text != base
            blocked('invalid-' + str(index), text)
            probe = write_source('readback-invalid-' + str(index), text)
            try:
                source_height_property(xml_root(probe).find('Footprint'))
            except ValueError:
                pass
            else:
                raise AssertionError('独立源校验未拒绝非法props')
        misplaced = base.replace(valid, '').replace('</root>', valid + '</root>')
        blocked('wrong-owner', misplaced)
    print(json.dumps({'passed': passed, 'rejected': rejected, 'mutations': mutations}, ensure_ascii=False))


if __name__ == '__main__':
    main()
