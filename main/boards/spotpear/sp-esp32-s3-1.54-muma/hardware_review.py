"""Audit the hardware evidence for this adapter."""
import re

from verify_upstream_board_hardware import CPP_COMMENT, DEFINE


def compare_spotpear_touch(checks, touch, upstream, sources, core):
    pin = 'TP_PIN_NUM_TP_INT'
    probe = [path for path, payload in upstream if re.search(
        rf'gpio_set_direction\(\s*{pin},\s*GPIO_MODE_INPUT\s*\)\s*;\s*'
        rf'int\s+(\w+)\s*=\s*gpio_get_level\(\s*{pin}\s*\)\s*;\s*'
        r'if\s*\(\s*\1\s*==\s*1\s*\)\s*\{\s*InitializeCodecI2c_Touch\(\);\s*'
        r'InitializeCst816DTouchPad\(\);', CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace')))]
    codes = [DEFINE.sub('', CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace')))
             for payload in sources]
    core = CPP_COMMENT.sub('', core)
    config = re.search(r'constexpr\s+gpio_num_t\s+kTouchPresence\s*=\s*GPIO_NUM_(\d+)\s*;', core)
    core_probe = re.search(r'gpio_set_direction\(kTouchPresence,\s*GPIO_MODE_INPUT\)\s*==\s*ESP_OK\s*&&\s*'
                           r'gpio_get_level\(kTouchPresence\)\s*==\s*1\)\s*'
                           r'TouchSpiBoard::InitializeInputs\(\);', core)
    for check in checks:
        if check['field'] == 'touch.interrupt' and probe and check['symbols'] == [pin]:
            if check['core'] == -1 and config and core_probe and (
                    check['upstream_candidates'] == [int(config[1])] and touch.get('presence_gpio') == int(config[1])):
                check.update(status='runtime-match', upstream_role='touch_presence', runtime_sources=probe)
        if check['field'] == 'touch.reset' and check['core'] == -1 and check['symbols'] == ['TP_PIN_NUM_TP_RST']:
            if not any(re.search(r'\bTP_PIN_NUM_TP_RST\b', code) for code in codes):
                check.update(status='unused-gpio-option', upstream_role='unreferenced_touch_reset')


def review_touch(checks, evidence):
    compare_spotpear_touch(checks, evidence.touch, evidence.board_code, evidence.upstream_files, evidence.core_source)
