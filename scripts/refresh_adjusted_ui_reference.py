#!/usr/bin/env python3
"""Render the approved flow changes with the project's independent Apple-style painter."""
import argparse
from collections import Counter
from functools import lru_cache
import hashlib
from html import escape
import importlib
import json
from pathlib import Path
import re
import sys
from urllib.parse import quote

from review_ui_elements import ui_translation


ROOT = Path(__file__).resolve().parents[1]
SPEC = ROOT / 'docs/device-ui/requirements.zh-CN.md'
STATUS = '规格内调整 · 待补参考'


def reference_state(code, page_mode, input_name, network, examples):
    """Current flow fixtures. The renderer's element trace is never an input."""
    if code == '12-navigation':
        raise ValueError('retired reference scene is unavailable')
    copy = ui_translation('zh-CN')['ui']
    back = ['Back']
    models = {
        '05-wifi-setup': ('WIFI SETUP', ['Xiaoke-1234', '192.168.4.1', 'Connect your phone'], back),
        '06-connecting': ('WIFI SETUP', ['Xiaoke-1234', '192.168.4.1', 'Connecting...'], back),
        '08-cellular': ('Mobile network', ['Connecting...'], []),
        '09-registration-check': ('Register device', ['Checking registration'], back),
        '10-registration': ('Register device', ['123456', 'Community > My devices > Register device'],
                            back),
        '28-full-description': ('小智 AI', [examples['summary']], back),
        '34-installed-success': ('Installed', ['小智 AI'], ['Open', *back]),
        '35-cancel-pending': ('Installing', ['小智 AI', 'Cancelling installation'], back),
        '37-install-failed': ('Download failed. Retry', ['小智 AI'], ['Retry download', 'Cancel installation', *back]),
        '38-verify-failed': ('Package verification failed', ['小智 AI'],
                            ['Retry download', 'Cancel installation', *back]),
        '39-no-space': ('Not enough space. Remove app', ['小智 AI'],
                        ['Retry download', 'Cancel installation', 'Free up space', *back]),
        '41-remove-confirm': ('Remove', ['贪吃蛇 · 2.5.2'], ['Keep app', 'Confirm remove']),
        '51-unregistered': ('Register device', ['Market unavailable'], back),
    }
    result = {'id': code, 'key': code, 'color': 'normal', 'actions': [], 'primary': '', 'rows': [], 'status': ''}
    if code == '07-network-failed':
        result.update(kind='list', title=copy['XIAOKE'],
                      rows=examples['apps'],
                      status=copy['Offline: installed apps'],
                      compact_title=copy['Available offline'], key='offline-local')
    elif code == '43-current-job':
        label = copy['View installation']
        app_name = examples['apps'][0][0]
        status = f"{copy['Installation paused']} · {app_name}"
        if page_mode == 'one':
            result.update(kind='list', title=copy['XIAOKE'], key='installed',
                          rows=[*examples['apps'], *examples['system'], (label, status)],
                          selected_row=label)
        else:
            result.update(kind='info', title='系统信息', rows=examples['system'],
                          status=status, actions=[label], selected_action=label)
    elif code == '50-system':
        result.update(kind='info', title='系统信息', rows=examples['system'],
                      actions=[])
    else:
        title, lines, actions = models[code]
        actions = list(actions)
        if code in {'05-wifi-setup', '06-connecting'} and input_name not in {'single-key', 'touch'}:
            actions.remove('Back')
        result.update(kind='reader' if code == '28-full-description' else 'state',
                      title=copy.get(title, title), body='\n'.join(copy.get(line, line) for line in lines),
                      actions=[copy.get(action, action) for action in actions],
                      key='registration' if code == '10-registration' else
                          'cancel-pending' if code == '35-cancel-pending' else code)
        if code in {'37-install-failed', '38-verify-failed', '39-no-space'}:
            result['compact_title'] = {'37-install-failed': '下载失败', '38-verify-failed': '校验失败',
                                       '39-no-space': '空间不足'}[code]
    result['screen_title'] = result['title']
    result['percent'] = None
    return result


