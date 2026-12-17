#!/usr/bin/env python3
"""Render Core with the production framebuffer at every registered screen profile."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
import gzip
from io import BytesIO
import json
from math import isqrt
import os
from pathlib import Path
import subprocess
import sys
from build_board import board_screen
from generate_language_font import LANGUAGES, generate
from tempfile import TemporaryDirectory
from ui_screen_class import page_mode, screen_class
import ui_frame_acceptance
from verify_touch_targets import verify_touch_targets

from PIL import Image, ImageChops, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
STATIC_DRIVERS = {'ssd1681', 'epaper', 'uc-like-native-2683'}


def profiles():
    adapters = json.loads((ROOT / 'main/boards/adapters.json').read_text())
    names = json.loads((ROOT / 'catalog/button-names.json').read_text())['boards']
    catalog = json.loads((ROOT / 'catalog/base-boards.json').read_text())['variants']
    boards = {}
    for variant in catalog:
        name = variant['name']
        port = json.loads((ROOT / 'main/boards' / adapters[name]['directory'] / 'port.json').read_text())
        screen = board_screen(name, adapters[name], port)
        w, h = screen['width'], screen['height']
        key = (w, h, 'touch' in port['controls'].get('navigation', []),
               bool(screen.get('round')), screen.get('safe_inset_px', 0),
               screen['monochrome'], screen['driver'] not in STATIC_DRIVERS,
               variant['flash_mb'] == 4)
        controls = port['controls']
        kind = controls['kind']
        gpios = controls.get('gpios', {})
        one_key = (kind in {'single-button-gesture', 'button-gesture'} or
                   kind == 'touch-and-button' and not gpios.get('up') and not gpios.get('down'))
        flags = names[name]
        inputs = ('single-key' if one_key else 'rotary' if 'rotary' in kind else
                  'keyboard' if 'keyboard' in kind else
                  'two-key' if kind in {'two-button', 'ok-and-back-buttons', 'expander-two-key'} else
                  'touch-only' if kind in {'touch-only', 'touch', 'touch-and-head-sensor'} else
                  'boot-alias' if 'primary_alias_gpio' in controls or controls.get('input_fallback') == 'single-key' else
                  'return-key' if flags['dedicated_back'] and not flags['back_direction'] else
                  'direction-keys')
        hint = ('Click: next; double-click: open' if one_key else
                'Turn: choose; press knob: open' if inputs == 'rotary' else
                ';/.: choose; Enter: open; Delete: return' if inputs == 'keyboard' else
                'Next: choose; confirm: open' if inputs == 'two-key' else
                'Up/down: choose; confirm: open')
        labels = flags['labels']
        env = {f'XIAOKE_PREVIEW_{role.upper()}_KEY': labels.get(role, '')
               for role in ('confirm', 'back', 'previous', 'next')}
        env.update({f'XIAOKE_PREVIEW_{flag.upper()}': str(int(flags[flag]))
                    for flag in ('dedicated_back', 'voice_button', 'selection_back', 'back_direction')})
        env['XIAOKE_PREVIEW_NAVIGATION'] = hint
        class_override = port['screen'].get('class_override')
        if class_override:
            env['XIAOKE_PREVIEW_SCREEN_CLASS'] = class_override
        if not controls.get('physical_column_gesture', True):
            env['XIAOKE_PREVIEW_NO_PHYSICAL_COLUMN'] = '1'
        panel_labels = controls.get('control_labels', {})
        if 'confirm' in panel_labels:
            env['XIAOKE_PREVIEW_PRIMARY'] = panel_labels['confirm']
        if 'next' in panel_labels:
            env['XIAOKE_PREVIEW_NEXT'] = panel_labels['next']
        boards.setdefault(key, []).append({
            'id': name, 'input_fallback': controls.get('input_fallback'), 'display': screen, 'controls': kind, 'input': inputs,
            'page_mode': page_mode(w, h, key[2], one_key, class_override),
            'screen_class': screen_class(w, h, class_override),
            'physical_labels': labels, 'network': port['network']['transport'],
            'preview_input': env,
        })
    if len(catalog) != len({row['id'] for rows in boards.values() for row in rows}):
        raise ValueError('duplicate board in the Core catalog')
    return boards


def profile_name(profile):
    w, h, touch, round_screen, inset, mono, animated, small_flash = profile
    return (f'{w}x{h}' + ('-round' if round_screen else '') + ('-touch' if touch else '') +
            (f'-inset{inset}' if inset else '') + ('-mono' if mono else '') +
            ('' if animated else '-static') + ('-4mb' if small_flash else ''))


def native_heading(profile):
    w, h, _, round_screen, inset, mono, _, small_flash = profile
    if mono or small_flash:
        return 0
    if round_screen:
        diameter = min(w, h)
        w = 2 * (diameter // 2 - max(3, inset))
        h = w - 2 * (diameter * 9 // 100)
    else:
        w, h = w - 2 * inset, h - 2 * inset
    if w >= 600 and h >= 700:
        return 32
    if w >= 600 or min(w, h) >= 480:
        return 28
    if w >= 320 and h >= 180:
        return 22
    return 18 if w >= 112 and h >= 120 else 12


def preview_args(profile, locale):
    _, _, touch, round_screen, inset, mono, _, _ = profile
    return ['touch' if touch else 'buttons', 'round' if round_screen else 'rect',
            str(inset), 'mono' if mono else 'color', locale]

@lru_cache(maxsize=32)
def panel_margin(w, h, rounded, inset):
    mask = Image.new('1', (w, h), 1)
    if rounded:
        cx, cy = w // 2, h // 2
        radius = min(w, h) // 2 - max(3, inset)
        for y in range(h):
            square = radius * radius - (y - cy) ** 2
            half = isqrt(square) if square > 0 else 0
            if half:
                mask.paste(0, (cx - half, y, cx + half, y + 1))
    else:
        mask.paste(0, (inset, inset, w - inset, h - inset))
    return mask.convert('RGB')


def reuse_file(source, destination):
    if not source or not source.is_file():
        return False
    temporary = destination.with_suffix('.link')
    temporary.unlink(missing_ok=True)
    try:
        os.link(source, temporary)
    except OSError:
        return False
    try:
        temporary.replace(destination)
    finally:
        temporary.unlink(missing_ok=True)
    return True


def render(executable, scratch, output, profile, locale, scenes, sheets, elements,
           input_env=None, reuse=None, trace_only=False):
    w, h, touch, round_screen, inset, mono, animated, _ = profile
    env = {k: v for k, v in os.environ.items()
           if k not in {'XIAOKE_PREVIEW_STATIC_TEXT', 'XIAOKE_PREVIEW_NO_PSRAM',
                        'XIAOKE_PREVIEW_SCENES', 'XIAOKE_PREVIEW_ELEMENTS',
                        'XIAOKE_PREVIEW_TRACE_ONLY', 'XIAOKE_PREVIEW_GLYPHS',
                        'XIAOKE_PREVIEW_FRAMES', 'XIAOKE_PREVIEW_NETWORK'}}
    if not animated:
        env['XIAOKE_PREVIEW_STATIC_TEXT'] = '1'
    if scenes:
        env['XIAOKE_PREVIEW_SCENES'] = '\n' + '\n'.join(scenes) + '\n'
    if elements:
        env['XIAOKE_PREVIEW_ELEMENTS'] = '1'
    if input_env:
        env.update(input_env)
    args = preview_args(profile, locale)
    if trace_only:
        output.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(executable), str(w), str(h), str(output), *args],
                       env={**env, 'XIAOKE_PREVIEW_TRACE_ONLY': '1'}, check=True)
        if any(not (output / (scene + '.tsv')).stat().st_size for scene in scenes):
            raise RuntimeError(f'preview produced an empty text trace: {output}')
        if ('XIAOKE_PREVIEW_GLYPHS' in env or 'XIAOKE_PREVIEW_FRAMES' in env) and not mono:
            indexed = output / 'indexed'
            subprocess.run([str(executable), str(w), str(h), str(indexed), *args],
                           env={**env, 'XIAOKE_PREVIEW_TRACE_ONLY': '1',
                                'XIAOKE_PREVIEW_NO_PSRAM': '1'}, check=True)
        return len(scenes)
    full, indexed = scratch / 'full', scratch / 'indexed'
    subprocess.run([str(executable), str(w), str(h), str(full), *args], env=env, check=True)
    subprocess.run([str(executable), str(w), str(h), str(indexed), *args],
                   env={**env, 'XIAOKE_PREVIEW_NO_PSRAM': '1'}, check=True)
    paths = sorted(full.glob('*.ppm.gz'))
    if not paths:
        raise RuntimeError('preview produced no images')
    if {path.name.removesuffix('.ppm.gz') for path in paths} != set(scenes):
        raise RuntimeError(f'preview did not render every requested scene: {output}')
    if {path.name for path in paths} != {path.name for path in indexed.glob('*.ppm.gz')}:
        raise RuntimeError(f'indexed rendering produced a different scene set: {output}')
    output.mkdir(parents=True, exist_ok=True)
    tiles = []
    for path in paths:
        name = path.name.removesuffix('.ppm.gz')
        data = gzip.decompress(path.read_bytes())
        if data != gzip.decompress((indexed / path.name).read_bytes()):
            raise RuntimeError(f'RGB565 and indexed rendering differ: {output}/{path.name}')
        image = Image.open(BytesIO(data)).convert('RGB')
        if image.size != (w, h):
            raise RuntimeError(f'invalid framebuffer dimensions: {path}')
        # Area-filtered thumbnails blend palette colors directly in RGB565.
        colors = image.getcolors(65536 if artwork_enabled(profile, input_env) else 32)
        if not colors or len(colors) < 2:
            raise RuntimeError(f'invalid color count or blank screen: {output}/{path.name}')
        if mono and any(c not in {(0, 0, 0), (255, 255, 255)} for _, c in colors):
            raise RuntimeError(f'nonbinary monochrome preview: {output}/{path.name}')
        if round_screen or inset:
            background = Image.new('RGB', image.size, image.getpixel((0, 0)))
            difference = ImageChops.difference(image, background)
            outside = ImageChops.multiply(difference, panel_margin(w, h, round_screen, inset))
            if outside.getbbox():
                raise RuntimeError(f'drawing outside the safe display area: {output}/{path.name}')
        png = output / (name + '.png')
        prior = reuse / png.name if reuse else None
        same_pixels = False
        if prior and prior.is_file():
            with Image.open(prior) as baseline:
                same_pixels = image.size == baseline.size and image.tobytes() == baseline.convert('RGB').tobytes()
        if not same_pixels or not reuse_file(prior, png):
            temporary = png.with_suffix('.tmp')
            image.save(temporary, format='PNG', compress_level=3)
            temporary.replace(png)
        if elements:
            tsv = output / (name + '.tsv')
            trace = full / tsv.name
            prior = reuse / tsv.name if reuse else None
            if not (prior and prior.is_file() and prior.read_bytes() == trace.read_bytes()
                    and reuse_file(prior, tsv)):
                trace.replace(tsv)
        if sheets:
            if max(image.size) > 440:
                image.thumbnail((440, 440), Image.Resampling.LANCZOS)
            tile = Image.new('RGB', (max(220, image.width + 16), image.height + 36), '#e4e8ee')
            tile.paste(image, ((tile.width - image.width) // 2, 26))
            ImageDraw.Draw(tile).text((8, 6), name, fill='#172434')
            tiles.append(tile)
        path.unlink()
        (indexed / path.name).unlink()
    for source, destination in ((full, output), (indexed, output / 'indexed')):
        for report in ('frame-audit.tsv', 'glyph-audit.tsv', 'touch-targets.tsv'):
            artifact = source / report
            if artifact.is_file():
                destination.mkdir(exist_ok=True)
                artifact.replace(destination / report)
    if tiles:
        width, height = max(tile.width for tile in tiles), max(tile.height for tile in tiles)
        sheet = Image.new('RGB', (width * 4, height * ((len(tiles) + 3) // 4)), '#e4e8ee')
        for i, tile in enumerate(tiles):
            sheet.paste(tile, ((i % 4) * width, (i // 4) * height))
        sheet.save(output / 'screens.png')
    return len(paths)

def artwork_enabled(profile, input_env):
    override = (input_env or {}).get('XIAOKE_PREVIEW_SCREEN_CLASS')
    return not profile[5] and screen_class(*profile[:2], override) != 'small'


def capture_profile(executables, scratch, output, key, profile, variants, locales,
                    requested_scenes, sheets, elements, input_env, fallback=None, reuse=None, trace_only=False):
    rendered = {}
    locale_scenes = {}
    for locale in locales:
        executable = executables[locale, key[-1], native_heading(key), key[3],
                                 artwork_enabled(key, input_env)]
        list_env = {**os.environ, **input_env}
        if not key[6]:
            list_env['XIAOKE_PREVIEW_STATIC_TEXT'] = '1'
        supported = subprocess.check_output(
            [str(executable), '--list-scenes', *map(str, key[:2]), *preview_args(key, locale)],
            env=list_env, text=True).splitlines()
        if len(supported) != len(set(supported)):
            raise RuntimeError(f'duplicate scene for {profile} {locale}')
        capture_scenes = [scene for scene in requested_scenes or supported if scene in supported]
        if not capture_scenes:
            continue
        rendered[locale] = render(executable, scratch, output / profile / locale, key, locale,
                                  capture_scenes, sheets, elements, input_env,
                                  reuse / profile / locale if reuse else None, trace_only=trace_only)
        locale_scenes[locale] = capture_scenes
    if not rendered:
        return None
    print(f'{profile}: {len(variants)} board variants, {sum(rendered.values())} scenes', flush=True)
    return {'profile': profile, 'display_profile': profile_name(key), 'display_config': key, 'boards': variants,
            'scenes': rendered, 'scene_names': locale_scenes.get('zh-CN', next(iter(locale_scenes.values()))),
            'localized_scenes': locale_scenes, 'runtime_fallback': fallback,
            'acceptance_network': input_env.get('XIAOKE_PREVIEW_NETWORK')}


def verify_glyph_audit(output, profiles_report):
    frames = Counter()
    glyphs = Counter()
    issues = Counter()
    examples = {}
    viewport_glyphs = 0
    for profile in profiles_report:
        for locale, scenes in profile['localized_scenes'].items():
            captured = output / profile['profile'] / locale
            formats = {'rgb565': captured, 'indexed': captured / 'indexed'}
            if profile['display_config'][5]:
                formats = {'mono': captured}
            for pixel_format, folder in formats.items():
                seen = set()
                scene = None
                with (folder / 'glyph-audit.tsv').open() as records:
                    for record in records:
                        kind, *fields = record.rstrip('\n').split('\t')
                        if kind == 'frame':
                            scene, windowed = fields
                            seen.add(scene)
                            viewport_glyphs += int(windowed)
                            frames[pixel_format] += 1
                        elif kind == 'glyphs':
                            size, source, count = fields
                            glyphs[locale, size, source, pixel_format] += int(count)
                        elif kind == 'issue':
                            reason, cp, size, x, y = fields
                            issues[reason] += 1
                            key = (locale, reason, cp, size)
                            examples.setdefault(key, {
                                'profile': profile['profile'], 'locale': locale, 'frame': scene,
                                'format': pixel_format, 'reason': reason, 'codepoint': cp,
                                'size': int(size), 'x': int(x), 'y': int(y),
                            })
                        else:
                            raise RuntimeError(f'unrecognized glyph audit record: {folder}')
                if seen != set(scenes):
                    raise RuntimeError(f'glyph audit scene coverage mismatch: {folder}')
    summary = {
        'frames': dict(frames), 'glyphs_total': sum(glyphs.values()),
        'viewport_glyphs': viewport_glyphs, 'issues': dict(issues),
        'glyphs': [{'locale': locale, 'size': int(size), 'source': source,
                    'format': pixel_format, 'count': count}
                   for (locale, size, source, pixel_format), count in sorted(glyphs.items())],
        'examples': list(examples.values()),
    }
    report = output / 'glyph-legibility.json'
    report.write_text(json.dumps(summary, ensure_ascii=False, indent=2) + '\n')
    print(f'Glyph audit: {sum(frames.values()):,} frames, {sum(glyphs.values()):,} glyphs, '
          f'{sum(issues.values()):,} issues. {report}', flush=True)
    return not issues and bool(glyphs)


def verify_acceptance_inventory(report, cases, profile_filter, locales):
    expected = Counter(board['id'] for key, boards in cases.items()
                       if not profile_filter or profile_name(key) in profile_filter
                       for board in boards)
    actual = Counter(board['id'] for entry in report for board in entry['boards'])
    if actual != expected:
        raise RuntimeError(f'acceptance inventory mismatch: missing {expected - actual}, extra {actual - expected}')
    expected_fallbacks = {b['id'] for boards in cases.values() for b in boards
                          if b['id'] in expected and b.get('input_fallback')}
    if {entry['runtime_fallback'] for entry in report if entry['runtime_fallback']} != expected_fallbacks:
        raise RuntimeError('acceptance inventory is missing required input fallback cases')
    for entry in report:
        if set(entry['localized_scenes']) != set(locales):
            raise RuntimeError(f'acceptance locale coverage is incomplete: {entry["profile"]}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'build/ui-preview')
    parser.add_argument('--locale', action='append', choices=LANGUAGES)
    parser.add_argument('--theme', choices=('light', 'dark', 'mono'), default='light',
                        help='Light also includes the monochrome profiles; dark and mono filter by panel')
    parser.add_argument('--board', help='Render only this exact board variant.')
    parser.add_argument('--device-fixtures', choices=('normal', 'missing-summary', 'long-text'),
                        help='Include device-only UI states for acceptance testing.')
    parser.add_argument('--profile', action='append', help='Render a named screen profile (default: all).')
    parser.add_argument('--scene', action='append', help='Render a named screen scene (default: all).')
    parser.add_argument('--no-sheets', action='store_true', help='Write individual PNGs without contact sheets.')
    parser.add_argument('--elements', action='store_true', help='Record element bounds and rendered text per frame.')
    parser.add_argument('--text-ink-audit', action='store_true', help='Check text bounds and contrast in each rasterized frame.')
    parser.add_argument('--glyph-audit', action='store_true',
                        help='Check emitted glyphs on full and indexed buffers and fail on rendering defects.')
    parser.add_argument('--acceptance', choices=('normal', 'missing-summary', 'long-text', 'all'),
                        help='Exercise all applicable scenes and validate the production frames and elements.')
    parser.add_argument('--keep-framebuffer-images', action='store_true',
                        help='Save native PNGs alongside acceptance evidence for independent visual comparison.')
    parser.add_argument('--core-update-only', action='store_true',
                        help='Run the production acceptance checks for the Core update scenes.')
    parser.add_argument('--touch-target-audit', action='store_true',
                        help='Check production touch dispatch against each visible target.')
    parser.add_argument('--trace-only', action='store_true', help='Capture text and element traces without saving images.')
    parser.add_argument('--reuse-unchanged-from', type=Path,
                        help='Hard-link images and traces proven unchanged against an earlier capture.')
    parser.add_argument('--jobs', type=int, choices=range(1, 9), default=1,
                        help='Number of display profiles to capture concurrently.')
    parser.add_argument('--navigation', choices=('single-key', 'two-key', 'direction-keys',
                                                 'boot-alias', 'return-key', 'rotary', 'keyboard', 'touch-only'),
                        help='Exercise the physical navigation layout on matching profiles.')
    args = parser.parse_args()
    if args.keep_framebuffer_images and (not args.acceptance or args.trace_only):
        parser.error('--keep-framebuffer-images requires --acceptance without --trace-only')
    if args.core_update_only and not args.acceptance:
        parser.error('--core-update-only requires --acceptance')
    if args.acceptance:
        if args.scene or args.device_fixtures or args.reuse_unchanged_from:
            parser.error('--acceptance requires full scene coverage from a fresh render')
        args.elements = True
        args.glyph_audit = True
        args.trace_only = not args.keep_framebuffer_images
        if args.keep_framebuffer_images:
            args.no_sheets = True
        if args.core_update_only:
            policies = json.loads((ROOT / 'catalog/core-acceptance.json').read_text())['scene_policies']
            focused = ['Core update in progress', *policies['compact_core_update']]
            args.scene = [*policies['compact_core_progress'], *focused,
                          *(f'{scene} focus {index}' for scene in focused for index in (0, 1))]
    if args.text_ink_audit and not args.trace_only:
        parser.error('--text-ink-audit requires --trace-only')
    if args.glyph_audit and not (args.trace_only or args.keep_framebuffer_images):
        parser.error('--glyph-audit requires --trace-only')
    if args.touch_target_audit and not args.trace_only:
        parser.error('--touch-target-audit requires --trace-only')
    output = args.output.resolve()
    reuse = args.reuse_unchanged_from.resolve() if args.reuse_unchanged_from else None
    if reuse is not None and (reuse == output or not reuse.is_dir()):
        parser.error('--reuse-unchanged-from requires a different existing capture directory')
    output.mkdir(parents=True, exist_ok=True)
    cases = profiles()
    if args.board:
        cases = {key: [board for board in boards if board['id'] == args.board]
                 for key, boards in cases.items()}
        cases = {key: boards for key, boards in cases.items() if boards}
        if not cases:
            parser.error(f'unknown board: {args.board}')
    if args.device_fixtures and not args.board:
        parser.error('--device-fixtures requires --board')
    if args.theme == 'dark':
        cases = {key: boards for key, boards in cases.items() if not key[5]}
    elif args.theme == 'mono':
        cases = {key: boards for key, boards in cases.items() if key[5]}
    if args.navigation:
        cases = {key: [board for board in boards if board['input'] == args.navigation]
                 for key, boards in cases.items()}
        cases = {key: boards for key, boards in cases.items() if boards}
    if args.profile and (missing := set(args.profile) - {profile_name(key) for key in cases}):
        parser.error(f'unknown profiles: {sorted(missing)}')
    locales = args.locale or list(LANGUAGES)
    with TemporaryDirectory(prefix='xiaoke-ui-preview-') as temporary:
        scratch = Path(temporary)
        executables = {}
        cjson = scratch / 'cjson.o'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-O1', '-c',
                        'components/cjson/cJSON.c', '-o', str(cjson)], cwd=ROOT, check=True)
        qr = scratch / 'qrcodegen.o'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-O1', '-c',
                        'main/ui/qr/qrcodegen.c', '-o', str(qr)], cwd=ROOT, check=True)
        targets = {(key[-1], native_heading(key), key[3],
                    artwork_enabled(key, board['preview_input']))
                   for key, boards in cases.items() if not args.profile or profile_name(key) in args.profile
                   for board in boards}
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            compiling = []
            for locale in locales:
                i18n = scratch / locale / 'i18n'
                subprocess.run([sys.executable, str(ROOT / 'i18n/scripts/gen_device_i18n.py'),
                                '--locales', str(ROOT / 'i18n/locales'), '--out-dir', str(i18n),
                                '--single-lang', locale], check=True)
                prepared_fonts = set()
                for small_flash, heading_size, round_screen, artwork in sorted(targets):
                    executable = scratch / f'ui-preview-{locale}-{int(small_flash)}-{heading_size}-{int(round_screen)}-{int(artwork)}'
                    font_dir = scratch / locale / f'font-{int(small_flash)}-{heading_size}'
                    if (small_flash, heading_size) not in prepared_fonts:
                        generate(ROOT, locale, font_dir, compact=True, heading_size=heading_size,
                                 solid_body=small_flash)
                        prepared_fonts.add((small_flash, heading_size))
                    defines = [f'-DXIAOKE_UI_DARK={int(args.theme == "dark")}',
                               f'-DXIAOKE_CARD_ARTWORK={int(artwork)}',
                               f'-DXIAOKE_ROUND_LAYOUT={int(round_screen)}',
                               f'-DCONFIG_ESPTOOLPY_FLASHSIZE_4MB={int(small_flash)}',
                               '-DXIAOKE_SINGLE_LANGUAGE=1', '-DI18N_DEFAULT_LANG="' + locale + '"',
                               '-DXIAOKE_LANGUAGE_FONT_SELECTED=1']
                    if args.device_fixtures or args.acceptance:
                        defines.append('-DXIAOKE_PREVIEW_DEVICE_FIXTURES')
                    if args.elements or args.trace_only:
                        defines.append('-DXIAOKE_PREVIEW_ELEMENTS')
                    command = [os.environ.get('CXX', 'c++'), '-std=c++17', '-O1', '-DHOST_TEST', *defines,
                               '-I' + str(i18n), '-I' + str(font_dir),
                               '-Ihost_test/preview_stubs', '-Ihost_test/stubs', '-Imain/boards/common',
                               '-Imain/ui', '-Imain/i18n', '-Imain', '-Imain/app_manager',
                               '-Imain/manifest', '-Imain/network', '-Icomponents/cjson',
                               'host_test/ui_preview.cpp', 'main/ui/manager_ui.cpp',
                               'main/manifest/manifest_parser.cpp',
                               'main/boards/common/base_display.cpp', 'main/boards/common/board.cc',
                               str(i18n / 'i18n_strings.c'), str(cjson), str(qr), '-lz', '-o', str(executable)]
                    compiling.append(pool.submit(subprocess.run, command, cwd=ROOT, check=True))
                    executables[locale, small_flash, heading_size, round_screen, artwork] = executable
            for task in compiling:
                task.result()
        scenes = subprocess.check_output([str(next(iter(executables.values()))), '--list-scenes'],
                                         text=True).splitlines()
        if len(scenes) != len(set(scenes)):
            raise RuntimeError('duplicate scene name in host preview')
        fixtures = ('normal', 'missing-summary', 'long-text') if args.acceptance == 'all' else (args.acceptance,)
        output_root = output
        passed = True
        for fixture in fixtures:
            output = output_root / fixture if len(fixtures) > 1 else output_root
            with ThreadPoolExecutor(max_workers=args.jobs) as pool:
                pending = []
                for key, boards in sorted(cases.items()):
                    name = profile_name(key)
                    if args.profile and name not in args.profile:
                        continue
                    groups = {}
                    for board in boards:
                        inputs = (board['input'], tuple(sorted(board['preview_input'].items())))
                        if fixture or args.device_fixtures or board["network"] in ("ml307", "rndis"):
                            inputs = (inputs[0], (*inputs[1], ('XIAOKE_PREVIEW_NETWORK', board['network'])))
                        groups.setdefault(inputs, []).append(board)
                    for index, ((inputs, environment), variants) in enumerate(sorted(groups.items())):
                        profile = name if len(groups) == 1 else f'{name}-{inputs}-{index + 1}'
                        fixture_env = dict(environment)
                        if args.device_fixtures:
                            fixture_env['XIAOKE_PREVIEW_DEVICE_CASE'] = args.device_fixtures
                        if fixture:
                            fixture_env['XIAOKE_PREVIEW_DEVICE_CASE'] = fixture
                            fixture_env['XIAOKE_PREVIEW_FRAMES'] = '1'
                        if args.text_ink_audit:
                            fixture_env['XIAOKE_PREVIEW_TEXT_INK'] = '1'
                        if args.glyph_audit:
                            fixture_env['XIAOKE_PREVIEW_GLYPHS'] = '1'
                        if args.touch_target_audit:
                            fixture_env['XIAOKE_PREVIEW_TOUCH_TARGETS'] = '1'
                        pending.append(pool.submit(capture_profile, executables, scratch / profile, output, key,
                                                   profile, variants, locales, args.scene, not args.no_sheets,
                                                   args.elements or args.trace_only, fixture_env,
                                                   reuse=reuse, trace_only=args.trace_only))
                        for board in variants:
                            fallback_board = board['id']
                            fallback_env = dict(fixture_env)
                            if board.get('input_fallback') == 'single-key':
                                fallback_key = key
                                fallback_env['XIAOKE_PREVIEW_NAVIGATION'] = 'Click: next; double-click: open'
                            elif board.get('input_fallback') == 'no-pointer':
                                fallback_key = (*key[:2], False, *key[3:])
                            else:
                                continue
                            fallback = f'{name}-{fallback_board}-fallback'
                            if board.get('input_fallback') == 'single-key':
                                fallback = f'{name}-{fallback_board}-single-key'
                            pending.append(pool.submit(capture_profile, executables, scratch / fallback,
                                                       output, fallback_key, fallback, [], locales, args.scene,
                                                       not args.no_sheets, args.elements or args.trace_only,
                                                       fallback_env, fallback_board, reuse=reuse, trace_only=args.trace_only))
                report = [entry for task in pending if (entry := task.result())]
            if not report:
                parser.error('none of the requested displays supports these scenes')
            if fixture:
                verify_acceptance_inventory(report, cases, args.profile, locales)
            (output / 'boards.json').write_text(json.dumps({
                'scope': 'Production ManagerUI and framebuffer with simulated data and input capabilities',
                'theme': args.theme,
                'fixture': fixture,
                'scenes': args.scene or scenes,
                'profiles': report, 'board_count': sum(len(row['boards']) for row in report),
                'resolution_count': len({row['profile'].split('-')[0] for row in report}),
            }, ensure_ascii=False, indent=2) + '\n')
            if fixture:
                passed = ui_frame_acceptance.verify(output, report, ROOT, fixture,
                                                    core_update_only=args.core_update_only) and passed
            if args.glyph_audit:
                passed = verify_glyph_audit(output, report) and passed
            if args.touch_target_audit:
                passed = verify_touch_targets(output, report) and passed
    if not passed:
        sys.exit(1)


if __name__ == '__main__':
    main()
