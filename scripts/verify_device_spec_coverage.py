#!/usr/bin/env python3
"""Track every normative paragraph, bullet and table row in the device UI spec."""
import argparse
import hashlib
import json
from pathlib import Path
import re

from run_core_acceptance import CASES, load_catalog
from audit_core_coverage import checked_execution_cases, linked_evidence

ROOT = Path(__file__).resolve().parents[1]
SPEC = 'docs/device-ui/requirements.zh-CN.md'
COVERAGE = 'catalog/device-spec-tests.json'


def spec_clauses(path):
    section, topic, index = 0, '适用范围', 0
    lines = path.read_text(encoding='utf-8').splitlines()
    for line_number, raw in enumerate(lines, 1):
        text = raw.strip()
        if heading := re.match(r'^## (\d+)\. (.*)', text):
            section, topic, index = int(heading[1]), heading[2], 0
            continue
        if text.startswith('### '):
            topic = text[4:]
            continue
        if not text or text.startswith('#') or (section == 0 and re.match(r'^\d{4}-\d{2}-\d{2} · ', text)):
            continue
        if text.startswith('|'):
            separator = r'^\|(?:\s*:?-+:?\s*\|)+$'
            if (re.fullmatch(separator, text) or
                    line_number < len(lines) and re.fullmatch(separator, lines[line_number].strip())):
                continue
        index += 1
        yield {'id': f'S{section:02d}-{index:02d}', 'section': section, 'topic': topic, 'line': line_number,
               'text': text, 'sha256': hashlib.sha256(text.encode()).hexdigest()}


def verify(root=ROOT):
    cases = {row['id']: row for row in load_catalog(root)['branches']}
    coverage = json.loads((root / COVERAGE).read_text())
    clauses = list(spec_clauses(root / SPEC))
    expected = {row['id']: row for row in coverage['clauses']}
    if len(expected) != len(coverage['clauses']):
        raise ValueError('duplicate UI specification clause')
    if set(expected) != {row['id'] for row in clauses}:
        raise ValueError('UI specification clause inventory changed; review and map the changed requirements')
    for row in clauses:
        mapping = expected[row['id']]
        if mapping['sha256'] != row['sha256']:
            raise ValueError(f'{row["id"]} line {row["line"]}: requirement changed; recheck the case mapping')
        references = mapping['cases']
        if not references or len(references) != len(set(references)) or not set(references) <= cases.keys():
            raise ValueError(f'{row["id"]}: missing or invalid case references')
        row['cases'] = references
        row['case_ids'] = {kind: [f'{ref}/{kind}' for ref in references] for kind in CASES}
        row['external_evidence'] = sorted({env for ref in references for env in cases[ref]['external']})
    return clauses


def attach_execution(clauses, report):
    # A passing module is branch-level evidence. It does not prove all three
    # expectations for a branch independently or fill external test evidence.
    branch_reports = {branch['id']: branch for branch in report['branches']}
    modules = report['modules']
    counts = dict(mapped=len(clauses), all_host_modules_passed=0, external_evidence_pending=0)
    for clause in clauses:
        executed = {}
        environments = {}
        pending = set()
        for ref in clause['cases']:
            branch = branch_reports.get(ref)
            if branch is None or not set(CASES) <= branch['cases'].keys():
                raise ValueError(f'{clause["id"]}: execution report is missing {ref}')
            for kind in CASES:
                record = branch['cases'][kind]
                if record['id'] != f'{ref}/{kind}':
                    raise ValueError(f'{clause["id"]}: invalid executed case {record["id"]}')
                environments[record['id']] = record['external_evidence']
                pending.update(env for env, state in record['external_evidence'].items() if state != 'passed')
            executed[ref] = {name: bool(modules.get(name, {}).get('passed'))
                             for name in branch['host_modules']}
        all_passed = all(results and all(results.values()) for results in executed.values())
        counts['all_host_modules_passed'] += all_passed
        counts['external_evidence_pending'] += bool(pending)
        clause['executed_host_modules'] = executed
        clause['case_environment_status'] = environments
        clause['pending_external_evidence'] = sorted(pending)
    return counts


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--business-evidence', type=Path)
    parser.add_argument('--integration-evidence', type=Path)
    args = parser.parse_args()
    if args.integration_evidence and not args.business_evidence:
        parser.error('--integration-evidence requires --business-evidence')
    clauses = verify()
    report = {'spec': SPEC, 'clauses': clauses}
    if args.business_evidence:
        execution = json.loads(args.business_evidence.read_text())
        cases = checked_execution_cases(load_catalog(), execution, linked_evidence(args.integration_evidence))
        for _, _, case, _, external, _ in cases:
            case['external_evidence'] = external
        report['execution_summary'] = attach_execution(clauses, execution)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    print(f'{len(clauses)} UI specification clauses with resolvable acceptance cases')
