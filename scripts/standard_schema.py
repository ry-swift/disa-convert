"""保留正式命名空间的 DISA 2025 测试 XSD；不参与生产解析。"""
import argparse
import copy
import hashlib
import json
from functools import lru_cache
from pathlib import Path
import re
import xml.etree.ElementTree as ET

from lxml import etree

REPO = Path(__file__).resolve().parent.parent
FIXTURES = REPO / 'cpp/tests/fixtures/disa-2025'
XML_NS = 'http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage'
XSD_NS = {'x': 'http://www.w3.org/2001/XMLSchema'}
PARTS = (11, 22, 23)


def parse_xml(raw):
    parser = etree.XMLParser(resolve_entities=False, no_network=True, load_dtd=False)
    root = etree.fromstring(raw.encode('utf-8') if isinstance(raw, str) else raw, parser)
    if root.getroottree().docinfo.doctype or any(isinstance(n, etree._Entity) for n in root.iter()):
        raise ValueError('标准测试 XML 不允许 DTD 或实体声明')
    return root


def extract_schema(text):
    """只消除 PDF 排版噪声，未知正文或 schema 改动必须显式失败。"""
    begin = text.index('<xs:schema')
    text = text[begin:text.index('</xs:schema>', begin) + len('</xs:schema>')]
    text = text.replace('\f', '\n')
    text = re.sub(r'^\s*(?:T/)?DISA\s+4001\.[^\n]*$', '', text, flags=re.M)
    text = re.sub(r'^\s*\d+\s*$', '', text, flags=re.M)
    text = re.sub(r'--- PDF PAGE \d+ ---', '', text)
    if re.sub(r'<[^>]+>', '', text, flags=re.S).strip():
        raise ValueError('XSD 标签外仍有未识别的 PDF 文本，禁止静默丢弃')
    # PDF 会在 URI、属性名和属性值内部折行；不改动原有同一行空格。
    text = ''.join(re.sub(r'\s*\n\s*', '', tag) for tag in re.findall(r'<[^>]+>', text, re.S))
    text = re.sub(r'"(?=[A-Za-z_:][\w:.-]*=)', '" ', text)
    root = parse_xml(text)
    if root.get('targetNamespace') != XML_NS or root.get('elementFormDefault') != 'qualified':
        raise ValueError('正式 schema 命名空间或限定规则发生变化')
    etree.XMLSchema(root)
    return etree.tostring(root, encoding='UTF-8', xml_declaration=True, pretty_print=True)


@lru_cache(maxsize=1)
def schema_roots():
    return {part: parse_xml((FIXTURES / f'DISA-4001.{part}-2025.xsd').read_bytes()) for part in PARTS}


@lru_cache(maxsize=1)
def schemas():
    return {part: etree.XMLSchema(root) for part, root in schema_roots().items()}


def fields(schema, type_name):
    """按继承及正式 sequence 顺序返回字段，不补字段或默认值。"""
    type_name = type_name.rsplit(':', 1)[-1]
    node = schema.find(f"x:complexType[@name='{type_name}']", XSD_NS)
    if node is None:
        return []
    extension = node.find('.//x:extension', XSD_NS)
    inherited = fields(schema, extension.get('base')) if extension is not None else []
    return inherited + list(node.findall('.//x:element', XSD_NS))


def inventory():
    field_map, enums, root_map = {}, {}, {}
    for part, schema in schema_roots().items():
        for node in schema.findall('x:complexType', XSD_NS):
            owner = node.get('name')
            if owner == 'root':
                if part in (22, 23):
                    root_map[part] = [f.get('name') for f in fields(schema, owner)]
                continue
            for f in fields(schema, owner):
                restriction = f.find('.//x:restriction', XSD_NS)
                kind = f.get('type') or (restriction.get('base') if restriction is not None else 'xs:string')
                value = {'type': kind, 'min': f.get('minOccurs', '1'),
                         'max': f.get('maxOccurs', '1'), 'default': f.get('default')}
                key = (owner, f.get('name'))
                if key in field_map and any(field_map[key][k] != value[k] for k in value):
                    raise ValueError(f'正式 schema 字段存在冲突: {key}')
                field_map.setdefault(key, dict(value, parts=[]))['parts'].append(part)
        for node in schema.findall('x:simpleType', XSD_NS):
            values = [v.get('value') for v in node.findall('.//x:enumeration', XSD_NS)]
            if values:
                name = node.get('name')
                if name in enums and set(enums[name]) != set(values):
                    raise ValueError(f'正式 schema 枚举存在冲突: {name}')
                enums[name] = values
    return {'fields': field_map, 'enums': enums, 'roots': root_map}


def canonicalize(root, part):
    """仅用于显式测试工厂：补命名空间并按 XSD 排序，不改变值和重复项顺序。"""
    if not isinstance(root, etree._Element):
        root = parse_xml(ET.tostring(root, encoding='utf-8'))
    else:
        root = copy.deepcopy(root)
    schema = schema_roots()[part]

    def convert(node, type_name, top=False):
        name = etree.QName(node).localname
        if etree.QName(node).namespace not in (None, XML_NS):
            raise ValueError('测试工厂不得覆盖错误的源命名空间')
        target = etree.Element(f'{{{XML_NS}}}{name}', nsmap={None: XML_NS} if top else None)
        target.attrib.update(node.attrib)
        target.text, target.tail = node.text, node.tail
        declarations = fields(schema, type_name)
        order = {f.get('name'): i for i, f in enumerate(declarations)}
        types = {f.get('name'): f.get('type', '') for f in declarations}
        children = list(node)
        # root 是 choice，根声明顺序与 Shapes 等有语义的重复列表必须保持。
        if type_name != 'root':
            children.sort(key=lambda n: order.get(etree.QName(n).localname, len(order)))
        for child in children:
            if isinstance(child.tag, str):
                child_name = etree.QName(child).localname
                target.append(convert(child, types.get(child_name, '')))
        return target

    return convert(root, 'root', True)


