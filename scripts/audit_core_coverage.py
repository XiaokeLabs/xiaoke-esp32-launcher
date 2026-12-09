"""Count Core acceptance definitions, recorded integrations and rendered scenarios."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path

from run_core_acceptance import CASES, load_catalog


INTEGRATION_ENVIRONMENTS = ('isolated-hub', 'board', 'disposable-board')
BASELINE_BRANCHES = ('H-', 'A-')
EXPECTED_CAPTURES = {(theme, fixture) for theme in ('light', 'dark')
                     for fixture in ('normal', 'missing-summary', 'long-text')}


def integration_counts(rows):
    by_env = Counter()
    for row in rows:
        for env in row['pending_integrations']:
            by_env[env] += 1
    return {'branches_with_pending_integrations': len({row['branch'] for row in rows
                                                      if row['pending_integrations']}),
            'cases_with_pending_integrations': sum(bool(row['pending_integrations']) for row in rows),
            'pending_case_environment_pairs': sum(by_env.values()),
            'pending_by_environment': dict(by_env)}


def render_inventory(manifest):
    return {(profile['profile'], tuple(profile.get('display_config', ())),
             tuple(sorted(board['id'] for board in profile.get('boards', ()))), locale)
            for profile in manifest['profiles'] for locale in profile['localized_scenes']}


def linked_evidence(path):
    if path is None:
        return {}
    indexed = {}
    traces = {}
    for record in json.loads(path.read_text())['records']:
        key = record['case'], record['environment']
        if key in indexed or record['status'] not in ('passed', 'failed', 'partial'):
            raise ValueError(f'invalid or duplicate integration evidence {key}')
        evidence = path.parent / record['file']
        for reference in [record, *record.get('supporting_host_tests', [])]:
            log = path.parent / reference['file']
            if hashlib.sha256(log.read_bytes()).hexdigest() != reference['sha256']:
                raise ValueError(f'evidence digest differs for {key}: {log.name}')
        if not record['scope'].strip():
            raise ValueError(f'integration evidence scope is missing for {key}')
        if record.get('format') == 'go-test-jsonl':
            if evidence not in traces:
                traces[evidence] = {(entry.get('Package'), entry.get('Test'), entry.get('Action'))
                                    for line in evidence.read_text().splitlines()
                                    if line.strip() for entry in (json.loads(line),)}
            ident = record.get('package'), record.get('test')
            action = 'fail' if record['status'] == 'failed' else 'pass'
            if not all(ident) or (*ident, action) not in traces[evidence]:
                raise ValueError(f'integration test did not report {action} for {key}')
        indexed[key] = record
    return indexed


def checked_execution_cases(catalog, business, integrations=None):
    branches = catalog['branches']
    recorded = {row['id']: row for row in business['branches']}
    if set(recorded) != {branch['id'] for branch in branches} or len(recorded) != len(business['branches']):
        raise ValueError('business report branch inventory differs from the catalog')
    integrations = dict(integrations or {})
    for branch in branches:
        identifier = branch['id']
        record = recorded[identifier]
        modules = branch['host_tests']
        if set(record['host_modules']) != set(modules) or set(record['cases']) != set(CASES):
            raise ValueError(f'{identifier}: stale host or case inventory')
        host_passed = all(business['modules'].get(name, {}).get('passed') and
                          business['modules'][name]['test_count'] > 0 for name in modules)
        for kind in CASES:
            case = record['cases'][kind]
            if case['id'] != f'{identifier}/{kind}' or case['expected'] != branch[kind]:
                raise ValueError(f'{identifier}/{kind}: stale case definition')
            external = dict(case['external_evidence'])
            if set(external) != set(branch['external']):
                raise ValueError(f'{case["id"]}: evidence requirements differ from the catalog')
            proofs = []
            for env in external:
                proof = integrations.pop((case['id'], env), None)
                if proof is None:
                    continue
                if proof['expectation'] != case['expected']:
                    raise ValueError(f'{case["id"]}: integration evidence is for a different expectation')
                for supporting in proof.get('supporting_host_tests', []):
                    if not business['modules'].get(supporting['module'], {}).get('passed'):
                        raise ValueError(f'{case["id"]}: supporting host module did not pass')
                proofs.append(proof)
                external[env] = proof['status']
            yield identifier, kind, case, host_passed, external, proofs
    if integrations:
        raise ValueError(f'integration evidence names unknown cases or environments: {sorted(integrations)}')


def audit(catalog, business, render_summary, integrations=None, supplemental=()):
    branches = catalog['branches']
    modules = business['modules']
    linked_modules = {module for branch in branches for module in branch['host_tests']}
    rows = []
    for identifier, _, case, host_passed, external, proofs in checked_execution_cases(catalog, business, integrations):
        rows.append({'branch': identifier, 'case': case['id'], 'expectation': case['expected'],
                     'linked_host_modules_passed': host_passed,
                     'integrations_recorded': proofs,
                     'pending_integrations': [env for env in INTEGRATION_ENVIRONMENTS
                                              if env in external and external[env] != 'passed'],
                     'other_pending_evidence': [env for env, result in external.items()
                                                if env not in INTEGRATION_ENVIRONMENTS and result != 'passed']})
    expected = {scene for branch in branches for scene in branch['scenes']}
    captures = []
    capture_keys = set()
    base_manifests = {}
    passed_families = set()
    for slot in json.loads(render_summary.read_text())['captures']:
        key = (slot['theme'], slot['fixture'])
        if key in capture_keys:
            raise ValueError(f'duplicate scene capture {key}')
        capture_keys.add(key)
        summary_path = render_summary.parent / slot['summary']
        base_manifests[key] = summary_path.with_name('boards.json')
        evidence = json.loads(summary_path.read_text())
        present = set(evidence['scenario_families'])
        if evidence['frames'] > 0 and evidence['frames'] == evidence['passed_frames'] and not evidence['failures']:
            passed_families.update(present)
        captures.append({'theme': slot['theme'], 'fixture': slot['fixture'],
                         'frames': evidence['frames'], 'passed_frames': evidence['passed_frames'],
                         'observed_families': len(present), 'missing_families': sorted(expected - present),
                         'unexpected_families': sorted(present - expected), 'failures': evidence['failures']})
    if not captures:
        raise ValueError('scene report has no captures')
    supplements = []
    scoped_captures = {key: set() for key in capture_keys}
    for path in supplemental:
        payload = path.read_bytes()
        evidence = json.loads(payload)
        if not (0 < evidence['frames'] == evidence['passed_frames'] and not evidence['failures']):
            raise ValueError(f'cannot count incomplete or failed supplemental render evidence: {path}')
        scenes = set(evidence['scenario_families'])
        link = {'path': str(path), 'sha256': hashlib.sha256(payload).hexdigest(),
                'frames': evidence['frames'], 'families_added': sorted(scenes - passed_families)}
        if evidence.get('scope') == 'core-update':
            manifest = json.loads(path.with_name('boards.json').read_text())
            key = (manifest['theme'], manifest['fixture'])
            if key not in capture_keys or scoped_captures[key]:
                raise ValueError(f'invalid or duplicate scoped capture {key}')
            original = json.loads(base_manifests[key].read_text())
            for field in ('theme', 'fixture'):
                if original[field] != manifest[field]:
                    raise ValueError(f'scoped capture differs from original {field}: {path}')
            original_inventory = render_inventory(original)
            if not original_inventory or render_inventory(manifest) != original_inventory:
                raise ValueError(f'scoped capture does not cover the original profile and language inventory: {path}')
            scoped_captures[key].update(scenes)
            link.update(theme=key[0], fixture=key[1], scope=evidence['scope'])
        supplements.append(link)
        passed_families.update(scenes)
    for record in captures:
        key = record['theme'], record['fixture']
        scoped = scoped_captures[key]
        if scoped:
            record['families_covered_by_scoped_capture'] = sorted(set(record['missing_families']) & scoped)
            record['remaining_missing_families'] = sorted(set(record['missing_families']) - scoped)

    return {'branch_definitions': len(branches), 'case_definitions': len(rows),
            'host_suite': {'modules': len(modules),
                           'fully_passed_modules': sum(bool(module['passed']) for module in modules.values()),
                           'passing_tests': sum(module['test_count'] - module.get('skipped_test_count', 0)
                                                for module in modules.values()
                                                if module.get('successful', module['passed'])),
                           'skipped_tests': sum(module.get('skipped_test_count', 0) for module in modules.values())},
            'branch_level_host_evidence': {'modules': len(linked_modules),
                                           'granularity': 'module',
                                           'passing_tests': sum(modules[name]['test_count'] for name in linked_modules
                                                                if modules.get(name, {}).get('passed')),
                                           'case_definitions_linked_to_passing_modules':
                                               sum(row['linked_host_modules_passed'] for row in rows)},
            'integration_across_catalog': integration_counts(rows),
            'integration_for_business_branches': integration_counts(
                [row for row in rows if not row['branch'].startswith(BASELINE_BRANCHES)]),
            'other_pending_case_environment_pairs': sum(len(row['other_pending_evidence']) for row in rows),
            'host_render': {'defined_families': len(expected), 'captures': captures,
                            'supplemental_evidence': supplements,
                            'scenario_families_with_passing_evidence': len(passed_families & expected),
                            'scenario_families_without_passing_evidence': sorted(expected - passed_families),
                            'missing_capture_combinations': sorted(EXPECTED_CAPTURES - capture_keys),
                            'branches_without_ui_scene_links': [row['id'] for row in branches if not row['scenes']]},
            'cases': rows}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--business', required=True, type=Path)
    parser.add_argument('--render-summary', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--integration-evidence', type=Path)
    parser.add_argument('--supplemental-render-evidence', type=Path, action='append', default=[])
    args = parser.parse_args()
    report = audit(load_catalog(), json.loads(args.business.read_text()), args.render_summary,
                   linked_evidence(args.integration_evidence), args.supplemental_render_evidence)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    print(json.dumps({key: report[key] for key in ('branch_definitions', 'case_definitions',
                     'integration_across_catalog', 'integration_for_business_branches')}, ensure_ascii=False))
