"""从源 XML 独立选择父级字段，不依赖目标字段或转换器结果。"""
from verify_embedded_fonts import subset_for

STANDARD_FIELDS = ('Reference', 'Value', 'Footprint', 'Datasheet')


def visible(attribute):
    return attribute is None or attribute.findtext('ValueVisible', 'true').strip() not in ('false', '0')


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
    return (visible(attribute), attribute.findtext('FillColor', '').upper(), number(text, 'FontSize'),
            string('Align'), string('FontFamily'), None if italic is None else italic.strip() in ('true', '1'),
            *(number(definition, field) for field in ('Weight', 'Width', 'CharSpace', 'LineSpace')))


def symbol_fields(symbol, references, objects):
    """按源符号用途、部件与 Shapes 顺序确定父字段和各部件保留的属性文字。"""
    purpose = symbol.findtext('Purpose')
    pins = [source for refs in references for source in refs if source.tag == 'Pin']
    pin_attributes = {pin.findtext(key) for pin in pins for key in ('PinName', 'PinNumber')}
    pin_attributes.update(ref.text.strip() for pin in pins for ref in pin.findall('Attribute'))
    parts = [[source for source in refs if source.tag == 'SymbolAttribute' and
              source.findtext('ID') not in pin_attributes] for refs in references]
    first = {}
    for part in parts:
        for source in part:
            first.setdefault(source.findtext('Key'), source)
    name = next((a.findtext('Value') for part in parts for a in part
                 if a.findtext('Key') == 'SymbolName' and a.findtext('Value')),
                symbol.findtext('Name') or symbol.findtext('ID'))

    shared = set(STANDARD_FIELDS) if len(parts) == 1 else {'Reference'}
    if len(parts) > 1:
        groups = [[a for a in part if a.findtext('Key') == 'Value'] for part in parts]
        if all(len(group) == 1 for group in groups):
            values = [group[0] for group in groups]
            styles = [_style(a, objects) for a in values]
            if styles[0] is not None and len(set(styles)) == 1 and len({a.findtext('Value', '') for a in values}) == 1:
                shared.add('Value')
    fields = {}
    for key in STANDARD_FIELDS:
        source = first.get(key)
        if source is None:
            value = ''
            hidden = key != 'Value' or purpose in ('Drawing', 'Netflag', 'Netport', 'NoneElectric')
        else:
            value = source.findtext('Value', '')
            hidden = not visible(source) or key not in shared
        fields[key] = (source, name if key == 'Value' else value, hidden)
    if purpose in ('Netflag', 'Netport'):
        # 只认 Symbol.Purpose，同名业务属性仍按所属部件的文字规则处理。
        fields['Purpose'] = (None, purpose, True)
    texts = [[a for a in part if a.findtext('Key') not in shared and
              (a.findtext('Key') in STANDARD_FIELDS or visible(a))] for part in parts]
    return fields, texts
