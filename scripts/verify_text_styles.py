"""独立比较符号及封装文本的源字体与原生 effects，不调用生产投影。"""
import math
from verify_numbered_fonts import numbered_family, read_text_blocks, verify_numbered_style


def _children(node, key):
    return [n for n in node if isinstance(n, list) and n and n[0] == key]


def _one(node, key):
    found = _children(node, key)
    if len(found) != 1:
        raise ValueError("文字字段缺失或重复: " + key)
    return found[0]


def _close(actual, expected, label, tolerance=0.00000051):
    if not math.isfinite(float(actual)) or not math.isfinite(expected) or abs(float(actual) - expected) > tolerance:
        raise ValueError("文字" + label + "与源语义不一致")


def _point(source):
    return tuple(float(source.findtext("OriginPoint/" + axis, "0")) for axis in ("X", "Y"))


def _hidden_dimensions_allowed(text, objects, actual_hidden):
    if text is None or not actual_hidden:
        return False
    consumers = [n for n in objects.values() if n.findtext('Text') == text.findtext('ID')]
    return bool(consumers) and all(n.tag == 'FootprintAttribute' and all(
        n.findtext(key, '').strip() in ('false', '0') for key in ('KeyVisible', 'ValueVisible')) for n in consumers)


def _text_style(node):
    effects = _children(node, "effects")
    if len(effects) > 1 or (effects and _children(effects[0], "color")):
        raise ValueError("文字样式重复或颜色未放在原生 font 中")
    fonts = _children(effects[0], "font") if effects else []
    if len(fonts) > 1:
        raise ValueError("文字字体字段重复")
    return fonts[0] if fonts else []


def _flag(font, key):
    fields = _children(font, key)
    if len(fields) > 1 or (fields and key in font):
        raise ValueError("文字字体标记重复: " + key)
    if not fields:
        return key in font
    if len(fields[0]) != 2 or fields[0][1] not in ("yes", "no"):
        raise ValueError("文字字体标记非法: " + key)
    return fields[0][1] == "yes"


def _verify_color(font, role):
    colors = _children(font, "color")
    expected = role.findtext("FillColor") if role is not None else None
    if expected is None:
        if colors:
            raise ValueError("基础文本继承了其它使用角色的颜色")
        return
    if len(expected) != 8 or any(c not in "0123456789abcdefABCDEF" for c in expected):
        raise ValueError("源文字颜色非法")
    color = _one(font, "color")
    if len(color) != 5:
        raise ValueError("目标文字 RGBA 分量数量错误")
    components = [float(value) for value in color[1:]]
    if any(not math.isfinite(value) or not 0 <= value <= 255 or not value.is_integer()
           for value in components[:3]) or not math.isfinite(components[3]) or not 0 <= components[3] <= 1:
        raise ValueError("目标文字 RGBA 分量超出原生取值范围")
    rgba = [int(expected[i:i + 2], 16) for i in range(0, 8, 2)]
    rgba[3] /= 255
    for index, value in enumerate(color[1:]):
        _close(value, rgba[index] if index == 3 or rgba[3] != 0 else float(value), " RGBA", 0.000051)
    if rgba[3] == 0 and all(value == 0 for value in components):
        raise ValueError("全透明文字被改成目标主题色哨兵")


