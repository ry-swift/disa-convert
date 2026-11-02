"""附件占位图保留且载荷不混入属性；缺失/非法内容仍阻断。"""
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
        for payload, code in (('blob:missing', 'ATTACHMENT_SOURCE_UNRESOLVED'),
                              ('data:image/png;base64,@@@', 'INVALID_DISA_BLOB'),
                              ('https://example.test/a.png', 'INVALID_DISA_BLOB')):
            raw = base.format(source=payload)
            source.write_text(raw, encoding='utf-8')
            process = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                     capture_output=True, text=True, encoding='utf-8')
            result = json.loads(process.stdout)
            assert process.returncode == 1 and not result['ok'] and not output.exists(), result
            assert any(d['code'] == code for d in result['diagnostics']), result
            assert source.read_text(encoding='utf-8') == raw
        raw = base.format(source='data:image/png;base64,AA==')
        source.write_text(raw, encoding='utf-8')
        process = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                 capture_output=True, text=True, encoding='utf-8')
        result = json.loads(process.stdout)
        assert process.returncode == 0 and verify(output, [source])['ok'], result
        assert any(d['code'] == 'GSYM_METADATA_NOT_EXPORTED' and 'Attachment=' in d['message']
                   for d in result['diagnostics']), result
        placeholders = [d for d in result['diagnostics'] if d['code'] == 'SYMBOL_ATTACHMENT_PLACEHOLDER']
        assert placeholders and all(d['severity'] == 'warning' and '仅输出Board占位边框' in d['message'] and
            '附件载荷和布局元数据未写入GSYM' in d['message'] and '内容未渲染' in d['message']
            for d in placeholders), result
        original = read_tree(output)
        owner = children(original, 'symbol')[0]
        assert {p[1] for p in children(owner, 'property')} == {'Reference', 'Value', 'Footprint', 'Datasheet'}
        assert 'data:image/png' not in output.read_text(encoding='utf-8')
        for field in ('start', 'end'):
            changed = copy.deepcopy(original)
            unit = children(children(changed, 'symbol')[0], 'symbol')[0]
            one(children(unit, 'rectangle')[0], field)[1] = '8'
            output.write_text(expression(changed), encoding='utf-8')
            try: verify(output, [source])
            except ValueError: pass
            else: raise AssertionError('未检出附件占位框坐标/尺寸篡改')
    print('附件占位/载荷省略正例、两项几何篡改及三项非法内容阻断通过')


if __name__ == '__main__':
    main()
