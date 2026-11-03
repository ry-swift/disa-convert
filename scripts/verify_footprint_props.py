"""独立核对私有高度字符串的形状、原值和所属封装，不推导高度几何。"""
from verify_pad_fields import children


HEIGHT_KEY = 'PACKAGE_HEIGHT_MAX'


def source_height_property(footprint):
    containers = [node for node in footprint if node.tag.rsplit('}', 1)[-1] == 'props']
    if not containers:
        return None
    if len(containers) != 1 or containers[0].tag != 'props':
        raise ValueError('私有props重复或命名空间不匹配')
    container = containers[0]
    if container.attrib or (container.text or '').strip():
        raise ValueError('私有props含额外XML属性或混合文字')
    if len(container) != 1 or container[0].tag != HEIGHT_KEY:
        raise ValueError('私有props只能有一个PACKAGE_HEIGHT_MAX')
    value = container[0]
    if value.attrib or len(value) or (value.tail or '').strip():
        raise ValueError('私有高度必须是无额外属性或子元素的字符串标量')
    return value.text or ''


def verify_footprint_props(target, footprint, objects):
    expected = source_height_property(footprint)
    attributes = [objects[(ref.text or '').strip()] for ref in footprint.findall('Shapes')]
    attributes = [node for node in attributes if node.tag == 'FootprintAttribute' and node.findtext('Key') == HEIGHT_KEY]
    found = [node for node in children(target, 'property') if len(node) > 1 and node[1] == HEIGHT_KEY]
    if expected is None:
        if found and not attributes:
            raise ValueError('高度property被添加到没有该源属性的封装')
        return
    if any(node.findtext('Value', '') != expected for node in attributes):
        raise ValueError('私有高度与同名源业务属性冲突')
    if len(found) != 1 or len(found[0]) != 3 or found[0][2] != expected:
        raise ValueError('私有高度property缺失、重复、改值或所属封装错误')
