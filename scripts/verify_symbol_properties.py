"""从源 XML 独立选择父级字段，不依赖目标字段或转换器结果。"""
from verify_embedded_fonts import subset_for


def _style(attribute, objects):
    text = objects.get(attribute.findtext('Text'))
    if subset_for(text, objects) is not None:
        return None
    definition = objects.get(text.findtext('FontDefinition')) if text is not None else None

    def number(node, field):
        value = node.findtext(field) if node is not None else None
        return float(value) if value is not None else None

    def string(field):
        return definition.findtext(field, '') if definition is not None else ''

    italic = definition.findtext('Italic') if definition is not None else None
    return (attribute.findtext('ValueVisible', 'true').strip() not in ('false', '0'),
            attribute.findtext('FillColor', '').upper(), number(text, 'FontSize'),
            string('Align'), string('FontFamily'), None if italic is None else italic.strip() in ('true', '1'),
            *(number(definition, field) for field in ('Weight', 'Width', 'CharSpace', 'LineSpace')))


def projected_subpart_properties(symbol, objects):
    parts = symbol.findall('SubPart')
    if len(parts) < 2:
        return {}
    result = {}
    references = [objects[ref.text.strip()] for part in parts for ref in part.findall('Shapes')]
    pins = [source for source in references if source.tag == 'Pin']
    pin_attributes = {pin.findtext(key) for pin in pins for key in ('PinName', 'PinNumber')}
    pin_attributes.update(ref.text.strip() for pin in pins for ref in pin.findall('Attribute'))
    # 父位号取首个真正的子件属性；同名引脚标签或附加属性不参与选择。
    reference = next((source for source in references if source.tag == 'SymbolAttribute' and
                      source.findtext('ID') not in pin_attributes and source.findtext('Key') == 'Reference'), None)
    if reference is not None:
        result['Reference'] = (reference, reference.findtext('Value', ''))
    for key in ('Value',):
        groups = [[objects[ref.text.strip()] for ref in part.findall('Shapes')
                   if objects[ref.text.strip()].tag == 'SymbolAttribute' and
                   objects[ref.text.strip()].findtext('Key') == key] for part in parts]
        if any(len(group) != 1 for group in groups):
            continue
        attributes = [group[0] for group in groups]
        styles = [_style(attribute, objects) for attribute in attributes]
        if styles[0] is None or any(style != styles[0] for style in styles):
            continue
        values = [attribute.findtext('Value', '') for attribute in attributes]
        if all(value == values[0] for value in values):
            result[key] = (attributes[0], values[0])
    return result
