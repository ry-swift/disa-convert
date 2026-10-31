"""从源比例独立核对 GFTP 数字字体文字块，不复用生产投影。"""
import math


def numbered_family(value):
    return bool(value) and all('0' <= c <= '9' for c in value) and any(c != '0' for c in value)


def _children(node, key):
    return [n for n in node if isinstance(n, list) and n and n[0] == key]


def _one(node, key):
    values = _children(node, key)
    if len(values) != 1 or len(values[0]) != 2:
        raise ValueError('文字块字段缺失、重复或分量数量错误: ' + key)
    return values[0][1]


def _identity(node):
    value = _one(node, 'textblk')
    if not value or any(c < '0' or c > '9' for c in value) or int(value) <= 0:
        raise ValueError('文字块编号必须是正整数')
    return int(value)


def read_text_blocks(tree):
    tables = _children(tree, 'textblksettings')
    if len(tables) > 1:
        raise ValueError('文字块设置表重复')
    blocks, metrics = {}, set()
    for block in _children(tables[0], 'textsetupsetting') if tables else []:
        identity = _identity(block)
        if identity in blocks:
            raise ValueError('文字块定义编号重复')
        values = tuple(float(_one(block, key)) for key in
                       ('textheight', 'textwidth', 'textphotowidth', 'textcharspace', 'textlinespace'))
        if any(not math.isfinite(v) or v < 0 for v in values):
            raise ValueError('文字块尺寸和间距必须是有限非负数')
        if _one(block, 'textname') != '-1':
            raise ValueError('数字字体没有使用已声明的默认字体替代')
        if values in metrics:
            raise ValueError('相同尺寸和间距的文字块未复用')
        metrics.add(values)
        blocks[identity] = values
    used, seen = [], set()
    for text in _children(tree, 'fp_text'):
        if _children(text, 'textblk'):
            identity = _identity(text)
            if identity not in blocks:
                raise ValueError('文字引用了未定义的文字块')
            if identity not in seen:
                seen.add(identity)
                used.append(identity)
    if list(blocks) != list(range(1, len(blocks) + 1)) or used != list(blocks):
        raise ValueError('文字块未按首次使用顺序编号或存在未使用定义')
    if bool(tables) != bool(blocks):
        raise ValueError('文字块设置表不应为空')
    return blocks


def verify_numbered_style(actual, font, definition, text, size, width, thickness, blocks, hidden_dimensions):
    ratios = [float(definition.findtext(key, '0')) for key in ('CharSpace', 'LineSpace')]
    if any(not math.isfinite(value) or value < 0 for value in ratios):
        raise ValueError('数字字体间距比例必须是有限非负数')
    if ratios[1] and any(c in text.findtext('Text', '') for c in ('\n', '\r')):
        raise ValueError('非零行距的多行数字字体尚未校准')
    expected = (size, size * width if width > 0 else size, thickness, *(size * r for r in ratios))
    if size > 0 and any(r > 0 and size * r == 0 for r in ratios):
        raise ValueError('数字字体的非零间距乘积下溢')
    block = blocks.get(_identity(actual))
    if block is None:
        raise ValueError('数字字体缺少文字块定义')
    for index, (actual_value, expected_value) in enumerate(zip(block, expected)):
        if not math.isfinite(expected_value) or abs(actual_value - expected_value) > 0.00000051:
            raise ValueError('文字块尺寸、线粗或间距与源比例不一致')
        if expected_value > 0 and actual_value == 0 and (index >= 3 or not hidden_dimensions):
            raise ValueError('数字字体的非零尺寸或间距被量化丢失')
    scaled = expected[-1] * 1000000
    if not math.isfinite(scaled) or scaled > 9007199254740991:
        raise ValueError('行距超过可精确表达的整数范围')
    line_spacing = _one(font, 'line_spacing')
    if any(c < '0' or c > '9' for c in line_spacing) or not line_spacing:
        raise ValueError('逐文本行距必须是非负整数')
    rounded = math.floor(scaled) + (scaled - math.floor(scaled) >= 0.5)
    if int(line_spacing) != rounded:
        raise ValueError('逐文本行距与文字块毫米行距不一致')
