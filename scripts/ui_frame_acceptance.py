"""Validate every frame and element emitted by the production host renderer."""
from collections import Counter
import gzip
from itertools import combinations
import json
import re

ELEMENT_KINDS = frozenset((
    'text', 'clip-text', 'title', 'control', 'card', 'icon', 'ring', 'placeholder',
    'notice', 'startup-countdown', 'description-reader', 'description-reader-target', 'information',
    'favorite', 'page', 'header-back', 'column-key-hint', 'row', 'back-key-hint', 'list-back',
    'list-network', 'list-register', 'list-transfer', 'list-information', 'launcher-update', 'confirm-dialog', 'navigation-hint', 'task-status',
    'status-placement', 'header-divider', 'setup-qr',
))
VARIANT_SUFFIX = re.compile(r' (?:page \d+|focus (?:reader|\d+))$')
PROGRESS_TEXT = re.compile(r'(?<!\d)(\d+)%')
LIST_COUNTER = re.compile(r'([1-9][0-9]*)/([1-9][0-9]*)')


def scene_family(name):
    name = VARIANT_SUFFIX.sub('', name)
    if name.startswith('Startup auto-open full list '):
        return name.replace(' full list', '', 1)
    return name


def in_frame(box, width, height):
    left, top, right, bottom = box
    return 0 <= left < right <= width and 0 <= top < bottom <= height


def element_geometry(box, width, height):
    left, top, right, bottom = box
    w, h = right - left, bottom - top
    positive = in_frame(box, width, height)
    negative = not in_frame((left, top, left, bottom), width, height)
    exact = ((0, 0, w, h), (width - w, height - h, width, height))
    overflow = ((-1, 0, w - 1, h), (0, -1, w, h - 1),
                (width - w + 1, height - h, width + 1, height),
                (width - w, height - h + 1, width, height + 1))
    boundary = (all(in_frame(edge, width, height) for edge in exact) and
                not any(in_frame(edge, width, height) for edge in overflow))
    return positive, negative, boundary


def read_frames(folder):
    records = {}
    with (folder / 'frame-audit.tsv').open() as trace:
        for line in trace:
            name, w, h, count, checksum, visible, outside, nonbinary = line.rstrip('\n').split('\t')
            if name in records:
                raise ValueError(f'{folder}: multiple flushes for {name}')
            records[name] = (int(w), int(h), int(count), checksum, int(visible), int(outside), int(nonbinary))
    return records


def check_frame_shape(record, width, height):
    w, h, pixels, _, visible, outside, nonbinary = record
    return (w, h, pixels) == (width, height, width * height) and bool(visible) and not outside and not nonbinary


def frame_cases(record, width, height):
    expected = width * height
    positive = check_frame_shape(record, width, height)
    negative = not check_frame_shape((*record[:4], 0, *record[5:]), width, height)
    boundary = positive and not any(check_frame_shape((*record[:2], size, *record[3:]), width, height)
                                   for size in (expected - 1, expected + 1))
    return dict(positive=positive, negative=negative, boundary=boundary)


def contract_by_scene(catalog):
    cases = {}
    for branch in catalog['branches']:
        for name in branch['scenes']:
            cases.setdefault(name, []).append(branch['id'])
    return cases


def check_list_counter(elements):
    counters = [element for element in elements if element[0] == 'page']
    if len(counters) != 1:
        return {'multiple-list-counters'} if counters else set()
    _, left, top, right, bottom, _, _, _, label, *_ = counters[0]
    errors = set()
    match = LIST_COUNTER.fullmatch(label)
    if label not in ('0/0', '-/-') and (not match or int(match[1]) > int(match[2])):
        errors.add('invalid-list-counter')
    if not any(e[0] == 'text' and e[8] == label and
               left <= e[1] < e[3] <= right and top <= e[2] < e[4] <= bottom for e in elements):
        errors.add('list-counter-not-fully-visible')
    if any(e[0] in ('title', 'header-back') and
           max(left, e[1]) < min(right, e[3]) and max(top, e[2]) < min(bottom, e[4]) for e in elements):
        errors.add('list-counter-overlaps-header')
    return errors


