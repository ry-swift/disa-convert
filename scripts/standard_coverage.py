"""将严格源见证绑定到字段/根声明；不把字段出现次数解释成业务支持率。"""
from collections import defaultdict
from copy import deepcopy
import json

from lxml import etree as ET
from standard_schema import FIXTURES, XSD_NS, fields, inventory, parse_xml, schema_roots, schemas


def local(node):
    return ET.QName(node).localname


def witnesses(cases):
    catalog = inventory()
    field_cases, root_cases, enum_cases = defaultdict(set), defaultdict(set), defaultdict(set)
    samples = {}
    for case in cases:
        part = 23 if case.footprint else 22
        schema = schema_roots()[part]
        try:
            doc = parse_xml(case.raw)
        except (ET.XMLSyntaxError, ValueError):
            continue
        if not schemas()[part].validate(doc):
            continue
        def bases(kind):
            result = [kind]
            declaration = schema.find(f"x:complexType[@name='{kind}']", XSD_NS)
            extension = declaration.find('.//x:extension', XSD_NS) if declaration is not None else None
            if extension is not None:
                result.extend(bases(extension.get('base').rsplit(':', 1)[-1]))
            return result
        def walk(item, kind):
            declarations = {f.get('name'): f for f in fields(schema, kind)}
            for child in item:
                name = local(child)
                declaration = declarations.get(name)
                if declaration is None:
                    continue
                if declaration.get('type') in catalog['enums']:
                    enum_cases[(declaration.get('type'), child.text)].add(case.identifier)
                for owner in bases(kind):
                    key = (owner, name)
                    if key in catalog['fields']:
                        field_cases[key].add(case.identifier)
                        samples.setdefault(key, (case, item.getroottree().getpath(child), declaration))
                walk(child, declaration.get('type', '').rsplit(':', 1)[-1])
        for item in doc:
            root_cases[(part, local(item))].add(case.identifier)
            walk(item, local(item))
    missing_fields = sorted(set(catalog['fields']) - set(field_cases))
    expected_roots = {(part, name) for part, names in catalog['roots'].items() for name in names}
    missing_roots = sorted(expected_roots - set(root_cases))
    return catalog, field_cases, root_cases, samples, missing_fields, missing_roots, enum_cases


def schema_mutations(samples):
    """逐字段检验 XSD 的必填、次数和词法约束；不收紧历史生产输入合同。"""
    rows = []
    for key, (case, path, declaration) in sorted(samples.items()):
        schema = schemas()[23 if case.footprint else 22]
        minimum, maximum = declaration.get('minOccurs', '1'), declaration.get('maxOccurs', '1')
        variants = []
        if int(minimum) > 0:
            variants.append(('required', lambda parent, selected: [parent.remove(c)
                             for c in list(parent) if c.tag == selected.tag]))
        if maximum == '1':
            variants.append(('maximum', lambda parent, selected: parent.insert(parent.index(selected), deepcopy(selected))))
        restriction = declaration.find('.//x:restriction', XSD_NS)
        kind = declaration.get('type') or (restriction.get('base', '') if restriction is not None else '')
        if kind.startswith('Enum'):
            variants.append(('enum', lambda parent, selected: setattr(selected, 'text', '__INVALID__')))
        if kind in ('xs:double', 'xs:float', 'xs:boolean'):
            variants.append(('lexical', lambda parent, selected: setattr(selected, 'text', '__INVALID__')))
        for mutation, apply in variants:
            doc = parse_xml(case.raw)
            selected = doc.xpath(path, namespaces={'d': ET.QName(doc).namespace}) if ':' in path else doc.xpath(path)
            # lxml 对默认命名空间生成 *[n] 路径，不依赖测试数据的 ID 或名称。
            if len(selected) != 1:
                raise AssertionError(f'字段见证路径不唯一: {key} {path}')
            apply(selected[0].getparent(), selected[0])
            if schema.validate(doc):
                raise AssertionError(f'标准结构反例意外通过: {key}/{mutation}')
            rows.append({'id': 'schema/' + '.'.join(key) + '/' + mutation,
                         'sourceCase': case.identifier, 'expected': 'xsd_reject', 'passed': True})
    return rows


def coverage_report(cases, results):
    catalog, field_cases, root_cases, samples, missing_fields, missing_roots, enum_cases = witnesses(cases)
    expected_enums = {(name, value) for name, values in catalog['enums'].items() for value in values}
    missing_enums = sorted(expected_enums - set(enum_cases))
    matrix = json.loads((FIXTURES / 'coverage-matrix.json').read_text(encoding='utf-8'))
    missing_cases = sorted(set(matrix['requiredCases']) - {case.identifier for case in cases})
    by_id = {row['id']: row for row in results}
    def states(ids):
        return sorted({by_id[i].get('conversion', 'not_run') for i in ids})
    report = {
        'meaning': '字段/根声明仅表示严格源见证；业务支持由每项角色案例和独立断言另行证明',
        'fieldCount': len(catalog['fields']), 'fieldWitnessCount': len(field_cases),
        'enumGroups': len(catalog['enums']), 'enumValues': len(expected_enums), 'enumWitnessCount': len(enum_cases),
        'rootDeclarationCount': sum(map(len, catalog['roots'].values())), 'rootWitnessCount': len(root_cases),
        'missingFields': ['.'.join(k) for k in missing_fields],
        'missingRoots': [f'{part}/{name}' for part, name in missing_roots],
        'missingEnums': [name + '/' + value for name, value in missing_enums],
        'missingCases': missing_cases,
        'caseMatrix': matrix,
        'enumerations': [{'enum': name, 'value': value, 'cases': sorted(enum_cases[(name, value)]),
                          'conversionStates': states(enum_cases[(name, value)])} for name, value in sorted(expected_enums)],
        'fields': [{'field': '.'.join(key), **catalog['fields'][key], 'cases': sorted(field_cases[key]),
                    'conversionStates': states(field_cases[key])} for key in sorted(catalog['fields'])],
        'roots': [{'part': part, 'type': name, 'cases': sorted(root_cases[(part, name)]),
                   'conversionStates': states(root_cases[(part, name)])}
                  for part, names in catalog['roots'].items() for name in names],
    }
    return report, schema_mutations(samples)
