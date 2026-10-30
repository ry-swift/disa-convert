"""仅回读指定的 sot_23_5 真实文件；内存篡改不写入源语料。"""
import copy
import hashlib
import json
import math
import sys
from pathlib import Path

sys.dont_write_bytecode = True
from verify_arc_graphics import REFERENCE_ERROR, verify_footprint_graphics
from verify_curve_topology import footprint_reference, source_closed
from verify_disa_semantics import children, read_tree, verify, xml_root
from verify_region_geometry import source_outline


def rejected(action, label):
    try:
        action()
    except ValueError:
        return
    raise AssertionError('独立回读未拒绝：' + label)


def main(source, output):
    digest = hashlib.sha256(source.read_bytes()).hexdigest()
    result = verify(output, [source])
    tree, root = read_tree(output), xml_root(source)
    objects = {node.findtext('ID'): node for node in root if node.find('ID') is not None}
    footprint, stroke = root.find('Footprint'), objects['g19']
    assert footprint.findtext('Name') == 'sot_23_5' and len(children(tree, 'pad')) == 5
    reference = stroke.findtext('Shape')
    expected = source_outline(reference, objects, reference_error=REFERENCE_ERROR)
    assert not source_closed(reference, objects) and expected[0] != expected[-1]
    normalized, closed = footprint_reference(stroke, objects, expected)
    assert closed and normalized[0] == normalized[-1] == expected[-1]
    assert normalized[1:] == expected[1:], '只能移动计算起点，不能改变其余源轨迹'
    gap = math.dist(expected[0], expected[-1])
    assert 0 < gap < 1e-14

    for layer, accepted in (('BottomSilkscreenLayer', True), ('DocumentLayer', False), ('TopLayer', False)):
        changed = copy.deepcopy(stroke)
        changed.find('Layer').text = layer
        assert footprint_reference(changed, objects, expected)[1] is accepted, layer
    for width in ('0', str(gap)):
        changed = copy.deepcopy(stroke)
        changed.find('LineWidth').text = width
        assert not footprint_reference(changed, objects, expected)[1], '无宽度或无区域重叠不能吸附'
    separated = copy.deepcopy(objects)
    separated['g17'].find('EndPoint/X').text = str(expected[-1][0] + 1e-10)
    far = source_outline(reference, separated, reference_error=REFERENCE_ERROR)
    assert not footprint_reference(stroke, separated, far)[1], '不能放宽机器误差界'
    collapsed = [expected[0], expected[-1], *expected[2:]]
    assert not footprint_reference(stroke, objects, collapsed)[1], '不能压塌非零邻边'
    explicit = copy.deepcopy(objects)
    explicit[reference].findall('Curve')[0].text = 'g13'
    assert not footprint_reference(stroke, explicit, expected)[1], '两个显式端点不能吸附'

    for mutation in ('open', 'width', 'layer', 'missing'):
        altered = copy.deepcopy(tree)
        lines = children(altered, 'fp_line')
        if mutation == 'open':
            start = children(lines[0], 'start')[0]
            start[2] = str(float(start[2]) + 1e-6)
        elif mutation == 'width':
            children(lines[0], 'width')[0][1] = '0.2'
        elif mutation == 'layer':
            children(lines[0], 'layer')[0][1] = 'TopLayer'
        else:
            altered.remove(lines[0])
        rejected(lambda: verify_footprint_graphics(altered, footprint, objects), mutation)
    assert hashlib.sha256(source.read_bytes()).hexdigest() == digest
    result.update(source_sha256=digest, pads=5, seam_gap_mm=gap, boundary_checks=8, mutations_rejected=4)
    print(json.dumps(result, ensure_ascii=False))


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