def check_elements(trace, width, height):
    roles, errors, actions = Counter(), set(), set()
    controls, text_boxes = [], []
    elements = []
    focused = 0
    with trace.open(encoding='utf-8') as entries:
        for line in entries:
            kind, l, t, r, b, size, color, focus, label = line.rstrip('\n').split('\t', 8)
            box = tuple(map(int, (l, t, r, b)))
            geometry = element_geometry(box, width, height)
            elements.append([kind, *box, int(size), int(color), int(focus), label, *geometry])
            if kind not in ELEMENT_KINDS or not all(geometry):
                errors.add(f'element-geometry/{kind}')
            if kind in ('text', 'clip-text'):
                text_boxes.append(box)
                if not label.strip() or int(size) <= 0 or not 0 <= int(color) <= 65535:
                    errors.add(f'element-payload/{kind}')
            if kind == 'ring' and (box[2] - box[0] != box[3] - box[1] or not 0 <= int(size) <= 100):
                errors.add('invalid-progress-ring')
            if kind == 'status-placement':
                top, bottom = box[1], box[3]
                group_height, group_top = int(size), int(color)
                anchor_start = int(focus)
                anchor = anchor_start + ((height - anchor_start) * 382 + 500) // 1000
                ideal_top = anchor - (group_height * 382 + 500) // 1000
                if not 0 <= anchor_start <= top or group_top != max(top, min(ideal_top, bottom - group_height)):
                    errors.add('incorrect-status-anchor')
            if kind == 'control':
                controls.append(box)
                actions.add(label)
                focused += focus == '1'
                if not label.strip():
                    errors.add('empty-control-label')
            roles[kind] += 1
    titles = roles['title']
    for kind, x, y, right, bottom, pitch, *_ in elements:
        if kind != 'setup-qr':
            continue
        side = right - x
        if (roles[kind] != 1 or side != bottom - y or pitch < 2 or side % pitch or
                side // pitch not in range(29, 50, 4)):
            errors.add('invalid-setup-qr')
        if any(max(x, l) < min(right, r) and max(y, t) < min(bottom, b)
               for l, t, r, b in controls + text_boxes):
            errors.add('overlapping-setup-qr')
    header_role = 'title' if roles['confirm-dialog'] else 'header-divider'
    if roles['status-placement'] and roles[header_role]:
        header_bottom = next(element[4] for element in elements if element[0] == header_role)
        if any(element[0] == 'status-placement' and element[7] != header_bottom for element in elements):
            errors.add('status-anchor-does-not-exclude-header')
    if titles == 0 and scene_family(trace.stem) in ('Startup auto-open 5', 'Startup auto-open 15'):
        titles = sum(1 for kind, left, top, right, bottom, _, _, _, label, *_ in elements
                     if kind == 'startup-countdown' and top == 0
                     and any(e[0] == 'text' and e[8] == label
                             and left <= e[1] < e[3] <= right and top <= e[2] < e[4] <= bottom
                             for e in elements))
    compact_cleanup = height <= 40 and roles['list-back'] == 1 and scene_family(trace.stem) in (
        'Choose apps to remove', 'No app to remove', 'Cleanup removal failed')
    if titles != (0 if compact_cleanup else 1) or not text_boxes or focused > 1 or roles['ring'] > 1:
        errors.add('invalid-element-hierarchy')
    for l, t, r, b in controls:
        if not any(l <= tl < tr <= r and t <= tt < tb <= b for tl, tt, tr, tb in text_boxes):
            errors.add('control-without-visible-label')
        if roles['information'] and any(
            max(l, tl) < min(r, tr) and max(t, tt) < min(b, tb)
            and not (l <= tl and tr <= r and t <= tt and tb <= b)
            for tl, tt, tr, tb in text_boxes
        ):
            errors.add('information-text-overlaps-action')
    for a, b in combinations(controls, 2):
        if a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]:
            errors.add('overlapping-controls')
        if a[1] == b[1] and a[3] != b[3]:
            errors.add('unequal-action-row-height')
    if roles['page']:
        errors.update(check_list_counter(elements))
    return roles, actions, errors, elements


