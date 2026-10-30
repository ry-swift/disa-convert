"""元件轮廓有界闭合的独立资格、轨迹与篡改回归；文件只写临时目录。"""
import copy
import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_arc_graphics import _verify_trace, verify_footprint_graphics, _verify_symbol_graphic
from verify_curve_topology import (footprint_source_closed, source_closed, CLOSED_FOOTPRINT_LAYERS,
                                   normalize_reference, validate_source_curves, validate_target_ring, grid_point)
from verify_disa_semantics import children, read_tree, verify, xml_root
from verify_region_geometry import source_outline


def rejected(action, label):
    try:
        action()
    except ValueError:
        return
    raise AssertionError('独立轮廓回读未拒绝: ' + label)


def document(delta=1e-15, layer='ComponentOutlineLayer', reverse=False, shared=False):
    end = 0 if reverse else math.tau
    refs = ('arc', 'line') if reverse else ('line', 'arc')
    shapes = '<Shapes>sh</Shapes>'
    extra = ''
    if shared:
        shapes += '<Shapes>doc</Shapes>'
        extra = ('<FootprintLine><ID>doc</ID><Layer>DocumentLayer</Layer><LineWidth>0.1</LineWidth>'
                 '<Shape>g</Shape></FootprintLine>')
    return ('<root xmlns="http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage">'
            '<LineSegment2D><ID>line</ID><StartPoint><X>1</X><Y>0</Y></StartPoint>'
            '<EndPoint><X>-1</X><Y>0</Y></EndPoint></LineSegment2D>'
            f'<Arc2D><ID>arc</ID><CenterPoint><X>{delta}</X><Y>0</Y></CenterPoint><Radius>1</Radius>'
            f'<StartAngle>{math.pi}</StartAngle><EndAngle>{end}</EndAngle></Arc2D>'
            f'<Polycurve2D><ID>g</ID><Curve>{refs[0]}</Curve><Curve>{refs[1]}</Curve></Polycurve2D>'
            f'<FootprintLine><ID>sh</ID><Layer>{layer}</Layer><LineWidth>0.1</LineWidth>'
            '<Shape>g</Shape></FootprintLine>' + extra + '<Footprint><ID>fp</ID><Name>outline-closure</Name>'
            '<Purpose>Component</Purpose>' + shapes + '</Footprint></root>')


def parsed(text):
    root = ET.fromstring(text)
    for node in root.iter():
        node.tag = node.tag.split('}')[-1]
    objects = {node.findtext('ID'): node for node in root if node.find('ID') is not None}
    return root, objects


def variant_document(kind):
    root, objects = parsed(document())
    objects['line'].find('StartPoint/X').text = '5e-7'
    objects['line'].find('EndPoint/X').text = '-1.9999995'
    objects['arc'].find('CenterPoint/X').text = '-0.9999995'
    objects['arc'].find('EndAngle').text = str(math.tau - 1e-14)
    if kind == 'custom-open':
        objects['sh'].find('Layer').text = ' ComponentOutlineLayer '
        objects['g'].remove(objects['g'].findall('Curve')[-1])
    elif kind != 'half-grid':
        tail = ET.fromstring('<LineSegment2D><ID>tail</ID><StartPoint><X>5e-7</X><Y>0</Y>'
                            '</StartPoint><EndPoint><X>5e-7</X><Y>0</Y></EndPoint></LineSegment2D>')
        root.append(tail)
        ET.SubElement(objects['g'], 'Curve').text = 'tail'
    if kind == 'nested-tail':
        inner = copy.deepcopy(objects['g'])
        inner.find('ID').text = 'inner'
        for curve in list(objects['g'].findall('Curve')):
            objects['g'].remove(curve)
        ET.SubElement(objects['g'], 'Curve').text = 'inner'
        root.append(inner)
    root.set('xmlns', 'http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage')
    return ET.tostring(root, encoding='unicode')


def scale_document():
    root, objects = parsed(document())
    big = copy.deepcopy(objects['arc'])
    big.find('ID').text = 'big'
    big.find('CenterPoint/X').text = '-99'
    big.find('Radius').text = '100'
    big.find('StartAngle').text = '1e-14'
    big.find('EndAngle').text = str(math.pi)
    objects['line'].find('StartPoint/X').text = '-199'
    objects['line'].find('StartPoint/Y').text = str(100 * math.sin(math.pi))
    objects['arc'].find('CenterPoint/X').text = '0'
    objects['arc'].find('EndAngle').text = str(math.tau - 1e-14)
    objects['g'].insert(1, ET.fromstring('<Curve>big</Curve>'))
    root.append(big)
    root.set('xmlns', 'http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage')
    return ET.tostring(root, encoding='unicode')


