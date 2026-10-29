"""逐源交付真实语料、独立回读和清单；原始 XML 始终只读。"""
from __future__ import annotations

import argparse
from collections import Counter
from concurrent.futures import ProcessPoolExecutor, as_completed
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time

sys.dont_write_bytecode = True
from verify_disa_semantics import verify, xml_root


def digest(path):
    result = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            result.update(chunk)
    return result.hexdigest()


def write_json(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')


def cli_path(path):
    value = str(path.resolve())
    # MSVC/MinGW文件流需要显式扩展路径；源文件名仍完整保留在交付目录中。
    if os.name == 'nt' and not value.startswith('\\\\?\\'):
        return '\\\\?\\UNC\\' + value[2:] if value.startswith('\\\\') else '\\\\?\\' + value
    return value


def normal_path(value):
    return Path('\\\\' + value[8:] if value.startswith('\\\\?\\UNC\\') else
                value[4:] if value.startswith('\\\\?\\') else value)


def convert_one(task):
    cli, source_root, destination, relative, source_hash = task
    source = Path(source_root) / relative
    output = Path(destination) / 'files' / relative
    output.mkdir(parents=True, exist_ok=False)
    row = {'source': relative, 'sha256': source_hash, 'kind': source.suffix.lower(),
           'generation': 'failed', 'readback': 'not_run', 'outputs': [], 'attempts': []}
    started = time.monotonic()
    try:
        if digest(source) != source_hash:
            raise ValueError('输入在运行中发生改变')
        for segments in (4096, 65536):
            process = subprocess.run([cli, 'convert', '--input', cli_path(source), '--format', 'auto',
                '--output', cli_path(output), '--max-curve-segments', str(segments)],
                capture_output=True, text=True, encoding='utf-8', timeout=180)
            document = json.loads(process.stdout)
            write_json(output / ('stdout-' + str(segments) + '.json'), document)
            if document.get('schemaVersion') != '2.0' or document.get('exitCode') != process.returncode:
                raise ValueError('stdout schema或退出码不一致')
            row['attempts'].append({'segments': segments, 'exitCode': process.returncode})
            row['diagnostics'] = document.get('diagnostics', [])
            blocked = [d for d in row['diagnostics'] if d.get('severity') == 'blocking']
            if process.returncode == 0 and document.get('ok') is True:
                break
            if not blocked or any(d['code'] != 'RESOURCE_LIMIT_EXCEEDED' or
                                  not any(term in d.get('message', '') for term in ('分段', '段数')) for d in blocked):
                break
        if process.returncode == 0 and document.get('ok') is True:
            if blocked:
                raise ValueError('成功状态包含阻塞诊断')
            files = [Path(p) for p in document.get('outputFiles', [])]
            roots = xml_root(source)
            count = 1 if source.suffix.lower() == '.dsym' else len(roots.findall('Footprint'))
            if not count or len(files) != count or len(set(files)) != count:
                raise ValueError('产物数量与原始XML不一致')
            for path in files:
                if not normal_path(str(path.resolve())).is_relative_to(output.resolve()) or not path.is_file():
                    raise ValueError('产物路径越界或文件不存在')
                row['outputs'].append({'path': normal_path(str(path)).relative_to(destination).as_posix(),
                    'sha256': digest(path), 'bytes': path.stat().st_size})
            row['generation'] = 'passed'
            row['readback'] = 'failed'
            for path in files:
                verify(path, [source])
            row['readback'] = 'passed'
        else:
            row['generation'] = 'blocked'
        row['sourceUnchanged'] = digest(source) == source_hash
        if not row['sourceUnchanged']:
            raise ValueError('输入摘要在转换后不一致')
    except Exception as error:
        row['error'] = str(error)
    row['compatibilityRules'] = sorted({d['code'] for d in row.get('diagnostics', [])
                                       if d.get('severity') == 'warning'})
    row['seconds'] = round(time.monotonic() - started, 3)
    write_json(output / 'result.json', row)
    return row


def run(cli, source_root, destination, workers):
    cli, source_root, destination = cli.resolve(), source_root.resolve(), destination.resolve()
    if destination.is_relative_to(source_root) or source_root.is_relative_to(destination):
        raise ValueError('结果目录必须与源目录隔离')
    destination.mkdir(parents=True, exist_ok=False)
    cli_hash = digest(cli)
    sources = sorted(p for p in source_root.rglob('*') if p.is_file() and p.suffix.lower() in ('.dsym', '.dfoo'))
    snapshot = {p.relative_to(source_root).as_posix(): digest(p) for p in sources}
    write_json(destination / 'source-snapshot.json', snapshot)
    tasks = [(str(cli), str(source_root), str(destination), name, value) for name, value in snapshot.items()]
    rows = []
    with (destination / 'manifest.jsonl').open('w', encoding='utf-8') as stream:
        with ProcessPoolExecutor(max_workers=workers) as pool:
            pending = {pool.submit(convert_one, task): task[3] for task in tasks}
            for future in as_completed(pending):
                row = future.result()
                rows.append(row)
                stream.write(json.dumps(row, ensure_ascii=False) + '\n')
                stream.flush()
                if len(rows) % 100 == 0 or len(rows) == len(tasks):
                    print(json.dumps({'processed': len(rows), 'total': len(tasks),
                        'generated': sum(r['generation'] == 'passed' for r in rows),
                        'readbackPassed': sum(r['readback'] == 'passed' for r in rows)}, ensure_ascii=False), flush=True)
    final_files = sorted(p for p in source_root.rglob('*') if p.is_file() and p.suffix.lower() in ('.dsym', '.dfoo'))
    final = {p.relative_to(source_root).as_posix(): digest(p) for p in final_files}
    summary = {'sourceRoot': str(source_root), 'cli': str(cli), 'cliSha256': digest(cli),
        'files': len(rows), 'sourceUnchanged': final == snapshot, 'cliUnchanged': digest(cli) == cli_hash,
        'generationPassed': sum(r['generation'] == 'passed' for r in rows),
        'readbackPassed': sum(r['readback'] == 'passed' for r in rows),
        'byKind': dict(Counter(r['kind'] for r in rows)),
        'blockingCodes': dict(Counter(d['code'] for r in rows for d in r.get('diagnostics', []) if d['severity'] == 'blocking')),
        'warningCodes': dict(Counter(code for r in rows for code in r['compatibilityRules'])),
        'editorVerified': False}
    write_json(destination / 'summary.json', summary)
    write_json(destination / 'unresolved.json', sorted((r for r in rows if r['readback'] != 'passed'), key=lambda r: r['source']))
    print(json.dumps(summary, ensure_ascii=False), flush=True)
    if not summary['sourceUnchanged'] or not summary['cliUnchanged']:
        raise ValueError('源目录或CLI摘要不一致，不能作为最终验收')
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--workers', type=int, choices=range(1, 5), default=4)
    args = parser.parse_args()
    os.environ['PYTHONDONTWRITEBYTECODE'] = '1'
    run(args.cli, args.source, args.output, args.workers)


if __name__ == '__main__':
    main()
