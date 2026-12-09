"""Audit the hardware evidence for this adapter."""
from collections import defaultdict
import re

from verify_upstream_board_hardware import CPP_COMMENT, config_branches, config_value


def compare_magiclick_display(checks, upstream, core):
    # The adapter port describes the default ST7735. Compare both branches
    # using the values passed to the display by each project's factory.
    fields = {'offset_x': 'offset_x', 'offset_y': 'offset_y', 'mirror_x': 'mirror_x',
              'mirror_y': 'mirror_y', 'swap_xy': 'swap_xy', 'invert': 'invert_color', 'spi_mode': 'spi_mode'}
    profiles = defaultdict(lambda: defaultdict(set))
    files = defaultdict(set)
    for path, payload in upstream:
        code = CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace'))
        used = set()
        if re.search(r'new\s+SpiLcdDisplay\([^;]+config\.offset_x,\s*config\.offset_y,', code):
            used.update(('offset_x', 'offset_y'))
        if re.search(r'\besp_lcd_panel_mirror\(\s*\w+,\s*config\.mirror_x,\s*config\.mirror_y\)', code):
            used.update(('mirror_x', 'mirror_y'))
        for field, fn in (('invert', 'invert_color'), ('swap_xy', 'swap_xy')):
            if re.search(rf'\besp_lcd_panel_{fn}\(\s*\w+,\s*config\.{fn}\)', code):
                used.add(field)
        if re.search(r'\bio_config\.spi_mode\s*=\s*config\.spi_mode\s*;', code):
            used.add('spi_mode')
        for body in re.findall(r'\breturn\s+DisplayConfig\s*\{([^}]+)\}', code):
            profile = re.search(r'\.use_gc9107\s*=\s*(true|false)\s*,', body)
            if not profile:
                return
            for field in used:
                value = re.search(rf'\.{fields[field]}\s*=\s*(-?\d+|true|false)\s*,', body)
                profiles[field][profile[1]].add(config_value(value[1]) if value else None)
                files[field].add(path)
    code = CPP_COMMENT.sub('', core)
    if not re.search(r'gc9107\s*\?\s*esp_lcd_new_panel_gc9a01\s*:\s*esp_lcd_new_panel_st7789', code):
        return
    for check in checks:
        field = check['field'].removeprefix('panel.')
        variants = profiles.get(field)
        if not variants or set(variants) != {'true', 'false'} or any(None in values for values in variants.values()):
            continue
        options = re.findall(rf'\.{field}\s*=\s*([^,]+)\s*,', code)
        if len(options) != 1 or (actual := config_branches(options[0], 'gc9107')) is None:
            continue
        by_panel = {'gc9107': sorted(variants['true']), 'st7735': sorted(variants['false'])}
        match = by_panel == {'gc9107': [actual[0]], 'st7735': [actual[1]]} and check['core'] == actual[1]
        check.update(status='runtime-match' if match else 'runtime-different', runtime_candidates=by_panel,
                     core_runtime_values=dict(zip(by_panel, actual)), runtime_sources=sorted(files[field]))


def review_panel(checks, evidence):
    compare_magiclick_display(checks, evidence.board_code, evidence.core_source)
