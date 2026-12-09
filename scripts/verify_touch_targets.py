"""Verify the tap routing of the actual ManagerUI host fixture."""
from collections import Counter
import json

from ui_frame_acceptance import scene_family

OTHER_INPUT_LOOPS = frozenset((
    'Startup', 'Storage unavailable', 'Core update paused', 'Mobile network',
    'WIFI SETUP', 'CONNECTING', 'Wi-Fi failed', 'Wi-Fi save failed', 'Wi-Fi connected',
))
TARGET_KINDS = frozenset(('control', 'card', 'row', 'header-back',
                          'favorite', 'description-reader', 'description-reader-target'))


def read_checks(path):
    frames = {}
    scene = None
    with path.open(encoding='utf-8') as stream:
        for line in stream:
            kind, name, *fields = line.rstrip('\n').split('\t')
            if kind == 'frame':
                if name in frames or fields not in (['0'], ['1']):
                    raise ValueError(f'{path}: invalid or duplicate frame {name}')
                scene = name
                frames[scene] = (fields == ['1'], [])
            elif kind == 'target' and scene is not None:
                if len(fields) != 9 or set(fields[-3:]) - {'0', '1'}:
                    raise ValueError(f'{path}: malformed target for {scene}')
                frames[scene][1].append((name, *map(int, fields)))
            else:
                raise ValueError(f'{path}: unexpected record {kind}')
    return frames


def verify_touch_targets(output, profiles):
    counts, failures, samples = Counter(), Counter(), {}
    for profile in profiles:
        if not profile['display_config'][2]:
            continue
        for locale, scenes in profile['localized_scenes'].items():
            folder = output / profile['profile'] / locale
            checks = read_checks(folder / 'touch-targets.tsv')
            expected = {name for name in scenes if scene_family(name) not in OTHER_INPUT_LOOPS}
            if set(checks) != expected:
                raise ValueError(f'{folder}: missing or extra ManagerUI tap fixtures: {sorted(set(checks) ^ expected)}')
            counts['other_input_loop_frames'] += len(scenes) - len(expected)
            counts['frames'] += len(checks)
            for scene, (outside, targets) in checks.items():
                with (folder / f'{scene}.tsv').open(encoding='utf-8') as trace:
                    visible = Counter()
                    for line in trace:
                        kind, x, y, right, bottom, _ = line.split('\t', 5)
                        if kind in TARGET_KINDS:
                            visible[kind, int(x), int(y), int(right), int(bottom)] += 1
                if any(key[0] == 'description-reader-target' for key in visible):
                    visible = Counter({key: count for key, count in visible.items()
                                       if key[0] != 'description-reader'})
                if Counter(target[:5] for target in targets) != visible:
                    raise ValueError(f'{folder}: touch audit target inventory differs from render for {scene}')
                if not outside:
                    failures['outside-display'] += 1
                for kind, x, y, right, bottom, expected_tap, actual_tap, positive, negative, boundary in targets:
                    counts['targets'] += 1
                    for case, ok in zip(('positive', 'negative', 'boundary'), (positive, negative, boundary)):
                        if ok:
                            continue
                        failures[case] += 1
                        examples = samples.setdefault(case, [])
                        if len(examples) < 12:
                            examples.append([profile['profile'], locale, scene, kind,
                                             [x, y, right, bottom], expected_tap, actual_tap])
    report = dict(counts, failures=dict(failures), examples=samples)
    (output / 'touch-targets.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    print(f'Touch dispatch: {counts["frames"]:,} frames, {counts["targets"]:,} targets, '
          f'{sum(failures.values()):,} findings', flush=True)
    return not failures
