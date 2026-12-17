"""Negative and boundary regressions for the three independent acceptance baselines."""
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
from device_style import check_style, illustrated_card_heights, layout_findings, state_findings, style_contract
from audit_core_coverage import checked_execution_cases
from refresh_adjusted_ui_reference import reference_state, required_values, write_review_index
from analyze_base_eligibility import verified_exclusions
from review_ui_elements import (action_layout_differences, adjusted_scene_findings, capture_name, checked_compact_recovery, checked_static_progress,
                                checked_description_metadata, checked_fitting_progress_ring, compare, documented_inventory_actions,
                                checked_native_action_rail, checked_round_inventory, localized_layout,
                                physical_return_reference, selector_return_row,
                                reference_alignment_gaps, reference_inapplicability, returned_root_reference, revised_capture, spec_adjustments,
                                touch_footer_voice, touch_header_return, trace, ui_translation)
from review_core_update_reference import ACTIVE, compact_body_difference
from verify_device_spec_coverage import COVERAGE, SPEC, attach_execution, spec_clauses, verify
from ui_frame_acceptance import check_elements
from verify_upstream_board_hardware import (CODEC_HEADERS, UPSTREAM_COMPONENTS, UPSTREAM_SPI_DISPLAY,
                                           active_board_code, active_board_headers, active_variant_source,
                                           attach_active_panel_reset, attach_documented_touch_bus, board_review_module,
                                           attach_factory_orientation,
                                           attach_indirect_control_roles, attach_panel_initializers, attach_polled_touch_gpio, audio_checks,
                                           audio_gpio_arguments, board_directory_routes,
                                           compare_boot_route, compare_fields, compare_indirect_backlight, compare_indirect_boot,
                                           compare_panel_owned_inversion,
                                           compare_panel_probe_clock,
                                           compare_transposed_panel, panel_runtime_flags,
                                           disabled_kconfig_defaults, display_choices, effective_panel,
                                           epaper_transfer_values, exact_source_gaps, explicit_sdk_options,
                                           attach_lvgl_orientation, attach_schematic_touch,
                                           pinned_spi_defaults, st77916_inversion, verified_vendor_file,
                                           local_headers, matches_board_route, memory_checks, numeric_macros,
                                           panel_display_dimensions, panel_initializer_values, runtime_panel_gaps, touch_i2c_bus_values,
                                           upstream_inventory, variant_settings, verify_file_blobs)


compare_lilygo_shared_touch_irq = board_review_module('lilygo/t-display-s3-pro-mvsrlora').compare_lilygo_shared_touch_irq
compare_magiclick_display = board_review_module('magiclick/2p5').compare_magiclick_display
compare_otto_wiring = board_review_module('otto-robot').compare_otto_wiring
compare_spotpear_touch = board_review_module('spotpear/sp-esp32-s3-1.54-muma').compare_spotpear_touch
compare_vocat_audio = board_review_module('espressif/esp-vocat').compare_vocat_audio
esp_hi_review = board_review_module('espressif/esp-hi')


