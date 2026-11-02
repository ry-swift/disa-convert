"""独立回读单圆包装及黑色属性，拒绝颜色丢失、串绑和额外可视颜色。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, children, one, read_tree, verify


def expression(node):
    return ('(' + ' '.join(expression(n) for n in node) + ')' if isinstance(node, list)
            else json.dumps(str(node), ensure_ascii=False))


def source(color, shared):
    objects, shapes = '', ''
    for suffix, layer in (('1', 'TopSilkscreenLayer'), ('2', 'TopAssemblyLayer')):
        objects += (f'<Circle2D><ID>c{suffix}</ID><CenterPoint><X>-3.81</X><Y>10.172</Y>'
                    '</CenterPoint><Radius>0.2</Radius></Circle2D>')
        if not shared or suffix == '1':
            objects += f'<Polycurve2D><ID>p{suffix}</ID><Curve>c{suffix}</Curve></Polycurve2D>'
        reference = '1' if shared else suffix
        objects += (f'<FootprintLine><ID>l{suffix}</ID><Shape>p{reference}</Shape>'
                    f'<Layer>{layer}</Layer><LineWidth>0.4</LineWidth></FootprintLine>'
                    f'<Text2D><ID>t{suffix}</ID><Text>TEXT{suffix}</Text>'
                    f'<OriginPoint><X>{suffix}</X><Y>2</Y></OriginPoint><FontSize>1</FontSize></Text2D>'
                    f'<FootprintAttribute><ID>a{suffix}</ID><Key>Note{suffix}</Key><Value>TEXT{suffix}</Value>'
                    f'<Text>t{suffix}</Text><Layer>{layer}</Layer><KeyVisible>false</KeyVisible>'
                    f'<ValueVisible>true</ValueVisible><FillColor>{color}</FillColor></FootprintAttribute>')
        shapes += f'<Shapes>l{suffix}</Shapes><Shapes>a{suffix}</Shapes>'
    return (f'<root xmlns="{NS}">{objects}<Footprint><ID>f</ID><Name>legacy-circle-color</Name>'
            f'{shapes}</Footprint></root>')


def property_node(tree, suffix):
    return next(p for p in children(tree, 'property') if p[1] == 'DISA.Semantics/FootprintAttribute/' + suffix)


def target_node(tree, identity):
    for path in property_node(tree, identity + '/Target')[2].split():
        assert path.startswith('$/'), path
        target = tree
        for index in path.split('/')[1:]:
            target = target[int(index)]
        if target[0] == 'fp_text':
            return target
    raise AssertionError('属性缺少可视文字绑定: ' + identity)


def mutations(original):
    changed = copy.deepcopy(original)
    property_node(changed, 'a1/FillColor')[2] = 'FF0000FF'
    yield '修改颜色元数据', changed
    changed = copy.deepcopy(original)
    changed.remove(property_node(changed, 'a1/FillColor'))
    yield '删除颜色元数据', changed
    changed = copy.deepcopy(original)
    changed.append(copy.deepcopy(property_node(changed, 'a1/FillColor')))
    yield '重复颜色元数据', changed
    changed = copy.deepcopy(original)
    property_node(changed, 'a1/FillColor')[1] = 'DISA.Semantics/FootprintAttribute/missing/FillColor'
    yield '串绑颜色所属对象', changed
    changed = copy.deepcopy(original)
    property_node(changed, 'a1/Target')[2] = property_node(changed, 'a2/Target')[2]
    yield '串绑目标文字', changed
    changed = copy.deepcopy(original)
    text = target_node(changed, 'a1')
    one(one(text, 'effects'), 'font').append(['color', '0', '0', '0', '1'])
    yield '擅自添加原生字体颜色', changed
    changed = copy.deepcopy(original)
    target_node(changed, 'a1')[2] = 'CHANGED'
    yield '修改属性可视文字', changed
    changed = copy.deepcopy(original)
    one(children(changed, 'fp_line')[0], 'width')[1] = '0.5'
    yield '改变圆线宽', changed
    changed = copy.deepcopy(original)
    endpoint = one(children(changed, 'fp_line')[0], 'start')
    endpoint[1] = str(float(endpoint[1]) + 0.05)
    yield '改变圆轮廓', changed


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = rejected = 0
    with tempfile.TemporaryDirectory(prefix='disa-legacy-circle-color-') as folder:
        source_path, output = Path(folder) / 'source.dfoo', Path(folder) / 'target.gftp'
        for color in ('000000FF', '000000ff', '000000fF'):
            for shared in (False, True):
                source_path.write_text(source(color, shared), encoding='utf-8')
                output.unlink(missing_ok=True)
                result = subprocess.run([str(cli), 'convert', '--input', str(source_path), '--output', str(output)],
                                        capture_output=True, encoding='utf-8')
                status = json.loads(result.stdout)
                assert result.returncode == 0 and status['ok'], status
                assert verify(output, [source_path])['ok'], (color, shared)
                warnings = [d['code'] for d in status['diagnostics'] if d['severity'] == 'warning']
                assert warnings.count('DISA_CIRCLE_CURVE_REFERENCE') == (1 if shared else 2), warnings
                assert warnings.count('FOOTPRINT_ATTRIBUTE_COLOR_PRESERVED') == 2, warnings
                original = read_tree(output)
                for identity in ('a1', 'a2'):
                    assert property_node(original, identity + '/FillColor')[2] == '000000FF'
                    assert not children(one(one(target_node(original, identity), 'effects'), 'font'), 'color')
                passed += 1
                for label, changed in mutations(original):
                    output.write_text(expression(changed), encoding='utf-8')
                    try:
                        outcome = verify(output, [source_path])
                    except ValueError:
                        rejected += 1
                    else:
                        assert not outcome['ok'], '独立回读未检出: ' + label
                        rejected += 1
    print(json.dumps({'passed': passed, 'tamperingDetected': rejected}))


if __name__ == '__main__':
    main()
