"""Audit the hardware evidence for this adapter."""
from verify_upstream_board_hardware import verified_vendor_file


SENSAIR_SCHEMATIC = {'file': 'espressif-esp-sensairshuttle-schematic.pdf',
 'sha256': 'c47bb9a4838cf43e7f97041b078a74d2287382d0d50579c8f48531f35eab8edd',
 'source': 'https://dl.espressif.com/AE/esp-dev-kits/SCH_SCH-ESP-SensairShuttle-MainBoard-V1_0_2025-12-16.pdf',
 'drawing_sections': ['X1 LCD interface and R30 LEDK', 'Q2 LCD_3V3 power gate']}


def review_vendor(checks, folder):
    if verified_vendor_file(folder, SENSAIR_SCHEMATIC):
        for check in checks:
            if check['field'] == 'panel.backlight' and check['status'] == 'unresolved':
                check.update(status='documented-wiring-match' if check['core'] == -1 else 'runtime-different',
                             documented_gpio=-1, upstream_role='ledk-grounded-through-r30',
                             vendor_evidence=SENSAIR_SCHEMATIC)
