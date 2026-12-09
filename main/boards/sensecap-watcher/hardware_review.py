"""Audit the hardware evidence for this adapter."""
from verify_upstream_board_hardware import attach_panel_initializers, panel_initializer_values, verified_vendor_file


WATCHER_BSP = {'file': 'seeed-sensecap-watcher-bsp.c',
 'sha256': '863ddc65720174d08090d2fd93ffab6f9b830e1281cf908c01862f3335f3e0fe',
 'source': 'https://raw.githubusercontent.com/Seeed-Studio/SenseCAP-Watcher-Firmware/main/components/sensecap-watcher/sensecap-watcher.c'}


def review_vendor(checks, folder):
    if path := verified_vendor_file(folder, WATCHER_BSP):
        initializers = panel_initializer_values([(path.name, path.read_bytes())], {})
        pending = [check for check in checks if check['field'] in ('touch.interrupt', 'touch.reset') and
                   check['status'] == 'unresolved']
        attach_panel_initializers(pending, initializers)
        for check in pending:
            if check['status'] != 'unresolved':
                check['vendor_evidence'] = WATCHER_BSP