def _verify_text_style(actual, text, role, objects, *, hidden=False, footprint=False, blocks=None):
    effects = _children(actual, "effects")
    if footprint and effects and "hide" in effects[0]:
        raise ValueError("封装文字 hide 必须放在 fp_text 直属位置")
    actual_hidden = "hide" in actual if footprint else bool(effects and "hide" in effects[0])
    from verify_embedded_fonts import subset_for
    if subset_for(text, objects) is not None:
        if footprint and (_children(actual, 'textblk') or _children(_text_style(actual), 'line_spacing')):
            raise ValueError('内嵌字形不得重复应用数字字体排版')
        if actual[0] in ('name', 'number'):
            return  # 引脚原生标签由符号级显示开关隐藏，逐单元检查负责核对该开关。
        if not actual_hidden:
            raise ValueError('内嵌字形的原生文字必须隐藏')
        return  # 字体精确参数及实际字形由逐对象语义和面覆盖独立核验。
    if hidden is not None and actual_hidden != hidden:
        raise ValueError("文字样式改变了源对象的可见性")
    if footprint:
        mirror = _children(actual, "mirror")
        if len(mirror) > 1 or "mirror" in actual[3:] or (mirror and (len(mirror[0]) != 2 or mirror[0][1] not in ("0", "1"))):
            raise ValueError("封装文字直属mirror重复或非法")
        pending = [node for node in actual if isinstance(node, list) and node and node[0] != "mirror"]
        while pending:
            node = pending.pop()
            if _children(node, "mirror"):
                raise ValueError("封装文字mirror必须放在fp_text直属位置")
            pending.extend(child for child in node if isinstance(child, list))
        declarations = text.findall("Mirror") if text is not None else []
        declared = (declarations[0].text or "").strip() if declarations else "false"
        if len(declarations) > 1 or declared not in ("true", "false", "1", "0"):
            raise ValueError("源文字Mirror声明非法")
        if bool(mirror and mirror[0][1] == "1") != (declared in ("true", "1")):
            raise ValueError("封装文字镜像方向被改变")
    font = _text_style(actual)
    _verify_color(font, role)
    definition = objects.get(text.findtext("FontDefinition")) if text is not None else None
    size = float(text.findtext("FontSize")) if text is not None and text.findtext("FontSize") is not None else None
    declared_size = size
    if footprint and size is None:
        size = 1.0
    width = float(definition.findtext("Width", "0")) if definition is not None else 0
    if not math.isfinite(width) or width < 0:
        raise ValueError("源字体宽度比例非法")
    if width > 0 and declared_size is None:
        raise ValueError("正字体宽度比例缺少源字号")
    actual_size = _children(font, "size")
    if size is not None:
        actual_size = _one(font, "size")
        if size < 0 or (size == 0 and not actual_hidden) or len(actual_size) != 3:
            raise ValueError("文字字号或两维尺寸非法")
        _close(actual_size[1], size, "高度")
        _close(actual_size[2], size * width if width > 0 else size, "宽度")
        if size > 0 and any(float(value) <= 0 for value in actual_size[1:]):
            if not _hidden_dimensions_allowed(text, objects, actual_hidden):
                raise ValueError('可见或未明确隐藏的文本尺寸不能量化为零')
    elif actual_size:
        raise ValueError("源未声明的字号被改成了显式尺寸")
    family = definition.findtext("FontFamily", "") if definition is not None else ""
    numbered = footprint and numbered_family(family)
    if numbered and declared_size is None:
        raise ValueError('数字字体文字块缺少明确字号')
    expected_face = family if family not in ("", "default") and not numbered else None
    faces = _children(font, "face")
    if (faces and (len(faces) != 1 or faces[0] != ["face", expected_face])) or (not faces and expected_face):
        raise ValueError("文字字体名称被改变或使用了假默认字体")
    italic = definition is not None and definition.findtext("Italic", "false").strip() in ("true", "1")
    weight = float(definition.findtext("Weight", "0")) if definition is not None else 0
    fractional = (family in ("", "default") and 0 < weight <= 0.2) or (numbered and 0 < weight < 1)
    if not math.isfinite(weight) or (weight not in (0, 400, 700) and not fractional):
        raise ValueError("源字体字重不在当前可投影范围")
    if fractional and declared_size is None:
        raise ValueError("描边字体字重比例缺少源字号")
    if _flag(font, "italic") != italic or _flag(font, "bold") != (weight > 400):
        raise ValueError("文字斜体或粗体被改变")
    align = definition.findtext("Align", "Center") if definition is not None else "Center"
    if align not in ("Center", "CenterLeft", "CenterRight", "TopLeft", "TopCenter", "TopRight", "BottomLeft", "BottomCenter", "BottomRight"):
        raise ValueError("源字体对齐枚举非法")
    expected_justify = [side for side in ("left", "right", "top", "bottom")
                        if align.endswith(side.title()) or align.startswith(side.title())]
    actual_justify = _children(effects[0], "justify") if effects else []
    if (actual_justify and (len(actual_justify) != 1 or actual_justify[0][1:] != expected_justify)) or (expected_justify and not actual_justify):
        raise ValueError("文字九宫格对齐语义被改变")
    thickness = _children(font, "thickness")
    if fractional or footprint:
        expected = size * weight if fractional and size is not None else 0.15
        thickness = _one(font, "thickness")
        if len(thickness) != 2:
            raise ValueError("文字笔画线粗必须恰好有一个数值")
        _close(thickness[1], expected, "笔画线粗")
        if expected > 0 and float(thickness[1]) <= 0 and not _hidden_dimensions_allowed(text, objects, actual_hidden):
            raise ValueError('可见或未明确隐藏的文字笔画不能量化为零')
    elif thickness:
        raise ValueError("非比例字体被增加笔画线粗")
    if numbered:
        verify_numbered_style(actual, font, definition, text, size, width, expected, blocks or {},
                              _hidden_dimensions_allowed(text, objects, actual_hidden))
    elif _children(actual, 'textblk') or _children(font, 'line_spacing'):
        raise ValueError('非数字字体被增加了文字块或间距')
    if definition is not None:
        if (not numbered and any(float(definition.findtext(field, "0")) != 0 for field in ("CharSpace", "LineSpace"))) or any(
                definition.findtext(field, "false").strip() not in ("false", "0") for field in ("Overline", "Strikenout", "Underline")):
            raise ValueError("源文字包含当前尚无等价投影的间距或装饰")