def install_models(api):
    layout = api.layout
    api.install_style()
    original_header = layout.draw_header
    original_geometry = layout.geometry
    original_ring = layout.state_ring
    translations = ui_translation('zh-CN')
    compact_labels = {translations['ui'][key]: label for key, label in translations['ui_compact'].items()
                      if key in translations['ui']}
    compact_labels[translations['ui']['Insert SIM / check mobile signal']] = '检查信号'

    def two_rails(g, actions):
        return 40 < g['h'] <= 90 and g['w'] <= 72 and len(actions) > 2

    class ReferencePainter(api.SystemPainter):
        def action_label(self, name, width, size, bold=False):
            label = super().action_label(name, width, size, bold)
            room = width - 2 * layout.base.action_text_padding(width, size)
            if api.measure(label, size, bold) > room:
                return compact_labels.get(name, label)
            return label

        def rail(self, actions, bounds, active=0, **style):
            if two_rails(self.g, actions):
                x, y, w, h = bounds
                super().rail(actions[:2], bounds, active, **style)
                super().rail(actions[2:], (x, y + h + 1, w, h), active - 2, **style)
            else:
                super().rail(actions, bounds, active, **style)

    def model(profile, scene):
        options = dict(scene, scene=scene)
        options.setdefault('body', '')
        options['animated'] = not profile['static']
        options['actions'] = list(scene['actions'])
        # Move touch back into the header wherever the state has other actions
        # or a content reader. Provisioning keeps its explicit exit action.
        if profile['touch'] and '返回' in options['actions'] and not scene['id'].startswith(('05-', '06-')):
            options['actions'].remove('返回')
        if scene.get('compact_title') and layout.tokens(profile)['h'] <= 90:
            options['status'] = ''
            options['title'] = scene['compact_title']
        return options

    def header(painter, profile, scene, options, frame, geometry):
        header_profile = dict(profile, touch=False) if options['kind'] == 'list' else profile
        original_header(painter, header_profile, scene, options, frame, geometry)

    def geometry(profile, scene, options=None):
        options = model(profile, scene) if options is None else options
        g = original_geometry(profile, scene, options)
        if two_rails(g, options['actions']):
            g['fy'] = g['y'] + g['h'] - 2 * g['control_h'] - 1
            g['bh'] = max(1, g['fy'] - g['by'] - 1)
        return g

    layout.Painter = ReferencePainter
    layout.model = model
    layout.draw_header = header
    layout.geometry = geometry
    layout.state_ring = lambda options, g: original_ring(options, g) if options['animated'] else 0
    return layout


def device_profile(row):
    return dict(id=row['id'], width=row['size'][0], height=row['size'][1], touch=row['touch'],
                round=row['rounded'], inset=row['inset'], mono=row['mono'], static=not row['animated'])


def focus_frames(layout, profile, scene, name):
    if scene.get('selected_row') and layout.tokens(profile)['h'] <= 40:
        yield dict(mode='micro', lines=[scene['selected_row']], part=1, parts=1, actions=[])
        return
    frames = layout.build_frames(profile, scene)
    match = re.search(r' focus (\d+)$', name)
    focus = int(match[1]) if match else 0
    for frame in frames:
        if scene.get('selected_row'):
            found = next((index for index, (text, _) in enumerate(frame.get('rows', []))
                          if text == scene['selected_row']), None)
            if found is None:
                continue
            frame['selected_i'] = found
        if scene.get('selected_action'):
            frame['action_i'] = frame['actions'].index(scene['selected_action'])
        elif frame.get('actions'):
            if focus >= len(frame['actions']):
                raise ValueError(f"reference has no focus {focus} in {name}")
            frame['action_i'] = focus
        yield frame


def write_review_index(output, mappings, summary):
    configurations = {}
    for item in mappings:
        entries = configurations.setdefault(item['configuration'], {})
        entries.update((image, f"{item['capture']} · 第 {part} 屏")
                       for part, image in enumerate(item['reference_images'], 1))
    with (output / 'index.html').open('w') as index:
        index.write('''<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>小壳 · 规格调整的视觉参考</title>
<style>
body{font:16px system-ui,sans-serif;margin:24px;color:#1c1c1e;background:#f2f2f7}
details{margin:8px 0;padding:12px;background:white;border-radius:10px}
summary{cursor:pointer}section{display:flex;flex-wrap:wrap;align-items:flex-start;gap:16px}
figure{margin:12px 0;width:min(240px,100%)}img{display:block;max-width:100%;max-height:320px}figcaption{padding-top:6px}
</style>
<h1>规格调整的视觉参考</h1>
''')
        index.write(f"<p>{summary['mapped']} 项对应 {summary['independent_images']} 张独立设计图。点击图像查看原生像素。</p>")
        for config, entries in configurations.items():
            index.write(f'<details><summary>{escape(config)}</summary><section>')
            for image, name in entries.items():
                url, label = quote(image), escape(name)
                index.write(f'<figure><a href="{url}"><img src="{url}" alt="{label}" loading="lazy"></a>'
                            f'<figcaption>{label}</figcaption></figure>')
            index.write('</section></details>')
        index.write('</html>')


