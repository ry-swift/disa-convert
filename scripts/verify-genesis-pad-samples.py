"""从指定Genesis实物样本取证孔型/铜面语法，再用独立XML夹具核对输出；不导入目标软件。"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from xml.sax.saxutils import escape

from verify_disa_semantics import NS, read_tree, verify, children, one
from fidelity_chamfer_cases import corner_fields


def shape(identifier, kind, size):
    width, height = (v / 1000000 for v in size)
    if kind == 'circle':
        return f'<Circle2D><ID>{identifier}</ID><Radius>{width / 2}</Radius></Circle2D>'
    fields = corner_fields(str(min(width, height) / 2), str(min(width, height) / 2), ('Elliptic',) * 4) if kind == 'oval' else ''
    assert kind in ('oval', 'rectangle')
    return (f'<Rectangle><ID>{identifier}</ID><Position><X>{-width / 2}</X><Y>{height / 2}</Y></Position>'
            f'<Width>{width}</Width><Height>{height}</Height>{fields}</Rectangle>')


def native_shape(node):
    return node[0], tuple(float(one(node, key)[1]) for key in ('width', 'height'))


def check(cli, reference, stack, directory):
    drill = one(stack, 'drill')
    code = int(one(drill, 'type')[1])
    dimensions = tuple(map(float, one(drill, 'size')[1:]))
    geometry = shape('hole', {0: 'circle', 1: 'oval', 3: 'rectangle'}[code], dimensions)
    layers, expected = '', {}
    mapping = {'BEGIN LAYER': 'TopLayer', 'DEFAULT INTERNAL': 'InnerLayer', 'END LAYER': 'BottomLayer'}
    for layer in children(stack, 'design_layer'):
        name = one(layer, 'name')[1]
        if name not in mapping:
            continue
        kind, size = native_shape(one(layer, 'regularpad')[1])
        identifier = 'c' + str(len(expected))
        geometry += shape(identifier, kind, size) + f'<PadShape><ID>{identifier}s</ID><Shape>{identifier}</Shape></PadShape>'
        layers += f'<LayerPadShape><Layer>{mapping[name]}</Layer><RegularPad>{identifier}s</RegularPad></LayerPadShape>'
        expected[name] = kind, size
    plated = one(drill, 'plating')[1] == '0'
    name = escape(one(stack, 'name')[1])
    raw = (f'<root xmlns="{NS}">{geometry}<PadStack><ID>stack</ID><Name>{name}</Name><PadStackType>ThroughPad</PadStackType>'
           f'{layers}<Drill><HoleShape>hole</HoleShape><DrillArray><X>0</X><Y>0</Y></DrillArray>'
           f'<Plated>{str(plated).lower()}</Plated></Drill></PadStack>'
           '<Pad><ID>pad</ID><PadStack>stack</PadStack><PadNumber>1</PadNumber><Location><X>2</X><Y>3</Y></Location><Rotation>0.35</Rotation></Pad>'
           '<Footprint><ID>fp</ID><Name>native-evidence</Name><Pad>pad</Pad></Footprint></root>')
    directory.mkdir(parents=True, exist_ok=False)
    source, output = directory / 'evidence.dfoo', directory / 'evidence.gftp'
    source.write_text(raw, encoding='utf-8')
    result = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                            capture_output=True, text=True, encoding='utf-8', timeout=60)
    status = json.loads(result.stdout)
    assert result.returncode == 0 and status['ok'], status
    assert verify(output, [source])['ok']
    actual = children(read_tree(output), 'gpadstack')[0]
    native_drill = one(actual, 'drill')
    for key in ('type', 'plating', 'size'):
        assert one(native_drill, key)[1:] == one(drill, key)[1:], (key, reference)
    assert one(actual, 'type')[1] == one(stack, 'type')[1]
    for layer in children(actual, 'design_layer'):
        assert native_shape(one(layer, 'regularpad')[1]) == expected[one(layer, 'name')[1]]
    return {'reference': str(reference), 'referenceSha256': hashlib.sha256(reference.read_bytes()).hexdigest(),
            'embedded': reference.suffix != '.gpad', 'stack': one(stack, 'name')[1], 'holeType': code,
            'holeSize': dimensions, 'symbolSize': [one(drill, k)[1] for k in ('width', 'height')],
            'layersChecked': list(expected), 'generated': str(output), 'independentReadback': True}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--samples', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    rows = []
    for path in sorted(args.samples.rglob('*')):
        if not path.is_file():
            continue
        tree = read_tree(path)
        stacks = [tree] if tree[0] == 'gpadstack' else children(tree, 'gpadstack')
        for stack in stacks:
            rows.append(check(args.cli.resolve(), path, stack, args.output / str(len(rows))))
    assert {r['holeType'] for r in rows} == {0, 1, 3}
    rectangular = [r for r in rows if r['embedded'] and 'WBC0104' in r['reference']]
    assert len(rectangular) == 2 and all(r['holeType'] == 3 and r['holeSize'] == (400000, 600000) for r in rectangular)
    (args.output / 'report.json').write_text(json.dumps({'cases': rows, 'editorVerified': False,
        'scope': '内嵌及独立栈分别取证；对照三类孔型、实际孔尺寸、金属化与顶/内/底铜面，未推断额外自定义层'},
        ensure_ascii=False, indent=2), encoding='utf-8')
    print(f'{len(rows)}组原生焊盘栈取证、生成及独立回读通过')


if __name__ == '__main__':
    main()