def self_tests():
    for reverse in (False, True):
        _, objects = parsed(document(reverse=reverse))
        expected = source_outline('g', objects, reference_error=0.000005, explicit_closed=False)
        assert not source_closed('g', objects), '正例须缺少严格源闭环身份'
        assert expected[0] != expected[-1], '正例须保留未规范化的计算接缝'
        for layer in CLOSED_FOOTPRINT_LAYERS:
            objects['sh'].find('Layer').text = layer
            assert footprint_source_closed(objects['sh'], objects, expected)
        actual = [(round(x, 6), round(y, 6)) for x, y in expected]
        actual[0 if reverse else -1] = actual[-1 if reverse else 0]
        _verify_trace(actual, expected, closed=True)
        opened = actual[:-1] + [(actual[-1][0], actual[-1][1] + 1e-6)]
        rejected(lambda: _verify_trace(opened, expected, closed=True), '规范化目标被打开')
        for layer in ('TopSilkscreenLayer', 'BottomSilkscreenLayer'):
            silk = copy.deepcopy(objects['sh'])
            silk.find('Layer').text = layer
            assert footprint_source_closed(silk, objects, expected), '有宽丝印的机器误差级重叠接缝'
        for layer in ('DocumentLayer', 'TopLayer'):
            other = copy.deepcopy(objects['sh'])
            other.find('Layer').text = layer
            assert not footprint_source_closed(other, objects, expected), '其它实例不能借轮廓层闭合'
            rejected(lambda: _verify_trace(actual, expected, closed=False), '普通开放图形被伪造闭合')
        collided = expected[:-1] + expected[:1]
        if reverse:
            rejected(lambda: footprint_source_closed(objects['sh'], objects, collided), '碰撞不能移动显式Line端点')
        else:
            assert footprint_source_closed(objects['sh'], objects, collided), '闭合实例的零计算残差不应误拒绝'
        objects['sh'].find('Layer').text = 'DocumentLayer'
        rejected(lambda: footprint_source_closed(objects['sh'], objects, collided), '开放实例的计算端点碰撞')
        objects['sh'].find('Layer').text = 'ComponentOutlineLayer'
        collapsed = [(1, 0), (0, 1), (1, 0), (1, 1e-15)]
        if reverse:
            collapsed = list(reversed(collapsed))
        rejected(lambda: footprint_source_closed(objects['sh'], objects, collapsed), '非零邻边被压塌')

    _, far = parsed(document(delta=1e-10))
    rejected(lambda: source_outline('g', far, reference_error=0.000005), '内部接点超出机器误差界')
    _, exact = parsed(document(delta=0))
    assert source_closed('g', exact)
    assert footprint_source_closed(exact['sh'], exact, source_outline('g', exact))
    _, straight = parsed(document())
    straight['g'] = ET.fromstring('<Polycurve2D><ID>g</ID><Curve>line</Curve></Polycurve2D>')
    rejected(lambda: footprint_source_closed(straight['sh'], straight, [(1, 0), (0, 1), (1, 1e-15)]),
             '精确直线端点不可被吸附')
    primitive_tests()
    joint_tests()


