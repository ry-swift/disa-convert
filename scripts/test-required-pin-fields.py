"""必需 Pin 源字段：逐字段拒绝、未引用对象、写盘保护与独立回读回归。"""
import copy
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

sys.dont_write_bytecode = True
from verify_disa_semantics import verify


FIELDS = ('ElectricalType', 'Location', 'PinLength', 'Rotation')
EMPTY_CODES = {'ElectricalType': 'INVALID_DISA_ENUM', 'Location': 'INVALID_DISA_GEOMETRY',
               'PinLength': 'INVALID_DISA_NUMBER', 'Rotation': 'INVALID_DISA_NUMBER'}
INVALID_CODES = {'ElectricalType': 'INVALID_DISA_ENUM', 'Location': 'INVALID_DISA_NUMBER',
                 'PinLength': 'INVALID_DISA_GEOMETRY', 'Rotation': 'INVALID_DISA_GEOMETRY'}


def fixture(active):
    path = Path(__file__).resolve().parents[1] / 'cpp/tests/fixtures/standard-symbol.dsym'
    root = ET.fromstring(path.read_text(encoding='utf-8'))
    namespace = root.tag[1:].split('}')[0]
    for node in root.iter():
        node.tag = node.tag.rsplit('}', 1)[-1]
    root.set('xmlns', namespace)
    if not active:
        part = root.find('Symbol/SubPart')
        part.remove(next(node for node in part.findall('Shapes') if node.text == 'p'))
    return root


def invalid_source(base, field, mode):
    root = copy.deepcopy(base)
    pin = root.find('Pin')
    node = pin.find(field)
    if mode == 'missing':
        pin.remove(node)
        code = 'MISSING_REQUIRED_DISA_FIELD'
    elif mode in ('empty', 'whitespace'):
        node.clear()
        node.text = ' \t\n' if mode == 'whitespace' else None
        code = EMPTY_CODES[field]
    elif mode == 'duplicate':
        pin.append(copy.deepcopy(node))
        code = 'INVALID_DISA_CARDINALITY'
    else:
        if field == 'Location':
            node.find('X').text = 'nan'
        else:
            node.text = {'ElectricalType': 'invented', 'PinLength': '-1', 'Rotation': '7'}[field]
        code = INVALID_CODES[field]
    return root, code


def main():
    cli = Path(sys.argv[1]).resolve()
    rejected = positive = 0
    with tempfile.TemporaryDirectory(prefix='disa-required-pin-') as temporary:
        directory = Path(temporary)
        source, output = directory / 'source.dsym', directory / 'target.gsym'

        def convert(root):
            content = ET.tostring(root, encoding='unicode')
            source.write_text(content, encoding='utf-8')
            run = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(output)],
                                 capture_output=True, text=True, encoding='utf-8', timeout=60)
            assert source.read_text(encoding='utf-8') == content, '转换不得改动源文件'
            return run.returncode, json.loads(run.stdout)

        def assert_rejected(root, code, field, mode, valid_output):
            nonlocal rejected
            for existing in (False, True):
                if existing:
                    output.write_bytes(b'KEEP')
                status, document = convert(root)
                assert status == 1 and not document['ok'], document
                assert not document['artifacts'] and not document['outputFiles'], document
                blocking = [d for d in document['diagnostics'] if d['severity'] == 'blocking']
                assert any(d['code'] == code for d in blocking), (field, mode, document)
                if mode == 'missing':
                    assert any(d['code'] == code and field in d['message'] for d in blocking), document
                else:
                    assert all(d['code'] != 'MISSING_REQUIRED_DISA_FIELD' for d in blocking), document
                if existing:
                    assert output.read_bytes() == b'KEEP', '拒绝转换不得覆盖已有文件'
                    output.unlink()
                else:
                    assert not output.exists(), '拒绝转换不得创建目标文件'
                assert set(directory.iterdir()) == {source}, '拒绝转换不得遗留临时产物'
            # 使用同一对象图的合法产物，避免因目标无效而掩盖源字段缺陷。
            output.write_bytes(valid_output)
            try:
                verify(output, [source])
            except ValueError:
                pass
            else:
                raise AssertionError('独立回读未拒绝: ' + field + '/' + mode)
            output.unlink()
            rejected += 1

        for active in (True, False):
            base = fixture(active)
            status, document = convert(base)
            assert status == 0 and document['ok'] and verify(output, [source])['ok'], document
            valid_output = output.read_bytes()
            output.unlink()
            for field in FIELDS:
                for mode in ('missing', 'empty', 'whitespace', 'invalid', 'duplicate'):
                    root, code = invalid_source(base, field, mode)
                    assert_rejected(root, code, field, mode, valid_output)
            for length in ('0', '1e-9'):
                for rotation in (-math.tau, 0, math.tau):
                    root = copy.deepcopy(base)
                    root.find('Pin/PinLength').text = length
                    root.find('Pin/Rotation').text = str(rotation)
                    status, document = convert(root)
                    assert status == 0 and document['ok'] and verify(output, [source])['ok'], document
                    if length == '0':
                        assert any(d['code'] == 'DISA_ZERO_LENGTH_PIN' and d['severity'] == 'warning'
                                   for d in document['diagnostics']), document
                    output.unlink()
                    positive += 1
    print(json.dumps({'rejectedSources': rejected, 'writeProtectionChecks': rejected * 2,
                      'independentReadbackRejections': rejected, 'validBoundarySources': positive}))


if __name__ == '__main__':
    main()