def page_header_geometry(elements):
    dividers = [element for element in elements if element[0] == 'header-divider']
    if len(dividers) != 1:
        return None
    _, left, top, right, bottom, _, color, *_ = dividers[0]
    titles = [e for e in elements if e[0] in ('title', 'startup-countdown') and e[4] == bottom]
    if bottom - top != 1 or len(titles) != 1:
        return None
    _, x, y, end, _, size, *_ = titles[0]
    if not left <= x < end <= right or not y <= top or not 0 <= color <= 65535:
        return None
    return left, top, right, bottom, color, y, size


def check_scene_policy(family, one_page, mobile_transport, actions, roles, strings, policies):
    errors = set()
    if ((one_page and family in policies['six_page_only']) or
            (not mobile_transport and family in policies['mobile_only']) or
            (mobile_transport and family in policies['wifi_only'])):
        errors.add('unsupported-scene')
    if one_page and roles['column-key-hint']:
        errors.add('unexpected-column-control')
    for key in policies['forbidden_actions'].get(family, []):
        if strings.get(key, key) in actions:
            errors.add(f'forbidden-action/{key}')
    for key in policies['required_actions'].get(family, []):
        if strings.get(key, key) not in actions:
            errors.add(f'missing-action/{key}')
    return errors


def verify(output, profiles, root, fixture, *, core_update_only=False):
    catalog = json.loads((root / 'catalog/core-acceptance.json').read_text())
    scene_cases = contract_by_scene(catalog)
    policies = catalog['scene_policies']
    counts, failures, failure_examples = Counter(), Counter(), {}
    seen_scenes = set()
    translations = {}
    with gzip.open(output / 'ui-acceptance-frames.jsonl.gz', 'wt', encoding='utf-8') as ledger:
        for profile in profiles:
            name = profile['profile']
            width, height, _, _, _, mono, animated, _ = profile['display_config']
            network = profile['acceptance_network']
            mobile_transport = network in ('ml307', 'rndis')
            one_page = bool(profile['runtime_fallback']) or profile['boards'][0]['page_mode'] == 'one'
            compact_progress = set()
            if width <= 128 and height <= 64 and animated:
                compact_progress.update(policies['compact_core_progress'])
                compact_progress.update(policies['compact_core_update'])
            shared_header = None
            for locale, scenes in profile['localized_scenes'].items():
                if locale not in translations:
                    locale_json = json.loads((root / 'i18n/locales' / f'{locale}.json').read_text())
                    translations[locale] = locale_json['ui']
                strings = translations[locale]
                folder = output / name / locale
                frame_data = read_frames(folder)
                indexed = {} if mono else read_frames(folder / 'indexed')
                if set(frame_data) != set(scenes) or (not mono and set(indexed) != set(scenes)):
                    raise ValueError(f'{folder}: missing or extra frame flush')
                render_families = {scene_family(scene) for scene in scenes}
                required = set(policies['required'])
                required.update(policies['mobile_only'] if mobile_transport else policies['wifi_required'])
                required.update(policies['one_page_required'] if one_page else policies['six_page_required'])
                if not mobile_transport:
                    required.update(('LAN install address and PIN', 'LAN install without local apps')
                                    if one_page else ('LAN system address and PIN',))
                focused_transfer = set(policies['focused_transfer'])
                if compact_progress:
                    required.update(compact_progress)
                    focused_transfer.update(policies['compact_core_update'])
                if core_update_only:
                    required = {'Core update in progress'} | compact_progress
                    focused_transfer &= required
                missing_cases = required - render_families
                missing_cases.update(f'{family} focus {i}' for family in focused_transfer
                                     for i in (0, 1) if f'{family} focus {i}' not in frame_data)
                for missing in sorted(missing_cases):
                    failures['missing-required-scene'] += 1
                    examples = failure_examples.setdefault('missing-required-scene', [])
                    if len(examples) < 5:
                        examples.append([name, locale, fixture, missing])
                for scene in scenes:
                    family = scene_family(scene)
                    seen_scenes.add(family)
                    errors = set()
                    datum = frame_data[scene]
                    frame_results = frame_cases(datum, width, height)
                    for kind, passed in frame_results.items():
                        if not passed:
                            errors.add(f'frame-{kind}')
                    if not mono and datum != indexed[scene]:
                        errors.add('framebuffer-path-mismatch')
                    if family not in scene_cases:
                        errors.add('unmapped-scene')
                    trace = folder / f'{scene}.tsv'
                    try:
                        roles, actions, element_errors, elements = check_elements(trace, width, height)
                    except UnicodeDecodeError:
                        roles, actions, elements = Counter(), set(), []
                        element_errors = {'invalid-utf8-element'}
                    errors.update(element_errors)
                    if height > 40 and not roles['confirm-dialog']:
                        counts['header_frames'] += 1
                        header = page_header_geometry(elements)
                        if header is None:
                            errors.add('invalid-page-header')
                        elif shared_header is None:
                            shared_header = header
                        elif header != shared_header:
                            errors.add('inconsistent-page-header')
                    errors.update(check_scene_policy(family, one_page, mobile_transport, actions, roles,
                                                     strings, policies))
                    if min(width, height) >= 180 and family in policies['task_status'] and roles['task-status'] != 1:
                        errors.add('missing-task-status-group')
                    if compact_progress and family in compact_progress | {'Core update in progress'} and roles['clip-text']:
                        errors.add('clipped-compact-update-copy')
                    if family in policies['progress']:
                        percentages = [int(value) for element in elements if element[0] in ('text', 'clip-text')
                                       for value in PROGRESS_TEXT.findall(element[8])]
                        wanted = policies['progress'][family]
                        if percentages != ([] if wanted is None else [wanted]):
                            errors.add('incorrect-progress-text')
                    if family in focused_transfer and scene != family:
                        expected = int(scene.rsplit(' ', 1)[-1])
                        control_focus = [element[7] for element in elements if element[0] == 'control']
                        if [n for n, value in enumerate(control_focus) if value == 1] != [expected]:
                            errors.add('incorrect-transfer-focus')
                    counts['elements'] += sum(roles.values())
                    for error in sorted(errors):
                        failures[error] += 1
                        example = failure_examples.setdefault(error, [])
                        if len(example) < 5:
                            example.append([name, locale, scene, trace.name])
                    counts['frames'] += 1
                    counts['passed_frames'] += not errors
                    ledger.write(json.dumps({
                        'configuration': name, 'locale': locale, 'fixture': fixture, 'scene': scene,
                        'branches': scene_cases.get(family, []), 'elements': elements,
                        'frame_cases': frame_results,
                        'pixels_crc32': datum[3], 'framebuffers': 1 if mono else 2,
                        'indexed_crc32': None if mono else indexed[scene][3],
                        'assertions': ['frame-bounds', 'frame-payload-boundary', 'panel-pixels',
                                       'element-geometry', 'element-outside-and-edge',
                                       'element-roles', 'scene-and-action-policy', 'operation-focus', 'list-counter',
                                       'shared-page-header'],
                        'failures': sorted(errors),
                    }, ensure_ascii=False, separators=(',', ':')) + '\n')
    summary = dict(counts, scenario_families=sorted(seen_scenes), failures=dict(failures), examples=failure_examples)
    if core_update_only:
        summary['scope'] = 'core-update'
    (output / 'ui-acceptance.json').write_text(json.dumps(summary, ensure_ascii=False, indent=2) + '\n')
    print(f'UI acceptance: {counts["passed_frames"]:,}/{counts["frames"]:,} frames, '
          f'{counts["elements"]:,} elements, {sum(failures.values()):,} failures', flush=True)
    return not failures and counts['frames'] > 0