def verify_symbol_font_thickness(target, symbol, objects):
    """保留旧入口名，核对普通文字、属性及引脚标签的完整受支持字体样式。"""
    from verify_disa_semantics import symbol_parts
    from verify_pin_names import expected_pin_name
    parts = symbol_parts(symbol, objects)
    references = [[objects[ref.text.strip()] for ref in part.findall("Shapes") if ref.text] for part in parts]
    units = _children(target, "symbol")
    pin_attributes = {p.findtext(field) for refs in references for p in refs if p.tag == "Pin"
                      for field in ("PinName", "PinNumber")}
    properties = {p[1]: p for p in _children(target, "property")}
    checked_properties = set()
    for index, refs in enumerate(references):
        selected = [units[index]] if len(parts) > 1 else units
        texts = [text for unit in selected for text in _children(unit, "text")]
        pins = [pin for unit in selected for pin in _children(unit, "pin")]

        def graphic(text, value, role, hidden=False):
            x, y = _point(text) if text is not None else (0, 0)
            angle = float(text.findtext("Rotation", "0")) * 1800 / math.pi if text is not None else 0
            def same(actual):
                at = _one(actual, "at")
                return actual[1] == value and len(at) == 4 and all(
                    math.isclose(float(a), b, abs_tol=tolerance, rel_tol=0)
                    for a, b, tolerance in zip(at[1:], (x, y, angle), (0.0000011, 0.0000011, 0.00011)))
            for actual in [candidate for candidate in texts if same(candidate)]:
                try:
                    _verify_text_style(actual, text, role, objects, hidden=hidden)
                except ValueError:
                    continue
                texts.remove(actual)
                return
            raise ValueError("源文字的位置、颜色或字体样式丢失")

        for source in refs:
            if source.tag in ("SymbolText", "Text2D"):
                text = objects[source.findtext("Text")] if source.tag == "SymbolText" else source
                graphic(text, text.findtext("Text", ""), source if source.tag == "SymbolText" else None)
            elif source.tag == "SymbolAttribute" and source.findtext("ID") not in pin_attributes:
                key = source.findtext("Key", "")
                if len(parts) > 1:
                    graphic(objects.get(source.findtext('Text')), source.findtext('Value', ''), source,
                            source.findtext('ValueVisible', 'true').strip() in ('false', '0'))
                if key in properties and key not in checked_properties:
                    _verify_text_style(properties[key], objects.get(source.findtext("Text")), source, objects, hidden=None)
                    checked_properties.add(key)
            elif source.tag == "Pin":
                for reference in source.findall('Attribute'):
                    attribute = objects[reference.text.strip()]
                    graphic(objects.get(attribute.findtext('Text')), attribute.findtext('Value', ''), attribute,
                            attribute.findtext('ValueVisible', 'true').strip() in ('false', '0'))
                labels = [objects.get(source.findtext(field)) for field in ("PinName", "PinNumber")]
                values = [a.findtext("Value", "") if a is not None else "" for a in labels]
                values[0] = expected_pin_name(values[0])
                match = next((p for p in pins if [_one(p, field)[1] for field in ("name", "number")] ==
                              values), None)
                if match is None:
                    raise ValueError("源引脚标签与目标引脚归属不一致")
                pins.remove(match)
                for head, attribute in zip(("name", "number"), labels):
                    text = objects.get(attribute.findtext("Text")) if attribute is not None else None
                    _verify_text_style(_one(match, head), text, attribute, objects)
                    hidden = attribute is not None and attribute.findtext("ValueVisible", "true").strip() in ("false", "0")
                    value = attribute.findtext("Value", "") if attribute is not None else ""
                    if head == "name":
                        value = expected_pin_name(value)
                    if text is not None and value and not hidden and source.findtext("PinVisible", "true").strip() not in ("false", "0"):
                        graphic(text, value, attribute)
        if texts:
            raise ValueError("符号子件出现源中没有的额外文字")


