"""严格 DISA 源、角色场景及独立回读门禁；目标未验收绝不计为完整支持。"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from standard_cases import positive_cases
from standard_checks import negative_cases, tamper_check
from standard_coverage import coverage_report
from standard_expectations import allowed_pending, pending_patterns, self_test as check_pending_contracts
from standard_schema import check_sources, parse_xml, schemas, self_test
from verify_disa_semantics import verify


def run(cli, source, target, options=()):
    process = subprocess.run([str(cli), 'convert', '--input', str(source), '--output', str(target), *options],
                             capture_output=True, encoding='utf-8', timeout=120)
    status = json.loads(process.stdout)
    if status.get('schemaVersion') != '2.0' or status.get('exitCode') != process.returncode:
        raise AssertionError('stdout 2.0 进程合同不一致')
    return process, status


def execute_case(cli, case, directory, index):
    row = {'id': case.identifier, 'clause': case.clause, 'role': case.role,
           'expectation': case.expectation, 'limitation': case.limitation,
           'sourceSha256': hashlib.sha256(case.raw).hexdigest(),
           'sourceSchema': 'not_run', 'conversion': 'not_run', 'independentReadback': 'not_run',
           'genesisImport': 'not_run', 'genesisBehavior': 'not_run'}
    source = directory / (f'{index}.dfoo' if case.footprint else f'{index}.dsym')
    output = directory / (f'{index}.gftp' if case.footprint else f'{index}.gsym')
    try:
        schemas()[23 if case.footprint else 22].assertValid(parse_xml(case.raw))
        row['sourceSchema'] = 'passed'
        source.write_bytes(case.raw)
        process, status = run(cli, source, output)
        diagnostics = status.get('diagnostics', [])
        codes = sorted({d['code'] for d in diagnostics if d['severity'] == 'blocking'})
        row['blockingCodes'] = codes
        blocking = [d for d in diagnostics if d['severity'] == 'blocking']
        row['blockingDiagnostics'] = blocking
        row['expectedBlockingPatterns'] = pending_patterns(case)
        if process.returncode != 0:
            if status.get('ok') or output.exists() or status.get('artifacts') or status.get('outputFiles'):
                raise AssertionError('失败转换仍发布产物或声明成功')
            if not allowed_pending(case, blocking):
                raise AssertionError('非预期阻断: ' + json.dumps(diagnostics, ensure_ascii=False))
            row['conversion'] = 'known_unimplemented'
            return row
        if not status.get('ok') or not output.is_file() or codes:
            raise AssertionError('转换成功状态与产物不一致')
        row['conversion'] = 'passed'
        result = verify(output, [source])
        if not result.get('ok'):
            raise AssertionError('独立回读失败: ' + str(result))
        row['independentReadback'] = 'passed'
        row['targetSha256'] = hashlib.sha256(output.read_bytes()).hexdigest()
        row['tamperDetection'] = tamper_check(output, source, case.role)
        row['warnings'] = sorted({d['code'] for d in diagnostics if d['severity'] == 'warning'})
    except Exception as error:
        row['failure'] = f'{type(error).__name__}: {error}'
    return row


def execute_negatives(cli, directory):
    rows = []
    for index, (name, raw, options, expected_codes) in enumerate(negative_cases()):
        source, output = directory / f'negative-{index}.dsym', directory / f'negative-{index}.gsym'
        source.write_bytes(raw)
        row = {'id': 'safety/' + name, 'passed': False}
        try:
            process, status = run(cli, source, output, options)
            codes = {d['code'] for d in status['diagnostics'] if d['severity'] == 'blocking'}
            if not process.returncode or status.get('ok') or output.exists() or status.get('artifacts') or status.get('outputFiles'):
                raise AssertionError('非法源或资源反例没有阻断')
            if not expected_codes <= codes:
                raise AssertionError(f'错误分类漂移: {sorted(codes)}')
            row.update(passed=True, blockingCodes=sorted(codes))
        except Exception as error:
            row['failure'] = f'{type(error).__name__}: {error}'
        rows.append(row)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cli', type=Path)
    parser.add_argument('--report', type=Path)
    parser.add_argument('--require-complete', action='store_true')
    args = parser.parse_args()
    self_test()
    source_manifest = check_sources()
    cases = positive_cases()
    check_pending_contracts(cases)
    with tempfile.TemporaryDirectory(prefix='disa-standard-conformance-') as scratch:
        directory = Path(scratch)
        results = [execute_case(args.cli.resolve(), case, directory, i) for i, case in enumerate(cases)]
        negatives = execute_negatives(args.cli.resolve(), directory)
    coverage, grammar = coverage_report(cases, results)
    unexpected = [row for row in results + negatives if 'failure' in row]
    missing = coverage['missingFields'] + coverage['missingRoots'] + coverage['missingEnums'] + coverage['missingCases']
    unresolved = [row['id'] for row in results if row['conversion'] == 'known_unimplemented']
    # 目标验证是独立证据，不能由本方生成与本方回读推定为 passed。
    pending_evidence = ['Genesis 导入、保存重开、电气连接、编辑联动及制造行为尚未验证',
                        '图片拟合、孔阵列锚点、多Shape重叠及具体内层解释仍需闭合',
                        '未提供字形或真实字体资源的字形保真不能由合成字体代替']
    checks_ok = not unexpected and not missing
    complete = checks_ok and not unresolved and not pending_evidence and all(
        row['genesisImport'] == 'passed' and row['genesisBehavior'] == 'passed' for row in results)
    summary = {'ok': checks_ok, 'complete': complete,
               'cases': len(cases), 'convertedAndReadBack': sum(r['independentReadback'] == 'passed' for r in results),
               'knownUnimplemented': len(unresolved), 'unexpectedFailures': len(unexpected),
               'fields': coverage['fieldWitnessCount'], 'rootDeclarations': coverage['rootWitnessCount'],
               'enumValues': coverage['enumWitnessCount'], 'schemaNegativeCases': len(grammar),
               'safetyNegativeCases': len(negatives), 'missingCoverage': missing,
               'targetEvidence': 'not_available'}
    report = {'summary': summary, 'sources': source_manifest, 'coverage': coverage,
              'cases': results, 'schemaNegativeCases': grammar, 'safetyNegativeCases': negatives,
              'unresolved': unresolved, 'pendingEvidence': pending_evidence,
              'externalChecks': [
                  {'scope': '引用循环、错误拓扑、工作预算、输出预算及路径别名',
                   'entry': 'CTest：现有 source_constraints / XML / CLI / fidelity 安全测试', 'status': 'not_run'},
                  {'scope': '全量真实语料及14DSYM/BUSPCI', 'entry': 'scripts/verify-forward-corpus.py', 'status': 'not_run'},
                  {'scope': 'Genesis显示、连接、编辑和制造行为', 'entry': '目标软件验收', 'status': 'not_run'}]}
    if args.report:
        args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(summary, ensure_ascii=False))
    for row in unexpected:
        print(row['id'] + ': ' + row['failure'], file=sys.stderr)
    if not summary['ok']:
        return 1
    return 2 if args.require_complete and not complete else 0


if __name__ == '__main__':
    raise SystemExit(main())
