#!/usr/bin/env python3
"""Reconcile active-update frames with the matching reference parts and input profiles."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
from PIL import Image

from render_ui_preview import LANGUAGES
from review_ui_elements import capture_name, checked_fitting_progress_ring, compare, trace, ui_strings
from ui_frame_acceptance import in_frame

ACTIVE = 'Core update in progress'
REFERENCE_SCENE = '53-core-update'
COMPACT = {(64, 64), (128, 32), (128, 64)}
NOTICE_SCENES = {'Core update power notice': 'Keep power on',
                 'Core update apps kept': 'Apps kept',
                 'Core update pairing kept': 'Pairing kept'}
SUFFIXES = ('', ' focus 0', ' focus 1')
PROGRESS_SCENES = {'Core update preparing': ('Prepare storage', 0),
                   'Core update verifying': ('Verify package', 42),
                   'Core update writing': ('Installing', 100)}
ROOT = Path(__file__).resolve().parents[1]


def compact_body_difference(frame, names, elements):
    """Keep a copy gap visible when a legacy split page has no equivalent."""
    if (frame['scene'] != REFERENCE_SCENE or ACTIVE not in names or
            frame['content_part'] <= 1 or frame['pagination_reason'] != 'body-length' or
            (frame['original_width'], frame['original_height']) not in COMPACT or
            frame['focus_index'] != -1 or frame['action_labels']):
        return None
    labels = [e[5] for e in elements if e[0] == 'control']
    copy = ''.join(e[5] for e in elements if e[0] in ('title', 'text', 'clip-text'))
    if labels != ['取消安装', '返回'] or '正在下载并校验' not in copy:
        return None
    if all(text in copy for text in ('请保持供电', '应用和登记信息将保留')):
        return None
    return '参考续页的供电和资料保留提醒没有完整对应文案'


def active_frame_differences(frame, elements, animated, mono=False):
    display = mono, animated
    differences = compare(frame, elements, display=display)
    notes = []
    if checked_fitting_progress_ring(frame, elements, display, 'zh-CN'):
        notes.append('当前内容区可放下居中的进度环和完整阶段文字。')
    controls = [e for e in elements if e[0] == 'control']
    labels = [e[5] for e in controls]
    if not frame['action_labels'] and labels in (['取消安装', '返回'], ['取消安装', '返回', '按住说话']):
        differences = [d for d in differences if not d.startswith('控件数量 ')]
        notes.append('暂存期间保留取消与返回，返回不会取消任务。')
        auxiliary = [e[1] for e in elements if e[0] in {'control', 'navigation-hint'}]
        body_copy = [e for e in elements if e[0] in ('text', 'clip-text') and not any(
                     l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= b for l, t, r, b in auxiliary)]
        sizes = {e[2] for e in body_copy}
        expected_sizes = set(frame['font_sizes'])
        strings = ui_strings('zh-CN')
        stage = [e for e in body_copy if e[0] == 'text' and e[5] == strings['Downloading / verifying']]
        app = [e for e in body_copy if e[0] == 'text' and e[5] == strings['XIAOKE']]
        if (len(app) == len(stage) == 1 and app[0][1][3] <= stage[0][1][1] < stage[0][1][3] <= controls[0][1][1] and
                stage[0][2] <= app[0][2] and sorted({e[2] for e in body_copy if e != stage[0]}) == sorted(expected_sizes)):
            sizes = expected_sizes
            notes.append('独立阶段说明采用同页的辅助文案字号，标题和应用名字号与参考一致。')
        if sizes == expected_sizes:
            differences = [d for d in differences if not d.startswith('字号 ')]
    if not animated and '进度环数量 1→0' in differences:
        differences.remove('进度环数量 1→0')
        notes.append('静态屏保留阶段文字。')
    return differences, notes


def checked_compact_notices(captures, entry):
    width, height, _, _, _, mono, _, _ = entry['display_config']
    if (width, height) not in COMPACT or set(entry['localized_scenes']) != set(LANGUAGES):
        raise ValueError(f'{entry["profile"]}: incomplete compact update coverage')
    frames = []
    for locale, names in entry['localized_scenes'].items():
        translations = json.loads((ROOT / 'i18n/locales' / f'{locale}.json').read_text())
        words, short = translations['ui'], translations['ui_compact']
        folder = captures / entry['profile'] / locale

        def check(name, label, buttons):
            path = folder / f'{name}.tsv'
            if name not in names:
                raise ValueError(f'{folder}: missing {name}')
            elements = trace(path)
            copy = ''.join(e[5] for e in elements if e[0] == 'text')
            if (''.join(label.split()) not in ''.join(copy.split()) or
                    any(e[0] == 'clip-text' or not in_frame(e[1], width, height) for e in elements) or
                    [(e[1], e[4], e[5]) for e in elements if e[0] == 'control'] != buttons):
                raise ValueError(f'{path}: missing or clipped {label!r}, or actions differ')
            png = path.with_suffix('.png')
            with Image.open(png) as pixels:
                if (pixels.size != (width, height) or
                        (mono and {color for _, color in pixels.convert('RGB').getcolors()} != {(0, 0, 0), (255, 255, 255)})):
                    raise ValueError(f'{path}: invalid compact update framebuffer')
            frames.append({'scene': name, 'locale': locale, 'trace': str(path),
                           'sha256': hashlib.sha256(path.read_bytes()).hexdigest(),
                           'image': str(png), 'image_sha256': hashlib.sha256(png.read_bytes()).hexdigest()})

        for suffix in SUFFIXES:
            progression = trace(folder / f'{ACTIVE}{suffix}.tsv')
            buttons = [(e[1], e[4], e[5]) for e in progression if e[0] == 'control']
            expected_focus = [0, 1] if suffix.endswith('1') else [1, 0]
            if ([e[2] for e in buttons] != [words['Cancel installation'], words['Back']] or
                    [e[1] for e in buttons] != expected_focus):
                raise ValueError(f'{folder}: cancel or back differs from expected focus')
            check(ACTIVE + suffix, short['Downloading / verifying'], buttons)
            for base, key in NOTICE_SCENES.items():
                check(base + suffix, words[key], buttons)
            if not suffix:
                for scene, (key, percent) in PROGRESS_SCENES.items():
                    check(scene, f'{short[key]} {percent}%', buttons)
    return frames


def review(reference, checks, capture_dirs, compact=None):
    previous = json.loads(checks.read_text())
    profiles = {row['id']: row for row in previous['profiles']}
    totals = Counter(previous['totals'])
    records = []
    notice_coverage = {}
    for theme, captures in capture_dirs.items():
        available = json.loads((captures / 'boards.json').read_text())
        if available['theme'] != theme:
            raise ValueError(f'{captures}: expected {theme} captures')
        entries = {board['id']: row for row in available['profiles'] for board in row['boards']}
        fallbacks = {row['runtime_fallback']: row for row in available['profiles'] if row['runtime_fallback']}
        compact_captures = compact / theme if compact else None
        compact_boards = {}
        if compact_captures:
            revised = json.loads((compact_captures / 'boards.json').read_text())
            if revised['theme'] != theme:
                raise ValueError(f'{compact_captures}: expected {theme} captures')
            compact_boards = {board['id']: row for row in revised['profiles'] for board in row['boards']}
        manifest = json.loads((reference / 'apple-system' / theme / 'screenshots.json').read_text())
        frames = {f['file']: f for p in manifest for f in p['frames'] if f['scene'] == REFERENCE_SCENE}
        for key, group in previous['results'].items():
            profile_id, mode, palette = key.split('|')
            if palette != theme or REFERENCE_SCENE not in group['scenes']:
                continue
            profile = profiles[profile_id]
            board_ids = [board for board, control in profile['boards'].items() if control == mode]
            fallback = profile['fallback_for']
            if fallback:
                entry = fallbacks[fallback]
            else:
                entry = entries[board_ids[0]]
                if any(entries[board] is not entry for board in board_ids):
                    raise ValueError(f'{key}: ambiguous active-update capture')
            config = [*profile['size'], *(profile[k] for k in ('touch', 'rounded', 'inset', 'mono', 'animated', 'flash4'))]
            if entry['display_config'] != config:
                raise ValueError(f'{key}: display configuration differs')
            if not fallback and any(b['input'] != mode for b in entry['boards'] if b['id'] in board_ids):
                raise ValueError(f'{key}: input profile differs')
            folder = captures / entry['profile'] / 'zh-CN'
            names = set(entry['localized_scenes']['zh-CN'])
            for previous_part in group['scenes'][REFERENCE_SCENE]:
                if previous_part['state'] != '缺对应帧':
                    continue
                frame = frames[previous_part['reference']]
                ref_file = reference / frame['file']
                if hashlib.sha256(ref_file.read_bytes()).hexdigest() != frame['image_sha256']:
                    raise ValueError(f'{ref_file}: reference image differs from its manifest')
                name, reason = capture_name(frame, names, profile['touch'])
                actual = folder / f'{name or ACTIVE}.tsv'
                elements = trace(actual)
                outcome = '缺对应帧'
                differences, notes = [reason], []
                if name:
                    differences, notes = active_frame_differences(frame, elements, profile['animated'], profile['mono'])
                    outcome = '有可比差异' if differences else '规格内调整' if notes else '结构检查通过'
                notices = None
                if not name and (copy_gap := compact_body_difference(frame, names, elements)):
                    if compact_captures and not fallback:
                        exact = compact_boards[board_ids[0]]
                        if (exact['display_config'] != config or
                                any(compact_boards[b] is not exact for b in board_ids) or
                                any(b['input'] != mode for b in exact['boards'] if b['id'] in board_ids)):
                            raise ValueError(f'{key}: reminder configuration differs')
                        notices = f'{theme}|{exact["profile"]}'
                        if notices not in notice_coverage:
                            notice_coverage[notices] = checked_compact_notices(compact_captures, exact)
                        outcome, differences = '规格内调整', []
                        notes = ['供电、应用和登记提醒按设备文案同页轮播，取消和返回始终可用。']
                    else:
                        differences.append(copy_gap)
                totals[previous_part['state']] -= 1
                totals[outcome] += 1
                records.append({'profile': profile_id, 'input': mode, 'theme': theme, 'boards': board_ids,
                                'reference': frame['file'], 'reference_part': frame['content_part'],
                                'state': outcome, 'gaps': differences, 'spec_adjustments': notes,
                                'trace': str(actual), 'trace_sha256': hashlib.sha256(actual.read_bytes()).hexdigest(),
                                'trace_is_exact_part': bool(name), 'reminder_evidence': notices})
    return {'totals': dict(totals), 'initial_totals': previous['totals'],
            'supplemental_matches': sum(row['trace_is_exact_part'] for row in records),
            'reminder_matches': sum(bool(row['reminder_evidence']) for row in records),
            'structure_only': True, 'records': records, 'compact_frames': notice_coverage}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', required=True, type=Path)
    parser.add_argument('--checks', required=True, type=Path)
    parser.add_argument('--light', required=True, type=Path)
    parser.add_argument('--dark', required=True, type=Path)
    parser.add_argument('--compact', type=Path, help='Ten-language compact reminder captures in light/ and dark/')
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    report = review(args.reference, args.checks, {'light': args.light, 'dark': args.dark}, args.compact)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    print(json.dumps(report['totals'], ensure_ascii=False))
