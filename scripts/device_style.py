"""Test exact UI tokens from the approved design, using production element traces."""
from collections import Counter, defaultdict
import gzip
from itertools import combinations
import json
from pathlib import Path

from ui_frame_acceptance import scene_family
from ui_screen_class import screen_class

ROOT = Path(__file__).resolve().parents[1]
RING_SCENES = {'Download', 'Verify package', 'Install app', 'Install resources', 'Prepare storage',
               'Core update in progress'}
LOCAL_LIST_STATES = {'XIAOKE', 'Startup apps', 'Return from app', 'My apps offline',
                     'Network recovery', 'Local app launch failed', 'Voice unavailable'}
EMPTY_STATES = {'My apps empty', 'Market empty', 'Voice search empty',
                'Market offline', 'Market unavailable'}


def rgb565(value):
    rgb = int(value.lstrip('#'), 16)
    return ((((rgb >> 16 & 255) * 31 + 127) // 255) << 11 |
            (((rgb >> 8 & 255) * 63 + 127) // 255) << 5 |
            ((rgb & 255) * 31 + 127) // 255)


def style_contract(theme, root=ROOT):
    data = json.loads((root / 'catalog/apple-style.json').read_text())
    colors = data['palette'].get(theme, {})
    return {key: rgb565(color) for key, color in colors.items()}, data['max_text_sizes']


def layout_findings(elements):
    errors = set()
    cards = [element for element in elements if element[0] == 'card']
    if len({card[4] - card[2] for card in cards}) > 1:
        errors.add('layout/card-height')
    columns = defaultdict(set)
    for card in cards:
        columns[card[1]].add(card[3])
    if any(len(right_edges) > 1 for right_edges in columns.values()):
        errors.add('layout/card-column-right-edge')

    controls_by_row = defaultdict(list)
    texts = [element for element in elements if element[0] in ('text', 'clip-text')]
    controls = [element for element in elements if element[0] == 'control']
    for a, b in combinations(controls, 2):
        if (max(a[2], b[2]) < min(a[4], b[4]) and
                (a[3] <= b[1] or b[3] <= a[1]) and (a[2], a[4]) != (b[2], b[4])):
            errors.add('layout/action-row-edges')
    for control in controls:
        controls_by_row[(control[2], control[4])].append(control)
    for row in controls_by_row.values():
        if len(row) < 2:
            continue
        row.sort(key=lambda control: control[1])
        gaps = [right[1] - left[3] for left, right in zip(row, row[1:])]
        if min(gaps) < 0 or max(gaps) - min(gaps) > 1:
            errors.add('layout/action-row-gap')
        labels = [[t for t in texts if c[1] <= t[1] < t[3] <= c[3]
                   and c[2] <= t[2] < t[4] <= c[4]] for c in row]
        if all(len(label) == 1 for label in labels):
            # Different scripts have different ink extents. Compare the
            # layout line, and leave glyph ink to the framebuffer checks.
            lines = [(label[0][2], label[0][4], label[0][5]) for label in labels]
            if len({size for _, _, size in lines}) != 1:
                errors.add('layout/action-row-type-size')
            elif max(bot for _, bot, _ in lines) - min(bot for _, bot, _ in lines) > 1:
                errors.add('layout/action-row-line-bottom')
    return errors


def illustrated_card_heights(elements):
    icons = [e for e in elements if e[0] == 'icon']
    return {b - t for kind, l, t, r, b, *_ in elements if kind == 'card'
            and any(l <= i[1] < i[3] <= r and t <= i[2] < i[4] <= b for i in icons)}


def state_findings(elements, scene, mono, animated, strings):
    family = scene_family(scene)
    if family in EMPTY_STATES or family == 'Market loading':
        states = [e for e in elements if e[0] == 'placeholder']
        if family == 'My apps empty' and scene != family and not states:
            return set()  # The remaining viewports show the local system items.
        if len(states) != 1:
            return {'state/placeholder-count'}
        _, left, top, right, bottom, *_ = states[0]
        group = [e for e in elements if e[0] in ('text', 'clip-text', 'ring')
                 and left <= e[1] < e[3] <= right and top <= e[2] < e[4] <= bottom]
        if not any(e[0] != 'ring' for e in group):
            return {'state/placeholder-copy'}
        errors = set()
        if (any(abs(e[1] + e[3] - left - right) > 1 for e in group) or
                abs(min(e[2] for e in group) + max(e[4] for e in group) - top - bottom) > 1):
            errors.add('state/placeholder-center')
        rings = [e for e in elements if e[0] == 'ring']
        if rings and (family != 'Market loading' or mono or not animated or len(rings) != 1 or
                      rings[0] not in group or
                      rings[0][4] > min(e[2] for e in group if e[0] != 'ring')):
            errors.add('state/placeholder-indicator')
        return errors

    if family not in ('Market loading with apps', 'My apps offline'):
        return set()
    titles = [e for e in elements if e[0] == 'title']
    rows = [e for e in elements if e[0] in ('card', 'row')]
    notices = [e for e in elements if e[0] == 'notice']
    if not titles or (not rows and (family != 'My apps offline' or scene == family)):
        return {'state/list-not-retained'}
    if family == 'My apps offline' and not notices:
        # Compact layouts put the localized offline status in the header.
        short = strings.get('Available offline', 'Available offline')
        return set() if titles[0][8] == short else {'state/list-notice-missing'}
    if len(notices) != 1:
        return {'state/list-notice-missing'}
    notice = notices[0]
    if notice[2] < titles[0][2] or any(notice[4] > row[2] for row in rows):
        return {'state/list-notice-position'}
    if any(e[0] in ('placeholder', 'ring') for e in elements):
        return {'state/list-blocked-by-placeholder'}
    return set()


def check_style(elements, width, mono, scene, colors, max_sizes, strings, animated=True):
    errors = layout_findings(elements)
    errors.update(state_findings(elements, scene, mono, animated, strings))
    sizes = {e[5] for e in elements if e[0] in ('text', 'clip-text')}
    if len(sizes) > max_sizes:
        errors.add('style/type-scale')
    if mono:
        return errors
    destructive = {strings.get(key, key) for key in ('Remove', 'Confirm remove', 'Update app')}
    filled_inks = {colors['primary']: colors['primaryfg'], colors['danger_fill']: colors['dangerfg']}
    progress_scene = scene_family(scene) in RING_SCENES
    for element in elements:
        kind, left, top, right, bottom, _, fill, selected, label = element[:9]
        if kind == 'card' and fill != colors['sel' if selected == 1 else 'card']:
            errors.add('style/card-color')
        if kind == 'control':
            expected_ink = filled_inks.get(fill)
            if selected == 1:
                allowed = {colors['primary']}
                if label in destructive:
                    allowed.add(colors['danger_fill'])
            else:
                allowed = {colors[key] for key in ('bg', 'card', 'secondary')}
                if label in destructive:
                    tints = {colors['destructive_surface'], colors['confirmation_surface']}
                    allowed.update(tints)
                    if fill in tints and fill != colors['card']:
                        expected_ink = colors['destructive_text']
            if fill not in allowed:
                errors.add('style/action-color')
            if expected_ink is not None:
                inks = {e[6] for e in elements if e[0] in ('text', 'clip-text')
                        and left <= e[1] < e[3] <= right and top <= e[2] < e[4] <= bottom}
                if inks != {expected_ink}:
                    errors.add('style/action-foreground')
        if kind == 'ring':
            if fill != colors['accent']:
                errors.add('style/progress-tint')
            if progress_scene:
                if abs(left + right - width) > 1:
                    errors.add('style/progress-center')
                if any(e[4] > top for e in elements if e[0] == 'title') or any(
                        e[2] < bottom for e in elements if e[0] == 'control'):
                    errors.add('style/progress-overlap')
    return errors


def audit_capture(summary_path, output):
    """Recheck an existing all-language host capture without rerendering it."""
    slots = json.loads(summary_path.read_text())['captures']
    return audit_directories([(summary_path.parent / slot['frame_evidence']).parent for slot in slots], output)


def audit_directories(directories, output):
    locales = {p.stem: json.loads(p.read_text())['ui'] for p in (ROOT / 'i18n/locales').glob('*.json')}
    total, failures, examples = 0, Counter(), {}
    local_card_series = defaultdict(dict)
    for directory in directories:
        data = json.loads((directory / 'boards.json').read_text())
        profiles = {profile['profile']: profile['display_config'] for profile in data['profiles']}
        theme, fixture = data['theme'], data['fixture']
        colors, sizes = style_contract(theme)
        with gzip.open(directory / 'ui-acceptance-frames.jsonl.gz', 'rt', encoding='utf-8') as frames:
            for line in frames:
                frame = json.loads(line)
                profile, locale, scene = frame['configuration'], frame['locale'], frame['scene']
                w, h, _, _, _, mono, animated, _ = profiles[profile]
                family = scene_family(scene)
                for problem in check_style(frame['elements'], w, mono, scene, colors, sizes,
                                           locales[locale], animated):
                    failures[problem] += 1
                    sample = examples.setdefault(problem, [])
                    if len(sample) < 8:
                        sample.append([theme, fixture, profile, locale, scene])
                if not mono and family in LOCAL_LIST_STATES and screen_class(w, h) != 'small':
                    series = local_card_series[theme, profile, locale]
                    for height in illustrated_card_heights(frame['elements']):
                        series.setdefault(height, [fixture, scene])
                total += 1
    if not total:
        raise ValueError('style audit had no frames')
    variable_heights = [[*key, heights] for key, heights in local_card_series.items() if len(heights) > 1]
    report = {'frames': total, 'failures': dict(failures), 'examples': examples,
              'local_card_height_series': {'checked': sum(bool(h) for h in local_card_series.values()),
                                           'different': len(variable_heights), 'examples': variable_heights[:8]},
              'scope': 'Approved theme colors, state roles, typography scale, alignment, progress and list feedback'}
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    print(f'Apple-style rules: {total:,} frames, {sum(failures.values()):,} reported differences')
    return not failures and not variable_heights


if __name__ == '__main__':
    import argparse
    args = argparse.ArgumentParser(description=__doc__)
    source = args.add_mutually_exclusive_group(required=True)
    source.add_argument('--capture-summary', type=Path)
    source.add_argument('--capture', type=Path, nargs='+')
    args.add_argument('--output', type=Path, required=True)
    args.add_argument('--report-only', action='store_true', help='Write findings without enforcing conformance')
    options = args.parse_args()
    passed = (audit_capture(options.capture_summary, options.output) if options.capture_summary
              else audit_directories(options.capture, options.output))
    raise SystemExit(not passed and not options.report_only)
