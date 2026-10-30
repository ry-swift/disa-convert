"""复合图片Source并集、孔洞、原生层及拒绝变换的合成验收。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from fidelity_image_cases import image_source, _targets
from verify_disa_semantics import verify, read_tree
from verify_pad_fields import children, one


def expression(node):
    return '(' + ' '.join(expression(n) for n in node) + ')' if isinstance(node, list) else json.dumps(str(node), ensure_ascii=False)


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = rejected = tampered = 0
    with tempfile.TemporaryDirectory(prefix='disa-image-union-') as tmp:
        src, out = Path(tmp) / 'a.dfoo', Path(tmp) / 'a.gftp'
        def run(raw):
            src.write_text(raw, encoding='utf-8'); out.unlink(missing_ok=True)
            result = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out)], capture_output=True, encoding='utf-8')
            return result, json.loads(result.stdout)
        for layer in ('TopSilkscreenLayer', 'TopLayer', 'DocumentLayer'):
            base = image_source(layer)
            duplicate = base.replace('<Source>face</Source>', '<Source>face</Source><Source>face</Source>')
            partial = base.replace('<Source>face</Source>', '<Source>face</Source><Source>p2</Source>')
            partial = partial.replace('</root>', '<Rectangle><ID>r2</ID><Position><X>1.5</X><Y>3.3</Y></Position><Width>1</Width><Height>1</Height></Rectangle><Polygon2D><ID>p2</ID><Outline>r2</Outline></Polygon2D></root>')
            donut = base.replace('<Source>face</Source>', '<Source>d</Source>').replace('<Width>4</Width>', '<Width>3</Width>', 1)
            donut = donut.replace('</root>', '<Donut><ID>d</ID><CenterPoint><X>2.5</X><Y>2.5</Y></CenterPoint><OuterRadius>1.5</OuterRadius><InnerRadius>.4</InnerRadius></Donut></root>')
            for raw in (duplicate, partial, donut):
                result, status = run(raw)
                assert result.returncode == 0, status
                assert verify(out, [src])['ok']
                passed += 1
                original = read_tree(out)
                for mode in ('remove', 'duplicate', 'move', 'layer'):
                    tree = copy.deepcopy(original)
                    piece = _targets(tree)[0]
                    if mode == 'remove': tree.remove(piece)
                    elif mode == 'duplicate': tree.append(copy.deepcopy(piece))
                    elif mode == 'layer': one(piece, 'layer' if piece[0] == 'fp_poly' else 'subclass')[1] = 'wrong'
                    else:
                        points = children(one(piece, 'pts'), 'xy') if piece[0] == 'fp_poly' else [one(line, field) for line in children(one(piece, 'boundary'), 'line') for field in ('start', 'end')]
                        for p in points: p[1] = str(float(p[1]) + .2)
                    out.write_text(expression(tree), encoding='utf-8')
                    try: verify(out, [src])
                    except ValueError: tampered += 1
                    else: raise AssertionError(f'未检出图片篡改 {layer}/{mode}')
            for field in ('Mirror', 'KeepRatio'):
                result, status = run(partial.replace(f'<{field}>false</{field}>', f'<{field}>true</{field}>'))
                assert result.returncode != 0 and not out.exists(), status
                assert any(d['code'] == 'TARGET_SEMANTICS_UNCONFIRMED' for d in status['diagnostics']), status
                rejected += 1
    print(json.dumps(dict(passed=passed, tamperingDetected=tampered, rejected=rejected)))


if __name__ == '__main__': main()