def primitive_tests():
    from verify_curve_source import _arc
    for grid, value in ((1, 5e-7), (-1, -5e-7), (0, math.nextafter(5e-7, 0))):
        assert grid_point((value, 0))[0] == grid, '六位网格须与生产舍入及半网格边界一致'
    near = document().replace(str(math.tau), str(math.tau - 1e-14))
    _, objects = parsed(near)
    objects['g'].insert(3, ET.fromstring('<Curve>tail</Curve>'))
    objects['tail'] = ET.fromstring('<LineSegment2D><ID>tail</ID><StartPoint><X>1</X><Y>0</Y></StartPoint>'
                                  '<EndPoint><X>1</X><Y>0</Y></EndPoint></LineSegment2D>')
    # 不仅根Arc：嵌套包装及尾零长锚点都不能掩盖近整周源角。
    objects['arc'].find('StartAngle').text = '0'
    rejected(lambda: source_outline('g', objects), '近整周加零长锚点')
    rejected(lambda: validate_source_curves('g', objects), '近整周源逐弧校验')
    rejected(lambda: _arc((1e6, 1e6), 1, 1, 0, 0, 1e-20), '非整周计算碰撞')
    for points in ([(0, 0), (1, 0), (2, 0), (0, 0)],
                   [(0, 0), (1, 1), (0, 1), (1, 0), (0, 0)],
                   [(0, 0), (1e-7, 0), (0, 1), (0, 0)]):
        rejected(lambda: validate_target_ring(points), '自然图形退化、自交或量化坍缩')
    # 普通笔画允许自交，不能把自然图形的简单环约束强加给它。
    crossed = [(0, 0), (1, 1), (0, 1), (1, 0), (0, 0)]
    _verify_trace(crossed, crossed, closed=True)
    _, objects = parsed(document())
    objects['g'] = ET.fromstring('<Ellipse2D><ID>g</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>'
                                '<RadiusX>1</RadiusX><RadiusY>1e-7</RadiusY></Ellipse2D>')
    collapsed = ['polyline', ['pts', *[['xy', x, y] for x, y in ((1, 0), (0, 0), (-1, 0), (1, 0))]]]
    rejected(lambda: _verify_symbol_graphic(collapsed, 'g', objects), '自然椭圆退化为线')
    objects['g'] = ET.fromstring('<Arc2D><ID>g</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>'
                                '<Radius>1</Radius><StartAngle>0</StartAngle><EndAngle>4e-6</EndAngle></Arc2D>')
    flat_arc = ['arc', ['start', 1, 0], ['mid', 1, 2e-6], ['end', 1, 4e-6]]
    rejected(lambda: _verify_symbol_graphic(flat_arc, 'g', objects), '原生圆弧三点量化后共线')


def joint_tests():
    from verify_curve_source import curve_endpoint_source
    _, objects = parsed(document(delta=0))
    objects['line'].find('EndPoint/Y').text = '1e-10'
    rejected(lambda: source_outline('g', objects), '精确源接点不能借固定1e-9容差相连')
    objects['arc'] = ET.fromstring('<LineSegment2D><ID>arc</ID><StartPoint><X>-1</X><Y>0</Y>'
                                 '</StartPoint><EndPoint><X>1</X><Y>0</Y></EndPoint></LineSegment2D>')
    rejected(lambda: source_outline('g', objects), '两个精确Line微隙')
    objects['line'].find('EndPoint/Y').text = '0'
    objects['line'].find('EndPoint/X').text = '1.0000001'
    rejected(lambda: validate_source_curves('g', objects), '真实短边不能由轨迹容差吞掉')
    _, objects = parsed(document())
    objects['line'].find('StartPoint/X').text = '5e-7'
    objects['line'].find('EndPoint/X').text = '-1.9999995'
    objects['arc'].find('CenterPoint/X').text = '-0.9999995'
    objects['arc'].find('EndAngle').text = str(math.tau - 1e-14)
    values = source_outline('g', objects)
    values, closed = normalize_reference(values, 'g', objects, require_closed=True)
    assert closed and values[0] == values[-1] == (5e-7, 0), '精确源锚点须优先于半网格两侧计算残差'
    objects['arc'].find('EndAngle').text = str(math.tau)
    raw = source_outline('g', objects)
    assert normalize_reference(raw, 'g', objects, require_closed=True)[0][0] == (5e-7, 0), '闭合实例保留显式Line锚'
    assert normalize_reference(raw, 'g', objects, auto_close=True)[0][-1] == (5e-7, 0), '面计算接缝不得形成伪微边'
    objects['g'] = ET.fromstring('<Polycurve2D><ID>g</ID><Curve>arc</Curve><Curve>tail</Curve></Polycurve2D>')
    objects['arc'].find('StartAngle').text = '1e-14'
    objects['arc'].find('EndAngle').text = str(math.pi)
    objects['tail'] = ET.fromstring('<LineSegment2D><ID>tail</ID><StartPoint><X>-1.9999995</X><Y>0</Y>'
                                  '</StartPoint><EndPoint><X>-1.9999995</X><Y>0</Y></EndPoint></LineSegment2D>')
    raw = source_outline('g', objects)
    assert raw[-1] == (-1.9999995, 0) and curve_endpoint_source('g', objects, False, [8000000])[0] is None
    opened = source_outline('g', objects, explicit_closed=True)
    assert opened == raw, 'Polygon宏观开口仍由面语义自动补边'
    for kind in ('half-grid', 'tail', 'nested-tail'):
        _, objects = parsed(variant_document(kind))
        raw = source_outline('g', objects)
        values, closed = normalize_reference(raw, 'g', objects, require_closed=True)
        assert closed and values[0] == values[-1] == (5e-7, 0), kind
        if kind != 'half-grid':
            assert curve_endpoint_source('g', objects, False, [8000000])[0] is None, kind
    _, objects = parsed(scale_document())
    rejected(lambda: normalize_reference(source_outline('g', objects), 'g', objects, require_closed=True),
             '不得借首端大尺度放宽末端误差界')
    _, objects = parsed(document())
    objects['arc'].find('StartAngle').text = '0'
    objects['arc'].find('EndAngle').text = str(math.pi / 2)
    previous = copy.deepcopy(objects['arc'])
    previous.find('ID').text = 'previous'
    previous.find('CenterPoint/X').text = '0'
    previous.find('StartAngle').text = str(-math.pi / 2)
    previous.find('EndAngle').text = '0'
    objects['previous'] = previous
    objects['arc'].find('CenterPoint/X').text = str(2 ** -48)
    objects['g'] = ET.fromstring('<Polycurve2D><ID>g</ID><Curve>previous</Curve><Curve>arc</Curve></Polycurve2D>')
    rejected(lambda: source_outline('g', objects), '内部Arc可证锚冲突不得借机器界吞点')
    assert source_outline('g', objects, closed_context=True), '闭合面可兼容误差界内派生锚'
    objects['arc'].find('CenterPoint/X').text = '1e-10'
    rejected(lambda: source_outline('g', objects, closed_context=True), '闭合实例仍拒绝超界接点')