def check_sources():
    manifest = json.loads((FIXTURES / 'sources.json').read_text(encoding='utf-8'))
    for row in manifest['schemas']:
        if hashlib.sha256((FIXTURES / row['file']).read_bytes()).hexdigest() != row['sha256']:
            raise ValueError(f"固定 XSD 摘要不匹配: {row['file']}")
    return manifest


def self_test():
    check_sources()
    inv = inventory()
    assert (len(inv['fields']), len(inv['enums']), sum(map(len, inv['roots'].values()))) == (211, 13, 45)
    assert sum(map(len, inv['enums'].values())) == 93
    valid = (f'<root xmlns="{XML_NS}"><Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y>'
             '</CenterPoint><Radius>1</Radius></Circle2D></root>')
    for schema in schemas().values():
        assert schema.validate(parse_xml(valid)), schema.error_log
        assert not schema.validate(parse_xml(valid.replace(XML_NS, 'urn:wrong')))
        assert not schema.validate(parse_xml(f'<root xmlns="{XML_NS}"/>'))
        assert not schema.validate(parse_xml(valid.replace('<Radius>1</Radius>', '<Radius>0</Radius>')))
    shuffled = ET.fromstring('<root><Circle2D><Radius>1</Radius><ID>c</ID>'
                            '<CenterPoint><Y>0</Y><X>0</X></CenterPoint></Circle2D></root>')
    assert schemas()[22].validate(canonicalize(shuffled, 22))
    incomplete = ET.fromstring('<root><Circle2D><ID>c</ID></Circle2D></root>')
    assert not schemas()[22].validate(canonicalize(incomplete, 22))
    try:
        parse_xml('<!DOCTYPE root [<!ENTITY x "1">]><root>&x;</root>')
    except ValueError:
        pass
    else:
        raise AssertionError('DTD/实体未拒绝')
    return {'fields': 211, 'enumGroups': 13, 'enumValues': 93, 'rootDeclarations': 45, 'schemas': 3}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--extract-text-dir', type=Path)
    parser.add_argument('--pdf-dir', type=Path)
    args = parser.parse_args()
    if args.extract_text_dir:
        if not args.pdf_dir:
            parser.error('提取时必须同时提供 --pdf-dir，以绑定五份正式 PDF 摘要')
        FIXTURES.mkdir(parents=True, exist_ok=True)
        pdfs, outputs = [], []
        for part in (1, 11, 21, 22, 23):
            name = f'DISA-4001.{part}-2025.pdf'
            pdfs.append({'part': part, 'file': name, 'sha256': hashlib.sha256((args.pdf_dir / name).read_bytes()).hexdigest()})
        for part in PARTS:
            text_file = args.extract_text_dir / f'DISA-4001.{part}-2025.txt'
            raw = extract_schema(text_file.read_text(encoding='utf-8'))
            name = f'DISA-4001.{part}-2025.xsd'
            (FIXTURES / name).write_bytes(raw)
            outputs.append({'part': part, 'file': name, 'section': '§7.1' if part == 23 else '§6.1',
                            'sha256': hashlib.sha256(raw).hexdigest(),
                            'extractedTextSha256': hashlib.sha256(text_file.read_bytes()).hexdigest()})
        manifest = {'standardEdition': 'T/DISA 4001—2025', 'namespace': XML_NS,
                    'pdfs': pdfs, 'schemas': outputs,
                    'extraction': ['删除 PDF 页眉、页号、分页符和已知页标记', '连接 XML 标签内部的排版折行',
                                   '保留 schema header、命名空间、字段顺序、基数、类型、枚举及数值约束'],
                    'interpretations': [
                        {'id': 'namespace-year', 'basis': '4001.11/.22 §6.1、.23 §7.1',
                         'decision': '2025 标准原文使用含 2024 的命名空间，不替换年份。'},
                        {'id': 'pad-shape-cardinality', 'basis': '4001.23 表12 与 §7.1',
                         'conflict': '正文 Shape 为 0..*；XSD 为 1..*。',
                         'decision': '严格正例至少一项；空 PadShape 作为标准解释待确认，不记成功。'},
                        {'id': 'zero-pin-and-line-width', 'basis': '4001.22 §6.1 PinLength/LineWidth',
                         'conflict': '正式 XSD 要求大于零，历史兼容可能接受显式零值。',
                         'decision': '显式零值归历史兼容，不作为严格 XSD 正例。'},
                        {'id': 'schema-vs-semantics', 'basis': '4001.11/.22/.23 正文与 XSD',
                         'decision': 'XSD 通过不证明引用类型、几何拓扑或目标语义；继续独立语义和转换验证。'}]}
        (FIXTURES / 'sources.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(self_test(), ensure_ascii=False))


if __name__ == '__main__':
    main()