class DesignBaselineTests(unittest.TestCase):
    def test_eink_indicator_can_be_replaced_only_by_matching_visible_stage_and_percent(self):
        frame = {'scene': '32-verify', 'progress_indicators': [{}], 'progress_percent': 42}
        stage = ui_translation('zh-CN')['ui_compact']['Verify package']
        copy = ('text', [8, 24, 90, 36], 12, 0, -1, f'{stage} 42%')
        eink = (True, False)
        self.assertTrue(checked_static_progress(frame, [copy], eink, 'zh-CN'))
        self.assertTrue(checked_static_progress(frame, [copy], (True, True), 'zh-CN'))
        self.assertFalse(checked_static_progress(frame, [copy], (False, False), 'zh-CN'))
        self.assertFalse(checked_static_progress(frame, [(*copy[:-1], f'{stage} 41%')], eink, 'zh-CN'))
        self.assertFalse(checked_static_progress(frame, [('clip-text', *copy[1:])], eink, 'zh-CN'))
        self.assertFalse(checked_static_progress(frame, [copy, ('control', copy[1], 12, 0, 0, '返回')], eink, 'zh-CN'))
        writing = {**frame, 'scene': '33-installing', 'progress_percent': 68}
        title = ('title', [2, 0, 126, 20], 12, 0, -1, '安装中')
        percent = (*copy[:-1], '68%')
        self.assertTrue(checked_static_progress(writing, [title, percent], eink, 'zh-CN'))
        self.assertFalse(checked_static_progress(writing, [percent], eink, 'zh-CN'))
        self.assertFalse(checked_static_progress(writing, [(*copy[:-1], f'{stage} 68%')], eink, 'zh-CN'))

    def test_added_progress_ring_requires_readable_copy_and_the_exact_progress(self):
        frame = {'scene': '31-download', 'progress_indicators': [], 'progress_percent': 42,
                 'original_width': 128, 'original_height': 128}
        title = ('title', [2, 0, 126, 26], 12, 0, -1, '安装中')
        ring = ('ring', [48, 34, 80, 66], 42, 0, -1, '')
        percentage = ('text', [52, 44, 76, 56], 12, 0, -1, '42%')
        app = ('text', [34, 68, 94, 80], 12, 0, -1, '小智 AI')
        stage = ('text', [52, 82, 76, 94], 12, 0, -1, '下载')
        action = ('control', [2, 102, 63, 126], 12, 0, 1, '取消安装')
        display = (False, True)
        elements = [title, app, stage, action, percentage]
        self.assertTrue(checked_fitting_progress_ring(frame, [ring, *elements], display, 'zh-CN'))
        for invalid in ([ring, ring, *elements], [ring, *elements, percentage],
                        [(*ring[:2], 41, *ring[3:]), *elements], [ring, title, action, percentage, stage],
                        [(ring[0], [49, 34, 81, 66], *ring[2:]), *elements],
                        [ring, title, app, action, percentage, ('clip-text', *stage[1:])]):
            self.assertFalse(checked_fitting_progress_ring(frame, invalid, display, 'zh-CN'))
        waiting = {**frame, 'scene': '06-connecting', 'progress_percent': None}
        connection = (*stage[:5], '连接中…')
        self.assertTrue(checked_fitting_progress_ring(waiting, [title, ring, connection], display, 'zh-CN'))
        self.assertFalse(checked_fitting_progress_ring(waiting, [title, ring, connection], (False, False), 'zh-CN'))

    def test_description_link_uses_reference_type_and_focus_with_a_variable_version(self):
        frame = {'scene': '27-detail-update', 'spacing_tokens': [6, 12, 18],
                 'content_regions': [{'kind': 'description-reader', 'action': 'read-description',
                                      'actionable': True, 'selected': True, 'bounds': [260, 68, 288, 82]}]}
        title = ('title', [12, 0, 300, 33], 22, 0, -1, '小智 AI')
        version = ('text', [82, 40, 114, 60], 14, 0, -1, '2.5.3')
        link = ('description-reader', [120, 40, 152, 60], 14, 0, 1, '简介')
        copy = ('text', [122, 40, 150, 60], 14, 0, -1, '简介')
        self.assertTrue(checked_description_metadata(frame, [title, version, link, copy], 'zh-CN'))
        self.assertFalse(checked_description_metadata(frame, [title, version, (*link[:4], 0, link[5]), copy], 'zh-CN'))
        self.assertFalse(checked_description_metadata(frame, [title, version, link, ('clip-text', *copy[1:])], 'zh-CN'))
        shifted_version = (version[0], [81, 40, 113, 60], *version[2:])
        self.assertFalse(checked_description_metadata(frame, [title, shifted_version, link, copy], 'zh-CN'))
        shifted_title = (title[0], [12, 0, 300, 32], *title[2:])
        self.assertFalse(checked_description_metadata(frame, [shifted_title, version, link, copy], 'zh-CN'))

    def test_added_wifi_back_does_not_hide_different_body_sizes(self):
        frame = {'scene': '05-wifi-setup', 'mode': 'state', 'font_sizes': [14], 'action_labels': [],
                 'content_regions': [], 'progress_indicators': [], 'progress_percent': None}
        back = ('control', [6, 64, 100, 88], 12, 0, -1, '返回')
        label = ('text', [40, 69, 64, 81], 12, 0, -1, '返回')
        ssid = ('text', [12, 36, 90, 55], 14, 0, -1, 'XiaoKe-1234')
        self.assertFalse(compare(frame, [back, label, ssid], wifi_back=back[1]))
        wrong = (*ssid[:2], 12, *ssid[3:])
        self.assertIn('字号 [14]→[12]', compare(frame, [back, label, wrong], wifi_back=back[1]))

    def test_round_cards_use_one_safe_width_and_preserve_reference_focus(self):
        frame = {'scene': '01-startup', 'mode': 'list', 'original_width': 240, 'original_height': 240,
                 'content_regions': [{'kind': 'app', 'selected': i == 0, 'bounds': [38, y, 202, y + 38]}
                                     for i, y in enumerate((54, 94))]}
        title = ('title', [40, 27, 200, 51], 18, 0, -1, '小壳')
        first = ('card', [30, 57, 210, 93], 14, 0, 1, '小智 AI')
        second = ('card', [30, 98, 210, 134], 14, 0, 0, '贪吃蛇')
        a = ('text', [36, 64, 94, 84], 14, 0, -1, first[5])
        b = ('text', [36, 104, 94, 124], 14, 0, -1, second[5])
        self.assertTrue(checked_round_inventory(frame, [title, first, second, a, b], 0, 'zh-CN'))
        wrong_width = (second[0], [28, 98, 212, 134], *second[2:])
        self.assertFalse(checked_round_inventory(frame, [title, first, wrong_width, a, b], 0, 'zh-CN'))
        self.assertFalse(checked_round_inventory(frame, [title, first, second, a, b], 18, 'zh-CN'))
        self.assertFalse(checked_round_inventory(frame, [title, first, second, b], 0, 'zh-CN'))
        self.assertFalse(checked_round_inventory(frame, [title, first, (*second[:4], 1, second[5]), a, b],
                                                0, 'zh-CN'))

    def test_centered_remove_dialog_preserves_the_reference_default_and_button_labels(self):
        frame = {'scene': '41-remove-confirm', 'original_width': 320, 'original_height': 240,
                 'spacing_tokens': [6, 12, 18]}
        plans = [{'action': name, 'font_px': 14, 'selected': n == 0,
                  'control_bounds': [12 + 154 * n, 194, 154 + 154 * n, 234]}
                 for n, name in enumerate(['保留固件', '确认移除'])]
        panel = ('confirm-dialog', [20, 60, 300, 180], 0, 0, -1, '移除')
        title = ('title', [36, 66, 284, 94], 22, 0, -1, '移除')
        keep = ('control', [26, 134, 154, 174], 14, 0, 1, '保留固件')
        remove = ('control', [166, 134, 294, 174], 14, 0, 0, '确认移除')
        labels = [('text', [62, 144, 118, 164], 14, 0, -1, '保留固件'),
                  ('text', [202, 144, 258, 164], 14, 0, -1, '确认移除')]
        def check(controls, widgets):
            return checked_native_action_rail(frame, plans, controls, widgets, True, None, None, 'zh-CN')
        self.assertTrue(check([keep, remove], [panel, title, *labels]))
        self.assertFalse(check([keep, remove], [title, *labels]))
        self.assertFalse(check([keep, remove], [panel, title, labels[0]]))
        self.assertFalse(check([(*keep[:4], 0, keep[5]), (*remove[:4], 1, remove[5])],
                               [panel, title, *labels]))

    def test_cleanup_exit_is_identified_by_action_role_even_when_app_is_named_back(self):
        frame = {'scene': '40-clean-up'}
        app = ('card', [4, 10, 90, 24], 12, 0, 1, '返回')
        back = ('card', [4, 28, 90, 42], 12, 0, 0, '返回')
        role = ('list-back', back[1], 0, -1, -1, '返回')
        self.assertEqual(selector_return_row(frame, [app, back, role], 'zh-CN'), back)
        self.assertIsNone(selector_return_row(frame, [app], 'zh-CN'))
        self.assertIsNone(selector_return_row(frame, [back, role, app], 'zh-CN'))
        self.assertIsNone(selector_return_row(frame, [app, back, role, role], 'zh-CN'))
        columns = frame
        self.assertEqual(documented_inventory_actions(columns, [app, back, role], 'zh-CN'), [back])
        header_back = ('header-back', [0, 0, 16, 10], 0, -1, -1, '返回')
        self.assertFalse(documented_inventory_actions(columns, [app, back, role, header_back], 'zh-CN'))

    def test_app_inventory_uses_emitted_roles_and_preserves_geometry_differences(self):
        app = ('card', [8, 18, 140, 50], 12, 0, 1, '连接Wi-Fi')
        wifi = ('card', [148, 18, 280, 50], 12, 0, 0, '连接Wi-Fi')
        role = ('list-network', wifi[1], 0, 0, -1, wifi[5])
        frame = {'scene': '03-offline-local', 'mode': 'list', 'action_labels': [], 'progress_indicators': [],
                 'progress_percent': None, 'font_sizes': [],
                 'content_regions': [{'kind': 'app', 'bounds': app[1], 'selected': True}]}
        self.assertEqual(compare(frame, [app, role, wifi]), [])
        self.assertEqual(compare(frame, [app, wifi]), ['app 数量 1→2'])
        self.assertEqual(compare(frame, [role, wifi]), ['app 数量 1→0'])
        shifted = (app[0], [8, 19, 140, 51], *app[2:])
        self.assertEqual(compare(frame, [shifted, role, wifi]), ['app 坐标或选中态'])
        self.assertFalse(documented_inventory_actions(frame, [role, wifi, app], 'zh-CN'))

    def test_return_uses_root_baseline_only_with_same_inventory_and_focus(self):
        frame = {'scene': '55-return-from-app', 'label': '已返回小壳', 'content_part': 1,
                 'content_parts': 1, 'position': 0, 'items_count': 1, 'focus_index': -1, 'mode': 'list'}
        root = {**frame, 'scene': '01-startup', 'label': '小壳'}
        title = ('title', [4, 0, 60, 12], 12, 0, -1, '小壳')
        app = ('card', [4, 16, 60, 40], 12, 0, 1, '专注计时')
        elements = [title, app]
        self.assertEqual(returned_root_reference(frame, [frame, root], elements, elements, 'zh-CN'), root)
        self.assertIsNone(returned_root_reference(frame, [root], elements, [title, (*app[:4], 0, app[5])], 'zh-CN'))
        self.assertIsNone(returned_root_reference(frame, [dict(root, items_count=2)], elements, elements, 'zh-CN'))
        self.assertIsNone(returned_root_reference(frame, [], elements, elements, 'zh-CN'))

    def test_compact_recovery_uses_two_rows_with_unchanged_focus_and_readable_actions(self):
        frame = {'scene': '38-verify-failed', 'original_width': 64, 'original_height': 64,
                 'action_labels': [{'action': name, 'selected': i == 0,
                                    'control_bounds': [2 + i * 21, 46, 20 + i * 21, 62]}
                                   for i, name in enumerate(('重试下载', '取消安装', '返回'))]}
        elements = [('control', [2, 28, 31, 44], 12, 0, 1, '重试下载'),
                    ('text', [4, 30, 28, 42], 12, 0, -1, '重试'),
                    ('control', [33, 28, 62, 44], 12, 0, 0, '取消安装'),
                    ('text', [35, 30, 59, 42], 12, 0, -1, '取消'),
                    ('control', [2, 46, 62, 62], 12, 0, 0, '返回'),
                    ('text', [20, 48, 44, 60], 12, 0, -1, '返回')]
        self.assertTrue(checked_compact_recovery(frame, elements, 'zh-CN'))
        self.assertFalse(checked_compact_recovery(frame, [*elements[:-1], (*elements[-1][:-1], '返')], 'zh-CN'))
        self.assertFalse(checked_compact_recovery(frame, [(*elements[0][:4], 0, '重试下载'), *elements[1:]], 'zh-CN'))
        self.assertFalse(checked_compact_recovery({**frame, 'original_width': 128}, elements, 'zh-CN'))

    def test_current_spec_has_exactly_one_mapping_for_each_clause(self):
        clauses = verify()
        grouped = defaultdict(set)
        for clause in clauses:
            grouped[clause['section']].update(clause['cases'])
        self.assertEqual(set(grouped), set(range(8)))
        self.assertIn('A-02', grouped[5])
        self.assertIn('H-01', grouped[6])

    def test_spec_edit_and_new_row_require_a_case_review(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'catalog').mkdir()
            (root / 'scripts').mkdir()
            (root / 'scripts/tests').symlink_to(ROOT / 'scripts/tests', target_is_directory=True)
            (root / 'catalog/core-acceptance.json').write_bytes((ROOT / 'catalog/core-acceptance.json').read_bytes())
            spec = root / SPEC
            spec.parent.mkdir(parents=True)
            current = '## 1. Test\n- Exact board\n'
            spec.write_text(current)
            clause, = list(spec_clauses(spec))
            coverage = dict(clauses=[dict(id=clause['id'], sha256=clause['sha256'], cases=['H-01'])])
            (root / COVERAGE).write_text(json.dumps(coverage))
            self.assertEqual(len(verify(root)), 1)
            spec.write_text(current.replace('Exact board', 'Any board'))
            with self.assertRaisesRegex(ValueError, 'requirement changed'):
                verify(root)
            spec.write_text(current + '| New requirement | Result |\n')
            with self.assertRaisesRegex(ValueError, 'inventory changed'):
                verify(root)

    def test_spec_execution_preserves_pending_and_rejects_missing_cases(self):
        clauses = [{'id': 'S02-01', 'cases': ['N-05']}]
        report = {'modules': {'test_input': {'passed': True}}, 'branches': [{
            'id': 'N-05', 'host_modules': ['test_input'],
            'cases': {kind: {'id': f'N-05/{kind}', 'external_evidence': {'board': 'pending'}}
                      for kind in ('positive', 'negative', 'boundary')},
        }]}
        self.assertEqual(attach_execution(clauses, report), {
            'mapped': 1, 'all_host_modules_passed': 1, 'external_evidence_pending': 1,
        })
        self.assertEqual(clauses[0]['pending_external_evidence'], ['board'])
        report['modules'].clear()
        self.assertFalse(attach_execution(clauses, report)['all_host_modules_passed'])
        del report['branches'][0]['cases']['boundary']
        with self.assertRaisesRegex(ValueError, 'missing N-05'):
            attach_execution(clauses, report)

    def test_spec_applies_case_evidence_only_to_the_verified_environment(self):
        catalog = {'branches': [{'id': 'P0-01', 'host_tests': ['test_a'],
                                'external': ['isolated-hub', 'board'],
                                **{kind: kind for kind in ('positive', 'negative', 'boundary')}}]}
        report = {'modules': {'test_a': {'test_count': 1, 'passed': True}},
                  'branches': [{'id': 'P0-01', 'host_modules': ['test_a'], 'cases': {
                      kind: {'id': f'P0-01/{kind}', 'expected': kind,
                             'external_evidence': {'isolated-hub': 'pending', 'board': 'pending'}}
                      for kind in ('positive', 'negative', 'boundary')}}]}
        key = 'P0-01/negative', 'isolated-hub'
        evidence = {key: {'expectation': 'negative', 'status': 'passed'}}
        for _, kind, _, host_passed, external, _ in checked_execution_cases(catalog, report, evidence):
            self.assertTrue(host_passed)
            self.assertEqual(external, {'isolated-hub': 'passed' if kind == 'negative' else 'pending',
                                        'board': 'pending'})
        evidence[key]['expectation'] = 'boundary'
        with self.assertRaisesRegex(ValueError, 'different expectation'):
            list(checked_execution_cases(catalog, report, evidence))
        report['branches'][0]['cases']['negative']['external_evidence'].pop('board')
        with self.assertRaisesRegex(ValueError, 'evidence requirements differ'):
            list(checked_execution_cases(catalog, report))

    def test_strict_upstream_requires_every_adapter_and_resolved_field(self):
        report = {'upstream_inventory_gaps': {'release_missing_from_catalog': []},
                  'upstream_variants_without_core_adapter': [],
                  'variants': [{'board': 'test', 'identity_equal': True}],
                  'field_checks': {'equal': 3, 'runtime-match': 1}}
        complete = exact_source_gaps(report)
        self.assertFalse(any(complete['inventory'].values()))
        self.assertFalse(complete['missing_adapters'] or complete['field_findings'])
        report['upstream_variants_without_core_adapter'] = ['missing']
        self.assertEqual(exact_source_gaps(report)['missing_adapters'], ['missing'])
        report['field_checks'].update(conditional=2, unresolved=1, **{'runtime-different': 1})
        self.assertEqual(exact_source_gaps(report)['field_findings'],
                         {'conditional': 2, 'unresolved': 1, 'runtime-different': 1})

    def test_only_exact_source_verified_display_exclusions_satisfy_adapter_gate(self):
        data = b'No usable display on the stock board.'
        path = 'sample/README.md'
        review = dict(name='headless', board='sample', decision='excluded_no_display',
                      reason='Stock configuration has no display.',
                      evidence=[dict(path=path, sha256=hashlib.sha256(data).hexdigest())])
        reviews = dict(schema_version=1, upstream_commit='locked', reviews=[review])
        board = {'headless': {'board': 'sample'}}
        read = lambda name, directory: data if (name, directory) == (path, 'sample') else None
        reviewed = verified_exclusions(reviews, 'locked', board, {}, read)
        self.assertEqual(reviewed, {'headless': review})
        report = dict(upstream_inventory_gaps={}, upstream_variants_without_core_adapter=['headless', 'other'],
                      reviewed_out_of_scope=list(reviewed.values()), variants=[], field_checks={})
        self.assertEqual(exact_source_gaps(report)['missing_adapters'], ['other'])
        with self.assertRaisesRegex(ValueError, 'evidence changed'):
            verified_exclusions(reviews, 'locked', board, {}, lambda name, directory: b'wrong')
        with self.assertRaisesRegex(ValueError, 'conflicts with'):
            verified_exclusions(reviews, 'locked', board, {'headless': {}}, read)
        with self.assertRaisesRegex(ValueError, 'another upstream commit'):
            verified_exclusions(reviews, 'new', board, {}, read)
        with self.assertRaisesRegex(ValueError, 'conflicts with'):
            verified_exclusions({**reviews, 'reviews': [review, review]}, 'locked', board, {}, read)
        for invalid in ('other/README.md', 'sample/../other/README.md'):
            with self.subTest(invalid=invalid), self.assertRaisesRegex(ValueError, 'invalid .* evidence path'):
                verified_exclusions({**reviews, 'reviews': [
                    {**review, 'evidence': [{**review['evidence'][0], 'path': invalid}]}
                ]}, 'locked', board, {}, read)

    def test_upstream_macro_alias_gpio_nc_and_mismatch(self):
        header = b'''#define DISPLAY_DC_PIN (GPIO_NUM_3)
#define DISPLAY_RST_PIN GPIO_NUM_NC
#define LCD_DC_ALIAS DISPLAY_DC_PIN
#if MODEL
#define DISPLAY_WIDTH 320
#else
#define DISPLAY_WIDTH 240
#endif
'''
        resolved = numeric_macros(header)
        fields = dict(dc=('LCD_DC_ALIAS',), reset=('DISPLAY_RST_PIN',), width=('DISPLAY_WIDTH',))
        results = compare_fields('panel', dict(dc=3, reset=-1, width=240), resolved, fields)
        self.assertEqual([row['status'] for row in results], ['equal', 'equal', 'conditional'])
        results = compare_fields('panel', dict(dc=4, reset=0, width=0), resolved, fields)
        self.assertEqual([row['status'] for row in results], ['different'] * 3)

    def test_upstream_display_choice_excludes_other_panel_branches_only_for_the_exact_variant(self):
        choices = display_choices(b'''
choice DISPLAY_OLED_TYPE
    config OLED_32
        bool "32"
    config OLED_64
        bool "64"
endchoice
''')
        board = 'main/boards/example/config.h'
        files = {board: b'''
#ifndef BOARD_H
#if CONFIG_OLED_32 // display variant
#include "panel32.h"
#elif defined(CONFIG_OLED_64)
#include "panel64.h"
#else
#define DISPLAY_HEIGHT 48
#endif
#endif
#if RUNTIME_DETECT
#define DISPLAY_RST_PIN 3
#else
#define DISPLAY_RST_PIN 5
#endif
''', 'main/boards/example/panel32.h': b'#define DISPLAY_HEIGHT 32\n',
                 'main/boards/example/panel64.h': b'#define DISPLAY_HEIGHT 64\n'}
        for n in (32, 64):
            setting = variant_settings({'name': f'display-{n}', 'sdkconfig_append': [f'CONFIG_OLED_{n}=y']}, choices)
            headers = local_headers(files, board, setting)
            values = numeric_macros(b'\n'.join(headers.values()))
            self.assertEqual(values, {'DISPLAY_RST_PIN': {3, 5}, 'DISPLAY_HEIGHT': {n}})
        self.assertEqual(numeric_macros(b'\n'.join(local_headers(files, board).values()))['DISPLAY_HEIGHT'], {32, 48, 64})
        with self.assertRaisesRegex(ValueError, 'conflicting upstream display choices'):
            variant_settings({'name': 'invalid', 'sdkconfig_append': ['CONFIG_OLED_32=y', 'CONFIG_OLED_64=y']}, choices)
        processed = active_variant_source(b'#if UNKNOWN\n#define W 12\n#elif CONFIG_OLED_64\n#define W 64\n'
                                          b'#else\n#define W 0\n#endif', {'CONFIG_OLED_64': True})
        self.assertEqual(numeric_macros(processed)['W'], {12, 64})

    def test_upstream_oled_compares_the_build_height_instead_of_a_shared_port_default(self):
        port = {'screen': {'driver': 'ssd1306', 'width': 128, 'height': 64, 'orientation': 'board-defined'},
                'display_config': {'width': 128, 'height': 64},
                'screen_variants': {'short': {'height': 32}}}
        panel = effective_panel(port, 'short', {'oled_height': 32})
        check, = compare_fields('panel', panel, {'DISPLAY_HEIGHT': {32}}, {'height': ('DISPLAY_HEIGHT',)})
        self.assertEqual((check['core'], check['status']), (32, 'equal'))
        panel = effective_panel(port, 'short', {'oled_height': 64})
        check, = compare_fields('panel', panel, {'DISPLAY_HEIGHT': {32}}, {'height': ('DISPLAY_HEIGHT',)})
        self.assertEqual(check['status'], 'different')

    def test_kconfig_board_choice_and_scoped_panel_default_follow_exact_build(self):
        choices = display_choices(b'''
choice BOARD_TYPE
    config BOARD_P4_7B
        bool "7B"
    config BOARD_P4_8
        bool "8"
endchoice
choice DISPLAY_P4_7B
    depends on BOARD_P4_7B && (IDF_TARGET_ESP32P4 || READER)
    default PANEL_600
    config PANEL_600
        bool "600"
    config PANEL_800
        bool "800"
endchoice
choice DISPLAY_UNKNOWN
    depends on UNKNOWN
    default PANEL_UNKNOWN
    config PANEL_UNKNOWN
        bool "unknown"
endchoice
''')
        header = b'''
#if CONFIG_BOARD_P4_8 || (CONFIG_BOARD_P4_7B && defined(CONFIG_PANEL_800))
#define DISPLAY_HEIGHT 800
#elif CONFIG_BOARD_P4_7B && CONFIG_PANEL_600
#define DISPLAY_HEIGHT 600
#else
#define DISPLAY_HEIGHT 999
#endif
'''

        def heights(settings):
            return numeric_macros(active_variant_source(header, settings))['DISPLAY_HEIGHT']

        build = {'name': 'p4-7b'}
        exact = dict(board='CONFIG_BOARD_P4_7B', target='esp32p4')
        standard = variant_settings(build, choices, **exact)
        self.assertEqual(heights(standard), {600})
        self.assertNotIn('CONFIG_PANEL_UNKNOWN', standard)
        self.assertEqual(heights(variant_settings(build, choices, board='CONFIG_BOARD_P4_8')), {800})
        self.assertEqual(heights(variant_settings(build, choices, board='CONFIG_BOARD_P4_7B')), {600, 800, 999})
        sdk = ['CONFIG_PANEL_600=y']
        override = {'name': 'p4-7b-alt', 'sdkconfig_append': ['# CONFIG_PANEL_600 is not set', 'CONFIG_PANEL_800=y']}
        self.assertEqual(heights(variant_settings(override, choices, sdk_defaults=sdk, **exact)), {800})
        with self.assertRaisesRegex(ValueError, 'conflicting upstream display choices'):
            variant_settings({'name': 'conflict', 'sdkconfig_append': ['CONFIG_PANEL_800=y']},
                             choices, sdk_defaults=sdk, **exact)

    def test_board_identity_requires_locked_cmake_route_and_exact_mixed_case_symbol(self):
        v1, v2 = 'CONFIG_BOARD_TYPE_ePaper_v1', 'CONFIG_BOARD_TYPE_ePaper_v2'
        choices, = display_choices(b'''
choice BOARD_TYPE
    config BOARD_TYPE_ePaper_v1
        bool "v1"
    config BOARD_TYPE_ePaper_v2
        bool "v2"
endchoice
''')
        cmake = b'''
if(CONFIG_BOARD_TYPE_ePaper_v1)
    set(BOARD_DIR "maker/epaper")
elseif(CONFIG_BOARD_TYPE_ePaper_v2)
    set(BOARD_DIR "maker/epaper")
else()
    set(BOARD_DIR "unrelated")
endif()
'''
        routes = board_directory_routes(cmake)
        build = {'name': 'epaper-v2', 'sdkconfig_append': [v2 + '=y']}
        self.assertTrue(matches_board_route(build, 'maker/epaper', v2, routes, choices.members))
        self.assertFalse(matches_board_route(build, 'maker/epaper', v1, routes, choices.members))
        self.assertFalse(matches_board_route(build, 'unrelated', v2, routes, choices.members))
        self.assertFalse(matches_board_route(build, 'maker/epaper', v2.upper(), routes, choices.members))
        self.assertEqual(variant_settings(build, [choices]), {v1: False, v2: True})

    def test_source_feature_definitions_resolve_only_on_reachable_branches(self):
        source = b'''
#define HAS_PANEL (0)
#if defined(HAS_PANEL) && !HAS_PANEL
#define DISPLAY_WIDTH 128
#else
#define DISPLAY_WIDTH 240
#endif
#if UNKNOWN_REVISION
#define FLIPPED 1
#else
#undef FLIPPED
#endif
#ifdef FLIPPED
#define DISPLAY_HEIGHT 64
#else
#define DISPLAY_HEIGHT 32
#endif
#undef HAS_PANEL
#ifdef HAS_PANEL
#define DISPLAY_WIDTH 999
#endif
'''
        self.assertEqual(numeric_macros(active_variant_source(source, {})),
                         {'HAS_PANEL': {0}, 'DISPLAY_WIDTH': {128}, 'FLIPPED': {1}, 'DISPLAY_HEIGHT': {32, 64}})
        enabled = numeric_macros(active_variant_source(source, {'UNKNOWN_REVISION': True}))
        self.assertEqual(enabled['DISPLAY_HEIGHT'], {64})
        disabled = numeric_macros(active_variant_source(source, {'UNKNOWN_REVISION': False}))
        self.assertEqual(disabled['DISPLAY_HEIGHT'], {32})

    def test_standalone_kconfig_default_n_yields_to_the_exact_variant(self):
        source = b'''
config BOARD_EXTERNAL_AMP
    bool "External amplifier"
    default n
config MAY_BE_ENABLED
    bool "Selectable"
    default n
config ACTIVATOR
    bool "Activator"
    select MAY_BE_ENABLED
config POWER_MODE
    bool "Alternate power"
    default y if PLATFORM
    default n
'''
        defaults = disabled_kconfig_defaults(source, [])
        self.assertEqual(defaults, {'CONFIG_BOARD_EXTERNAL_AMP'})
        self.assertEqual(variant_settings({'name': 'onboard'}, [], disabled_defaults=defaults),
                         {'CONFIG_BOARD_EXTERNAL_AMP': False})
        self.assertEqual(variant_settings({'name': 'external', 'sdkconfig_append': ['CONFIG_BOARD_EXTERNAL_AMP=y']},
                                          [], disabled_defaults=defaults), {'CONFIG_BOARD_EXTERNAL_AMP': True})

    def test_touch_aliases_keep_case_and_polling_requires_shared_pin_source_evidence(self):
        macros = numeric_macros(b'''#define I2C_Touch_SDA_PIN GPIO_NUM_17
#define TOUCH_INT GPIO_NUM_21
#define SY6970_INT 21
#define PCF85063_INT 21
#define ICM20948_INT 21
''')
        self.assertEqual(macros['I2C_Touch_SDA_PIN'], {17})
        power = {'touch_shared_interrupt_gpio': 21, 'touch_interrupt_policy': 'poll; do not reconfigure shared IRQ'}
        upstream = b'auto panel = new Cst2xxse(i2c_bus_, 0x5A);'
        core = '''const TouchConfig kTouch{ .interrupt = -1, };
HardwareBoard() : TouchSpiBoard(kConfig, driver, kTouch, esp_lcd_touch_new_i2c_cst226se) {}'''
        for source, symbols, expected in (
                (upstream, macros, 'runtime-match'),
                (upstream + b' gpio_set_direction(TOUCH_INT, GPIO_MODE_INPUT);', macros, 'different'),
                (upstream, dict(macros, SY6970_INT={22}), 'different')):
            checks = compare_fields('touch', {'interrupt': -1}, symbols, {'interrupt': ('TOUCH_INT',)})
            compare_lilygo_shared_touch_irq(checks, power, symbols, [('board.cc', source)], core)
            self.assertEqual(checks[0]['status'], expected)

    def test_matrix_and_epaper_dimensions_follow_the_display_construction(self):
        macros = numeric_macros(b'''
#define TILE_WIDTH 64
#define TILE_HEIGHT 32
#define ROWS 2
#define COLUMNS 2
#define DISPLAY_WIDTH (TILE_WIDTH * COLUMNS)
#define DISPLAY_HEIGHT (TILE_HEIGHT * ROWS)
#define INVALID (INVALID * 2)
''')
        sources = [('matrix.cc', b'display_ = new CustomMatrixDisplay(DISPLAY_WIDTH, DISPLAY_HEIGHT);'
                                  b'stats_ = new CustomMatrixDisplay(5, 5);')]
        measurements = panel_display_dimensions(sources, macros)
        self.assertEqual(measurements['width']['values'], {128})
        self.assertEqual(measurements['height']['values'], {64})
        self.assertNotIn('INVALID', macros)
        epd = [('epd.cc', b'display_ = new CustomEpdDisplay(NULL, NULL, 800, 480, 0, 0, false);')]
        measurements = panel_display_dimensions(epd, {})
        checks = [{'field': 'panel.width', 'core': 799, 'status': 'unresolved'},
                  {'field': 'panel.height', 'core': 480, 'status': 'unresolved'}]
        attach_panel_initializers(checks, measurements)
        self.assertEqual([check['status'] for check in checks], ['runtime-different', 'runtime-match'])

    def test_runtime_gap_and_explicit_memory(self):
        sources = [('board.cc', b'esp_lcd_panel_set_gap(panel, 0x16, 0);')]
        self.assertEqual(runtime_panel_gaps(sources), [('board.cc', 22, 0)])
        self.assertEqual(explicit_sdk_options(['CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y',
                                               'CONFIG_ESPTOOLPY_FLASHMODE_OPI=y',
                                               'CONFIG_SPIRAM_MODE_OCT=y']),
                         {'flash_mb': 32, 'psram': 'oct', 'flash_mode': 'opi'})
        self.assertEqual(explicit_sdk_options(['CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y',
                                               'CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y']), {})
        self.assertEqual(explicit_sdk_options(['CONFIG_SPIRAM=n']), {'psram': 'none'})

    def test_upstream_display_uses_actual_clock_and_file_local_dimensions(self):
        macros = numeric_macros(b'#define LCD_CLOCK (20 * 1000 * 1000)\n#define SPI_CLOCK LCD_CLOCK\n')
        self.assertEqual(macros['SPI_CLOCK'], {20_000_000})
        source = b'''
#define WIDTH 240
#define HEIGHT 320
esp_lcd_panel_io_spi_config_t io = {};
io.pclk_hz = SPI_CLOCK;
display_ = new SpiLcdDisplay(io, panel, WIDTH, HEIGHT, 0, 0);
preview_ = new SpiLcdDisplay(io, panel, 480, 480, 0, 0);
'''
        checks = [{'field': f'panel.{name}', 'status': 'unresolved', 'core': value}
                  for name, value in [('width', 240), ('height', 320), ('clock_hz', 20_000_000)]]
        attach_panel_initializers(checks, panel_initializer_values([('board.cc', source)], macros))
        dimensions = panel_display_dimensions([('board.cc', source)], macros)
        attach_panel_initializers(checks, dimensions)
        self.assertEqual([c['status'] for c in checks], ['runtime-match'] * 3)
        checks[0]['core'] = 241
        attach_panel_initializers(checks, dimensions)
        self.assertEqual(checks[0]['status'], 'runtime-different')
        alternate = source.replace(b'new SpiLcdDisplay(io, panel, WIDTH', b'new SpiLcdDisplay(io, panel, 320')
        checks[0]['core'] = 240
        attach_panel_initializers(checks, panel_display_dimensions([('board.cc', source),
                                                                    ('other.cc', alternate)], macros))
        self.assertEqual(checks[0]['status'], 'conditional')

    def test_included_gpio_aliases_stay_inside_the_board_source(self):
        board = 'main/boards/example/'
        files = {
            board + 'config.h': b'#include "pins.h"\n#include "../other/config.h"\n#define DISPLAY_BL (static_cast<gpio_num_t>(LCD_BL))\n',
            board + 'pins.h': b'#include "config.h"\n#define LCD_BL GPIO_NUM_18\n',
            'main/boards/other/config.h': b'#define UNRELATED 20\n',
        }
        headers = local_headers(files, board + 'config.h')
        self.assertEqual(set(headers), {board + 'config.h', board + 'pins.h'})
        macros = numeric_macros(b'\n'.join(headers.values()))
        self.assertEqual(macros, {'DISPLAY_BL': {18}, 'LCD_BL': {18}})

    def test_absent_base_frame_does_not_count_as_a_localization_gap(self):
        path = Path('unused')
        languages = {'en': {'Latest'}, 'ja': set()}
        self.assertEqual(localized_layout({}, None, path, languages), {})
        self.assertEqual(localized_layout({}, 'Market empty', path, languages),
                         {'en': ['此语言无同名分屏'], 'ja': ['此语言无同名分屏']})
        self.assertEqual(localized_layout({}, 'Latest', path, languages)['en'], ['此语言无同名分屏'])

    def test_localized_input_exceptions_use_each_frame_actions_and_geometry(self):
        frame = {'scene': '05-wifi-setup', 'action_labels': [], 'content_regions': [], 'mode': 'list',
                 'font_sizes': [], 'progress_indicators': [], 'progress_percent': None}
        trace_line = 'control\t{}\t40\t{}\t64\t12\t0\t-1\t{}\n'
        with TemporaryDirectory() as directory:
            root = Path(directory)
            for locale in ('zh-CN', 'en'):
                (root / locale).mkdir()
            capture = root / 'en' / 'WIFI SETUP.tsv'
            capture.write_text(trace_line.format(12, 80, 'Back'))
            args = ('WIFI SETUP', root / 'zh-CN', {'en': {'WIFI SETUP'}})
            self.assertEqual(localized_layout(frame, *args, touch=True)['en'], ['布局检查通过'])
            self.assertEqual(localized_layout(frame, *args, mode='single-key')['en'], ['布局检查通过'])
            self.assertIn('控件数量 0→1', localized_layout(frame, *args, mode='two-key')['en'])
            capture.write_text(trace_line.format(12, 80, 'Remove'))
            trace.cache_clear()
            self.assertIn('控件数量 0→1', localized_layout(frame, *args, touch=True)['en'])

            listing = dict(frame, scene='01-startup', action_labels=[{'action': 'BOOT'}])
            capture = root / 'en' / 'Startup apps.tsv'
            args = ('Startup apps', root / 'zh-CN', {'en': {'Startup apps'}})
            one = trace_line.format(12, 80, 'Voice assistant')
            capture.write_text(one)
            self.assertEqual(localized_layout(listing, *args, touch=True)['en'], ['布局检查通过'])
            capture.write_text(one + trace_line.format(82, 120, 'End voice'))
            trace.cache_clear()
            self.assertIn('控件数量 1→2', localized_layout(listing, *args, touch=True)['en'])

    def test_touch_return_comparison_preserves_other_actions_and_detects_missing_back(self):
        planned = [{'action': key, 'label': key, 'selected': i == 0, 'font_px': 12,
                    'control_bounds': [4 + i * 42, 46, 42 + i * 42, 60]}
                   for i, key in enumerate(('打开', '返回', '移除'))]
        frame = {'scene': '27-detail-update', 'mode': 'list', 'action_labels': planned,
                 'action_regions': [{'controls': [0, 1, 2], 'gap': 4}], 'font_sizes': [],
                 'content_regions': [], 'progress_indicators': [], 'progress_percent': None}
        title = ('title', [20, 0, 124, 14], 16, 0, -1, 'App')
        header = ('header-back', [0, 0, 20, 14], 0, -1, -1, '返回')
        voice = ('control', [24, 74, 94, 90], 12, 0, -1, '按住说话')
        app_actions = [('control', ref['control_bounds'][:], 12, 0, int(ref['selected']), ref['action'])
                       for ref in (planned[0], planned[2])]
        elements = [title, header, *app_actions, voice]
        adjustment = touch_header_return(frame, elements, True, 'zh-CN')
        self.assertEqual(adjustment, (1, voice[1]))
        self.assertFalse(compare(frame, elements, header_return=adjustment))
        self.assertIsNone(touch_header_return(frame, elements, False, 'zh-CN'))
        self.assertIsNone(touch_header_return(frame, [title, *app_actions, voice], True, 'zh-CN'))
        self.assertIsNone(touch_header_return(frame, [*elements, header], True, 'zh-CN'))
        label = (*app_actions[1][:5], '更新固件')
        self.assertIn('控件操作有差异', compare(frame, [title, header, app_actions[0], label, voice],
                                                    header_return=adjustment))
        invalid_voice = ('control', [24, 40, 94, 56], 12, 0, -1, '按住说话')
        self.assertEqual(touch_header_return(frame, [title, header, *app_actions, invalid_voice], True, 'zh-CN'),
                         (1, None))

    def test_system_information_rejects_old_network_buttons(self):
        labels = ('启动器版本', '网络', '可用空间', '设备登记')
        fields = [('text', [6, 30 + i * 16, 78, 46 + i * 16], 12, 0, -1, label)
                  for i, label in enumerate(labels)]
        labels = ('配置 Wi-Fi', '插入SIM卡，检查信号', '连接USB网络适配器')
        setup = ('control', [6, 103, 220, 119], 12, 0, 1, '重配 Wi-Fi')
        self.assertEqual(adjusted_scene_findings('50-system', [*fields, setup], [fields], 'six'), [])
        for label in labels:
            with self.subTest(label=label):
                control = ('control', [6, 103, 220, 119], 12, 0, 1, label)
                self.assertIn('出现已移除的联网或登记按钮',
                              adjusted_scene_findings('50-system', [*fields, control], [fields], 'six'))

    def test_physical_back_requires_the_correct_visible_hint(self):
        frame = {'scene': '23-empty-results', 'action_labels': [{'action': '返回'}]}
        back = ('back-key-hint', [4, 52, 160, 64], 12, 0, -1, 'BOOT ×2 · 返回')
        text = ('text', [4, 52, 100, 64], 12, 0, -1, back[5])
        self.assertEqual(physical_return_reference(frame, [back, text], False, 'two-key', 'zh-CN'), (0, None))
        self.assertIsNone(physical_return_reference(frame, [back], False, 'two-key', 'zh-CN'))
        self.assertIsNone(physical_return_reference(frame, [back, text], False, 'single-key', 'zh-CN'))
        self.assertIsNone(physical_return_reference(frame, [back, text], True, 'two-key', 'zh-CN'))
        wrong_hint = (*back[:5], 'BOOT ×2 · 栏目')
        self.assertIsNone(physical_return_reference(frame, [wrong_hint, text], False, 'two-key', 'zh-CN'))

    def test_touch_voice_footer_does_not_hide_extra_buttons_or_bad_focus(self):
        action = {'action': '返回', 'label': '返回', 'control_bounds': [4, 40, 80, 60],
                  'font_px': 12, 'selected': False}
        frame = {'scene': '31-download', 'mode': 'state', 'action_labels': [action],
                 'content_regions': [], 'font_sizes': [], 'progress_indicators': [], 'progress_percent': None}
        title = ('title', [4, 0, 160, 16], 12, 0, -1, '安装中')
        back = ('control', action['control_bounds'], 12, 0, -1, '返回')
        voice = ('control', [4, 68, 80, 88], 12, 0, -1, '按住说话')
        self.assertFalse(compare(frame, [title, back, voice], touch=True))
        self.assertIn('控件数量 1→2', compare(frame, [title, back, voice]))
        self.assertIsNone(touch_footer_voice(frame, [title, back, (*voice[:4], 1, voice[5])], True, 'zh-CN'))
        self.assertIsNone(touch_footer_voice(frame, [title, back, voice, voice], True, 'zh-CN'))
        self.assertIn('控件数量 1→0', compare(frame, [title, voice], touch=True))

    def test_single_viewport_allows_only_the_actual_visible_inventory_counter(self):
        frame = {'scene': '13-installed', 'mode': 'list', 'content_part': 1, 'content_parts': 1,
                 'position': 0, 'items_count': 3, 'action_labels': [], 'content_regions': [],
                 'font_sizes': [12], 'progress_indicators': [], 'progress_percent': None}
        def comparison(label, kind='text'):
            counter = ('page', [68, 0, 96, 16], 12, 0, -1, label)
            text = (kind, [70, 2, 95, 14], 12, 0, -1, label)
            return compare(frame, [counter, text])

        self.assertFalse(comparison('1/3'))
        self.assertEqual(comparison('2/3'), ['页码'])
        self.assertEqual(comparison('1/4'), ['页码'])
        self.assertEqual(comparison('1/3', 'clip-text'), ['页码'])
        frame['position'] = 1
        self.assertEqual(comparison('1/3'), ['页码'])

    def test_short_update_reference_keeps_missing_body_visible_without_using_recovery(self):
        frame = {'scene': '53-core-update', 'content_part': 2, 'pagination_reason': 'body-length',
                 'original_width': 128, 'original_height': 32, 'focus_index': -1, 'action_labels': []}
        elements = [('title', [2, 0, 126, 13], 12, 65535, -1, '小壳 / 正在下载并校验'),
                    ('control', [2, 16, 64, 32], 12, 65535, 1, '取消安装'),
                    ('control', [65, 16, 126, 32], 12, 0, 0, '返回')]
        self.assertIn('提醒', compact_body_difference(frame, {ACTIVE}, elements))
        self.assertIsNone(compact_body_difference(frame, {'Core update paused'}, elements))
        self.assertIsNone(compact_body_difference(dict(frame, content_part=1), {ACTIVE}, elements))
        self.assertIsNone(compact_body_difference(dict(frame, focus_index=1), {ACTIVE}, elements))
        self.assertIsNone(compact_body_difference(frame, {ACTIVE}, elements[:-1]))
        complete = [*elements, ('text', [2, 0, 126, 13], 12, 65535, -1, '请保持供电，固件和登记信息将保留')]
        self.assertIsNone(compact_body_difference(frame, {ACTIVE}, complete))

    def test_strict_visual_coverage_requires_locales_and_actual_image_comparison(self):
        self.assertFalse(reference_alignment_gaps({'结构检查通过': 3, '不适用': 1}, {}, True))
        self.assertEqual(reference_alignment_gaps({'结构检查通过': 3}, {}, False), ['未对照像素图'])
        self.assertEqual(reference_alignment_gaps({'缺宿主语言': 1, '缺对应帧': 1},
                                                  {'ja': {'此语言无同名分屏': 2}}, True),
                         ['缺对应帧', '缺宿主语言', '多语言布局待核'])

    def test_upstream_inventory_and_sdk_version_boundary(self):
        definitions = [{'name': 'current', 'idf_version': '>=6.0'},
                       {'name': 'older', 'idf_version': '<6.0'}]
        source = {'main/boards/generic/config.json': json.dumps({
            'target': 'esp32p4', 'builds': definitions,
        }).encode()}
        self.assertEqual(set(upstream_inventory(source, '6.0')), {'current', 'older'})
        self.assertTrue(upstream_inventory(source, '6.0')['current']['sdk_eligible'])
        self.assertFalse(upstream_inventory(source, '6.0')['older']['sdk_eligible'])
        self.assertTrue(upstream_inventory(source, '5.5.4')['older']['sdk_eligible'])
        with self.assertRaisesRegex(ValueError, 'duplicate upstream release name'):
            upstream_inventory({**source, 'main/boards/second/config.json': next(iter(source.values()))}, '6.0')

    def test_upstream_storage_precedence_uses_the_exact_variant(self):
        source = {'sdkconfig.defaults': b'CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y\n',
                  'sdkconfig.defaults.esp32': b'CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y\n'}
        variant = {'target': 'esp32', 'flash_mb': 4}
        check, = memory_checks(source, variant, {})
        self.assertEqual((check['status'], check['upstream_source']), ('equal', 'sdkconfig.defaults.esp32'))
        build = {'sdkconfig_append': ['CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y']}
        check, = memory_checks(source, variant, build)
        self.assertEqual((check['status'], check['upstream_candidates']), ('different', [8]))
        self.assertEqual(memory_checks(source, dict(variant, flash_mb=8), build)[0]['status'], 'equal')

    def test_hardware_panel_initializer_tracks_driver_settings_and_unknown_branches(self):
        source = b"""
const unrelated_io_config wrong = {.pclk_hz = 53, .spi_mode = 2};
esp_lcd_panel_io_spi_config_t io_config = {
    .cs_gpio_num = GPIO_NUM_0, .dc_gpio_num = BOARD_DC,
    .pclk_hz = 40 * 1000 * 1000, .spi_mode = 3,
};
esp_lcd_panel_dev_config_t reset_config = {.reset_gpio_num = dynamic_reset()};
"""
        checks = [{'field': k, 'status': 'unresolved', 'core': v} for k, v in (
            ('panel.clock_hz', 40000000), ('panel.cs', 0), ('panel.dc', 4),
            ('panel.spi_mode', 0), ('panel.reset', -1),
        )]
        evidence = panel_initializer_values([('board.cc', source)], {'BOARD_DC': {4, 5}})
        attach_panel_initializers(checks, evidence)
        self.assertEqual([row['status'] for row in checks],
                         ['runtime-match', 'runtime-match', 'conditional', 'runtime-different', 'unresolved'])
        self.assertEqual(checks[-1]['initializer']['unresolved_expressions'], ['dynamic_reset()'])

    def test_rgb_clock_and_file_local_gpio_are_read_from_the_active_initializer(self):
        source = b"""
esp_lcd_rgb_panel_config_t unused = {.timings = {.pclk_hz = 9000000}};
esp_lcd_rgb_panel_config_t board = {.timings = {.pclk_hz = 16 * 1000 * 1000}};
esp_lcd_new_rgb_panel(&board, &panel);
#define LCD_DC_PIN GPIO_NUM_41
esp_lcd_panel_io_spi_config_t io_config = {};
io_config.dc_gpio_num = static_cast<gpio_num_t>(LCD_DC_PIN);
"""
        checks = [{'field': 'panel.clock_hz', 'status': 'unresolved', 'core': 16000000},
                  {'field': 'panel.dc', 'status': 'unresolved', 'core': 41}]
        attach_panel_initializers(checks, panel_initializer_values([('board.cc', source)], {}))
        self.assertEqual([c['status'] for c in checks], ['runtime-match', 'runtime-match'])
        self.assertEqual(checks[0]['initializer']['candidates'], [16000000])
        changed = source.replace(b'esp_lcd_new_rgb_panel(&board,', b'esp_lcd_new_rgb_panel(&unused,')
        attach_panel_initializers(checks, panel_initializer_values([('board.cc', changed)], {'LCD_DC_PIN': {5}}))
        self.assertEqual([c['status'] for c in checks], ['runtime-different', 'conditional'])

    def test_board_spi_probe_and_operating_clock_are_both_reported(self):
        source = b"""
esp_lcd_panel_io_spi_config_t io = {.pclk_hz = 3 * 1000 * 1000};
esp_lcd_new_panel_io_spi(QSPI, &io, &handle);
esp_lcd_panel_io_del(handle);
io.pclk_hz = 80 * 1000 * 1000;
esp_lcd_new_panel_io_spi(QSPI, &io, &handle);
"""
        checks = [{'field': 'panel.clock_hz', 'status': 'unresolved', 'core': 80000000}]
        attach_panel_initializers(checks, panel_initializer_values([('board.cc', source)], {}))
        self.assertEqual(checks[0]['status'], 'conditional')
        self.assertEqual(checks[0]['initializer']['candidates'], [3000000, 80000000])

        source = source.replace(b'esp_lcd_panel_io_del', b'esp_lcd_panel_io_rx_param(handle, 0, id, 4);\n'
                                b'esp_lcd_panel_io_del') + b'esp_lcd_new_panel_st77916(handle, &panel_cfg, &panel);'
        sources = [('board.cc', source)]
        compare_panel_probe_clock(checks, {'clock_hz': 3000000}, sources, {})
        self.assertEqual(checks[0]['status'], 'runtime-match')
        compare_panel_probe_clock(checks, {'clock_hz': 80000000}, sources, {})
        self.assertEqual(checks[0]['status'], 'runtime-different')
        self.assertEqual(checks[0]['operating_clock_hz'], 80000000)
        checks[0]['status'] = 'conditional'
        compare_panel_probe_clock(checks, {'clock_hz': 3000000},
                                  [('board.cc', source.replace(b'st77916(handle,', b'st77916(other,'))], {})
        self.assertEqual(checks[0]['status'], 'conditional')

    def test_private_panel_selectors_need_locked_header_and_unmodified_compiler_inputs(self):
        from unittest.mock import patch
        path = 'main/boards/test/config.h'
        source = b'#if CONFIG_PANEL_A\n#define PANEL_A\n#else\n#define PANEL_B\n#endif\n'
        source += b'#ifdef PANEL_A\n#define LCD_WIDTH 240\n#endif\n#ifdef PANEL_B\n#define LCD_WIDTH 320\n#endif\n'
        private = {path: (hashlib.sha256(source).hexdigest(), ('PANEL_A', 'PANEL_B'))}
        for choose_a, width in ((True, 240), (False, 320)):
            headers, selectors = active_board_headers({path: source}, 'main/boards/test/',
                                                       {'CONFIG_PANEL_A': choose_a}, private)
            self.assertEqual(selectors, {'PANEL_A': choose_a, 'PANEL_B': not choose_a})
            self.assertEqual(numeric_macros(headers[path])['LCD_WIDTH'], {width})
        for files in ({path: source + b'\n'}, {path: source, 'main/CMakeLists.txt': b'add_definitions(-DPANEL_B)'}):
            headers, selectors = active_board_headers(files, 'main/boards/test/', {'CONFIG_PANEL_A': True}, private)
            self.assertFalse(selectors)
            self.assertEqual(numeric_macros(headers[path])['LCD_WIDTH'], {240, 320})

    def test_panel_clock_follows_st7701_vendor_config_and_repeated_spi_io(self):
        source = b"""
void extra() {
  esp_lcd_rgb_panel_config_t detached = {.pclk_hz = 999};
  esp_lcd_panel_io_spi_config_t io = {.spi_mode = 3};
  io.spi_mode = 1;
}
void display() {
  esp_lcd_rgb_panel_config_t rgb = {.pclk_hz = 16000000};
  st7701_vendor_config_t vendor = {.rgb_config = &rgb};
  esp_lcd_panel_dev_config_t config = {.vendor_config = &vendor};
  esp_lcd_new_panel_st7701(io, &config, &panel);
  esp_lcd_panel_io_spi_config_t io = DRIVER_CONFIG(CS, DC);
  io.spi_mode = 0;
  esp_lcd_new_panel_io_spi(SPI2_HOST, &io, &handle);
}
"""
        checks = [dict(field='panel.clock_hz', core=16000000, status='unresolved'),
                  dict(field='panel.spi_mode', core=0, status='unresolved')]
        attach_panel_initializers(checks, panel_initializer_values([('board.cc', source)], {}))
        self.assertEqual([row['status'] for row in checks], ['runtime-match', 'runtime-match'])
        mismatched = source.replace(b'.vendor_config = &vendor', b'.vendor_config = &other')
        self.assertNotIn('clock_hz', panel_initializer_values([('board.cc', mismatched)], {}))

    def test_panel_clock_in_rgb_timing_macro_follows_the_device_vendor_assignment(self):
        board = b"""
esp_lcd_rgb_panel_config_t rgb = {.timings = LCD_RATE()};
gc9503_vendor_config_t vendor = {.rgb_config = &rgb};
esp_lcd_panel_dev_config_t panel = {};
panel.vendor_config = &vendor;
esp_lcd_new_panel_gc9503(io, &panel, &handle);
"""
        header = b'#define LCD_RATE() ' + bytes([92]) + b'\n{ .pclk_hz = 16 * 1000 * 1000, .other = 0 }'
        sources = [('board.cc', board)]
        values = panel_initializer_values(sources, {}, [('driver.h', header)])
        self.assertEqual(values['clock_hz']['values'], {16000000})
        self.assertEqual(values['clock_hz']['files'], {'board.cc', 'driver.h'})
        absent = panel_initializer_values(sources, {}, [('driver.h', header.replace(b'LCD_RATE', b'OTHER'))])
        self.assertEqual(absent['clock_hz']['unknown'], {'LCD_RATE()'})

    def test_epaper_clock_is_read_from_display_transmit_io_not_probe_io(self):
        driver = b"""
void CustomEpdDisplay::spi_port_init() {
    spi_device_interface_config_t config = {};
    config.clock_speed_hz = 40 * 1000 * 1000;
    spi_bus_add_device(SPI3_HOST, &config, &handle);
}
void CustomEpdDisplay::spi_port_rx_init() {
    spi_device_interface_config_t config = {};
    config.clock_speed_hz = 8 * 1000 * 1000;
    spi_bus_add_device(SPI3_HOST, &config, &handle);
}
"""
        files = [('board.cc', b'display = new CustomEpdDisplay(io);'), ('display.cc', driver)]
        self.assertEqual(epaper_transfer_values(files, {})['clock_hz']['values'], {40000000})
        self.assertNotIn('clock_hz', epaper_transfer_values(files[1:], {}))

    def test_touch_bus_follows_typed_board_local_i2c_driver_and_keeps_other_peripherals_out(self):
        files = [('driver.cc', b'Cst816x::Cst816x(i2c_master_bus_handle_t handle, uint8_t address)'
                               b' : I2cDevice(handle, address) {}'),
                 ('board.cc', b"""
i2c_master_bus_config_t other = {.sda_io_num = 1, .scl_io_num = 2};
i2c_new_master_bus(&other, &storage);
i2c_master_bus_config_t ui = {.sda_io_num = 38, .scl_io_num = 39};
i2c_new_master_bus(&ui, &panel);
touch = new Cst816x(panel, 0x15);
codec = new Codec(storage, 0x25);
""")]
        active = touch_i2c_bus_values(files, {})
        self.assertEqual(active['touch.sda']['values'], {38})
        self.assertEqual(active['touch.scl']['values'], {39})
        self.assertFalse(touch_i2c_bus_values(files[1:], {}))

    def test_only_uncalled_display_initializers_are_removed_from_a_known_branch(self):
        source = b'''
#include "config.h"
    void InitializeIli9341Display() {
        run_ili9341();
    }
    void InitializeSt7789Display() {
        run_st7789();
    }
    Board() {
#ifdef LCD_TYPE_ILI9341_SERIAL
        InitializeIli9341Display();
#else
        InitializeSt7789Display();
#endif
    }
'''
        settings = {'CONFIG_BOARD_TYPE_TEST': True}
        selector = {'LCD_TYPE_ILI9341_SERIAL': True}
        methods = {'LCD_TYPE_ILI9341_SERIAL': ('InitializeIli9341Display', 'InitializeSt7789Display')}
        self.assertNotIn(b'run_st7789', active_board_code(source, settings, selector, methods))
        self.assertIn(b'run_st7789', active_board_code(source, settings, {}, methods))
        reused = source + b'void secondary() { InitializeSt7789Display(); }'
        self.assertIn(b'run_st7789', active_board_code(reused, settings, selector, methods))

    def test_documented_touch_requires_both_pins_and_distinguishes_a_wrong_gpio(self):
        sda = '| IO38 | I2C SDA | 音频+触摸共用 |'
        scl = '| IO39 | I2C SCL | 音频+触摸共用 |'
        checks = [dict(field='touch.sda', core=38, status='unresolved'),
                  dict(field='touch.scl', core=40, status='unresolved')]
        supply = lambda *lines: [('board/README.md', '\n'.join(lines).encode())]
        for ambig in (scl.replace('音频+触摸共用', '音频'), scl.replace('IO39', 'IO40') + '\n' + scl):
            attach_documented_touch_bus(checks, supply(sda, ambig))
            self.assertEqual([c['status'] for c in checks], ['unresolved', 'unresolved'])
        attach_documented_touch_bus(checks, supply(sda, scl))
        self.assertEqual([c['status'] for c in checks], ['documented-wiring-match', 'different'])
        self.assertEqual(checks[1]['upstream_candidates'], [39])

    def test_factory_orientation_selects_the_proven_empty_nvs_branch(self):
        source = b'''
Settings s("lcd_display", true);
bool landscape = s.GetInt("lcd_mode", 1) != 0;
if (landscape) {
    esp_lcd_panel_swap_xy(panel, true);
} else {
    esp_lcd_panel_swap_xy(panel, false);
}
'''
        nvs = '''
int32_t Settings::GetInt(const std::string& key, int32_t default_value) {
    int32_t value = 0;
    if (nvs_get_i32(handle, key.c_str(), &value) != ESP_OK) {
        return default_value;
    }
    return value;
}
'''
        core = '.swap_xy = true,'
        for board, nvs_source, expected in (
            (source, nvs, 'factory-default-match'),
            (source.replace(b'"lcd_mode", 1', b'"lcd_mode", 0'), nvs, 'runtime-different'),
            (source, nvs.replace('return default_value;', 'return 0;'), 'conditional'),
        ):
            with self.subTest(expected=expected):
                checks = [dict(field='panel.swap_xy', core=True, status='conditional')]
                attach_factory_orientation(checks, [('board.cc', board)], {}, core, nvs_source)
                self.assertEqual(checks[0]['status'], expected)

    def test_touch_bus_pins_follow_the_driver_handle_through_shared_i2c(self):
        source = b"""
i2c_master_bus_config_t storage = {.sda_io_num = 8, .scl_io_num = 9};
i2c_new_master_bus(&storage, &other_bus);
esp_lcd_new_panel_io_i2c(other_bus, &oled_cfg, &oled_io);
esp_lcd_new_panel_ssd1306(oled_io, &oled_cfg, &oled);
i2c_master_bus_config_t codec = {};
codec.sda_io_num = CODEC_SDA;
codec.scl_io_num = GPIO_NUM_2;
i2c_new_master_bus(&codec, &shared_bus);
esp_lcd_new_panel_io_i2c(shared_bus, &touch_cfg, &touch_io);
esp_lcd_touch_new_i2c_ft5x06(touch_io, &touch_cfg, &touch);
"""
        macros = {'CODEC_SDA': {1}}
        checks = compare_fields('touch', {'sda': 1, 'scl': 2}, {}, {'sda': (), 'scl': ()})
        pins = touch_i2c_bus_values([('board.cc', source)], macros)
        attach_panel_initializers(checks, pins)
        self.assertEqual([row['status'] for row in checks], ['runtime-match', 'runtime-match'])
        self.assertEqual([row['initializer']['candidates'] for row in checks], [[1], [2]])
        self.assertEqual(touch_i2c_bus_values(
            [('board.cc', source.replace(b'ft5x06(touch_io,', b'ft5x06(another_io,'))], macros), {})
        checks[0]['core'] = 8
        attach_panel_initializers(checks, pins)
        self.assertEqual(checks[0]['status'], 'runtime-different')

    def test_touch_bus_through_legacy_wrapper_or_lvgl_pointer_keeps_other_buses_distinct(self):
        source = b'''
i2c_config_t legacy = {};
legacy.sda_io_num = GPIO_NUM_8;
legacy.scl_io_num = GPIO_NUM_7;
legacy_bus = i2c_bus_create(I2C_NUM_0, &legacy);
master = i2c_bus_get_internal_bus_handle(legacy_bus);
esp_lcd_new_panel_io_i2c(master, &io, &tp_io);
esp_lcd_touch_new_i2c_gt911(tp_io, &tp_cfg, &touch);
i2c_master_bus_config_t native = {.sda_io_num = 9, .scl_io_num = 10};
i2c_new_master_bus(&native, &native_bus);
i2c_master_bus_add_device(native_bus, &dev_cfg, &touch_dev);
lv_indev_set_type(indev, LV_INDEV_TYPE_ENCODER);
lv_indev_set_user_data(indev, touch_dev);
'''
        bus = touch_i2c_bus_values([('board.cc', source)], {})
        self.assertEqual((bus['touch.sda']['values'], bus['touch.scl']['values']), ({8}, {7}))
        source = source.replace(b'LV_INDEV_TYPE_ENCODER', b'LV_INDEV_TYPE_POINTER')
        bus = touch_i2c_bus_values([('board.cc', source)], {})
        self.assertEqual((bus['touch.sda']['values'], bus['touch.scl']['values']), ({8, 9}, {7, 10}))
        source = source.replace(b'esp_lcd_touch_new_i2c_gt911(tp_io,', b'esp_lcd_touch_new_i2c_gt911(wrong_io,')
        bus = touch_i2c_bus_values([('board.cc', source)], {})
        self.assertEqual((bus['touch.sda']['values'], bus['touch.scl']['values']), ({9}, {10}))

    def test_selected_panel_reset_excludes_other_panel_and_keeps_ambiguous_updates(self):
        source = b"""
void oled() {
    esp_lcd_panel_dev_config_t panel = {};
    panel.reset_gpio_num = GPIO_NUM_NC;
    esp_lcd_new_panel_ssd1306(io, &panel, &handle);
}
void lcd() {
    esp_lcd_panel_dev_config_t panel = {};
    panel.reset_gpio_num = GPIO_NUM_13;
    esp_lcd_new_panel_st7789(io, &panel, &handle);
}
"""
        reset = {'field': 'panel.reset', 'status': 'different', 'core': -1}
        attach_active_panel_reset([reset], 'ssd1306', [('board.cc', source)])
        self.assertEqual(reset['status'], 'runtime-match')
        reset['status'] = 'different'
        attach_active_panel_reset([reset], 'st7789', [('board.cc', source)])
        self.assertEqual(reset['status'], 'different')
        ambiguous = source.replace(b'panel.reset_gpio_num = GPIO_NUM_NC;',
                                   b'panel.reset_gpio_num = GPIO_NUM_NC; if (cfg) panel.reset_gpio_num = GPIO_NUM_13;')
        attach_active_panel_reset([reset], 'ssd1306', [('board.cc', ambiguous)])
        self.assertEqual(reset['status'], 'different')

    def test_magiclick_compares_offsets_on_each_panel_branch(self):
        source = b"""
if (revision) return DisplayConfig{.use_gc9107 = true, .offset_x = 0, .offset_y = 0,};
return DisplayConfig{.use_gc9107 = false, .offset_x = 2, .offset_y = 3,};
new SpiLcdDisplay(io, panel, W, H, config.offset_x, config.offset_y, mx, my, xy);
"""
        core = """
return {{.offset_x = gc9107 ? 0 : 2, .offset_y = gc9107 ? 0 : 3,},
        gc9107 ? esp_lcd_new_panel_gc9a01 : esp_lcd_new_panel_st7789};
"""
        rows = [{'field': 'panel.offset_x', 'status': 'different', 'core': 2},
                {'field': 'panel.offset_y', 'status': 'different', 'core': 3}]
        compare_magiclick_display(rows, [('board.cc', source)], core)
        self.assertEqual([row['status'] for row in rows], ['runtime-match', 'runtime-match'])
        compare_magiclick_display(rows, [('board.cc', source)], core.replace('? 0 : 2', '? 2 : 2'))
        self.assertEqual([row['status'] for row in rows], ['runtime-different', 'runtime-match'])

    def test_magiclick_checks_both_panel_directions_only_when_wired_to_the_panel(self):
        upstream = b"""
return DisplayConfig{.use_gc9107 = true, .mirror_x = false, .mirror_y = false,};
return DisplayConfig{.use_gc9107 = false, .mirror_x = true, .mirror_y = true,};
esp_lcd_panel_mirror(panel, config.mirror_x, config.mirror_y);
"""
        core = """
return {{.mirror_x = !gc9107, .mirror_y = !gc9107,},
        gc9107 ? esp_lcd_new_panel_gc9a01 : esp_lcd_new_panel_st7789};
"""
        rows = [dict(field=f'panel.{axis}', core=True, status='unresolved') for axis in ('mirror_x', 'mirror_y')]
        compare_magiclick_display(rows, [('board.cc', upstream)], core.replace('mirror_y = !gc9107', 'mirror_y = true'))
        self.assertEqual([row['status'] for row in rows], ['runtime-match', 'runtime-different'])
        self.assertEqual(rows[0]['runtime_candidates'], {'gc9107': [0], 'st7735': [1]})

    def test_otto_panel_wiring_requires_both_detected_pcb_branches(self):
        header = b"""
#define OTTO_VERSION_AUTO 0
#define OTTO_HARDWARE_VERSION OTTO_VERSION_AUTO
constexpr HardwareConfig CAMERA_VERSION_CONFIG = {.display_cs_pin = GPIO_NUM_NC,};
constexpr HardwareConfig NON_CAMERA_VERSION_CONFIG = {.display_cs_pin = GPIO_NUM_12,};
"""
        cpp = b"""
is_camera_board_ = DetectHardwareVersion();
if (is_camera_board_) hw_config_ = CAMERA_VERSION_CONFIG;
else hw_config_ = NON_CAMERA_VERSION_CONFIG;
io_config.cs_gpio_num = hw_config_.display_cs_pin;
"""
        core = 'camera_board = camera; return SpiBoardConfig{.cs = camera ? -1 : 12,};'
        for code, port, value in ((cpp, core, 'runtime-match'),
                                  (cpp, core.replace('? -1', '? 12'), 'runtime-different'),
                                  (cpp.replace(b'DetectHardwareVersion()', b'false'), core, 'unresolved')):
            checks = [dict(field='panel.cs', core=12, status='unresolved')]
            compare_otto_wiring(checks, {'board/config.h': header}, [('board.cc', code)], port)
            self.assertEqual(checks[0]['status'], value)

    def test_packed_boot_gpio_follows_the_active_board_constructor(self):
        root = ROOT / 'main/boards/common/packed_spi_board.hpp'
        core = """
constexpr PackedSpiConfig cfg{"sample",200,200,13,12,11,10,9,40000000,6};
Board() : Ssd1681Board(cfg, 8) {}
"""
        up = [('board.cc', b'Board() : boot_button_(BOOT_BUTTON_GPIO) {}')]
        port = {'controls': {'exit_gpio': 6}}
        macros = {'BOOT_BUTTON_GPIO': {6}}
        found, = compare_boot_route(port, core, macros, upstream_code=up, packed_route=root.read_text())
        self.assertEqual(found['status'], 'runtime-match')
        self.assertEqual(found['core_input_role'], 'PackedSpiConfig.action')
        higher, = compare_boot_route(port, core, {'BOOT_BUTTON_GPIO': {7}}, upstream_code=up,
                                     packed_route=root.read_text())
        self.assertEqual(higher['status'], 'runtime-different')
        detached, = compare_boot_route(port, core.replace('(cfg, 8)', '(other, 8)'), macros, upstream_code=up,
                                       packed_route=root.read_text())
        self.assertEqual(detached['status'], 'unresolved')

    def test_component_spi_defaults_follow_the_exact_dependency_and_active_call(self):
        board = b"""
esp_lcd_panel_io_spi_config_t cfg = NV3023_PANEL_IO_SPI_CONFIG(CS, DC, NULL, NULL);
esp_lcd_new_panel_io_spi(SPI3_HOST, &cfg, &io);
"""
        exact = b'dependencies:\n  78/esp_lcd_nv3023: ==1.0.1\n'
        values = pinned_spi_defaults(ROOT, exact, [('board.cc', board)], {}, 'nv3023')
        self.assertEqual(values['clock_hz']['values'], {40000000})
        self.assertEqual(values['spi_mode']['values'], {0})
        self.assertFalse(pinned_spi_defaults(ROOT, exact.replace(b'==', b'^'), [('board.cc', board)], {}, 'nv3023'))
        patched = board.replace(b'esp_lcd_new_panel', b'cfg.spi_mode = 3;\nesp_lcd_new_panel')
        self.assertNotIn('spi_mode', pinned_spi_defaults(ROOT, exact, [('board.cc', patched)], {}, 'nv3023'))

    def test_gc9a01_defaults_require_the_reviewed_series_and_the_consumed_config(self):
        manifest = b'dependencies:\n  espressif/esp_lcd_gc9a01: ~2.0.4\n'
        source = b"""
esp_lcd_panel_io_spi_config_t cfg = GC9A01_PANEL_IO_SPI_CONFIG(CS, DC, NULL, NULL);
cfg.pclk_hz = CLOCK;
esp_lcd_new_panel_io_spi(SPI3_HOST, &cfg, &io);
"""
        active = pinned_spi_defaults(ROOT, manifest, [('gc9a01.cc', source)], {}, 'gc9a01')
        self.assertEqual(active['spi_mode']['values'], {0})
        self.assertNotIn('clock_hz', active)
        self.assertFalse(pinned_spi_defaults(ROOT, manifest.replace(b'2.0.4', b'2.0.3'),
                                            [('board.cc', source)], {}, 'gc9a01'))
        self.assertFalse(pinned_spi_defaults(ROOT, manifest,
                                            [('board.cc', source.replace(b'&cfg', b'&spare'))], {}, 'gc9a01'))

    def test_nested_kconfig_choice_uses_explicit_selection_without_guessing_parent(self):
        choices = display_choices(b"""
menu "Audio"
    depends on BOARD_TYPE
    choice I2S_TYPE
        default STD
        config STD
            bool "Standard"
        config PDM
            bool "PDM"
    endchoice
endmenu
""")
        self.assertEqual(variant_settings({'name': 'unspecified'}, choices), {})
        selected = variant_settings({'name': 'pdm', 'sdkconfig_append': ['CONFIG_PDM=y']}, choices)
        self.assertEqual(selected, {'CONFIG_PDM': True, 'CONFIG_STD': False})

    def test_polled_touch_requires_live_callback_and_preserves_explicit_gpio(self):
        wiring = [{'field': 'touch.sda', 'status': 'equal'}, {'field': 'touch.scl', 'status': 'equal'}]
        code = b"""
    i2c_master_bus_add_device(bus, &dev_config, &touch_dev);
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_user_data(input, touch_dev);
    lv_indev_set_read_cb(input, ReadTouch);
    static void ReadTouch(lv_indev_t *input, lv_indev_data_t *data) {
        i2c_master_dev_handle_t dev = (i2c_master_dev_handle_t)lv_indev_get_user_data(input);
        i2c_master_transmit_receive(dev, command, 1, response, 1, 10);
    }
"""
        for source, expected in ((code, 'runtime-match'),
                                 (code.replace(b', touch_dev);', b', other);'), 'unresolved'),
                                 (code + b'gpio_isr_handler_add(15, handle, nullptr);', 'unresolved')):
            reset = {'field': 'touch.reset', 'status': 'unresolved', 'core': -1}
            irq = {'field': 'touch.interrupt', 'status': 'equal', 'core': 15}
            attach_polled_touch_gpio([*wiring, reset, irq], [('board.cc', source)])
            self.assertEqual(reset['status'], expected)
            self.assertEqual(irq['status'], 'equal')

    def test_backlight_polarity_comes_from_the_returned_pwm(self):
        checks = [{'field': 'panel.backlight_active_low', 'status': 'unresolved', 'core': False}]
        code = b'Backlight* GetBacklight() override { static PwmBacklight bl(5, INVERT); return &bl; }'
        for invert, status in ((0, 'runtime-match'), (1, 'runtime-different')):
            compare_indirect_backlight(checks, [('board.cc', code)], {'INVERT': {invert}})
            self.assertEqual(checks[0]['status'], status)
            checks[0]['status'] = 'unresolved'
        compare_indirect_backlight(checks, [('board.cc', code.replace(b'&bl', b'&other'))], {'INVERT': {0}})
        self.assertEqual(checks[0]['status'], 'unresolved')

    def test_panel_initialization_owns_inversion_only_without_an_explicit_override(self):
        settings = {'apply_inversion': False}
        upstream = b'esp_lcd_new_panel_sh8601(io, &config, &panel);'
        core = 'SpiBoard(kConfig, esp_lcd_new_panel_sh8601); .apply_inversion = false,'
        for source, display, adapter, expected in (
                (upstream, b'void RegisterDisplay();', core, 'panel-initialization-match'),
                (upstream, b'esp_lcd_panel_invert_color(panel, false);', core, 'unresolved'),
                (upstream + b'esp_lcd_panel_io_tx_param(io, 0x02002000, nullptr, 0);',
                 b'void RegisterDisplay();', core, 'unresolved'),
                (upstream, b'void RegisterDisplay();', core.replace('false', 'true'), 'unresolved')):
            check = {'field': 'panel.invert', 'status': 'unresolved', 'core': False}
            compare_panel_owned_inversion([check], settings, 'sh8601', [('board.cc', source)], display, adapter)
            self.assertEqual(check['status'], expected)

    def test_jiuchuan_does_not_advertise_a_touch_bus_on_the_button_pin(self):
        board = ROOT / 'main/boards/jiuchuan-s3'
        config = json.loads((board / 'port.json').read_text())
        self.assertNotIn('touch', config)
        self.assertNotIn('touch_config', config)
        self.assertEqual(config['display_config']['down'], 7)
        self.assertEqual(config['controls']['navigation'], ['buttons'])
        self.assertIn('HardwareBoard() : SpiBoard(', (board / 'base_board.cc').read_text())

    def test_esp_hi_vendor_profile_requires_all_artifacts_and_matching_display_identity(self):
        from unittest.mock import patch

        fields = {'panel.width': 160, 'panel.height': 80, 'panel.dc': 10, 'panel.mosi': 4, 'panel.sclk': 5}
        identity = [{'field': field, 'status': 'equal', 'core': pin} for field, pin in fields.items()]
        with TemporaryDirectory() as folder:
            root = Path(folder)
            contents = {'devices.yaml': b'devices', 'peripherals.yaml': b'peripherals', 'setup.c': b'setup'}
            proof = {'files': [{'file': name, 'sha256': hashlib.sha256(content).hexdigest()}
                               for name, content in contents.items()]}
            with patch.object(esp_hi_review, 'ESP_HI_BOARD_MANAGER', proof):
                check = {'field': 'panel.backlight', 'core': -1, 'status': 'unresolved'}
                esp_hi_review.attach_esp_hi_backlight([*identity, check], root)
                self.assertEqual(check['status'], 'unresolved')
                for name, content in contents.items():
                    (root / name).write_bytes(content)
                esp_hi_review.attach_esp_hi_backlight([*identity[:-1], check], root)
                self.assertEqual(check['status'], 'unresolved')
                esp_hi_review.attach_esp_hi_backlight([*identity, check], root)
                self.assertEqual(check['status'], 'runtime-match')

    def test_adc_ladder_cannot_hide_an_active_upstream_boot(self):
        code = b'adc_cfg.adc_channel = ADC_CHANNEL_0; new PassportAdcButton(adc_cfg);'
        core = 'AdcInput adc_{0}; adc_.ReadMillivolts(mv); .action = -1,'
        for prefix, status in ((b'', 'unused-gpio-option'), (b'Button boot(BOOT_BUTTON_GPIO);', 'unresolved')):
            row = {'field': 'input.boot', 'status': 'unresolved', 'upstream_candidates': [-1],
                   'symbols': ['BOOT_BUTTON_GPIO']}
            compare_indirect_boot([row], json.loads((ROOT / 'main/boards/folotoy/ai-passport/hardware-review.json').read_text())['boot'], [('board.cc', prefix + code)], core, ['core.cc'])
            self.assertEqual(row['status'], status)

    def test_vocat_compares_both_revisions_against_the_codec_argument(self):
        up = b"""
gpio_num_t AUDIO_I2S_GPIO_DIN = DIN1;
void ApplyV12Pins() { AUDIO_I2S_GPIO_DIN = DIN2; }
void DetectPcbVersion() { if (saved) ApplyV12Pins(); if (probe) ApplyV12Pins(); }
void Init() { uint8_t pcb_version = DetectPcbVersion(); }
static BoxAudioCodec codec(BUS, AUDIO_I2S_GPIO_DIN);
"""
        for revised, status in ((3, 'runtime-match'), (4, 'runtime-different')):
            check = {'field': 'audio.din', 'status': 'unresolved', 'core': 15}
            core = f'revision_ = revision; c.din = revision_ == 1 ? {revised} : 15;'
            compare_vocat_audio([check], {'DIN1': {15}, 'DIN2': {3}}, [('board.cc', up)], core)
            self.assertEqual(check['status'], status)

    def test_panel_inversion_uses_only_an_active_dcs_command_outside_vendor_banks(self):
        setup = b"""
const st77916_lcd_init_cmd_t table[] = {
    {0xF0, (uint8_t []){0x00}, 1, 0},
    {0x21, (uint8_t []){}, 0, 0},
    {0x11, (uint8_t []){}, 0, 120},
};
st77916_vendor_config_t vendor = {.init_cmds = table,};
config.vendor_config = &vendor;
esp_lcd_new_panel_st77916(io, &config, &panel);
esp_lcd_panel_init(panel);
"""
        evidence = st77916_inversion([('board.cc', setup)])
        self.assertEqual(evidence['invert']['values'], {True})
        for unknown in (setup.replace(b'0x00}', b'0x02}'), setup.replace(b'&config,', b'&other,')):
            self.assertFalse(st77916_inversion([('board.cc', unknown)]))
        conditional = setup.replace(b'.init_cmds = table,', b'').replace(
            b'config.vendor_config =', b'if (probe) vendor.init_cmds = table;\nconfig.vendor_config =')
        self.assertFalse(st77916_inversion([('board.cc', conditional)]))
        evidence = st77916_inversion([('board.cc', conditional)], (False, 'driver.c'))
        self.assertEqual(evidence['invert']['values'], {False, True})
        self.assertIn('driver.c', evidence['invert']['files'])

    def test_vendor_pins_are_hash_bound_and_preserve_existing_field_evidence(self):
        with TemporaryDirectory() as folder:
            folder = Path(folder)
            design = b'vendor drawing'
            record = {'sha256': hashlib.sha256(design).hexdigest(), 'file': 'board.pdf',
                      'pins': {'reset': 7, 'interrupt': 6}}
            self.assertIsNone(verified_vendor_file(folder, record))
            (folder / 'board.pdf').write_bytes(design)
            self.assertEqual(verified_vendor_file(folder, record), folder / 'board.pdf')
            checks = [dict(field='touch.reset', core=7, status='unresolved'),
                      dict(field='touch.interrupt', core=5, status='unresolved')]
            attach_schematic_touch(checks, record)
            self.assertEqual([c['status'] for c in checks], ['documented-wiring-match', 'runtime-different'])
            (folder / 'board.pdf').write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'digest differs'):
                verified_vendor_file(folder, record)

    def test_display_registration_overrides_panel_mirrors_for_the_vetted_lvgl_release(self):
        route = b"""
SpiLcdDisplay::SpiLcdDisplay(bool mirror_x, bool mirror_y) {
    Config display_cfg = {.panel_handle = panel_, .control_handle = nullptr,
        .rotation = {.mirror_x = mirror_x, .mirror_y = mirror_y}, .sw_rotate = 0};
    display = lvgl_port_add_disp(&display_cfg);
}
"""
        component = b'dependencies:\n  esp_lvgl_port: ~2.9.0\n'
        board = [('board.cc', b'new SpiLcdDisplay(io, panel, w, h, x, y, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, xy);')]
        macros = {'DISPLAY_MIRROR_X': {0}, 'DISPLAY_MIRROR_Y': {1}}
        for wrapper, package, expected in (
            (route, {'version': '2.9.0'}, ['runtime-match', 'runtime-different']),
            (route, None, ['conditional', 'conditional']),
            (route.replace(b'.sw_rotate = 0', b'.sw_rotate = 1'), {'version': '2.9.0'}, ['conditional', 'conditional']),
        ):
            checks = [dict(field=f'panel.mirror_{axis}', core=False, status='conditional') for axis in 'xy']
            attach_lvgl_orientation(checks, {UPSTREAM_COMPONENTS: component, UPSTREAM_SPI_DISPLAY: wrapper},
                                    board, macros, package)
            self.assertEqual([check['status'] for check in checks], expected)

    def test_spotpear_presence_pin_is_distinct_from_touch_driver_interrupt(self):
        source = b"""
gpio_set_direction(TP_PIN_NUM_TP_INT, GPIO_MODE_INPUT);
int level = gpio_get_level(TP_PIN_NUM_TP_INT);
if (level == 1) { InitializeCodecI2c_Touch(); InitializeCst816DTouchPad(); }
"""
        core = """
constexpr gpio_num_t kTouchPresence = GPIO_NUM_12;
if (gpio_set_direction(kTouchPresence, GPIO_MODE_INPUT) == ESP_OK &&
    gpio_get_level(kTouchPresence) == 1) TouchSpiBoard::InitializeInputs();
"""
        header = b"#define TP_PIN_NUM_TP_RST GPIO_NUM_6\n#define TP_PIN_NUM_TP_INT GPIO_NUM_12\n"
        checks = [{'field': 'touch.interrupt', 'status': 'different', 'symbols': ['TP_PIN_NUM_TP_INT'],
                   'core': -1, 'upstream_candidates': [12]},
                  {'field': 'touch.reset', 'status': 'different', 'symbols': ['TP_PIN_NUM_TP_RST'],
                   'core': -1, 'upstream_candidates': [6]}]
        compare_spotpear_touch(checks, {'presence_gpio': 12}, [('board.cc', source)], [source, header], core)
        self.assertEqual([c['status'] for c in checks], ['runtime-match', 'unused-gpio-option'])
        for check in checks:
            check['status'] = 'different'
        compare_spotpear_touch(checks, {'presence_gpio': 13}, [('board.cc', source)],
                               [source, header, b'gpio_set_level(TP_PIN_NUM_TP_RST, 1);'], core)
        self.assertEqual([c['status'] for c in checks], ['different', 'different'])

    def test_only_lcd_spi_bus_and_actual_touch_config_supply_driver_pins(self):
        code = b"""
spi_bus_config_t sd_bus = {.sclk_io_num = 8};
spi_bus_initialize(SPI3_HOST, &sd_bus, SPI_DMA_CH_AUTO);
spi_bus_config_t lcd_bus = {.sclk_io_num = GPIO_NUM_4, .mosi_io_num = GPIO_NUM_6};
spi_bus_initialize(SPI2_HOST, &lcd_bus, SPI_DMA_CH_AUTO);
esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &lcd);
esp_lcd_touch_config_t unused = {.rst_gpio_num = GPIO_NUM_9};
esp_lcd_touch_config_t config = {};
config.rst_gpio_num = GPIO_NUM_NC;
config.int_gpio_num = TOUCH_INT;
esp_lcd_touch_new_i2c_gt911(touch_io, &config, &touch);
config.rst_gpio_num = GPIO_NUM_8;
"""
        settings = panel_initializer_values([('board.cc', code)], {'TOUCH_INT': {12}})
        self.assertEqual({name: check['values'] for name, check in settings.items()},
                         {'sclk': {4}, 'mosi': {6}, 'touch.reset': {-1}, 'touch.interrupt': {12}})
        conditional = code.replace(b'config.int_gpio_num = TOUCH_INT;',
                                   b'config.int_gpio_num = TOUCH_INT; if (revision) config.int_gpio_num = 13;')
        settings = panel_initializer_values([('board.cc', conditional)], {'TOUCH_INT': {12}})
        self.assertEqual(settings['touch.interrupt']['values'], {12, 13})

        repeated = code + b"""
esp_lcd_touch_config_t config = {.rst_gpio_num = GPIO_NUM_NC, .int_gpio_num = GPIO_NUM_NC};
esp_lcd_touch_new_i2c_ft5x06(other_io, &config, &touch);
"""
        settings = panel_initializer_values([('board.cc', repeated)], {'TOUCH_INT': {12}})
        self.assertEqual(settings['touch.reset']['values'], {-1})
        self.assertEqual(settings['touch.interrupt']['values'], {-1, 12})

    def test_panel_flags_compare_the_values_passed_to_the_driver(self):
        source = b"""// esp_lcd_panel_mirror(panel, false, true);
esp_lcd_panel_mirror(panel, true, false);
esp_lcd_panel_invert_color(panel, INVERT_MODE);
"""
        checks = [{'field': key, 'status': 'unresolved', 'core': value}
                  for key, value in [('panel.mirror_x', True), ('panel.mirror_y', False), ('panel.invert', False)]]
        attach_panel_initializers(checks, panel_runtime_flags([('board.cc', source)], {'INVERT_MODE': {0, 1}}))
        self.assertEqual([row['status'] for row in checks], ['runtime-match', 'runtime-match', 'conditional'])
        checks[0]['core'] = False
        attach_panel_initializers(checks, panel_runtime_flags([('board.cc', source)], {}))
        self.assertEqual(checks[0]['status'], 'runtime-different')

    def test_panel_transposition_requires_both_physical_and_logical_dimensions(self):
        screen = dict(width=480, height=320, physical_width=320, physical_height=480, orientation='transposed')
        rows = compare_fields('panel', {'width': 320, 'height': 480},
                              {'W': {480}, 'H': {320}}, {'width': ('W',), 'height': ('H',)})
        compare_transposed_panel(rows, screen)
        self.assertEqual([row['status'] for row in rows], ['coordinate-match', 'coordinate-match'])
        rows = compare_fields('panel', {'width': 320, 'height': 479},
                              {'W': {480}, 'H': {320}}, {'width': ('W',), 'height': ('H',)})
        compare_transposed_panel(rows, screen)
        self.assertEqual([row['status'] for row in rows], ['different', 'different'])

    def test_upstream_boot_needs_the_same_core_gpio_in_the_adapter_and_port(self):
        port = {'display_config': {'action': 0, 'back': 2}}
        values = {'BOOT_BUTTON_GPIO': {0}}
        self.assertEqual(compare_boot_route(port, '.action = GPIO_NUM_0,', values)[0]['core_input_role'], 'action')
        self.assertEqual(compare_boot_route(port, '.action = GPIO_NUM_2,', values)[0]['status'], 'unresolved')
        self.assertEqual(compare_boot_route(port, '.action = 0, .action = 2,', values)[0]['status'], 'unresolved')
        self.assertEqual(compare_boot_route(port, '.action = 0,', {'BOOT_BUTTON_PIN': {0, 2}})[0]['status'],
                         'unresolved')
        navigation = {'navigation': {'action': 0}}
        self.assertEqual(compare_boot_route(navigation, '.action = BOARD_BUTTON,', values,
                                            {'BOARD_BUTTON': {0}})[0]['status'], 'runtime-match')
        self.assertEqual(compare_boot_route(navigation, '.action = BOARD_BUTTON,', values,
                                            {'BOARD_BUTTON': {0, 2}})[0]['status'], 'unresolved')
        navigation['display_config'] = {'action': 2}
        self.assertEqual(compare_boot_route(navigation, '.action = 0,', values)[0]['status'], 'unresolved')

    def test_upstream_boot_verifies_the_actual_legacy_exit_route(self):
        port = {'controls': {'exit_gpio': 35}}
        values = {'BOOT_BUTTON_GPIO': {35}}
        core = '.action = CORE_BOOT,'
        core_values = {'CORE_BOOT': {35}}
        upstream = [('board.cc', b'Board() : boot_button_(BOOT_BUTTON_GPIO) {}')]
        result, = compare_boot_route(port, core, values, core_values, upstream)
        self.assertEqual((result['status'], result['core'], result['runtime_sources']),
                         ('runtime-match', 35, ['board.cc']))
        for source in ([], [('board.cc', b'Board() : boot_button_(36) {}')],
                       upstream + [('other.cc', b'Board() : boot_button_(getBootGpio()) {}')]):
            result, = compare_boot_route(port, core, values, core_values, source)
            self.assertEqual(result['status'], 'unresolved')
        result, = compare_boot_route(port, core, values, {'CORE_BOOT': {35, 36}}, upstream)
        self.assertEqual(result['status'], 'unresolved')

    def test_indirect_board_controls_keep_physical_signal_roles_separate(self):
        checks = [{'field': 'touch.reset', 'core': -1, 'upstream_candidates': [21], 'status': 'different'},
                  {'field': 'panel.backlight_active_low', 'core': False, 'status': 'different'}]
        attach_indirect_control_roles(checks, {'reset': 21, 'backlight': -1},
                                      {'reset_shared_with_panel': True}, {})
        self.assertEqual([c['status'] for c in checks], ['shared-reset-match', 'unused-gpio-option'])
        for check in checks:
            check['status'] = 'different'
        attach_indirect_control_roles(checks, {'reset': 20, 'backlight': -1},
                                      {'reset_shared_with_panel': True}, {'DISPLAY_BACKLIGHT_PIN': {14}})
        self.assertEqual([c['status'] for c in checks], ['different', 'different'])

    def test_audio_selects_the_variant_and_keeps_input_clock_separate(self):
        voice = {'profiles': {
            'simplex': {'codec': 'I2sSimplex', 'pins': {'bclk': 0, 'mic_bclk': 39}},
            'duplex': {'codec': 'Es8311', 'bclk': 18, 'pa': -1},
        }}
        macros = numeric_macros(b'''#define AUDIO_I2S_SPK_GPIO_BCLK GPIO_NUM_0
#define AUDIO_I2S_MIC_GPIO_SCK GPIO_NUM_39
#define AUDIO_I2S_GPIO_BCLK GPIO_NUM_18
#define AUDIO_CODEC_PA_PIN GPIO_NUM_NC
''')
        self.assertEqual([c['status'] for c in audio_checks(voice, 'simplex', macros)], ['equal'] * 2)
        self.assertEqual([c['status'] for c in audio_checks(voice, 'duplex', macros)], ['equal'] * 2)
        voice['profiles']['simplex']['pins']['mic_bclk'] = 0
        self.assertEqual([c['status'] for c in audio_checks(voice, 'simplex', macros)], ['equal', 'different'])

    def test_codec_constructor_can_leave_header_mclk_pin_unused(self):
        voice = {'codec': 'Es8311', 'mclk': -1, 'use_mclk': False}
        macros = {'AUDIO_I2S_GPIO_MCLK': {13}}
        source = b'static Es8311AudioCodec codec(bus, port, in, out, GPIO_NUM_NC, bclk, ws, dout, din, pa, address, false);'
        options = [('board.cc', source)]
        self.assertEqual(audio_checks(voice, 'test', macros, options)[0]['status'], 'runtime-match')
        self.assertEqual(audio_checks(dict(voice, use_mclk=True), 'test', macros, options)[0]['status'],
                         'runtime-different')
        options.append(('other.cc', source.replace(b'GPIO_NUM_NC', b'AUDIO_I2S_GPIO_MCLK')))
        self.assertEqual(audio_checks(voice, 'test', macros, options)[0]['status'], 'different')

    def test_audio_codec_bus_is_resolved_from_its_constructor(self):
        voice = {'codec': 'Es8311', 'sda': 18, 'scl': 17}
        source = b"""
#define CODEC_DATA GPIO_NUM_18
i2c_master_bus_config_t sensor = {.sda_io_num = 4, .scl_io_num = 5};
i2c_new_master_bus(&sensor, &sensor_bus);
i2c_master_bus_config_t audio = {.sda_io_num = CODEC_DATA, .scl_io_num = GPIO_NUM_17};
i2c_new_master_bus(&audio, &audio_bus);
static BoxAudioCodec codec(audio_bus, port, input_rate, output_rate);
"""
        def statuses(payload):
            return [check['status'] for check in audio_checks(voice, 'test', {}, [('board.cc', payload)])]

        self.assertEqual(statuses(source), ['runtime-match', 'runtime-match'])
        self.assertEqual(statuses(source.replace(b'codec(audio_bus,', b'codec(unresolved_bus,')),
                         ['unresolved', 'unresolved'])
        self.assertEqual(statuses(source.replace(b'GPIO_NUM_18', b'GPIO_NUM_19')),
                         ['runtime-different', 'runtime-match'])
        alternate = source.replace(b'i2c_new_master_bus(&audio, &audio_bus);',
                                   b'audio.sda_io_num = GPIO_NUM_19; i2c_new_master_bus(&audio, &audio_bus);')
        self.assertEqual(statuses(alternate), ['conditional', 'runtime-match'])

    def test_codec_gpio_positions_follow_the_locked_driver_signature(self):
        header = CODEC_HEADERS['Es8388AudioCodec']
        signatures = audio_gpio_arguments({header: b'''
class Es8388AudioCodec {
    Es8388AudioCodec(void *bus, gpio_num_t pa_pin, gpio_num_t bclk, bool reference = false);
    ~Es8388AudioCodec();
};
'''})
        voice = {'codec': 'Es8388', 'pa': -1, 'bclk': 16}
        payload = b'static Es8388AudioCodec codec(bus, GPIO_NUM_NC, GPIO_NUM_16);'

        def fields(code, arguments=signatures):
            return {c['field']: c for c in audio_checks(voice, 'variant', {}, [('board.cc', code)], arguments)}

        exact = fields(payload)
        self.assertEqual(exact['audio.pa']['status'], 'runtime-match')
        self.assertEqual(exact['audio.pa']['initializer']['sources'], ['board.cc', header])
        self.assertEqual(exact['audio.bclk']['status'], 'runtime-match')
        self.assertEqual(fields(payload.replace(b'GPIO_NUM_NC', b'GPIO_NUM_4'))['audio.pa']['status'],
                         'runtime-different')
        self.assertEqual(fields(payload, {})['audio.pa']['status'], 'unresolved')
        self.assertEqual(fields(payload.replace(b'GPIO_NUM_NC, ', b''))['audio.pa']['status'], 'unresolved')
        alternate = b'static Es8388AudioCodec other(bus, GPIO_NUM_4, GPIO_NUM_16, true);'
        self.assertEqual(fields(payload + alternate)['audio.pa']['status'], 'conditional')

    def test_inherited_codec_pin_is_used_only_by_the_instantiated_board_codec(self):
        header = CODEC_HEADERS['BoxAudioCodec']
        signatures = audio_gpio_arguments({header: b'BoxAudioCodec(void *bus, gpio_num_t pa_pin);'})
        board = b"""
class CustomAudioCodec : public BoxAudioCodec {
    CustomAudioCodec(void *bus) : BoxAudioCodec(bus, GPIO_NUM_NC) {}
};
static CustomAudioCodec audio(bus);
"""
        args = ({'codec': 'Es8311', 'pa': -1}, 'test', {})
        exact, = audio_checks(*args, [('board.cc', board)], signatures)
        self.assertEqual(exact['status'], 'runtime-match')
        detached, = audio_checks(*args, [('board.cc', board.replace(b'static CustomAudioCodec', b'static OtherAudioCodec'))],
                                 signatures)
        self.assertEqual(detached['status'], 'unresolved')

    def test_backlight_requires_an_active_expander_instead_of_a_gpio_assumption(self):
        source = b"""
class ExpanderBacklight : public Backlight {
    void SetBrightnessImpl(uint8_t value) { custom_io_expander_set_pwm(device, value); }
};
backlight = new ExpanderBacklight(expander);
Backlight *GetBacklight() override { return backlight; }
"""
        for pin, expected in ((-1, 'runtime-match'), (12, 'runtime-different')):
            check = dict(field='panel.backlight', core=pin, status='unresolved')
            compare_indirect_backlight([check], [('board.cc', source)])
            self.assertEqual(check['status'], expected)
        unused = dict(field='panel.backlight', core=-1, status='unresolved')
        compare_indirect_backlight([unused], [('board.cc', source.replace(b'return backlight', b'return other'))])
        self.assertEqual(unused['status'], 'unresolved')

    def test_locked_upstream_blobs_reject_changes(self):
        name, commit, content = 'main/boards/example/config.h', 'a' * 40, b'#define DISPLAY_WIDTH 240\n'
        digest = hashlib.sha1(f'blob {len(content)}\0'.encode() + content).hexdigest()
        with TemporaryDirectory() as folder:
            tree = Path(folder) / 'tree.json'
            tree.write_text(json.dumps({'sha': commit, 'truncated': False,
                                        'tree': [{'type': 'blob', 'path': name, 'sha': digest}]}))
            verify_file_blobs(tree, {name: content}, commit)
            with self.assertRaisesRegex(ValueError, 'missing 1 locked files'):
                verify_file_blobs(tree, {}, commit)
            with self.assertRaisesRegex(ValueError, 'differs from the locked upstream Git blob'):
                verify_file_blobs(tree, {name: content.replace(b'240', b'320')}, commit)
            with self.assertRaisesRegex(ValueError, 'differs from the upstream lock'):
                verify_file_blobs(tree, {name: content}, 'b' * 40)

    def test_apple_card_tint_action_roles_and_odd_width_progress(self):
        for theme in ('light', 'dark'):
            colors, size = style_contract(theme)
            card = ['card', 1, 30, 239, 54, 18, colors['sel'], 1, 'Selected']
            button = ['control', 10, 200, 118, 232, 12, colors['primary'], 1, 'Cancel installation']
            label = ['text', 16, 209, 112, 222, 12, colors['primaryfg'], -1, 'Cancel installation']
            ring = ['ring', 97, 80, 144, 127, 42, colors['accent'], -1, '']
            self.assertFalse(check_style([card, button, label, ring], 240, False, 'Download', colors, size, {}))
            card[6] = colors['card']
            button[6] = colors['danger_fill']
            ring[1] += 3
            self.assertEqual(check_style([card, button, label, ring], 240, False, 'Download', colors, size, {}),
                             {'style/card-color', 'style/action-color', 'style/progress-center'})

    def test_apple_filled_button_ink_and_progress_body_limits(self):
        for theme in ('light', 'dark'):
            colors, sizes = style_contract(theme)
            title = ['title', 8, 0, 232, 36, 20, colors['fg'], -1, 'Installing']
            button = ['control', 10, 180, 230, 216, 12, colors['primary'], 1, 'Cancel installation']
            label = ['text', 16, 192, 224, 204, 12, colors['primaryfg'], -1, 'Cancel installation']
            ring = ['ring', 96, 36, 144, 84, 0, colors['accent'], -1, '']

            def check(elements):
                return check_style(elements, 240, False, 'Prepare storage', colors, sizes, {})

            self.assertFalse(check([title, button, label, ring]))
            self.assertIn('style/action-foreground', check([title, button, ring]))
            label[6] = colors['accent']
            self.assertEqual(check([title, button, label, ring]), {'style/action-foreground'})
            button[6], button[8] = colors['danger_fill'], 'Remove'
            label[6], label[8] = colors['dangerfg'], 'Remove'
            self.assertFalse(check([title, button, label, ring]))
            for top, bottom in ((35, 83), (133, 181)):
                ring[2], ring[4] = top, bottom
                self.assertEqual(check([title, button, label, ring]), {'style/progress-overlap'})

    def test_light_unselected_remove_keeps_a_distinct_surface_and_ink(self):
        colors, sizes = style_contract('light')
        button = ['control', 10, 200, 118, 232, 12, colors['destructive_surface'], 0, 'Remove']
        label = ['text', 20, 208, 108, 224, 12, colors['destructive_text'], -1, 'Remove']
        self.assertFalse(check_style([button, label], 240, False, 'App overview', colors, sizes, {}))
        label[6] = colors['error']
        self.assertEqual(check_style([button, label], 240, False, 'App overview', colors, sizes, {}),
                         {'style/action-foreground'})
        button[8] = 'BACK'
        self.assertEqual(check_style([button, label], 240, False, 'App overview', colors, sizes, {}),
                         {'style/action-color'})

    def test_light_focus_and_remove_text_contrast_survives_rgb565(self):
        colors, _ = style_contract('light')

        def luminance(pixel):
            channels = (pixel >> 11, (pixel >> 5) & 63, pixel & 31)
            ratios = (r / maximum for r, maximum in zip(channels, (31, 63, 31)))
            linear = (r / 12.92 if r <= 0.04045 else ((r + 0.055) / 1.055) ** 2.4 for r in ratios)
            return sum(value * weight for value, weight in zip(linear, (0.2126, 0.7152, 0.0722)))

        background = luminance(colors['bg']) + 0.05
        secondary_contrast = background / (luminance(colors['secondary']) + 0.05)
        pairs = (('sel', 'selfg', 1.4), ('sel', 'muted', 1.4), ('destructive_surface', 'destructive_text', 1.4),
                 ('confirmation_surface', 'destructive_text', secondary_contrast), ('secondary', 'fg', 1.25))
        for fill, text, surface_contrast in pairs:
            with self.subTest(fill=fill, text=text):
                fill_light = luminance(colors[fill]) + 0.05
                self.assertGreaterEqual(fill_light / (luminance(colors[text]) + 0.05), 4.5)
                self.assertGreaterEqual(background / fill_light, surface_contrast)

    def test_style_rejects_a_fourth_text_size_on_color_and_mono(self):
        colors, size = style_contract('light')
        labels = [['text', 0, 0, 64, 12, px, 0, -1, str(px)] for px in (12, 14, 18)]
        self.assertFalse(check_style(labels, 240, False, 'XIAOKE', colors, size, {}))
        for mono in (True, False):
            self.assertIn('style/type-scale', check_style(labels + [['text', 0, 0, 64, 12, 9, 0, -1, '9']],
                                                          240, mono, 'XIAOKE', colors, size, {}))

    def test_progress_endpoints_keep_approved_rgb565_and_one_pixel_alignment(self):
        with TemporaryDirectory() as folder:
            trace = Path(folder) / 'elements.tsv'
            for theme, accent in (('light', 0x02F9), ('dark', 0x5DBF)):
                colors, sizes = style_contract(theme)
                self.assertEqual(colors['accent'], accent)
                for percent in (-1, 0, 100, 101):
                    with self.subTest(theme=theme, percent=percent):
                        trace.write_text('title\t8\t0\t80\t20\t18\t0\t-1\tInstalling\n'
                                         'text\t8\t1\t80\t19\t18\t0\t-1\tInstalling\n'
                                         f'ring\t97\t60\t144\t107\t{percent}\t{accent}\t-1\t\n')
                        _, _, errors, elements = check_elements(trace, 240, 240)
                        if 0 <= percent <= 100:
                            self.assertFalse(errors)
                            self.assertFalse(check_style(elements, 240, False, 'Download', colors, sizes, {}))
                        else:
                            self.assertEqual(errors, {'invalid-progress-ring'})

    def test_apple_matched_card_heights_and_action_rows(self):
        cards = [['card', 8, y, 232, y + 32, 14] for y in (32, 68, 104)]
        controls = [['control', x, 204, x + 70, 236, 12] for x in (8, 82, 157)]
        labels = [['text', x, 214, x + 40, 226, 12] for x in (20, 93, 168)]
        self.assertFalse(layout_findings(cards + controls + labels))
        labels[1][2:5:2] = [215, 227]
        self.assertFalse(layout_findings(cards + controls + labels))
        labels[1][4] += 1
        cards[1][3:5] = [228, 101]
        controls[2][1:4:2] = [160, 230]
        self.assertEqual(layout_findings(cards + controls + labels), {
            'layout/card-height', 'layout/card-column-right-edge', 'layout/action-row-gap',
            'layout/action-row-line-bottom',
        })

    def test_apple_action_row_does_not_skip_a_vertically_shifted_button(self):
        left = ['control', 8, 204, 118, 236, 12]
        right = ['control', 122, 204, 232, 236, 12]
        self.assertFalse(layout_findings([left, right]))
        right[2] += 1
        right[4] += 1
        self.assertEqual(layout_findings([left, right]), {'layout/action-row-edges'})
        right[2:5:2] = [236, 268]
        self.assertFalse(layout_findings([left, right]))

    def test_cross_state_height_uses_icon_bearing_app_cards(self):
        elements = [['card', 8, 30, 232, 74], ['icon', 12, 34, 44, 66],
                    ['card', 8, 78, 232, 110], ['icon', 7, 78, 39, 110]]
        self.assertEqual(illustrated_card_heights(elements), {44})
        elements[-1][1] = 8
        self.assertEqual(illustrated_card_heights(elements), {32, 44})

    def test_apple_empty_and_initial_loading_content_centering(self):
        area = ['placeholder', 7, 30, 234, 200, 14, -1, -1, 'Empty']
        copy = ['text', 91, 107, 150, 123, 14, 0, -1, 'Empty']
        self.assertFalse(state_findings([area, copy], 'My apps empty', False, True, {}))
        copy[1] -= 1
        self.assertFalse(state_findings([area, copy], 'Market empty', True, False, {}))
        copy[1] -= 1
        self.assertEqual(state_findings([area, copy], 'Voice search empty', False, True, {}),
                         {'state/placeholder-center'})
        self.assertEqual(state_findings([area], 'Market offline', False, True, {}),
                         {'state/placeholder-copy'})
        ring = ['ring', 104, 86, 137, 119, 25, 0, -1, '']
        loading = ['text', 91, 128, 150, 144, 14, 0, -1, 'Loading']
        content = [area, ring, loading]
        self.assertFalse(state_findings(content, 'Market loading', False, True, {}))
        for scene, mono, animated in [('Market empty', False, True), ('Market loading', True, True),
                                      ('Market loading', False, False)]:
            self.assertIn('state/placeholder-indicator', state_findings(content, scene, mono, animated, {}))

    def test_apple_refresh_and_offline_notice_stay_with_existing_app_rows(self):
        title = ['title', 8, 0, 232, 28, 18, 0, -1, 'XiaoKe']
        notice = ['notice', 8, 32, 232, 50, 14, 0, -1, 'Refreshing']
        row = ['card', 8, 50, 232, 100, 16, 0, 0, 'Installed App']
        self.assertFalse(state_findings([title, notice, row], 'Market loading with apps', False, True, {}))
        notice[4] += 1
        self.assertEqual(state_findings([title, notice, row], 'Market loading with apps', False, True, {}),
                         {'state/list-notice-position'})
        self.assertEqual(state_findings([title, notice], 'Market loading with apps', False, True, {}),
                         {'state/list-not-retained'})
        compact = {'Available offline': '离线可用'}
        self.assertIn('state/list-notice-missing', state_findings([title, row], 'My apps offline', True, False, compact))
        title[8] = '离线可用'
        self.assertFalse(state_findings([title, row], 'My apps offline', True, False, compact))
        self.assertFalse(state_findings([title], 'My apps offline page 3', True, False, compact))
        self.assertFalse(state_findings([title], 'My apps empty page 2', True, False, compact))
        self.assertIn('state/placeholder-count', state_findings([title], 'My apps empty', True, False, compact))

    def test_reference_compares_action_gap_and_per_role_text_even_if_page_sizes_repeat(self):
        planned = [{'font_px': 12, 'control_bounds': [x, 40, x + 40, 60],
                    'text_bounds': [x + 4, 44, x + 36, 56]} for x in (4, 48)]
        frame = {'action_regions': [{'controls': [0, 1], 'gap': 4}]}
        actual = [['control', ref['control_bounds'][:], 12, 0, 0, 'OK'] for ref in planned]
        texts = [['text', ref['text_bounds'][:], 12, 0, -1, 'OK'] for ref in planned]
        self.assertEqual(action_layout_differences(frame, planned, actual, texts), [])
        texts[1][1][1] -= 2
        texts[1][1][3] += 2
        self.assertEqual(action_layout_differences(frame, planned, actual, texts), [])
        texts[1][1][3] += 1
        self.assertEqual(action_layout_differences(frame, planned, actual, texts), [])
        texts[1][1][3] += 1
        actual[1][2] = 10
        actual[1][1][0] += 1
        self.assertEqual(set(action_layout_differences(frame, planned, actual, texts)),
                         {'同排控件间距', '控件文字当行位置', '控件文字字号'})

    def test_reference_route_eligibility_uses_effective_network_and_page_mode(self):
        for transport in ('ml307', 'rndis'):
            entry = {'acceptance_network': transport, 'boards': []}
            self.assertIsNotNone(reference_inapplicability('05-wifi-setup', 'six', entry))
            self.assertIsNone(reference_inapplicability('08-cellular', 'six', entry))
        hosted = {'boards': [{'network': 'hosted'}]}
        self.assertIsNone(reference_inapplicability('05-wifi-setup', 'six', hosted))
        self.assertIsNotNone(reference_inapplicability('08-cellular', 'six', hosted))
        for mode in ('one', 'six'):
            self.assertIsNotNone(reference_inapplicability('12-navigation', mode, hosted))
        self.assertIsNone(reference_inapplicability('08-cellular', 'six', {'boards': []}))

    def test_replacement_state_wifi_requires_all_connection_values_across_readable_views(self):
        def text(value):
            return ('text', [2, 2, 62, 14], 12, 0, -1, value)

        first = [text('配置 Wi-Fi'), text('Xiaoke-12'), text('34')]
        address = [text('192.168.4.'), text('1')]
        self.assertEqual(adjusted_scene_findings('05-wifi-setup', first, [first, address], 'one'), [])
        self.assertEqual(adjusted_scene_findings('05-wifi-setup', first, [first, address[:1]], 'one'),
                         ['缺少可读内容 192.168.4.1'])
        clipped = ('clip-text', *text('192.168.4.1')[1:])
        self.assertEqual(adjusted_scene_findings('05-wifi-setup', first, [first, [clipped]], 'one'),
                         ['缺少可读内容 192.168.4.1'])

    def test_replacement_state_actions_match_business_mode_and_protect_remove(self):
        def element(kind, value, focus=-1):
            return (kind, [2, 2, 62, 14], 12, 0, focus, value)

        action = [element('card', '查看安装任务', 1)]
        self.assertEqual(adjusted_scene_findings('43-current-job', action, [action], 'one'), [])
        self.assertTrue(adjusted_scene_findings('43-current-job', action, [action], 'six'))
        cancel = [element('text', '正在取消安装'), element('header-back', '返回')]
        self.assertEqual(adjusted_scene_findings('35-cancel-pending', cancel, [cancel], 'six', touch=True), [])
        cancel.append(element('control', '取消安装', 1))
        self.assertIn('正在取消时出现冲突动作',
                      adjusted_scene_findings('35-cancel-pending', cancel, [cancel], 'six', touch=True))
        remove = [element('control', '保留固件', 0), element('control', '确认移除', 1)]
        self.assertEqual(adjusted_scene_findings('41-remove-confirm', remove, [remove], 'one'),
                         ['移除确认的初始焦点没有保护固件'])

    def test_replacement_state_accepts_reviewed_localized_short_offline_notice(self):
        row = ('card', [2, 42, 126, 60], 12, 0, 0, 'Xiaozhi AI')
        notice = ('clip-text', [2, 22, 126, 40], 12, 0, -1, 'Установленные без сети')
        self.assertEqual(adjusted_scene_findings('07-network-failed', [row], [[row, notice]], 'one', locale='ru'),
                         [])
        self.assertEqual(adjusted_scene_findings('07-network-failed', [row], [[row, notice]], 'one', locale='en'),
                         ['离线本机列表或状态缺失'])

    def test_updated_reference_keeps_current_installation_in_the_right_page_mode(self):
        examples = {'apps': [('Xiaozhi AI', '语音聊天')], 'system': [('设备登记', '已登记')],
                    'summary': '摘要', 'columns': ['小壳', '系统信息']}
        local = reference_state('43-current-job', 'one', 'single-key', 'wifi', examples)
        self.assertEqual(local['selected_row'], '查看安装任务')
        self.assertEqual(local['rows'], [*examples['apps'], *examples['system'], ('查看安装任务', '安装已暂停 · Xiaozhi AI')])
        system = reference_state('43-current-job', 'six', 'two-key', 'ml307', examples)
        self.assertEqual(system['actions'], ['查看安装任务'])
        cancel = reference_state('35-cancel-pending', 'one', 'single-key', 'wifi', examples)
        self.assertEqual(cancel['actions'], ['返回'])
        with self.assertRaisesRegex(ValueError, 'unavailable'):
            reference_state('12-navigation', 'one', 'single-key', 'wifi', examples)

    def test_gallery_displays_every_new_page_even_when_old_reference_parts_alias(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            entry = dict(configuration='64x64|single-key|light', capture='Setup',
                         reference_images=['first.png', 'second.png'])
            write_review_index(root, [entry, entry], {'mapped': 2, 'independent_images': 2})
            html = (root / 'index.html').read_text()
            self.assertEqual(html.count('<figure>'), 2)
            self.assertIn('Setup · 第 2 屏', html)

    def test_updated_reference_requires_complete_pairing_and_wifi_values(self):
        pages = [{'text': ['Xiaoke-1234']}, {'text': ['192.168.4.', '1']}]
        self.assertFalse(required_values('05-wifi-setup', pages))
        pages[-1]['text'].pop()
        pages.append({'text': ['1']})
        self.assertEqual(required_values('05-wifi-setup', pages), ['192.168.4.1'])
        self.assertEqual(required_values('10-registration', [{'text': ['登记', '12345…']}]), ['123456'])

    def test_reference_compares_only_the_same_market_or_update_state(self):
        market = {'scene': '52-service-unavailable', 'content_part': 1, 'focus_index': -1, 'mode': 'message'}
        captures = {'Market unavailable', 'Registration unavailable', 'Core update paused'}
        self.assertEqual(capture_name(market, captures, True), ('Market unavailable', ''))
        self.assertIsNotNone(reference_inapplicability(market['scene'], 'one', {'boards': []}))
        update = {**market, 'scene': '53-core-update'}
        self.assertIsNone(capture_name(update, captures, True)[0])
        self.assertEqual(revised_capture({**update, 'content_part': 2}, captures, False), (None, None))
        self.assertEqual(capture_name(update, captures | {'Core update in progress'}, True),
                         ('Core update in progress', ''))
