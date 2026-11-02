"""封装键名单独显示：源文字保真、隐藏业务值和独立篡改检出。"""
import copy
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def field(node, name, value):
    ET.SubElement(node, name).text = str(value)


def fixture(key='Designator', text='RefDes', key_visible='true', value_visible='false', duplicate=False):
    root = ET.Element('root', xmlns=NS)
    font = ET.SubElement(root, 'FontDefinition')
    for name, value in (('ID', 'font'), ('FontFamily', 'default'), ('Width', .6), ('Weight', .1),
                        ('Align', 'BottomLeft'), ('Italic', 'true')):
        field(font, name, value)
    fp = ET.SubElement(root, 'Footprint'); field(fp, 'ID', 'fp'); field(fp, 'Name', 'key-visible')
    for i in range(2 if duplicate else 1):
        label = ET.SubElement(root, 'Text2D')
        for name, value in (('ID', f't{i}'), ('Text', text + (str(i) if duplicate else '')),
                            ('FontDefinition', 'font'), ('FontSize', 1.2), ('Rotation', .4), ('Mirror', 'true')):
            field(label, name, value)
        origin = ET.SubElement(label, 'OriginPoint'); field(origin, 'X', 2 + i * 3); field(origin, 'Y', 3)
        attribute = ET.SubElement(root, 'FootprintAttribute')
        for name, value in (('ID', f'a{i}'), ('Key', key), ('Value', '?' + str(i)), ('Text', f't{i}'),
                            ('Layer', 'TopSilkscreenLayer'), ('ValueVisible', value_visible)):
            field(attribute, name, value)
        if key_visible is not None:
            field(attribute, 'KeyVisible', key_visible)
        field(fp, 'Shapes', f'a{i}')
    return root


def expression(value):
    return '(' + ' '.join(map(expression, value)) + ')' if isinstance(value, list) else json.dumps(str(value))


