"""缺失附件告警并保留占位框；非法源仍阻断且保护已有输出。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import children, one, read_tree, verify


def expression(node):
    return '(' + ' '.join(map(expression, node)) + ')' if isinstance(node, list) else json.dumps(node, ensure_ascii=False)


def main():
    cli = Path(sys.argv[1]).resolve()
    base = ('<root xmlns="http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage">'
        '<Rectangle><ID>b</ID><Width>2</Width><Height>1</Height></Rectangle>'
        '<SymbolAttachment><ID>a</ID><Board>b</Board><Source>{source}</Source><Mirror>false</Mirror><KeepRatio>true</KeepRatio></SymbolAttachment>'
        '<Symbol><ID>s</ID><Name>attachment</Name><SubPart><Name>1</Name><Shapes>a</Shapes></SubPart></Symbol></root>')
    with tempfile.TemporaryDirectory(prefix='disa-attachment-') as directory:
        source, output = Path(directory) / 'input.dsym', Path(directory) / 'output.gsym'

        def convert(raw):
            source.write_text(raw, encoding='utf-8')
            process = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                     capture_output=True, text=True, encoding='utf-8', timeout=60)
            assert source.read_text(encoding='utf-8') == raw
            return process.returncode, json.loads(process.stdout)

        for payload, repeated in (('blob:missing', False), ('blob:missing', True),
                                  ('data:image/png;base64,AA==', False),
                                  ('data:application/octet-stream;base64,AAECA/8=', False),
                                  ('data:application/octet-stream;base64,AAEC\n A/8=', False)):
            raw = base.format(source=payload)
            if repeated:
                raw = raw.replace('</Symbol>', '<SubPart><Name>2</Name><Shapes>a</Shapes></SubPart></Symbol>')
            status, result = convert(raw)
            assert status == 0 and result['ok'] and verify(output, [source])['ok'], result
            unresolved = [d for d in result['diagnostics'] if d['code'] == 'ATTACHMENT_SOURCE_UNRESOLVED']
            assert len(unresolved) == int(payload.startswith('blob:')), result
            assert all(d['severity'] == 'warning' and d['category'] == 'parser' and
                       '$.SymbolAttachment[0].Source[0]' in d['message'] and
                       '仅输出Board占位边框' in d['message'] and '无法恢复' in d['message'] for d in unresolved), result
            assert any(d['code'] == 'GSYM_METADATA_PRESERVED' and 'Attachment=' in d['message']
                       for d in result['diagnostics']), result
            placeholders = [d for d in result['diagnostics'] if d['code'] == 'SYMBOL_ATTACHMENT_PLACEHOLDER']
            assert len(placeholders) == (2 if repeated else 1) and all(
                d['severity'] == 'warning' and '仅输出Board占位边框' in d['message'] and
                '布局元数据由GSYM隐藏属性保留' in d['message'] and '内容未渲染' in d['message']
                for d in placeholders), result
            original = read_tree(output)
            owner = children(original, 'symbol')[0]
            assert {p[1] for p in children(owner, 'property') if not p[1].startswith('DISA.Semantics/')} == {'Reference', 'Value', 'Footprint', 'Datasheet'}
            assert next(p[2] for p in children(owner, 'property') if p[1].endswith('/SymbolAttachment/a/Source')) == payload
            for field in ('start', 'end'):
                changed = copy.deepcopy(original)
                unit = children(children(changed, 'symbol')[0], 'symbol')[0]
                one(children(unit, 'rectangle')[0], field)[1] = '8'
                output.write_text(expression(changed), encoding='utf-8')
                try: verify(output, [source])
                except ValueError: pass
                else: raise AssertionError('未检出附件占位框坐标/尺寸篡改')
            for suffix in ('Source', 'Mirror', 'KeepRatio', 'Board', 'Board/Width', 'Target'):
                changed = copy.deepcopy(original)
                prop = next(p for p in children(children(changed, 'symbol')[0], 'property')
                            if p[1] == 'DISA.Semantics/SymbolAttachment/a/' + suffix)
                prop[2] += '-tampered'
                output.write_text(expression(changed), encoding='utf-8')
                try: verify(output, [source])
                except ValueError: pass
                else: raise AssertionError('未检出附件源内容/布局/归属篡改: ' + suffix)
            output.unlink()

        invalid = [(base.format(source=payload), code) for payload, code in (
            ('blob:', 'INVALID_DISA_BLOB'), ('blob: \t\n', 'INVALID_DISA_BLOB'),
            ('data:image/png;base64,@@@', 'INVALID_DISA_BLOB'),
            ('data:image/png;base64,AB==', 'INVALID_DISA_BLOB'),
            ('data:image;base64,AA==', 'INVALID_DISA_BLOB'),
            ('https://example.test/a.png', 'INVALID_DISA_BLOB'),
            ('blob:' + 'x' * (1024 * 1024), 'RESOURCE_LIMIT_EXCEEDED'))]
        valid_blob = base.format(source='blob:missing')
        invalid.extend((valid_blob.replace(before, after), code) for before, after, code in (
            ('<Board>b</Board>', '<Board>missing</Board>', 'MISSING_OBJECT_REFERENCE'),
            ('<Board>b</Board>', '<Board>s</Board>', 'INVALID_DISA_REFERENCE_TYPE'),
            ('<Source>blob:missing</Source>', '', 'INVALID_DISA_CARDINALITY'),
            ('<Source>blob:missing</Source>', '<Source>blob:missing</Source><Source>blob:other</Source>',
             'INVALID_DISA_CARDINALITY'),
            ('<Source>blob:missing</Source>', '<Source><Nested>blob:missing</Nested></Source>', 'INVALID_DISA_SCALAR'),
            ('<Mirror>false</Mirror>', '<Mirror>yes</Mirror>', 'INVALID_DISA_BOOLEAN'),
            ('<KeepRatio>true</KeepRatio>', '<KeepRatio>yes</KeepRatio>', 'INVALID_DISA_BOOLEAN'),
            ('<Width>2</Width>', '<Width>-2</Width>', 'INVALID_DISA_GEOMETRY')))
        for raw, code in invalid:
            for existing in (False, True):
                if existing:
                    output.write_bytes(b'KEEP')
                status, result = convert(raw)
                assert status == 1 and not result['ok'], result
                assert not result['artifacts'] and not result['outputFiles'], result
                assert any(d['code'] == code and d['severity'] == 'blocking' for d in result['diagnostics']), result
                if existing:
                    assert output.read_bytes() == b'KEEP', '拒绝转换不得覆盖已有文件'
                    output.unlink()
                else:
                    assert not output.exists(), '拒绝转换不得创建目标文件'
                assert set(Path(directory).iterdir()) == {source}, '拒绝转换不得遗留临时产物'

        unused = ('<SymbolAttachment><ID>unused</ID><Board>b</Board><Source>blob:missing</Source>'
                  '<Mirror>false</Mirror><KeepRatio>true</KeepRatio></SymbolAttachment>')
        status, result = convert(valid_blob.replace('<Symbol>', unused + '<Symbol>'))
        assert status == 0 and result['ok'] and verify(output, [source])['ok'], result
        unresolved = [d for d in result['diagnostics'] if d['code'] == 'ATTACHMENT_SOURCE_UNRESOLVED']
        assert len(unresolved) == 2 and all(d['severity'] == 'warning' and d['category'] == 'parser'
                                           for d in unresolved), result
        for index in range(2):
            assert sum(f'$.SymbolAttachment[{index}].Source[0]' in d['message'] for d in unresolved) == 1, result
        assert sum(d['code'] == 'SYMBOL_ATTACHMENT_PLACEHOLDER' for d in result['diagnostics']) == 1, result
        output.unlink()

        batch = Path(directory) / 'batch'
        batch.mkdir()
        originals = [batch / name for name in ('a.dsym', 'b.dsym')]
        for path in originals:
            path.write_text(valid_blob, encoding='utf-8')
        process = subprocess.run([str(cli), 'convert', '--input', str(batch), '--output', str(output)],
                                 capture_output=True, text=True, encoding='utf-8', timeout=60)
        result = json.loads(process.stdout)
        assert process.returncode == 0 and result['ok'] and verify(output, originals)['ok'], result
        unresolved = [d for d in result['diagnostics'] if d['code'] == 'ATTACHMENT_SOURCE_UNRESOLVED']
        assert len(unresolved) == 2 and all(d['severity'] == 'warning' and d['category'] == 'parser'
                                           for d in unresolved), result
        for path in originals:
            assert path.read_text(encoding='utf-8') == valid_blob
            assert sum(d['message'].startswith(path.name + ': ') and
                       '$.SymbolAttachment[0].Source[0]' in d['message'] for d in unresolved) == 1, result
        assert 'blob:missing' in output.read_text(encoding='utf-8')
    print('附件blob/Data URL源信息与占位回读、逐源告警、源/布局/归属篡改及非法源写盘保护通过')


if __name__ == '__main__':
    main()