def required_values(code, pages):
    expected = {'05-wifi-setup': ('Xiaoke-1234', '192.168.4.1'),
                '06-connecting': ('Xiaoke-1234', '192.168.4.1'),
                '10-registration': ('123456',)}
    ink = [''.join(''.join(page['text']).split()) for page in pages]
    return [value for value in expected.get(code, ()) if not any(value in text for text in ink)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--checks', type=Path, required=True)
    parser.add_argument('--design-source', type=Path, required=True, help='Project directory containing render_apple_system.py')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    sys.path.insert(0, str(args.design_source.resolve()))
    api = importlib.import_module('render_apple_system')
    licensed = importlib.import_module('licensed_fonts')
    licensed.verify_font_source()
    layout = install_models(api)
    checks = json.loads(args.checks.read_text())
    profiles = {profile['id']: profile for profile in checks['profiles']}
    examples = {
        'apps': layout.base.APPS,
        'system': layout.base.SYSTEM_ROWS[:4],
        'summary': '语音聊天，支持你好小智唤醒和多轮对话。也可以继续追问，查看更完整的应用介绍。',
    }
    args.output.mkdir(parents=True, exist_ok=True)
    images, mappings, problems = {}, [], []
    counts = Counter(mapped=0, missing=0, mapped_with_layout_findings=0)
    for config, result in checks['results'].items():
        profile_id, input_name, api.THEME = config.split('|')
        profile_data = profiles[profile_id]
        profile = device_profile(profile_data)
        source = args.checks.parent / Path(result['folder']).parts[0] / 'boards.json'
        networks = board_networks(source)
        network = networks.get(profile_id)
        for code, old_frames in result['scenes'].items():
            if code == '12-navigation':
                continue
            for old in old_frames:
                if old['state'] != STATUS:
                    continue
                key = config, code, old['name']
                if key not in images:
                    scene = reference_state(code, profile_data['page_mode'],
                                            'touch' if profile_data['touch'] else input_name, network, examples)
                    rendered = []
                    try:
                        for part, frame in enumerate(focus_frames(layout, profile, scene, old['name']), 1):
                            painter = layout.draw_frame(profile, scene, frame)
                            _, sizes = layout.issue_checks(painter, profile, scene, frame)
                            folder = args.output / api.THEME / profile_id / input_name
                            folder.mkdir(parents=True, exist_ok=True)
                            file = folder / f"{code}-{old['name'].replace(' ', '-')}-{part:02d}.png"
                            painter.save(file)
                            rendered.append({'image': str(file.relative_to(args.output)), 'font_sizes': sizes,
                                             'sha256': hashlib.sha256(file.read_bytes()).hexdigest(),
                                             'actions': painter.action_labels, 'regions': painter.content_regions,
                                             'text': [op[1] for op in painter.ops if op[0] == 't'],
                                             'issues': painter.issues})
                    except (KeyError, ValueError) as error:
                        problems.append({'configuration': config, 'scene': code, 'name': old['name'], 'error': str(error)})
                    if missing := required_values(code, rendered):
                        problems.append({'configuration': config, 'scene': code, 'name': old['name'],
                                         'missing_reference_values': missing})
                    images[key] = rendered
                group = images[key]
                counts['mapped' if group else 'missing'] += 1
                counts['mapped_with_layout_findings'] += int(any(frame['issues'] for frame in group))
                mappings.append({'configuration': config, 'scene': code, 'old_reference': old['reference'],
                                 'capture': old['name'], 'reference_images': [frame['image'] for frame in group],
                                 'capture_trace': str(Path(result['folder']) / f"{old['name']}.tsv")})
    pages = [frame for group in images.values() for frame in group]
    if not mappings:
        raise ValueError('no items marked for the updated reference')
    output = {'spec_sha256': hashlib.sha256(SPEC.read_bytes()).hexdigest(), 'renderer': 'apple-system',
              'font_sha256': licensed.FONT_SHA256, 'license_sha256': licensed.LICENSE_SHA256,
              'design_source_sha256': {
                  name: hashlib.sha256((args.design_source / name).read_bytes()).hexdigest()
                  for name in ('render_apple_system.py', 'render_apple_style.py', 'render_recommendations.py', 'licensed_fonts.py')
              },
              'locale': 'zh-CN', 'mappings': mappings, 'references': pages, 'problems': problems,
              'summary': {**counts, 'independent_images': len(pages)}}
    (args.output / 'references.json').write_text(json.dumps(output, ensure_ascii=False, separators=(',', ':')) + '\n')
    licensed.write_font_evidence(args.output)
    write_review_index(args.output, mappings, output['summary'])
    print(json.dumps(output['summary'], ensure_ascii=False))
    return int(bool(problems or counts['missing'] or counts['mapped_with_layout_findings']))


@lru_cache(maxsize=2)
def board_networks(source):
    return {profile['profile']: profile.get('acceptance_network') for profile in json.loads(source.read_text())['profiles']}


if __name__ == '__main__':
    sys.exit(main())