def footprint_text_roles(footprint, objects):
    sources = [objects[(ref.text or "").strip()] for ref in footprint.findall("Shapes")]
    sources = [node for node in sources if node.tag in ("FootprintAttribute", "FootprintText")]
    reference = next((i for i in range(len(sources) - 1, -1, -1) if sources[i].findtext("Key") == "Designator"), None)
    value = next((i for i in range(len(sources) - 1, -1, -1) if sources[i].findtext("Key") in ("Name", "value")), None)
    return [(source, "reference" if i == reference else "value" if i == value else "user") for i, source in enumerate(sources)]


def verify_footprint_text_styles(tree, footprint, objects):
    blocks = read_text_blocks(tree)
    texts = list(_children(tree, "fp_text"))
    roles = footprint_text_roles(footprint, objects)
    layers = {"TopSilkscreenLayer": "Silkscreen_Top", "BottomSilkscreenLayer": "Silkscreen_Bottom",
              "TopAssemblyLayer": "Assembly_Top", "BottomAssemblyLayer": "Assembly_Bottom"}
    for source, kind in roles:
        text = objects.get(source.findtext("Text"))
        value = text.findtext("Text", "") if text is not None else ""
        value = value or source.findtext("Value", "")
        hidden = source.tag == "FootprintAttribute" and source.findtext("ValueVisible", "true").strip() in ("false", "0")
        x, y = _point(text) if text is not None else (0, 0)
        angle = float(text.findtext("Rotation", "0")) * 180 / math.pi if text is not None else 0
        layer = source.findtext("Layer", "")
        layer = layers.get(layer, layer)
        matched = None
        for actual in texts:
            if actual[1:3] != [kind, value] or _one(actual, "layer")[1] != layer:
                continue
            at = _one(actual, "at")
            if len(at) != 4 or not all(math.isclose(float(a), b, abs_tol=tolerance, rel_tol=0)
                                      for a, b, tolerance in zip(at[1:], (x, -y, angle), (0.0000011, 0.0000011, 0.00011))):
                continue
            try:
                _verify_text_style(actual, text, source, objects, hidden=hidden, footprint=True, blocks=blocks)
            except ValueError:
                continue
            matched = actual
            break
        if matched is None:
            raise ValueError("封装文字或属性的位置、可见性、层或字体样式丢失")
        texts.remove(matched)
    if any(node[1] == "user" for node in texts):
        raise ValueError("封装出现源中没有的额外用户文字")
    for kind, value in (("reference", "REF**"), ("value", tree[1])):
        defaults = [node for node in texts if node[1] == kind]
        expected_count = 0 if any(role == kind for source, role in roles) else 1
        if len(defaults) != expected_count:
            raise ValueError("封装标准文字或合成默认文字数量不一致")
        for actual in defaults:
            if actual[2] != value:
                raise ValueError("封装默认文字内容与默认合同不一致")
            _verify_text_style(actual, None, None, objects, footprint=True)
