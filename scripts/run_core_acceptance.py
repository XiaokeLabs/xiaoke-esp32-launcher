#!/usr/bin/env python3
"""Run the automated Core regressions and record their scope."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
CASES = ('positive', 'negative', 'boundary')
EXTERNAL = frozenset(('board', 'disposable-board', 'isolated-hub', 'firmware-matrix',
                      'upstream-review', 'design-review'))


def load_catalog(root=ROOT):
    catalog = json.loads((root / 'catalog/core-acceptance.json').read_text())
    seen = set()
    scenarios = set()
    for branch in catalog['branches']:
        key = branch['id']
        targets = branch['host_tests']
        if key in seen or not re.fullmatch(r'[A-Z0-9]+-\d\d', key):
            raise ValueError(f'invalid or duplicate branch ID {key}')
        seen.add(key)
        if any(not branch[case].strip() for case in CASES):
            raise ValueError(f'{key} lacks a positive, negative or boundary case')
        if not targets or len(targets) != len(set(targets)):
            raise ValueError(f'{key} needs distinct host test entry points')
        for target in targets:
            if not re.fullmatch(r'test_[a-z0-9_]+', target) or not (root / 'scripts/tests' / (target + '.py')).is_file():
                raise ValueError(f'{key} references a missing test module {target}')
        if not set(branch['external']) <= EXTERNAL:
            raise ValueError(f'{key} specifies an unknown execution environment')
        scenarios.update(branch['scenes'])
    if not seen:
        raise ValueError('empty acceptance catalog')
    for field, entries in catalog['scene_policies'].items():
        if missing := set(entries) - scenarios:
            raise ValueError(f'{field} names missing scenario families {sorted(missing)}')
    return catalog


def host_test_modules(root=ROOT):
    return sorted(path.stem for path in (root / 'scripts/tests').glob('test_*.py')
                  if path.is_file() and re.fullmatch(r'test_[a-z0-9_]+', path.stem))


def parse_unittest_result(output, returncode):
    count = re.search(r'^Ran (\d+) tests? in ', output, flags=re.MULTILINE)
    skipped = re.search(r'^(?:OK|FAILED) \([^\n]*\bskipped=(\d+)', output, flags=re.MULTILINE)
    ran = int(count[1]) if count else 0
    skipped_count = int(skipped[1]) if skipped else 0
    successful = returncode == 0 and ran > 0
    return {'successful': successful, 'passed': successful and not skipped_count,
            'test_count': ran, 'skipped_test_count': skipped_count}


def run_module(target, folder):
    env = dict(os.environ)
    env['PYTHONPATH'] = os.pathsep.join(filter(None, (str(ROOT / 'scripts/tests'), env.get('PYTHONPATH'))))
    log = folder / (target + '.log')
    with log.open('w') as out:
        run = subprocess.run([sys.executable, '-m', 'unittest', '-v', f'scripts.tests.{target}'],
                             cwd=ROOT, env=env, stdout=out, stderr=subprocess.STDOUT, check=False)
    result = parse_unittest_result(log.read_text(errors='replace'), run.returncode)
    status = 'passed' if result['passed'] else 'skipped tests' if result['successful'] else 'failed'
    print(f'{target}: {status}', flush=True)
    return target, {**result, 'log': log.name}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'build/core-acceptance')
    parser.add_argument('--jobs', type=int, choices=range(1, 9), default=4)
    parser.add_argument('--check-catalog', action='store_true')
    args = parser.parse_args()
    catalog = load_catalog()
    branches = catalog['branches']
    modules = host_test_modules()
    linked = {target for row in branches for target in row['host_tests']}
    print(f'{len(branches)} branches, {len(branches) * len(CASES)} defined cases, '
          f'{len(modules)} automated modules ({len(linked)} linked to branches)', flush=True)
    if args.check_catalog:
        return
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        reports = dict(pool.map(lambda module: run_module(module, output), modules))
    report = {
        'execution': 'Core host suite with SDK, network and storage fixtures where applicable',
        'modules': reports,
        'branches': [{
            'id': branch['id'], 'title': branch['title'],
            'cases': {case: {'id': f'{branch["id"]}/{case}', 'expected': branch[case],
                             'external_evidence': {env: 'pending' for env in branch['external']}}
                      for case in CASES},
            'host_modules': branch['host_tests'],
            'host_modules_passed': all(reports[module]['passed'] for module in branch['host_tests']),
        } for branch in branches],
    }
    (output / 'core-acceptance.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    if not all(record['successful'] for record in reports.values()):
        sys.exit(1)


if __name__ == '__main__':
    main()
