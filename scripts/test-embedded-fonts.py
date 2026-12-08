"""以合成源验收内嵌字形，并篡改实际几何、完整字体参数和归属。"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from verify_disa_semantics import NS, read_tree, verify


def expression(node):
    return '(' + ' '.join(expression(n) for n in node) + ')' if isinstance(node, list) else json.dumps(str(node), ensure_ascii=False)


def source(fp=False, align='BottomLeft', mirror=False, angle=0, size=2, hole=False, styles='', face='polygon', extra=False, expansion=None):
    geometry = '<Rectangle><ID>r</ID><Position><X>0</X><Y>1</Y></Position><Width>1</Width><Height>1</Height></Rectangle>'
    geometry += '<Rectangle><ID>h</ID><Position><X>.2</X><Y>.8</Y></Position><Width>.4</Width><Height>.4</Height></Rectangle>'
    geometry += '<Polygon2D><ID>p</ID><Outline>r</Outline>' + ('<Hole>h</Hole>' if hole else '') + '</Polygon2D>'
    geometry += '<Donut><ID>d</ID><CenterPoint><X>.5</X><Y>.5</Y></CenterPoint><InnerRadius>.2</InnerRadius><OuterRadius>.5</OuterRadius></Donut>'
    geometry += '<LineSegment2D><ID>l</ID><StartPoint><X>.2</X><Y>.2</Y></StartPoint><EndPoint><X>.8</X><Y>.8</Y></EndPoint></LineSegment2D><Stroke><ID>k</ID><Curve>l</Curve><Width>.2</Width></Stroke>'
    geometry += '<Rectangle><ID>r2</ID><Position><X>1.2</X><Y>.7</Y></Position><Width>.3</Width><Height>.4</Height></Rectangle><Polygon2D><ID>p2</ID><Outline>r2</Outline></Polygon2D>'
    font = f'<FontDefinition><ID>f</ID><Align>{align}</Align>{styles}</FontDefinition>'
    shape = {'polygon': 'p', 'donut': 'd', 'stroke': 'k'}[face]
    subset = f'<FontSubsetting><ID>subset</ID><Text>字形 A</Text><FontDefinition>f</FontDefinition><Width>1.5</Width><Height>1</Height><FontShape>{shape}</FontShape>'
    subset += ('<FontShape>p2</FontShape>' if extra else '') + '</FontSubsetting>'
    text = f'<Text2D><ID>t</ID><Text>字形 A</Text><FontDefinition>f</FontDefinition><FontSize>{size}</FontSize><OriginPoint><X>3.2</X><Y>-2.1</Y></OriginPoint><Rotation>{angle}</Rotation><Mirror>{str(mirror).lower()}</Mirror></Text2D>'
    if expansion is not None:
        text = text.replace('</Text2D>', ''.join(f'<InvertedExpansion>{v}</InvertedExpansion>' for v in expansion) + '</Text2D>')
    role = '<FootprintText><ID>g</ID><Text>t</Text><Layer>TopSilkscreenLayer</Layer></FootprintText>' if fp else '<SymbolText><ID>g</ID><Text>t</Text><FillColor>224466FF</FillColor></SymbolText>'
    owner = '<Footprint><ID>root</ID><Name>glyph</Name><Shapes>g</Shapes></Footprint>' if fp else '<Symbol><ID>root</ID><Name>glyph</Name><SubPart><Name>1</Name><Shapes>g</Shapes></SubPart></Symbol>'
    return f'<root xmlns="{NS}">{geometry}{font}{subset}{text}{role}{owner}</root>'


def main():
    cli = Path(sys.argv[1]).resolve()
    passed = mutations = rejected = 0
    with tempfile.TemporaryDirectory(prefix='disa-embedded-font-') as tmp:
        directory = Path(tmp)
        def convert(raw, fp, options=()):
            src, out = directory / ('a.dfoo' if fp else 'a.dsym'), directory / ('a.gftp' if fp else 'a.gsym')
            out.unlink(missing_ok=True)
            src.write_text(raw, encoding='utf-8')
            run = subprocess.run([str(cli), 'convert', '--input', str(src), '--output', str(out), *options], capture_output=True, encoding='utf-8')
            return run, json.loads(run.stdout), src, out
        cases = [dict(align=a, mirror=m, angle=.7) for a in ('TopLeft', 'TopCenter', 'TopRight', 'CenterLeft', 'Center', 'CenterRight', 'BottomLeft', 'BottomCenter', 'BottomRight') for m in (False, True)]
        cases += [dict(hole=True), dict(face='donut'), dict(face='stroke'), dict(hole=True, extra=True), dict(size=100),
                  dict(expansion=(.1, .2, .3, .4)), dict(expansion=(-.15, -.1, -.2, -.15), hole=True),
                  dict(expansion=(-.15, .1, .3, -.2), mirror=True, angle=.7),
                  dict(styles='<CharSpace>.2</CharSpace><LineSpace>.3</LineSpace><Weight>523</Weight><Underline>true</Underline><Overline>true</Overline><Strikenout>true</Strikenout><Width>1.3</Width><Italic>true</Italic><FontFamily>custom</FontFamily>')]
        for fp in (False, True):
            for i, options in enumerate(cases):
                run, status, src, out = convert(source(fp, **options), fp)
                assert run.returncode == 0 and status['ok'], (fp, i, status)
                try:
                    assert verify(out, [src])['ok'], (fp, i)
                except ValueError as error:
                    raise ValueError(f'字形用例 {fp=} {i=} {options}: {error}') from error
                passed += 1
            tree = read_tree(out)
            root = tree if fp else next(n for n in tree if isinstance(n, list) and n[0] == 'symbol')
            props = [p for p in root if isinstance(p, list) and p[0] == 'property' and '/EmbeddedFont/' in p[1]]
            assert bool(props) == fp, '嵌入字形的源参数属性只由GFTP保留'
            for key in [p[1] for p in props] + ['remove', 'move', 'duplicate', 'layer']:
                changed = copy.deepcopy(tree)
                owner = changed if fp else next(n for n in changed if isinstance(n, list) and n[0] == 'symbol')
                if key.startswith('DISA.'):
                    next(n for n in owner if isinstance(n, list) and n[0] == 'property' and n[1] == key)[2] += 'changed'
                else:
                    container = owner if fp else next(n for n in owner if isinstance(n, list) and n[0] == 'symbol')
                    glyph = next(n for n in container if isinstance(n, list) and n[0] in ('polyline', 'zone', 'fp_poly'))
                    if key == 'remove': container.remove(glyph)
                    elif key == 'duplicate': container.append(copy.deepcopy(glyph))
                    elif key == 'layer' and fp: next(n for n in glyph if isinstance(n, list) and n[0] == 'subclass')[2] = '196'
                    else:
                        pending = [glyph]
                        while pending:
                            n = pending.pop()
                            if n[0] in ('xy', 'start'):
                                n[1] = str(float(n[1]) + .15)
                                break
                            pending.extend(c for c in n if isinstance(c, list))
                out.write_text(expression(changed), encoding='utf-8')
                try: verify(out, [src])
                except ValueError: mutations += 1
                else: raise AssertionError('未检出字形篡改: ' + key)
            variants = [source(fp, expansion=(0, 0, 0, 0)).replace('<Width>1.5</Width>', '<Width>1</Width>'),
                        source(fp, extra=True).replace('<X>1.2</X>', '<X>.7</X>'),
                        source(fp).replace('<Shapes>g</Shapes>', '<Shapes>g</Shapes><Shapes>g</Shapes>'),
                        source(fp, face='stroke').replace('<Curve>l</Curve>', '<Curve>c</Curve>').replace('</root>',
                         '<Arc2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius><StartAngle>0</StartAngle><EndAngle>4</EndAngle></Arc2D></root>')]
            if not fp:
                variants += [source().replace('224466FF', '22446600'),
                             source().replace('</SubPart>', '</SubPart><SubPart><Name>2</Name><Shapes>g</Shapes></SubPart>')]
            for variant, raw in enumerate(variants):
                run, status, src, out = convert(raw, fp)
                assert run.returncode == 0 and status['ok'], status
                try: assert verify(out, [src])['ok']
                except ValueError as error: raise ValueError(f'{fp=} {variant=}: {error}') from error
                passed += 1
            tiny_hole = source(fp, hole=True).replace('<Width>.4</Width>', '<Width>.0004</Width>').replace('<Height>.4</Height>', '<Height>.0004</Height>')
            run, status, src, out = convert(tiny_hole, fp)
            assert run.returncode == 0 and verify(out, [src])['ok'], status
            passed += 1
            run, status, src, out = convert(tiny_hole.replace('<Hole>h</Hole>', ''), fp)
            assert run.returncode == 0, status
            src.write_text(tiny_hole, encoding='utf-8')
            try: verify(out, [src])
            except ValueError: mutations += 1
            else: raise AssertionError('未检出小于轮廓误差界的内洞被填平')
            unmatched = source(fp, styles='<Underline>true</Underline>').replace('</root>',
                '<Text2D><ID>u</ID><Text>unmatched</Text><FontDefinition>f</FontDefinition><FontSize>1</FontSize></Text2D>' +
                ('<FootprintText><ID>v</ID><Text>u</Text><Layer>TopSilkscreenLayer</Layer></FootprintText>' if fp else
                 '<SymbolText><ID>v</ID><Text>u</Text></SymbolText>') + '</root>').replace('<Shapes>g</Shapes>', '<Shapes>g</Shapes><Shapes>v</Shapes>')
            failures = [(source(fp).replace('<Width>1.5</Width>', '<Width>0</Width>'), (), 'INVALID_DISA_GEOMETRY'),
                        (source(fp).replace('<FontShape>p</FontShape>', '<FontShape>missing</FontShape>'), (), None),
                        (source(fp).replace('<Mirror>false</Mirror>', '<Mirror>false</Mirror><InvertedExpansion>-.1</InvertedExpansion>'), (), 'INVALID_DISA_CARDINALITY'),
                        (unmatched, (), 'TARGET_SEMANTICS_UNCONFIRMED'),
                        (source(fp, expansion=(-10, -10, -10, -10)), (), 'TARGET_SEMANTICS_UNCONFIRMED'),
                        (source(fp, face='donut'), ('--max-curve-segments', '1'), 'RESOURCE_LIMIT_EXCEEDED')]
            for raw, options, code in failures:
                run, status, src, out = convert(raw, fp, options)
                assert run.returncode != 0 and not status['ok'] and not out.exists(), status
                assert code is None or any(d['code'] == code and d['severity'] == 'blocking' for d in status['diagnostics']), status
                rejected += 1
    print(json.dumps(dict(passed=passed, tamperingDetected=mutations, rejected=rejected)))


if __name__ == '__main__':
    main()
