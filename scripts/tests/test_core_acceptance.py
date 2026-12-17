"""Regressions for the release gate so omitted states or invalid traces fail it."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import sys
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
from run_core_acceptance import host_test_modules, load_catalog, parse_unittest_result
from audit_core_coverage import audit, linked_evidence
from ui_frame_acceptance import check_elements, check_frame_shape, check_list_counter, check_scene_policy, element_geometry, frame_cases
from verify_touch_targets import verify_touch_targets


class CoreAcceptanceTests(unittest.TestCase):
    def test_host_runner_discovers_modules_outside_the_branch_catalog(self):
        catalog = load_catalog()
        linked = {module for branch in catalog['branches'] for module in branch['host_tests']}
        self.assertLessEqual(linked, set(host_test_modules()))
        with TemporaryDirectory() as directory:
            root = Path(directory)
            folder = root / 'scripts/tests'
            folder.mkdir(parents=True)
            for name in ('test_board_contract.py', 'test_locale.py', 'helper.py'):
                (folder / name).touch()
            self.assertEqual(host_test_modules(root), ['test_board_contract', 'test_locale'])

    def test_host_runner_requires_executed_tests_and_reports_skips(self):
        output = 'Ran 2 tests in 0.001s\n\n'
        self.assertEqual(parse_unittest_result(output + 'OK\n', 0),
                         {'successful': True, 'passed': True, 'test_count': 2, 'skipped_test_count': 0})
        self.assertFalse(parse_unittest_result(output + 'FAILED (failures=1)\n', 1)['passed'])
        self.assertFalse(parse_unittest_result('Ran 0 tests in 0.001s\n\nOK\n', 0)['passed'])
        for skipped in (1, 2):
            self.assertEqual(parse_unittest_result(output + f'OK (skipped={skipped})\n', 0),
                             {'successful': True, 'passed': False, 'test_count': 2, 'skipped_test_count': skipped})

    def test_business_audit_counts_unexecuted_integrations_and_missing_scenes(self):
        expectations = dict(positive='accepted', negative='rejected', boundary='retained')
        branch = dict(id='V-01', host_tests=['test_voice'], external=['board', 'isolated-hub'],
                      scenes=['Voice listening', 'Voice speaking'], **expectations)
        business = {'modules': {'test_voice': {'passed': True, 'test_count': 1},
                                'test_locale': {'passed': False, 'successful': True,
                                                'test_count': 2, 'skipped_test_count': 1}}, 'branches': [{
            'id': 'V-01', 'host_modules': ['test_voice'],
            'cases': {kind: {'id': f'V-01/{kind}', 'expected': expected,
                             'external_evidence': {'board': 'pending', 'isolated-hub': 'pending'}}
                      for kind, expected in expectations.items()},
        }]}
        with TemporaryDirectory() as directory:
            folder = Path(directory)
            summary = folder / 'summary.json'
            summary.write_text(json.dumps({'captures': [
                {'theme': 'light', 'fixture': 'normal', 'summary': 'capture.json'},
            ]}))
            (folder / 'capture.json').write_text(json.dumps({
                'frames': 1, 'passed_frames': 1, 'failures': {},
                'scenario_families': ['Voice listening'],
            }))
            report = audit({'branches': [branch]}, business, summary)
            self.assertEqual(report['host_suite'], {'modules': 2, 'fully_passed_modules': 1,
                                                   'passing_tests': 2, 'skipped_tests': 1})
            self.assertEqual(report['branch_level_host_evidence']['modules'], 1)
            self.assertEqual(report['branch_level_host_evidence']['passing_tests'], 1)
            self.assertEqual(report['integration_for_business_branches']['cases_with_pending_integrations'], 3)
            self.assertEqual(report['integration_for_business_branches']['pending_case_environment_pairs'], 6)
            self.assertEqual(report['host_render']['captures'][0]['missing_families'], ['Voice speaking'])
            self.assertEqual(report['host_render']['scenario_families_without_passing_evidence'], ['Voice speaking'])
            supplemental = folder / 'targeted.json'
            record = {'frames': 1, 'passed_frames': 1, 'failures': {}, 'scenario_families': ['Voice speaking']}
            supplemental.write_text(json.dumps(record))
            with_supplement = audit({'branches': [branch]}, business, summary, supplemental=[supplemental])
            self.assertEqual(with_supplement['host_render']['captures'][0]['missing_families'], ['Voice speaking'])
            self.assertFalse(with_supplement['host_render']['scenario_families_without_passing_evidence'])
            (folder / 'boards.json').write_text(json.dumps({
                'theme': 'light', 'fixture': 'normal',
                'profiles': [{'profile': '240x240', 'localized_scenes': {'zh-CN': ['Voice speaking']}}],
            }))
            supplemental.write_text(json.dumps({**record, 'scope': 'core-update'}))
            scoped = audit({'branches': [branch]}, business, summary, supplemental=[supplemental])
            self.assertFalse(scoped['host_render']['captures'][0]['remaining_missing_families'])
            with self.assertRaisesRegex(ValueError, 'duplicate scoped capture'):
                audit({'branches': [branch]}, business, summary, supplemental=[supplemental, supplemental])
            supplemental.write_text(json.dumps({**record, 'passed_frames': 0, 'failures': {'text-clipped': 1}}))
            with self.assertRaisesRegex(ValueError, 'failed supplemental render evidence'):
                audit({'branches': [branch]}, business, summary, supplemental=[supplemental])
            self.assertIn(('dark', 'normal'), report['host_render']['missing_capture_combinations'])
            trace = folder / 'actual.log'
            trace.write_text('the registered Hub-side assertion passed\n')
            evidences = folder / 'external.json'
            proof = {'case': 'V-01/positive', 'environment': 'isolated-hub', 'status': 'partial',
                     'scope': 'Hub layer', 'expectation': 'accepted', 'file': trace.name,
                     'sha256': hashlib.sha256(trace.read_bytes()).hexdigest()}
            evidences.write_text(json.dumps({'records': [proof]}))
            partial = audit({'branches': [branch]}, business, summary, linked_evidence(evidences))
            self.assertEqual(partial['integration_for_business_branches']['pending_case_environment_pairs'], 6)
            self.assertEqual(partial['cases'][0]['integrations_recorded'], [proof])
            evidences.write_text(json.dumps({'records': [dict(proof, status='passed')]}))
            complete = audit({'branches': [branch]}, business, summary, linked_evidence(evidences))
            self.assertEqual(complete['integration_for_business_branches']['pending_case_environment_pairs'], 5)
            trace.write_text('changed evidence')
            with self.assertRaisesRegex(ValueError, 'digest differs'):
                linked_evidence(evidences)
            business['branches'][0]['cases']['boundary']['expected'] = 'different'
            with self.assertRaisesRegex(ValueError, 'stale case definition'):
                audit({'branches': [branch]}, business, summary)

    def test_go_test_evidence_needs_the_named_case_and_matching_outcome(self):
        with TemporaryDirectory() as directory:
            folder = Path(directory)
            trace = folder / 'actual.jsonl'
            trace.write_text(json.dumps({'Package': 'hub/handlers', 'Test': 'TestActual', 'Action': 'pass'}) + '\n')
            proof = {'case': 'M-02/negative', 'environment': 'isolated-hub', 'status': 'passed',
                     'format': 'go-test-jsonl', 'package': 'hub/handlers', 'test': 'TestActual',
                     'scope': 'Hub response parsed by Core', 'expectation': 'rejected', 'file': trace.name,
                     'sha256': hashlib.sha256(trace.read_bytes()).hexdigest()}
            manifest = folder / 'external.json'
            manifest.write_text(json.dumps({'records': [proof]}))
            self.assertEqual(linked_evidence(manifest)[('M-02/negative', 'isolated-hub')], proof)
            for update in ({'test': 'TestMissing'}, {'package': 'hub/other'}, {'status': 'failed'}):
                manifest.write_text(json.dumps({'records': [dict(proof, **update)]}))
                with self.assertRaisesRegex(ValueError, 'integration test did not report'):
                    linked_evidence(manifest)

    def test_every_branch_has_triplet_and_resolvable_core_tests(self):
        catalog = load_catalog()
        ids = {branch['id'] for branch in catalog['branches']}
        handbook = (ROOT / 'docs/device-ui/240x240-acceptance.zh-CN.md').read_text()
        handbook_ids = set(re.findall(r'^\| ((?:P0|I|V|M|R)-\d\d) ', handbook, re.MULTILINE))
        expected = handbook_ids | {f'N-{n:02}' for n in range(1, 8)} | {'V-06', 'R-02', 'R-03'}
        self.assertLessEqual(expected, ids)

    def test_frame_and_element_right_bottom_edges(self):
        packet = (64, 32, 64 * 32, '12345678', 1, 0, 0)
        self.assertEqual(frame_cases(packet, 64, 32), dict(positive=True, negative=True, boundary=True))
        self.assertTrue(check_frame_shape(packet, 64, 32))
        self.assertFalse(check_frame_shape((64, 32, 64 * 32 - 1, *packet[3:]), 64, 32))
        self.assertFalse(check_frame_shape((*packet[:4], 0, 0, 0), 64, 32))
        self.assertFalse(check_frame_shape((*packet[:5], 1, 0), 64, 32))
        self.assertFalse(check_frame_shape((*packet[:6], 1), 64, 32))
        self.assertEqual(element_geometry((63, 31, 64, 32), 64, 32), (True, True, True))
        self.assertFalse(element_geometry((64, 31, 65, 32), 64, 32)[0])
        self.assertFalse(element_geometry((0, 0, 0, 32), 64, 32)[0])

    def test_frame_rejects_empty_action_and_overflowing_label(self):
        with TemporaryDirectory() as folder:
            path = Path(folder) / 'frame.tsv'
            title = 'title\t0\t0\t64\t12\t12\t0\t-1\tTitle\n'
            text = 'text\t4\t14\t24\t24\t12\t0\t-1\tAccept\n'
            control = 'control\t2\t12\t32\t30\t12\t65535\t1\tAccept\n'
            path.write_text(title + text + control)
            self.assertFalse(check_elements(path, 64, 32)[2])
            path.write_text(title + text + control.replace('\t32\t30\t', '\t20\t30\t'))
            self.assertIn('control-without-visible-label', check_elements(path, 64, 32)[2])
            path.write_text(title + text + control.replace('Accept', ''))
            self.assertIn('empty-control-label', check_elements(path, 64, 32)[2])
            path.write_text(title + text + control + control)
            self.assertIn('overlapping-controls', check_elements(path, 64, 32)[2])

    def test_list_counter_requires_valid_numbers_full_text_and_clear_header(self):
        counts = ('1/137', '137/137', '0/137', '138/137', '1/0', '1/…')
        for index, label in enumerate(counts):
            with self.subTest(label=label):
                page = ['page', 32, 0, 64, 14, 12, 0, -1, label]
                text = ['text', 32, 1, 64, 13, 12, 0, -1, label]
                title = ['title', 0, 0, 32, 14, 12, 0, -1, 'Home']
                self.assertEqual(check_list_counter([page, text, title]),
                                 {'invalid-list-counter'} if index > 1 else set())
        page[8] = text[8] = '1/3'
        self.assertFalse(check_list_counter([title, text]))
        self.assertEqual(check_list_counter([page, page, text]), {'multiple-list-counters'})
        clipping = ['clip-text', *text[1:]]
        self.assertEqual(check_list_counter([page, clipping]), {'list-counter-not-fully-visible'})
        title[3] += 1
        self.assertEqual(check_list_counter([page, text, title]), {'list-counter-overlaps-header'})

    def test_layout_and_task_states_reject_inapplicable_actions(self):
        policies = load_catalog()['scene_policies']
        strings = {'Cancel installation': '取消安装', 'Open': '打开'}
        hints = Counter({'column-key-hint': 1})
        def check(scene, one_page, mobile, actions, roles=Counter()):
            return check_scene_policy(scene, one_page, mobile, actions, roles, strings, policies)

        self.assertFalse(check('Download', True, False, {'取消安装'}))
        self.assertIn('missing-action/Cancel installation', check('Download', True, False, set()))
        self.assertIn('forbidden-action/Open', check('Download', True, False, {'取消安装', '打开'}))
        self.assertIn('forbidden-action/Cancel installation', check('Cancelling installation', True, False, {'取消安装'}))
        self.assertFalse(check('Installed', True, False, {'打开'}))
        self.assertIn('unsupported-scene', check('Next resident page', True, False, set(), hints))
        self.assertFalse(check('Next resident page', False, False, set(), hints))
        self.assertIn('unsupported-scene', check('Mobile network', True, False, set()))
        self.assertFalse(check('Mobile network', True, True, set()))
        self.assertIn('unsupported-scene', check('WIFI SETUP', True, True, set()))

    def test_touch_audit_rejects_unprobed_targets_and_boundary_failures(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            folder = root / 'touch' / 'zh-CN'
            folder.mkdir(parents=True)
            profile = {'profile': 'touch', 'display_config': [240, 240, True],
                       'localized_scenes': {'zh-CN': ['Download', 'WIFI SETUP page 2']}}
            (folder / 'Download.tsv').write_text('control\t8\t104\t64\t136\t12\t0\t0\tBack\n')
            report = folder / 'touch-targets.tsv'
            record = 'frame\tDownload\t1\ntarget\tcontrol\t8\t104\t64\t136\t2\t2\t1\t1\t1\n'
            report.write_text(record)
            self.assertTrue(verify_touch_targets(root, [profile]))
            report.write_text(record[:-2] + '0\n')
            self.assertFalse(verify_touch_targets(root, [profile]))
            report.write_text(record.splitlines()[0] + '\n')
            with self.assertRaisesRegex(ValueError, 'target inventory differs'):
                verify_touch_targets(root, [profile])
            report.write_text('')
            with self.assertRaisesRegex(ValueError, 'missing or extra ManagerUI'):
                verify_touch_targets(root, [profile])
            # ManagerUI renders the startup view without interactive controls.
            profile['localized_scenes']['zh-CN'] = ['Startup']
            (folder / 'Startup.tsv').write_text('')
            with self.assertRaisesRegex(ValueError, 'missing or extra ManagerUI'):
                verify_touch_targets(root, [profile])
            report.write_text('frame\tStartup\t1\n')
            self.assertTrue(verify_touch_targets(root, [profile]))