def cli_tests(cli):
    with tempfile.TemporaryDirectory(prefix='disa-outline-readback-') as temporary:
        work = Path(temporary)
        for name, text, success, normalized in (
                ('outline', document(), True, True),
                ('body', document(layer='ComponentBodyLayer'), True, True),
                ('cavity', document(layer='ComponentCavityLayer'), True, True),
                ('soldering', document(layer='PinSolderingLayer'), True, True),
                ('reverse', document(reverse=True), True, True),
                ('exact', document(delta=0), True, False),
                ('document', document(layer='DocumentLayer'), False, False),
                ('outside', document(delta=1e-10), False, False),
                ('half-grid', variant_document('half-grid'), True, True),
                ('custom-open', variant_document('custom-open'), True, False),
                ('tail', variant_document('tail'), True, False),
                ('nested-tail', variant_document('nested-tail'), False, False),
                ('scale', scale_document(), False, False),
                ('shared', document(shared=True), False, False)):
            source, output = work / (name + '.dfoo'), work / (name + '.gftp')
            source.write_text(text, encoding='utf-8')
            result = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                    capture_output=True, text=True, encoding='utf-8', check=False)
            status = json.loads(result.stdout)
            assert status['ok'] is success and result.returncode == (0 if success else 1), name
            if not success:
                assert not output.exists() and not status['artifacts'], '拒绝不得发布伪成功产物'
                code = ('INVALID_DISA_REFERENCE_TYPE' if name == 'nested-tail' else
                        'TARGET_PRECISION_LIMIT')
                assert any(d['code'] == code for d in status['diagnostics']), name
                continue
            assert any(d['code'] == 'FOOTPRINT_CLOSURE_NORMALIZED' for d in status['diagnostics']) is normalized
            verify(output, [source])
            if name != 'outline':
                continue
            tree = read_tree(output)
            root = xml_root(source)
            objects = {node.findtext('ID'): node for node in root if node.find('ID') is not None}
            footprint = root.find('Footprint')
            lines = children(tree, 'fp_line')
            assert children(lines[0], 'start')[0][1:] == children(lines[-1], 'end')[0][1:]

            opened = copy.deepcopy(tree)
            last = children(children(opened, 'fp_line')[-1], 'end')[0]
            last[2] = str(float(last[2]) + 1e-6)
            rejected(lambda: verify_footprint_graphics(opened, footprint, objects), '打开目标接缝')
            moved_source = copy.deepcopy(objects)
            moved_source['arc'].find('CenterPoint/X').text = '1e-10'
            rejected(lambda: verify_footprint_graphics(tree, footprint, moved_source), '扩大源间隙后伪造目标闭合')
            other_layer = copy.deepcopy(objects)
            other_layer['sh'].find('Layer').text = 'DocumentLayer'
            document_target = copy.deepcopy(tree)
            for line in children(document_target, 'fp_line'):
                children(line, 'layer')[0][1] = 'DocumentLayer'
            rejected(lambda: verify_footprint_graphics(document_target, footprint, other_layer),
                     '同时伪改源与目标图层绕过开放曲线保护')


if __name__ == '__main__':
    self_tests()
    if len(sys.argv) > 1:
        cli_tests(Path(sys.argv[1]).resolve())
    print('outline closure readback checks passed')