def main():
    cli = str(Path(sys.argv[1]).resolve())
    passed = rejected = mutations = 0
    with tempfile.TemporaryDirectory(prefix='disa-key-visible-test-') as temporary:
        work = Path(temporary)

        def run(name, root, code=None):
            nonlocal passed, rejected
            source, output = work / (name + '.dfoo'), work / (name + '.gftp')
            source.write_text(ET.tostring(root, encoding='unicode'), encoding='utf-8')
            original = source.read_bytes()
            result = subprocess.run([cli, 'convert', '--input', str(source), '--output', str(output)],
                                    capture_output=True, encoding='utf-8', timeout=60)
            status = json.loads(result.stdout)
            assert source.read_bytes() == original and status['schemaVersion'] == '2.0'
            if code:
                assert result.returncode != 0 and not status['ok'] and not output.exists(), status
                assert any(d['code'] == code and d['severity'] == 'blocking' for d in status['diagnostics']), status
                rejected += 1
                return source, output
            assert result.returncode == 0 and status['ok'], (name, status)
            for path in map(Path, status['outputFiles']):
                assert verify(path, [source])['ok'], name
            passed += 1
            return source, Path(status['outputFiles'][0])

        def tamper(source, output, change):
            nonlocal mutations
            tree = read_tree(output)
            change(tree)
            altered = work / 'altered.gftp'
            altered.write_text(expression(tree), encoding='utf-8')
            try:
                verify(altered, [source])
            except ValueError:
                mutations += 1
            else:
                raise AssertionError('独立回读未检出键名或隐藏值篡改')

        for key in ('Footprint', 'Custom', 'Designator', 'Name', 'value'):
            source, output = run('hidden-defaults-' + key,
                                 fixture(key=key, key_visible='false', value_visible='false'))
            texts = children(read_tree(output), 'fp_text')
            assert all('hide' in node for node in texts), texts
            for role in ('reference', 'value'):
                tamper(source, output, lambda t, role=role:
                       next(n for n in children(t, 'fp_text') if n[1] == role).remove('hide'))
        root = fixture(); root.find('Footprint').remove(root.find('Footprint/Shapes'))
        _, output = run('both-defaults-without-source', root)
        assert all('hide' in node for node in children(read_tree(output), 'fp_text'))
        for key in ('Designator', 'Name', 'value', 'Custom'):
            _, output = run('visible-source-' + key, fixture(key=key, key_visible='false', value_visible='true'))
            role = 'reference' if key == 'Designator' else 'value' if key in ('Name', 'value') else 'user'
            visible = next(n for n in children(read_tree(output), 'fp_text') if n[1] == role)
            assert visible[2] == 'RefDes' and 'hide' not in visible, visible

        for key in ('Designator', 'Name', 'value', 'Custom'):
            source, output = run(key, fixture(key=key))
            tree = read_tree(output)
            labels = [n for n in children(tree, 'fp_text') if n[1:3] == ['user', 'RefDes']]
            assert len(labels) == 1 and 'hide' not in labels[0], tree
            assert one(labels[0], 'at')[1:3] == ['2', '-3']
            if key != 'Custom':
                role = 'reference' if key == 'Designator' else 'value'
                native = next(n for n in children(tree, 'fp_text') if n[1] == role)
                assert native[2] == '?0' and 'hide' in native, native
                tamper(source, output, lambda t, role=role: next(n for n in children(t, 'fp_text') if n[1] == role).remove('hide'))
                tamper(source, output, lambda t, role=role: next(n for n in children(t, 'fp_text') if n[1] == role).__setitem__(2, 'RefDes'))
            label = lambda t: next(n for n in children(t, 'fp_text') if n[1:3] == ['user', 'RefDes'])
            tamper(source, output, lambda t: label(t).append('hide'))
            tamper(source, output, lambda t: label(t).__setitem__(2, '?0'))
            tamper(source, output, lambda t: one(label(t), 'at').__setitem__(1, '9'))
            tamper(source, output, lambda t: t.remove(label(t)))
            def omit_label_binding(tree):
                label_path = '$/' + str(next(i for i, n in enumerate(tree) if n is label(tree)))
                binding = next(n for n in children(tree, 'property') if n[1].endswith('/FootprintAttribute/a0/Target'))
                binding[2] = ' '.join(p for p in binding[2].split() if p != label_path)
            tamper(source, output, omit_label_binding)

        source, output = run('duplicates', fixture(duplicate=True))
        tree = read_tree(output)
        assert len([n for n in children(tree, 'fp_text') if n[1] == 'user' and 'hide' not in n]) == 2
        def swap_bindings(tree):
            bindings = [n for n in children(tree, 'property') if '/FootprintAttribute/' in n[1] and n[1].endswith('/Target')]
            assert len(bindings) == 2
            bindings[0][2], bindings[1][2] = bindings[1][2], bindings[0][2]
        tamper(source, output, swap_bindings)

        root = fixture(duplicate=True)
        root.findall('FootprintAttribute')[1].find('Text').text = 't0'
        run('shared-text', root)
        root = fixture(); field(root.find('Footprint'), 'Shapes', 'a0')
        run('repeated-shape', root)
        run('duplicate-name', fixture(key='Name', duplicate=True))
        root = fixture(); second = copy.deepcopy(root.find('Footprint'))
        second.find('ID').text = 'fp2'; second.find('Name').text = 'other'; root.append(second)
        run('shared-two-footprints', root)
        run('numeric-booleans', fixture(key_visible=' 1 ', value_visible=' 0 '))
        for key_visible in ('false', None):
            for value_visible in ('false', 'true'):
                run(f'old-{key_visible}-{value_visible}', fixture(key_visible=key_visible, value_visible=value_visible))
        run('both-visible', fixture(value_visible='true'), 'TARGET_SEMANTICS_UNCONFIRMED')
        root = fixture(); root.find('FootprintAttribute').remove(root.find('FootprintAttribute/ValueVisible'))
        run('unspecified-value-visibility', root, 'TARGET_SEMANTICS_UNCONFIRMED')
        run('empty-text', fixture(text=''), 'TARGET_SEMANTICS_UNCONFIRMED')
        run('invalid-key', fixture(key_visible='yes'), 'INVALID_DISA_BOOLEAN')
        run('invalid-value', fixture(value_visible='no'), 'INVALID_DISA_BOOLEAN')
        root = fixture(); root.find('Text2D/FontSize').text = '0'
        run('zero-size-visible-key', root, 'INVALID_DISA_GEOMETRY')
        root = fixture(); root.find('FontDefinition/Width').text = '0.0000000001'
        run('collapsed-visible-key', root, 'TARGET_PRECISION_LIMIT')
        root = fixture(); root.find('FootprintAttribute').remove(root.find('FootprintAttribute/Text'))
        run('missing-layout', root, 'TARGET_SEMANTICS_UNCONFIRMED')

        spec = importlib.util.spec_from_file_location('attribute_fixture', Path(__file__).with_name('test-attribute-glyphs.py'))
        module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
        root = ET.fromstring(module.source(fp=True, hidden=True))
        for node in root.iter(): node.tag = node.tag.rsplit('}', 1)[-1]
        root.set('xmlns', NS)
        field(root.find('FootprintAttribute'), 'KeyVisible', 'true')
        root.find('FootprintAttribute/Key').text = 'Designator'
        root.find('FootprintAttribute/Value').text = '?'
        source, output = run('embedded-key', root)
        tree = read_tree(output)
        assert any(n[0] in ('zone', 'fp_poly') for n in tree if isinstance(n, list)), tree
        tamper(source, output, lambda t: t.remove(next(n for n in t if isinstance(n, list) and n[0] in ('zone', 'fp_poly'))))
        tamper(source, output, lambda t: next(n for n in children(t, 'fp_text') if n[1] == 'reference').remove('hide'))
        tamper(source, output, lambda t: next(n for n in children(t, 'fp_text') if n[1] == 'user').remove('hide'))
        print(json.dumps(dict(passed=passed, rejected=rejected, tamperingDetected=mutations)))


if __name__ == '__main__':
    main()
