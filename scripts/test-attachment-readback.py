"""缺失附件内容和非法内嵌内容不能产生替代产物。"""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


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
    print('附件缺失及非法内容保持明确阻塞，无替代文件')


if __name__ == '__main__':
    main()
