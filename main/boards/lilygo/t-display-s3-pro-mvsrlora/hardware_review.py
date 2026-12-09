"""Audit the hardware evidence for this adapter."""
import re

from verify_upstream_board_hardware import CPP_COMMENT


def compare_lilygo_shared_touch_irq(checks, power, macros, upstream, core):
    gpio = power.get('touch_shared_interrupt_gpio')
    if (type(gpio) is not int or gpio < 0 or
            power.get('touch_interrupt_policy') != 'poll; do not reconfigure shared IRQ'):
        return
    shared = ('TOUCH_INT', 'SY6970_INT', 'PCF85063_INT', 'ICM20948_INT')
    if any(macros.get(name) != {gpio} for name in shared):
        return
    sources = [(path, CPP_COMMENT.sub('', data.decode('utf-8', errors='replace'))) for path, data in upstream]
    if any(re.search(r'\bTOUCH_INT\b', code) for _, code in sources):
        return
    polling = [path for path, code in sources if re.search(r'\bnew\s+Cst2xxse\s*\(\s*i2c_bus_\s*,\s*0x5[Aa]\s*\)', code)]
    core = CPP_COMMENT.sub('', core)
    if (not polling or not re.search(r'\bTouchConfig\s+kTouch\s*\{[^;]*\.interrupt\s*=\s*-1\s*,', core) or
            not re.search(r'\bTouchSpiBoard\s*\([^;]*\bkTouch\s*,\s*esp_lcd_touch_new_i2c_cst226se\s*\)', core)):
        return
    for check in checks:
        if (check['field'] == 'touch.interrupt' and check['status'] == 'different' and check['core'] == -1 and
                check['upstream_candidates'] == [gpio]):
            check.update(status='runtime-match', upstream_role='shared_irq_polled', shared_gpio=gpio,
                         shared_signals=list(shared), runtime_sources=polling)


def review_touch(checks, evidence):
    compare_lilygo_shared_touch_irq(checks, evidence.power, evidence.macros, evidence.board_code, evidence.core_source)
