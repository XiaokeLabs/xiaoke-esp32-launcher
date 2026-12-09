"""Audit the hardware evidence for this adapter."""
from verify_upstream_board_hardware import verified_vendor_file


ESP_HI_BOARD_MANAGER = {'commit': '1d1550d6f70cf97d9c7817b6bfd5994bf2ef9f0d',
 'source': 'https://github.com/espressif/esp-board-manager/tree/1d1550d6f70cf97d9c7817b6bfd5994bf2ef9f0d/esp_friends_boards/esp_hi',
 'files': ({'file': 'espressif-esp-hi-board-devices.yaml',
            'sha256': 'd63c79256cad8584aa974b04b353e9bc1487e6d961d945f27590f1549efc35f5'},
           {'file': 'espressif-esp-hi-board-peripherals.yaml',
            'sha256': '269723d03bb6f547c377d035ddbf343533046601184767601f632d3c24045c7e'},
           {'file': 'espressif-esp-hi-setup-device.c',
            'sha256': 'c77a89b0359a12013c2a039bcecbc62e9cb773abc354fa1a2cf5966a3b7ad312'})}


def attach_esp_hi_backlight(checks, folder):
    if not all(verified_vendor_file(folder, record) for record in ESP_HI_BOARD_MANAGER['files']):
        return
    identity = {'panel.width': 160, 'panel.height': 80, 'panel.dc': 10, 'panel.mosi': 4, 'panel.sclk': 5}
    matches = {check['field']: check['core'] for check in checks if check['status'] in ('equal', 'runtime-match')}
    if any(matches.get(field) != value for field, value in identity.items()):
        return
    for check in checks:
        if check['field'] == 'panel.backlight' and check['status'] == 'unresolved':
            check.update(status='runtime-match' if check['core'] == -1 else 'runtime-different',
                         upstream_role='vendor-display-profile-no-dedicated-mcu-pwm',
                         runtime_candidates=[-1], vendor_evidence=ESP_HI_BOARD_MANAGER)


def review_vendor(checks, folder):
    attach_esp_hi_backlight(checks, folder)
