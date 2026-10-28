"""不依赖语义property，按原生对象归属核对活动矩形倒角。"""
from collections import Counter
from verify_pad_fields import children, one, close
from verify_rectangle_geometry import rectangle_parameters, verify_rectangle_targets


def _active(source, objects):
    shape = objects.get((source.findtext('Shape') or '').strip())
    if shape is None:
        raise ValueError('活动图形的源几何引用缺失')
    if shape.tag != 'Rectangle':
        return False
    _, _, x, y, corners = rectangle_parameters(shape)
    return x > 0 and y > 0 and any(corners)


def _uuid(seed):
    raw = seed.encode('utf-8')
    values = []
    for start in (1469598103934665603, 1099511628211):
        value = start
        for byte in raw:
            value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
        values.extend(value.to_bytes(8, 'big'))
    result = bytes(values).hex()
    return '-'.join((result[:8], result[8:12], result[12:16], result[16:20], result[20:]))


def verify_symbol_chamfers(target, parts, objects):
    from verify_semantic_properties import _hidden
    units = children(target, 'symbol')
    for index, part in enumerate(parts):
        shapes = [objects[(ref.text or '').strip()] for ref in part.findall('Shapes')]
        shapes = [shape for shape in shapes if shape.tag == 'SymbolShape' and not _hidden(shape)]
        if not any(_active(shape, objects) for shape in shapes):
            continue
        selected = units if len(parts) == 1 else units[index:index + 1]
        native = [item for unit in selected for item in unit if isinstance(item, list) and item and
                  item[0] in ('circle', 'rectangle', 'polyline', 'arc', 'bezier')]
        if len(native) != len(shapes):
            raise ValueError('含倒角子件的原生图形数量或使用次数改变')
        for item, shape in zip(native, shapes):
            if _active(shape, objects):
                verify_rectangle_targets([item], shape, objects)


def verify_footprint_chamfers(target, footprint, objects):
    sources = [objects[(ref.text or '').strip()] for ref in footprint.findall('Shapes')]
    sources = [source for source in sources if source.tag == 'FootprintLine']
    if not any(_active(source, objects) for source in sources):
        return
    name = footprint.findtext('Name') or footprint.findtext('ID')
    def stamp(source):
        return next((source.findtext(field) for field in ('uuid', 'UUID', 'Uuid') if source.findtext(field)),
                    _uuid(name + '|line|' + source.findtext('ID')))
    expected = Counter(stamp(source) for source in sources)
    native = children(target, 'fp_line')
    if not native:
        raise ValueError('活动倒角封装线全部丢失')
    stamps = [fields[0][1] if len(fields := children(node, 'tstamp')) == 1 and len(fields[0]) == 2 else '' for node in native]
    groups = {}
    for owner in {stamp(source) for source in sources if _active(source, objects)}:
        if len(owner.encode('utf-8')) * len(native) > 8000000:
            raise ValueError('倒角原生身份核对超过8M工作预算')
        derived = [_uuid(owner + '|' + str(index)) for index in range(len(native))]
        starts = [index for index, value in enumerate(stamps) if value == derived[0]]
        if len(starts) != expected[owner]:
            raise ValueError('倒角封装线来源、同形对象或共享使用次数改变')
        groups[owner] = []
        for start in starts:
            end = start
            while end < len(native) and end - start < len(derived) and stamps[end] == derived[end - start]:
                end += 1
            groups[owner].append(native[start:end])
    layer_names = {'TopSilkscreenLayer': 'SILKTOP', 'BottomSilkscreenLayer': 'Silkscreen_Bottom',
                   'TopAssemblyLayer': 'Assembly_Top', 'BottomAssemblyLayer': 'Assembly_Bottom',
                   'F.SilkS': 'SILKTOP', 'B.SilkS': 'Silkscreen_Bottom', 'F.Fab': 'Assembly_Top',
                   'B.Fab': 'Assembly_Bottom', 'F.Cu': 'TopLayer', 'B.Cu': 'BottomLayer',
                   'F.Mask': 'TopSolderMaskLayer', 'B.Mask': 'BottomSolderMaskLayer',
                   'F.Paste': 'TopPasteMaskLayer', 'B.Paste': 'BottomPasteMaskLayer',
                   'Dwgs.User': 'DocumentLayer', 'Edge.Cuts': 'BoardOutlineLayer', '*.Cu': 'InnerLayer'}
    for source in sources:
        if not _active(source, objects):
            continue
        available = groups[stamp(source)]
        for index, group in enumerate(available):
            try:
                verify_rectangle_targets(group, source, objects)
                expected_layer = layer_names.get(source.findtext('Layer'), source.findtext('Layer'))
                for node in group:
                    if one(node, 'layer', 2)[1] != expected_layer:
                        raise ValueError('倒角封装线层被改变')
                    close(one(node, 'width', 2)[1], float(source.findtext('LineWidth', '0')), '倒角线宽')
                available.pop(index)
                break
            except ValueError:
                continue
        else:
            raise ValueError('倒角封装线来源、闭合轮廓、层或线宽与源不一致')
