#!/usr/bin/env python3
"""Compare production preview elements with the Apple-style reference manifests."""
import argparse
import csv
import json
import re
from collections import Counter
from functools import lru_cache
from pathlib import Path
from PIL import Image

from device_style import style_contract
from render_ui_preview import LANGUAGES, profile_name, profiles
from ui_frame_acceptance import check_list_counter
from ui_screen_class import screen_class

MULTI_PAGE_SCENES = {
    '14-mine', '15-latest', '16-curated', '17-downloads', '22-loading', '23-empty-results', '24-list-failed', '52-service-unavailable',
    '25-detail-installed', '26-detail-new', '27-detail-update', '28-full-description',
    '29-favorite-success', '30-favorite-failed', '44-voice-results', '48-search-results',
    '50-system', '58-detail-overview',
}

SCENES = {
    '01-startup': 'Startup apps', '02-empty-installed': 'My apps empty',
    '03-offline-local': 'My apps offline', '05-wifi-setup': 'WIFI SETUP', '06-connecting': 'CONNECTING',
    '07-network-failed': 'Network recovery', '08-cellular': 'Mobile network',
    '09-registration-check': 'Registration checking', '10-registration': 'Register device',
    '13-installed': 'XIAOKE',
    '14-mine': 'Mine', '15-latest': 'Latest', '16-curated': 'Community picks', '17-downloads': 'Downloads',
    '22-loading': 'Market loading', '23-empty-results': 'Voice search empty', '24-list-failed': 'Market unavailable',
    '25-detail-installed': 'App installed offline', '26-detail-new': 'App available to install',
    '27-detail-update': 'App', '28-full-description': 'FULL SUMMARY', '29-favorite-success': 'App saved',
    '30-favorite-failed': 'Save failed', '31-download': 'Download', '32-verify': 'Verify package',
    '33-installing': 'Install app', '34-installed-success': 'Installed', '35-cancel-pending': 'Cancelling installation',
    '36-cancelled': 'Installation cancelled', '37-install-failed': 'Installation paused',
    '38-verify-failed': 'Package verification failed', '39-no-space': 'Installation needs space',
    '40-clean-up': 'Choose apps to remove', '41-remove-confirm': 'Remove', '42-removed': 'Application removed',
    '43-current-job': 'Current installation entry', '44-voice-results': 'VOICE SEARCH', '45-voice-listening': 'Voice listening',
    '46-voice-thinking': 'Voice thinking', '47-voice-speaking': 'Voice speaking',
    '48-search-results': 'VOICE SEARCH', '49-voice-unavailable': 'Voice unavailable',
    '50-system': 'System information', '51-unregistered': 'Registration unavailable',
    '52-service-unavailable': 'Market unavailable', '53-core-update': 'Core update in progress',
    '55-return-from-app': 'Return from app', '58-detail-overview': 'App overview',
}

# Auth success clears the pairing code and resumes the existing route.
# The design's standalone "registered" list has no device state of its own.
REFERENCE_ONLY = {'11-registered': '登记成功后恢复原业务页面，固件无独立的「已登记」固件列表。'}

ACTION_NAMES = {
    'BOOT': {'确认'}, '上项': {'上一项'}, '下项': {'下一项'},
    '话筒': {'按住说话'}, '退出配网': {'返回'},
    '重新获取': {'获取登记码'}, '更换网络': {'更换Wi-Fi'},
    '打开固件': {'打开'}, '安装固件': {'安装'}, '重试下载': {'重试'},
}
LIST_CAPTURES = {
    'Startup apps', 'My apps offline', 'XIAOKE',
    'Mine', 'Latest', 'Community picks', 'Downloads', 'Installation cancelled', 'Choose apps to remove', 'Application removed',
    'Columns with installation', 'Voice listening', 'Voice thinking', 'Voice speaking',
    'VOICE SEARCH', 'Voice unavailable', 'Return from app',
}

REPLACED_SCENES = {
    '05-wifi-setup': ('WIFI SETUP', '显示小智原版热点名称和浏览器地址，设备返回只收起提示。'),
    '06-connecting': ('CONNECTING', '手机提交后显示正在连接，失败或成功都由手机流程继续。'),
    '07-network-failed': ('Network recovery', '小壳保留离线固件，Wi-Fi 的失败重试留在手机配网页。'),
    '09-registration-check': ('Registration checking', '设备自动检查登记，等待中可以返回。'),
    '10-registration': ('Register device', '设备自动获取和核验登记码，手机输入，设备仅保留返回。'),
    '50-system': ('System information', '系统信息显示只读网络和登记值。常驻页之间直接切换。'),
    '35-cancel-pending': ('Cancelling installation', '取消请求已受理，取消中的画面保留返回入口。'),
    '43-current-job': ('Current installation entry', '查看安装任务位于小壳的系统区或系统信息，入口与安装状态分开显示。'),
    '51-unregistered': ('Registration unavailable', '联网、未登记和取码失败分别通过登记流程处理。'),
}

READING_SCENES = {
    '05-wifi-setup', '06-connecting', '08-cellular', '10-registration', '28-full-description',
    '34-installed-success', '35-cancel-pending', '37-install-failed',
    '38-verify-failed', '39-no-space', '41-remove-confirm',
    '50-system',
}

INSTALL_PROGRESS_SCENES = {'31-download', '32-verify', '33-installing', '35-cancel-pending'}
PROGRESS_STAGE_COPY = {'06-connecting': 'Connecting...', '08-cellular': 'Connecting...',
                       '22-loading': 'Loading apps', '31-download': 'Download',
                       '32-verify': 'Verify package', '33-installing': 'Installing',
                       '53-core-update': 'Downloading / verifying'}
WIFI_SCENES = {'05-wifi-setup', '06-connecting'}
TOUCH_LIST_SCENES = {
    code for code, capture in SCENES.items() if capture in LIST_CAPTURES
} | {'02-empty-installed', '13-installed', '22-loading', '23-empty-results', '24-list-failed',
     '52-service-unavailable'}
OLD_TOUCH_NAVIGATION = {'返回', '上项', '上一项', '下项', '下一项', 'BOOT', '确认', '话筒', '按住说话'}
TOUCH_LIST_VOICE = ('Voice apps', 'End voice')
TOUCH_HEADER_RETURN_SCENES = {
    '26-detail-new', '27-detail-update', '28-full-description', '29-favorite-success',
    '30-favorite-failed', '34-installed-success', '37-install-failed', '38-verify-failed',
    '39-no-space', '23-empty-results', '25-detail-installed',
    '58-detail-overview',
}
TOUCH_FOOTER_VOICE_SCENES = INSTALL_PROGRESS_SCENES | TOUCH_HEADER_RETURN_SCENES | {'41-remove-confirm'}
ROOT_MARKET_PLACEHOLDERS = {'22-loading', '24-list-failed', '52-service-unavailable'}
APP_DETAIL_SCENES = {'25-detail-installed', '26-detail-new', '27-detail-update',
                     '29-favorite-success', '30-favorite-failed', '58-detail-overview'}
RELEASE_VERSION = re.compile(r'v?\d+\.\d+(?:\.\d+)?(?:[-+][A-Za-z0-9.+-]+)?')

INVENTORY_COUNTER_SCENES = {
    '13-installed', '14-mine', '15-latest', '16-curated', '17-downloads', '48-search-results',
}
LOCAL_INVENTORY_SCENES = {
    '01-startup', '02-empty-installed', '03-offline-local', '13-installed',
    '36-cancelled', '42-removed', '45-voice-listening', '46-voice-thinking',
    '47-voice-speaking', '49-voice-unavailable', '55-return-from-app',
}


@lru_cache(maxsize=len(LANGUAGES))
def ui_translation(locale):
    root = Path(__file__).resolve().parents[1]
    return json.loads((root / 'i18n/locales' / f'{locale}.json').read_text())


def ui_strings(locale):
    return ui_translation(locale)['ui']


@lru_cache(maxsize=2)
def reference_palette(theme):
    return style_contract(theme)[0]


@lru_cache(maxsize=4096)
def trace(path):
    elements = []
    for line in path.read_text().splitlines():
        kind, x1, y1, x2, y2, size, color, focus, text = line.split('\t', 8)
        elements.append((kind, [int(x1), int(y1), int(x2), int(y2)], int(size), int(color), int(focus), text))
    return elements


def reference_inapplicability(code, page_mode, entry):
    if code == '12-navigation':
        return '常驻页通过按键或横滑直接切换。此参考稿画面已退役。'
    network = entry.get('acceptance_network')
    if not network:
        transports = {board.get('network') for board in entry['boards']}
        network = next(iter(transports)) if len(transports) == 1 else None
    if network:
        mobile = network in {'ml307', 'rndis'}
        if mobile and code in WIFI_SCENES:
            return '此联网方式使用专属连接流程，不进入 Wi-Fi 配网。'
        if not mobile and code == '08-cellular':
            return '此联网方式不适用蜂窝或 USB 专属连接画面。'
    if page_mode == 'one' and code in MULTI_PAGE_SCENES:
        return '第 1 节规定一页模式无此设备页面。'
    return None


def returned_root_reference(frame, references, elements, startup, locale):
    """Compare a confirmed return to the ordinary root, using its existing reference."""
    if (frame['scene'] != '55-return-from-app' or frame['label'] != '已返回小壳' or
            not elements or elements != startup or
            [e[5] for e in elements if e[0] == 'title'] != [ui_strings(locale)['XIAOKE']]):
        return None
    identity = ('content_part', 'content_parts', 'position', 'items_count', 'focus_index', 'mode')
    return next((candidate for candidate in references if candidate['scene'] == '01-startup' and
                 all(candidate[key] == frame[key] for key in identity)), None)


def capture_name(frame, implemented, touch):
    name = SCENES.get(frame['scene'])
    if not name:
        return None, '缺少对应状态'
    page, focus = frame['content_part'], frame['focus_index']
    if frame['scene'] in {'05-wifi-setup', '06-connecting'} and page > 1:
        candidate = f'{name} page {page}'
    elif frame['mode'] == 'list' or name == 'FULL SUMMARY' or name in LIST_CAPTURES:
        candidate = name if page == 1 else f'{name} page {page}'
    elif page > 1:
        return None, '缺少对应内容分页'
    elif not touch and focus >= 0:
        if name == 'Remove' and focus == 1:
            candidate = 'Remove confirm focus'
        elif f'{name} focus {focus}' in implemented:
            candidate = f'{name} focus {focus}'
        elif focus == frame['focus_total'] - 1 and f'{name} focus reader' in implemented:
            candidate = f'{name} focus reader'
        elif focus == 0:
            candidate = name
        else:
            return None, '缺少对应焦点'
    else:
        candidate = name
    if candidate not in implemented:
        return None, '缺少宿主页'
    return candidate, ''


def capture_at_reference_focus(frame, candidate, implemented, path, touch):
    if touch or frame['focus_index'] < 0 or frame['content_part'] != 1 or not candidate:
        return candidate
    if any(item['kind'] == 'description-reader' and item.get('selected')
           for item in frame['content_regions']):
        role, labels = 'description-reader', None
    else:
        active = next((a for a in frame['action_labels'] if a['selected']), None)
        if not active:
            return candidate
        role = 'control'
        labels = {active['action'], active['label']} | ACTION_NAMES.get(active['action'], set())
    base = SCENES[frame['scene']]
    variants = [candidate, base, *sorted(n for n in implemented if n.startswith(base + ' focus '))]
    for name in dict.fromkeys(variants):
        if name in implemented and any(kind == role and focused == 1 and (labels is None or text in labels)
                                       for kind, _, _, _, focused, text in trace(path / f'{name}.tsv')):
            return name
    return candidate


def revised_capture(frame, implemented, touch):
    """Use an actual device state when the approved requirements changed its route."""
    code = frame['scene']
    if code in REPLACED_SCENES:
        name, reason = REPLACED_SCENES[code]
        if name in implemented:
            focus = f'{name} focus {frame["focus_index"]}'
            candidate = focus if focus in implemented and not touch else name
            return candidate, reason
    if code in READING_SCENES and frame['content_part'] > 1:
        name = SCENES[code]
        focus = f'{name} focus {frame["focus_index"]}'
        candidate = focus if focus in implemented and not touch else name
        if candidate in implemented:
            return candidate, '固件按实际文案和可读区域分屏。右侧是同状态的实际画面，全部正式渲染帧可查看其余分屏。'
    return None, None


def adjusted_scene_findings(code, elements, viewports, page_mode, *, touch=False, locale='zh-CN'):
    """Check current-spec content and action rules when the older design used another state."""
    translations = ui_translation(locale)
    strings, compact = translations['ui'], translations.get('ui_compact', {})
    labels = {text for kind, _, _, _, _, text in elements if kind in {'control', 'header-back'}}
    rows = {text for kind, _, _, _, _, text in elements if kind in {'card', 'row'}}
    title = ' '.join(text for kind, _, _, _, _, text in elements if kind == 'title')
    errors = []

    def copy_text(viewport, kinds):
        return ''.join(text for kind, _, _, _, _, text in viewport if kind in kinds)

    def has(key, *, complete=False):
        # Line wrapping and static viewports may divide a word, PIN or IP.
        values = {strings.get(key, key)}
        if key in compact and not complete:
            values.add(compact[key])
        values = {re.sub(r'\s+', '', value) for value in values}
        kinds = {'text'} if complete else {'text', 'clip-text'}
        return any(any(value in re.sub(r'\s+', '', copy_text(viewport, kinds)) for value in values)
                   for viewport in viewports)

    required_actions = {
        '09-registration-check': ('Back',),
        '10-registration': ('Back',),
        '34-installed-success': ('Open', 'Back'),
        '35-cancel-pending': ('Back',),
        '37-install-failed': ('Retry download', 'Cancel installation', 'Back'),
        '38-verify-failed': ('Retry download', 'Cancel installation', 'Back'),
        '39-no-space': ('Cancel installation', 'Free up space', 'Back'),
        '41-remove-confirm': ('Keep app', 'Confirm remove'),
        '51-unregistered': ('Back',),
    }
    for key in required_actions.get(code, ()):
        accepted = {strings.get(key, key)}
        if key == 'Back':
            accepted.add(strings.get('BACK', 'BACK'))
        if labels.isdisjoint(accepted):
            errors.append(f'缺少动作 {key}')
    required_copy = {
        '05-wifi-setup': ('WIFI SETUP', 'Xiaoke-1234', '192.168.4.1'),
        '06-connecting': ('Connecting...',),
        '08-cellular': ('Mobile network', 'Connecting...'),
        '09-registration-check': ('Checking registration',),
        '10-registration': ('123456',),
        '35-cancel-pending': ('Cancelling installation',),
        '51-unregistered': ('Market unavailable',),
    }
    for key in required_copy.get(code, ()):
        if not has(key, complete=key in {'Xiaoke-1234', '192.168.4.1', '123456'}):
            errors.append(f'缺少可读内容 {key}')
    if code == '07-network-failed':
        if not rows or not (strings['Available offline'] in title or has('Offline: installed apps')):
            errors.append('离线本机列表或状态缺失')
    if code in {'07-network-failed', '09-registration-check', '10-registration', '50-system', '51-unregistered'}:
        retired = {'Check registration', 'Get registration code', 'Change Wi-Fi', 'WIFI SETUP',
                   'Insert SIM / check mobile signal', 'Connect USB RNDIS adapter / DHCP'}
        if code in {'50-system', '51-unregistered'}:
            retired.remove('Change Wi-Fi')
        if any(strings.get(key, key) in labels for key in retired):
            errors.append('出现已移除的联网或登记按钮')
    if code in {'50-system', '43-current-job'} and (
            strings['Back'] in labels or strings['Back'] in rows or
            any(e[0] == 'header-back' for e in elements)):
        errors.append('常驻页存在返回入口')
    if code == '50-system':
        for key in ('Base version', 'Network', 'Available space', 'Registration'):
            if strings.get(key, key) not in rows and not has(key):
                errors.append(f'缺少系统状态 {key}')
    if code == '35-cancel-pending' and any(strings[key] in labels for key in
                                           ('Cancel installation', 'Retry download', 'Open')):
        errors.append('正在取消时出现冲突动作')
    if code == '41-remove-confirm':
        focused = [text for kind, _, _, _, focus, text in elements if kind == 'control' and focus == 1]
        if focused != [strings['Keep app']]:
            errors.append('移除确认的初始焦点没有保护固件')
    if code == '43-current-job':
        entry = strings['View installation']
        if (page_mode == 'one' and (entry not in rows or entry in labels) or
                page_mode != 'one' and (entry not in labels or entry in rows)):
            errors.append('当前安装入口未按页面模式呈现')
    if code == '28-full-description' and not (title and any(
            len(copy_text(viewport, {'text', 'clip-text'})) > len(title) for viewport in viewports)):
        errors.append('完整简介正文缺失')
    return errors


def adjusted_state_checks(code, path, name, available, page_mode, touch, locale='zh-CN'):
    if name not in available or not (path / f'{name}.tsv').is_file():
        return None
    elements = trace(path / f'{name}.tsv')
    viewports = [elements]
    if code in WIFI_SCENES:
        viewports.extend(trace(path / f'{part}.tsv') for part in sorted(available)
                         if part.startswith(f'{name} page '))
    return adjusted_scene_findings(code, elements, viewports, page_mode, touch=touch, locale=locale)


def spec_adjustments(frame, elements, touch, mode, locale='zh-CN', network=None):
    controls = [e for e in elements if e[0] == 'control']
    labels = [e[5] for e in controls]
    strings = ui_strings(locale)
    wifi_back = (controls[0][1] if frame['scene'] in WIFI_SCENES and (touch or mode == 'single-key')
                 and not frame['action_labels'] and labels == [strings['Back']] else None)
    notes = []
    allowed_actions = {}
    if reference_item_counter(frame, elements):
        notes.append('第 1 节允许按屏幕显示实际固件位置和总数。当前计数与同一输入的参考库存一致。')
    direct_touch = (touch and frame['scene'] in TOUCH_LIST_SCENES and
                    len(labels) <= 1 and
                    set(labels) <= {strings[key] for key in TOUCH_LIST_VOICE}
                    and all(ref['action'] in OLD_TOUCH_NAVIGATION for ref in frame['action_labels']))
    if direct_touch and (labels or frame['action_labels']):
        notes.append('第 2 节规定触控列表直接点选与滑动。虚拟方向键和确认键省去，语音使用独立入口。')
    if wifi_back:
        if touch and mode == 'single-key':
            action = '触控点按或双击主键执行屏上的「返回」'
        elif touch:
            action = '触控可点按「返回」'
        else:
            action = '单 BOOT 双击执行屏上的「返回」'
        notes.append(f'配网规格要求{action}，参考帧未画出该控件。')
    if (frame['scene'] in INSTALL_PROGRESS_SCENES and '返回' in labels
            and any(ref['action'] == '返回小壳' for ref in frame['action_labels'])):
        notes.append('第 2、3 节要求返回安装来源页，并保留当前安装任务。')
        allowed_actions['返回小壳'] = '返回'
    if (frame['scene'] == '39-no-space' and '选择清理固件' in labels
            and not any('清理' in ref['action'] for ref in frame['action_labels'])):
        notes.append('第 3 节要求空间不足时提供本机固件清理，清理结束后回到同一安装任务。')
        # The reference has two return actions. The cleanup action can take
        # the redundant one's slot only when cancel and return are both kept.
        if ('取消安装' in labels and ('返回' in labels or touch_header_return(frame, elements, touch, locale))
                and {ref['action'] for ref in frame['action_labels']} >= {'返回小壳', '返回'}):
            allowed_actions['返回小壳'] = '选择清理固件'
    return notes, wifi_back, allowed_actions, direct_touch


def reference_item_counter(frame, elements):
    if (frame['scene'] not in INVENTORY_COUNTER_SCENES or frame['content_parts'] != 1 or
            frame['content_part'] != 1 or frame.get('position') != 0 or not frame.get('items_count')):
        return False
    counters = [item for item in elements if item[0] == 'page']
    if len(counters) != 1 or counters[0][5] != f'1/{frame["items_count"]}':
        return False
    return not check_list_counter([(kind, *bounds, size, color, focus, text)
                                   for kind, bounds, size, color, focus, text in elements])


def touch_header_return(frame, elements, touch, locale):
    if not touch or frame['scene'] not in TOUCH_HEADER_RETURN_SCENES:
        return None
    strings = ui_strings(locale)
    labels = frame['action_labels']
    indices = [i for i, ref in enumerate(labels) if ref['action'] in {'返回', '返回详情'}]
    back = [e for e in elements if e[0] == 'header-back']
    titles = [e for e in elements if e[0] == 'title']
    controls = [e for e in elements if e[0] == 'control']
    if (len(indices) != 1 or len(back) != 1 or len(titles) != 1 or back[0][5] != strings['BACK'] or
            any(e[5] == strings['Back'] for e in controls)):
        return None
    left, top, right, bottom = back[0][1]
    title_left, title_top, _, title_bottom = titles[0][1]
    if not (0 <= left < right <= title_left and 0 <= top < bottom and
            max(top, title_top) < min(bottom, title_bottom)):
        return None
    return indices[0], touch_footer_voice(frame, elements, touch, locale)


def touch_footer_voice(frame, elements, touch, locale):
    if (not touch or frame['scene'] not in TOUCH_FOOTER_VOICE_SCENES or
            any(a['action'] in {'话筒', '按住说话'} for a in frame['action_labels'])):
        return None
    controls = [e for e in elements if e[0] == 'control']
    voice = [e for e in controls if e[5] == ui_strings(locale)['HOLD MIC']]
    if len(voice) != 1 or voice[0][4] != -1:
        return None
    other = [e for e in elements if e[0] == 'title' or (e[0] == 'control' and e != voice[0])]
    if other and voice[0][1][1] >= max(e[1][3] for e in other):
        return voice[0][1]
    return None


def physical_return_reference(frame, elements, touch, mode, locale):
    if touch or mode not in {'two-key', 'direction-keys', 'boot-alias', 'return-key', 'rotary', 'keyboard'}:
        return None
    code = frame['scene']
    actions = [a['action'] for a in frame['action_labels']]
    if actions != (['返回详情'] if code == '28-full-description' else ['返回']):
        return None
    controls = [e for e in elements if e[0] in {'control', 'header-back'}]
    if controls:
        return None
    hint_kind = ('column-key-hint' if code in ROOT_MARKET_PLACEHOLDERS else
                 'back-key-hint' if code in {'23-empty-results', '28-full-description'} else None)
    hints = [e for e in elements if e[0] == hint_kind]
    if len(hints) != 1 or not hints[0][5].strip():
        return None
    hint = hints[0]
    left, top, right, bottom = hint[1]
    if not any(e[0] in {'text', 'clip-text'} and e[5].strip() and
               left <= e[1][0] < e[1][2] <= right and top <= e[1][1] < e[1][3] <= bottom for e in elements):
        return None
    if code == '23-empty-results' and not hint[5].endswith(ui_strings(locale)['Back']):
        return None
    return 0, None


def action_layout_differences(frame, planned, actual, texts, reference_indices=None):
    issues = set()
    for ref, drawn in zip(planned, actual):
        if drawn[2] != ref['font_px']:
            issues.add('控件文字字号')
        left, top, right, bottom = drawn[1]
        lines = [bounds for _, bounds, _, _, _, _ in texts
                 if left <= bounds[0] < bounds[2] <= right and top <= bounds[1] < bounds[3] <= bottom]
        if len(lines) == 1 and ref.get('text_bounds'):
            # The design records ink bounds while the capture records the
            # full line box. Compare vertical centering, which both use.
            # Odd-height boxes may land on either side of a half pixel.
            ref_control, ref_text = ref['control_bounds'], ref['text_bounds']
            wanted = ref_text[1] + ref_text[3] - ref_control[1] - ref_control[3]
            actual_center = lines[0][1] + lines[0][3] - top - bottom
            if abs(actual_center - wanted) > 1:
                issues.add('控件文字当行位置')
    reference = planned if reference_indices is None else frame['action_labels']
    kept = range(len(planned)) if reference_indices is None else reference_indices
    positions = {old: current for current, old in enumerate(kept)}
    for region in frame.get('action_regions', []):
        indices = sorted(region['controls'], key=lambda i: reference[i]['control_bounds'][0])
        for left, right in zip(indices, indices[1:]):
            if left not in positions or right not in positions:
                continue
            a, b = actual[positions[left]][1], actual[positions[right]][1]
            if a[1] != b[1] or b[0] - a[2] != region['gap']:
                issues.add('同排控件间距')
    return sorted(issues)


def checked_static_progress(frame, elements, display, locale):
    """Check text that replaces a reference indicator on a monochrome panel."""
    if not display or not display[0] or len(frame['progress_indicators']) != 1:
        return False
    stage = PROGRESS_STAGE_COPY.get(frame['scene'])
    if not stage or any(item[0] == 'ring' for item in elements):
        return False
    translation = ui_translation(locale)
    labels = {translation['ui'][stage], translation['ui_compact'].get(stage, translation['ui'][stage])}
    controls = [item[1] for item in elements if item[0] == 'control']
    copy = [item[5] for item in elements if item[0] == 'text' and
            not any(l <= item[1][0] < item[1][2] <= r and t <= item[1][1] < item[1][3] <= b
                    for l, t, r, b in controls)]
    percent = frame['progress_percent']
    if percent is None:
        return any(line in labels for line in copy)
    if frame['scene'] == '33-installing' and any(e[0] == 'title' and e[5] in labels for e in elements):
        return f'{percent}%' in copy
    return any(f'{label} {percent}%' in copy for label in labels)


def checked_fitting_progress_ring(frame, elements, display, locale):
    """Validate a ring the old frame omitted before native text was measured."""
    if not display or display[0] or frame['progress_indicators']:
        return False
    stage = PROGRESS_STAGE_COPY.get(frame['scene'])
    expected = frame['progress_percent']
    if not stage or (expected is None and not display[1]):
        return False
    rings = [e for e in elements if e[0] == 'ring']
    titles = [e for e in elements if e[0] == 'title']
    if len(rings) != 1 or len(titles) != 1:
        return False
    left, top, right, bottom = rings[0][1]
    width, height = frame['original_width'], frame['original_height']
    control_top = min([height, *(e[1][1] for e in elements if e[0] == 'control')])
    if (not (0 <= left < right <= width and titles[0][1][3] <= top < bottom <= control_top) or
            right - left != bottom - top or abs(left + right - width) > 1):
        return False
    words = ui_translation(locale)
    labels = {words['ui'][stage], words['ui_compact'].get(stage)}
    copy = [e for e in elements if e[0] == 'text' and bottom <= e[1][1] < e[1][3] <= control_top]
    stage_in_title = frame['scene'] == '33-installing' and titles[0][5] in labels
    if not stage_in_title and not any(e[5] in labels and abs(e[1][0] + e[1][2] - width) <= 1 for e in copy):
        return False
    percentages = [e for e in elements if e[0] in {'text', 'clip-text'} and re.search(r'\d+%', e[5])]
    if expected is None:
        return not percentages
    if len(percentages) != 1 or rings[0][2] != expected or percentages[0][5] != f'{expected}%':
        return False
    inner_left, inner_top, inner_right, inner_bottom = percentages[0][1]
    app = any(e[5] not in labels and e[5].strip() and abs(e[1][0] + e[1][2] - width) <= 1 for e in copy)
    return (app and percentages[0][0] == 'text' and left <= inner_left < inner_right <= right and
            top <= inner_top < inner_bottom <= bottom)


def checked_description_metadata(frame, elements, locale):
    """Compare the link relative to the version, whose text is supplied by Hub."""
    if frame['scene'] not in APP_DETAIL_SCENES or not frame.get('spacing_tokens'):
        return False
    planned = [r for r in frame['content_regions'] if r['kind'] == 'description-reader']
    links = [e for e in elements if e[0] == 'description-reader']
    titles = [e for e in elements if e[0] == 'title']
    if len(planned) != 1 or len(links) != 1 or len(titles) != 1:
        return False
    expected, link, title = planned[0], links[0], titles[0]
    words = ui_translation(locale)
    label = words['ui_compact'].get('About this app', words['ui']['About this app'])
    l, t, r, b = link[1]
    size = expected['bounds'][3] - expected['bounds'][1]
    if (expected.get('action') != 'read-description' or not expected.get('actionable') or
            bool(expected.get('selected')) != (link[4] == 1) or link[2] != size or link[5] != label):
        return False
    ink = [e for e in elements if e[0] == 'text' and e[2] == size and e[5] == label and
           l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= b]
    if len(ink) != 1:
        return False
    gap = frame['spacing_tokens'][0]
    x1, y1, x2, y2 = ink[0][1]
    if x1 - l != 2 or r - x2 != 2 or abs(y1 + y2 - t - b) > 1:
        return False
    versions = [e for e in elements if e[0] == 'text' and e[2] == size and
                e[1][1] == y1 and e[1][3] == y2 and l - e[1][2] == gap and
                RELEASE_VERSION.fullmatch(e[5])]
    if len(versions) != 1:
        return False
    artwork = [e for e in elements if e[0] == 'icon' and e[1][2] < versions[0][1][0]]
    below_header = t == title[1][3] + gap + 1
    by_wide_cover = (len(artwork) == 1 and t == artwork[0][1][1] + title[2] + gap and
                     versions[0][1][0] == artwork[0][1][2] + 2 * gap)
    return below_header or by_wide_cover


def selector_return_row(frame, elements, locale):
    """Identify a selector's sole exit separately from its inventory."""
    if frame['scene'] != '40-clean-up':
        return None
    back = ui_strings(locale)['Back']
    rows = [item for item in elements if item[0] in ('card', 'row')]
    targets = [item[1] for item in elements if item[0] == 'list-back' and item[5] == back]
    exits = [item for item in rows if item[1] in targets and item[5] == back]
    if len(targets) == len(exits) == 1 and exits[0] == rows[-1] and not any(
            item[0] == 'header-back' or (item[0] == 'control' and item[5] == back) for item in elements):
        return exits[0]
    return None


def documented_inventory_actions(frame, elements, locale):
    """Match emitted action roles to their rows before counting inventory."""
    if frame['scene'] == '40-clean-up':
        exit_row = selector_return_row(frame, elements, locale)
        return [exit_row] if exit_row else []
    if frame['scene'] not in LOCAL_INVENTORY_SCENES:
        return []
    markers = [e for e in elements if e[0] in {'list-network', 'list-register', 'list-transfer', 'list-back'}]
    rows = [e for e in elements if e[0] in {'card', 'row'}]
    roles = {marker[0] for marker in markers}
    if (not markers or len(roles) != len(markers) or {'list-network', 'list-register'} <= roles or
            ('list-back' in roles and any(e[0] == 'header-back' or
             (e[0] == 'control' and e[5] == ui_strings(locale)['Back']) for e in elements))):
        return []
    trailing = rows[-len(markers):]
    if (len(trailing) == len(markers) and
            all(row[1] == role[1] and row[5] == role[5] and row[5].strip()
                for row, role in zip(trailing, markers))):
        return trailing
    return []


def checked_local_app_viewports(frame, path, names, round_inset, touch, locale):
    """Use every native viewport when a small round list divides the same fixture."""
    if (round_inset is None or frame['original_width'] not in {160, 240, 360} or
            frame['scene'] not in LOCAL_INVENTORY_SCENES | {'40-clean-up'} or frame['scene'] == '02-empty-installed'):
        return False
    scene = SCENES[frame['scene']]
    viewports = [scene] + sorted((name for name in names if name.startswith(scene + ' page ')),
                                 key=lambda name: int(name.rsplit(' ', 1)[-1]))
    if scene not in names:
        return False
    words = ui_strings(locale)
    fixtures = (['小智 AI', '贪吃蛇', '专注计时'] if locale in {'zh-CN', 'zh-TW'}
                else ['Xiaozhi AI', 'Snake', 'Focus Timer'])
    inventory = []
    w, h = frame['original_width'], frame['original_height']
    radius2 = (min(w, h) - 2 * max(3, round_inset)) ** 2
    for name in viewports:
        elements = trace(path / f'{name}.tsv')
        if not elements or len([e for e in elements if e[0] == 'title']) != 1:
            return False
        actions = documented_inventory_actions(frame, elements, locale)
        cards = [e for e in elements if e[0] in {'card', 'row'} and e not in actions]
        focus = [i for i, e in enumerate(cards) if e[4] == 1]
        if focus != ([0] if cards and not touch else []):
            return False
        reserved = {e[1][1] for e in elements if e[0] == 'control'}
        for card in cards:
            l, t, r, b = card[1]
            if (card[5] not in fixtures or b > min(reserved, default=h) or
                    any((2 * x - w) ** 2 + (2 * y - h) ** 2 > radius2 for x in (l, r - 1) for y in (t, b - 1)) or
                    not any(e[0] in {'text', 'clip-text'} and e[5] == card[5] and
                            l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= b for e in elements)):
                return False
            inventory.append(card[5])
        if not cards and any(e[0] == 'placeholder' and e[5] != words['Back'] for e in elements):
            return False
    return inventory == fixtures


def checked_round_inventory(frame, elements, safe_inset, locale):
    """Verify native circular card geometry against the fixed-square reference."""
    if safe_inset is None or frame['mode'] != 'list':
        return False
    expected = [r for r in frame['content_regions'] if r['kind'] == 'app']
    system = documented_inventory_actions(frame, elements, locale)
    cards = [e for e in elements if e[0] in {'card', 'row'} and e not in system]
    if not expected or len(cards) != len(expected) or [e[4] == 1 for e in cards] != [
            bool(r.get('selected')) for r in expected]:
        return False
    w, h = frame['original_width'], frame['original_height']
    half_side = min(w, h) * 7 / 20
    old = [r['bounds'] for r in expected]
    if any(not (w / 2 - half_side - 1 <= l < r <= w / 2 + half_side + 1 and
                h / 2 - half_side - 1 <= t < b <= h / 2 + half_side + 1) for l, t, r, b in old):
        return False
    radius2 = (min(w, h) - 2 * max(3, safe_inset)) ** 2

    def inside(box):
        l, t, r, b = box
        return all((2 * x - w) ** 2 + (2 * y - h) ** 2 <= radius2
                   for x in (l, r - 1) for y in (t, b - 1))

    bounds = [e[1] for e in cards]
    if not all(inside(box) for box in bounds) or len({(r - l, b - t) for l, t, r, b in bounds}) != 1:
        return False
    if not (max(r - l for l, _, r, _ in bounds) > max(r - l for l, _, r, _ in old) or
            any(not inside(box) for box in old)):
        return False
    header_bottom = max((e[1][3] for e in elements if e[0] in {'title', 'notice'}), default=0)
    footer_top = min((e[1][1] for e in elements if e[0] in {'control', 'column-key-hint'}), default=h)
    rows = {}
    for box in bounds:
        l, t, r, b = box
        if not header_bottom <= t < b <= footer_top:
            return False
        rows.setdefault(t, []).append(box)
        if not any(e[0] in {'text', 'clip-text'} and e[5].strip() and
                   l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= b for e in elements):
            return False
    ordered = [sorted(row) for _, row in sorted(rows.items())]
    first = ordered[0]
    if abs(first[0][0] + first[-1][2] - w) > 2:
        return False
    for row in ordered:
        if [(l, r) for l, _, r, _ in row] != [(l, r) for l, _, r, _ in first[:len(row)]]:
            return False
        if any(a[2] > b[0] for a, b in zip(row, row[1:])):
            return False
    return all(a[0][3] <= b[0][1] for a, b in zip(ordered, ordered[1:]))


def checked_narrow_list_header(frame, elements, locale):
    """Account for the native title line height on narrow portrait panels."""
    if frame['mode'] != 'list' or not 128 <= frame.get('original_width', 0) < 180 or frame['original_height'] < 220:
        return False
    wanted = [r for r in frame['content_regions'] if r['kind'] == 'app']
    actions = documented_inventory_actions(frame, elements, locale)
    cards = [e for e in elements if e[0] == 'card' and e not in actions]
    titles = [e for e in elements if e[0] == 'title' and e[2] == 16]
    if not wanted or len(wanted) != len(cards) or len(titles) != 1:
        return False
    top, bottom = titles[0][1][1:4:2]
    native_title_line = any(e[0] == 'text' and e[2] == 16 and e[1][1] == top and e[1][3] == bottom
                            and e[5] == titles[0][5] for e in elements)
    if not native_title_line or bottom - top != 22:
        return False
    return all((l, t + 2, r, b + 2) == tuple(card[1]) and bool(ref.get('selected')) == (card[4] == 1)
               for card, ref in zip(cards, wanted) for l, t, r, b in (ref['bounds'],))


def checked_static_app_cards(frame, elements, display, locale):
    size = frame.get('original_width'), frame.get('original_height')
    if display != (True, False) or size not in {(200, 200), (296, 128)} or frame['mode'] != 'list':
        return False
    roles = documented_inventory_actions(frame, elements, locale)
    cards = [e for e in elements if e[0] == 'card' and e not in roles]
    expected = [r for r in frame['content_regions'] if r['kind'] == 'app']
    if (not cards or len(cards) != len(expected) or
            [e[4] == 1 for e in cards] != [bool(r.get('selected')) for r in expected]):
        return False
    for card in cards:
        l, t, r, b = card[1]
        if (any(e[0] == 'clip-text' and l <= e[1][0] < r and t <= e[1][1] < b for e in elements) or
                not any(e[0] == 'text' and e[5] == card[5] and
                        l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= b for e in elements)):
            return False
    if size == (200, 200):
        return all(a[1] == [l, t - 4 * i, r, b - 4 * (i + 1)]
                   for i, (a, p) in enumerate(zip(cards, expected)) for l, t, r, b in (p['bounds'],))
    baseline = expected[0]['bounds'][1]
    height = 16 if frame['scene'] == '40-clean-up' else 28
    return all(a[1] == [2, baseline + i * (height + 2), 294, baseline + i * (height + 2) + height]
               and p['bounds'][1] == baseline for i, (a, p) in enumerate(zip(cards, expected)))


def checked_micro_app_row(frame, elements, locale):
    width = frame.get('original_width')
    if (width not in {64, 128} or frame.get('original_height') != 64 or
            frame['scene'] not in LOCAL_INVENTORY_SCENES | {'40-clean-up'}):
        return False
    right = width - 2
    expected = [r for r in frame['content_regions'] if r['kind'] == 'app']
    if len(expected) != 1 or expected[0]['bounds'] != [2, 18, right, 34]:
        return False
    actions = documented_inventory_actions(frame, elements, locale)
    cards = [e for e in elements if e[0] == 'card' and e not in actions]
    next_row = [e for e in [*actions, *elements] if e[0] == 'list-information' or e in actions]
    if (len(cards) != 1 or cards[0][1] != [2, 18, right, 36] or
            bool(expected[0].get('selected')) != (cards[0][4] == 1) or
            not any(e[1] == [2, 38, right, 56] for e in next_row)):
        return False
    return any(e[0] in {'text', 'clip-text'} and e[2] == 12 and e[5] == cards[0][5] and
               18 <= e[1][1] < e[1][3] <= 36 for e in elements)


def checked_compact_list_captions(frame, elements, fonts, flash4, round_inset, locale):
    expected = frame['font_sizes']
    if (frame['mode'] != 'list' or len(expected) != 3 or
            expected[0] <= 12 or fonts != [12, *expected[1:]]):
        return False
    copy = [e for e in elements if e[0] in {'text', 'clip-text'}]
    fields = [e for e in elements if e[0] == 'list-information']
    title = [e for e in elements if e[0] == 'title']
    if len(title) != 1 or title[0][2] != expected[-1]:
        return False
    words = ui_strings(locale)
    version = next((e for e in fields if e[5] == words['Base version']), None)
    round_hint = (round_inset and frame['scene'] in {'40-clean-up', '48-search-results'} and
                  any(e[0] == 'navigation-hint' for e in elements))
    if not flash4 and not round_hint:
        if not version:
            return False
        l, t, r, b = version[1]
        identifiers = [e for e in copy if e[0] == 'text' and e[2] == 12 and
                       l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= b and RELEASE_VERSION.fullmatch(e[5])]
        if len(identifiers) != 1 or (identifiers[0][1][2] - identifiers[0][1][0]) * expected[0] <= (r - l - 28) * 12:
            return False
    cards = [e for e in elements if e[0] == 'card' and e not in documented_inventory_actions(frame, elements, locale)]
    if not cards:
        return False
    for card in cards:
        l, t, r, b = card[1]
        titles = [e for e in copy if l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= b]
        if not titles or titles[0][2] != expected[1]:
            return False
    return True


def touch_cancel_is_secondary(frame, planned, actual, controls, touch):
    if (not touch or not frame.get('file') or frame.get('focus_index') != -1 or
            planned['action'] != '取消安装' or actual[4] != 0 or any(e[4] == 1 for e in controls)):
        return False
    theme = frame['file'].split('/')[1]
    role = 'bg' if frame['original_height'] <= 90 else 'secondary'
    return actual[3] == reference_palette(theme)[role]


def matched_control_focus(frame, planned, controls, touch):
    return all(e[4] < 0 or bool(r['selected']) == bool(e[4]) or
               touch_cancel_is_secondary(frame, r, e, controls, touch)
               for r, e in zip(planned, controls))


def checked_information_layout(frame, elements, round_inset, locale):
    if frame['scene'] != '50-system' or not frame.get('spacing_tokens'):
        return False
    fields = [e for e in elements if e[0] == 'information']
    wanted = [r['bounds'] for r in frame['content_regions'] if r['kind'] == 'information']
    if len(fields) != len(wanted) or not fields:
        return False
    strings = ui_strings(locale)
    labels = [strings[key] for key in ('Base version', 'Network', 'Available space', 'Registration')]
    if [e[5] for e in fields] != labels:
        return False
    w, h = frame['original_width'], frame['original_height']
    gap = frame['spacing_tokens'][0]
    actual = [e[1] for e in fields]
    cap = min((e[1][1] for e in elements if e[0] == 'control'), default=h)
    if (not all(0 <= l < r <= w and 0 <= t < b <= cap for l, t, r, b in actual) or
            any((a[0], a[2]) != (b[0], b[2]) or b[1] - a[3] != 2 * gap for a, b in zip(actual, actual[1:]))):
        return False
    for field in fields:
        l, t, r, b = field[1]
        texts = [e for e in elements if e[0] == 'text' and
                 l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= min(b + 2, cap)]
        if len(texts) != 2 or texts[0][5] != field[5] or not texts[1][5].strip():
            return False
    if round_inset is None:
        return (any(e[0] == 'column-key-hint' for e in elements) and all(
            p[0] == a[0] and p[2] == a[2] and a[1] == p[1] - i and a[3] == p[3] - i - 1
            for i, (p, a) in enumerate(zip(wanted, actual))))
    if all(p[:2] == a[:2] and p[3] == a[3] and abs(p[2] - a[2]) <= 1 for p, a in zip(wanted, actual)):
        return True
    if not round_inset:
        return False
    radius2 = (min(w, h) - 2 * max(3, round_inset)) ** 2

    def inside(box):
        l, t, r, b = box
        return all((2 * x - w) ** 2 + (2 * y - h) ** 2 <= radius2
                   for x in (l, r - 1) for y in (t, b - 1))

    return (all(inside(box) and abs(box[0] + box[2] - w) <= 1 for box in actual) and
            any(not inside(box) for box in wanted) and
            all(a[3] - a[1] == p[3] - p[1] for a, p in zip(actual, wanted)))


def checked_native_action_rail(frame, planned, controls, elements, touch, round_inset, voice_bounds, locale):
    """Check action geometry when an iOS confirmation or the panel changes the rail."""
    if not planned or len(planned) != len(controls) or not matched_control_focus(frame, planned, controls, touch):
        return ''
    if not frame.get('spacing_tokens'):
        return ''
    if any(c[2] != p['font_px'] for p, c in zip(planned, controls)):
        return ''
    boxes = [c[1] for c in controls]
    left, top, _, bottom = boxes[0]
    right = boxes[-1][2]
    widths = [r - l for l, _, r, _ in boxes]
    planned_gaps = set(frame['spacing_tokens'][:2])
    gaps = {b[0] - a[2] for a, b in zip(boxes, boxes[1:])}
    if (len({(t, b) for _, t, _, b in boxes}) != 1 or min(widths) <= 0 or max(widths) - min(widths) > 1 or
            len(gaps) > 1 or not gaps <= planned_gaps):
        return ''
    for box, control in zip(boxes, controls):
        l, t, r, b = box
        labels = [e for e in elements if e[0] == 'text' and e[2] == control[2] and
                  l <= e[1][0] < e[1][2] <= r and t <= e[1][1] < e[1][3] <= b]
        if len(labels) != 1 or abs(sum(labels[0][1][1::2]) - t - b) > 1:
            return ''
    titles = [e for e in elements if e[0] == 'title']
    if len(titles) != 1 or titles[0][1][3] > top:
        return ''
    w, h = frame['original_width'], frame['original_height']
    gap = frame['spacing_tokens'][0]
    dialogs = [e for e in elements if e[0] == 'confirm-dialog']
    if touch and frame['scene'] == '41-remove-confirm' and len(dialogs) == 1:
        l, t, r, b = dialogs[0][1]
        strings = ui_strings(locale)
        if ([c[5] for c in controls] == [strings['Keep app'], strings['Confirm remove']] and
                [c[4] for c in controls] == [1, 0] and
                0 < l < left < right < r < w and 0 < t < top < bottom < b < h and
                abs(l + r - w) <= 1 and abs(t + b - h) <= 1 and
                left - l == r - right == b - bottom == gap):
            return '触控移除采用居中确认框，保留安全默认动作、同排边距和字形基线。'
        return ''
    if dialogs:
        return ''
    wanted = [p['control_bounds'] for p in planned]
    if touch and touch_header_return(frame, elements, touch, locale):
        whole_rail = [p['control_bounds'] for p in frame['action_labels']]
        if (len(whole_rail) == len(boxes) + 1 and len({(p[1], p[3]) for p in whole_rail}) == 1 and
                [left, top, right, bottom] == [whole_rail[0][0], whole_rail[0][1],
                                              whole_rail[-1][2], whole_rail[0][3]]):
            return '返回移至页眉后，其余业务按钮平分同一动作行。'
    if (len({(p[1], p[3]) for p in wanted}) != 1 or
            wanted[0][3] - wanted[0][1] != bottom - top or abs(left + right - w) > 2):
        return ''
    if round_inset is not None:
        radius2 = (min(w, h) - 2 * max(3, round_inset)) ** 2

        def inside(box):
            l, t, r, b = box
            return all((2 * x - w) ** 2 + (2 * y - h) ** 2 <= radius2
                       for x in (l, r - 1) for y in (t, b - 1))

        if all(inside(box) for box in boxes) and (any(not inside(box) for box in wanted) or
                right - left > wanted[-1][2] - wanted[0][0] or top > wanted[0][1] or
                (voice_bounds and bottom <= voice_bounds[1] and wanted[0][3] > voice_bounds[1])):
            return '第 4 节要求动作行按圆弦布置，已验证各按钮同高、居中且在可视范围内。'
    elif (voice_bounds and bottom <= voice_bounds[1] < wanted[0][3] and
          voice_bounds[1] - bottom <= (voice_bounds[3] - voice_bounds[1]) // 2 + gap):
        return '当前可用的独立语音入口占底栏，业务动作行位于其上方并保持同高。'
    if not touch and frame['scene'] == '50-system':
        hints = [e for e in elements if e[0] == 'column-key-hint']
        if (len(hints) == 1 and bottom + gap == hints[0][1][1] < wanted[0][3] and
                left == wanted[0][0] and right == wanted[-1][2]):
            return '系统信息保留实体键长按进入栏目的提示，业务动作行位于提示上方。'
    return ''


def checked_compact_recovery(frame, elements, locale):
    if ((frame.get('original_width'), frame.get('original_height')) != (64, 64) or
            frame['scene'] not in {'37-install-failed', '38-verify-failed', '39-no-space'}):
        return False
    planned = frame['action_labels']
    controls = [e for e in elements if e[0] == 'control']
    keys = ['Retry download', 'Cancel installation']
    if frame['scene'] == '39-no-space':
        keys.append('Free up space')
    keys.append('Back')
    if not len(planned) == len(controls) == len(keys) or len({r['control_bounds'][1] for r in planned}) != 1:
        return False
    if [r['action'] for r in planned] != (['重试下载', '取消安装'] +
                                        (['返回小壳'] if len(keys) == 4 else []) + ['返回']):
        return False
    expected_boxes = [[2, 28, 31, 44], [33, 28, 62, 44]]
    expected_boxes.extend([[2, 46, 31, 62], [33, 46, 62, 62]] if len(keys) == 4 else [[2, 46, 62, 62]])
    translation = ui_translation(locale)
    for ref, control, box, key in zip(planned, controls, expected_boxes, keys):
        if control[1] != box or control[2] != 12 or control[4] != int(ref['selected']):
            return False
        full = translation['ui'][key]
        if control[5] != full:
            return False
        left, top, right, bottom = box
        copy = [e for e in elements if e[0] in ('text', 'clip-text') and
                left <= e[1][0] < e[1][2] <= right and top <= e[1][1] < e[1][3] <= bottom]
        if (len(copy) != 1 or copy[0][0] != 'text' or copy[0][2] != 12 or
                copy[0][5] not in {full, translation['ui_compact'].get(key)}):
            return False
    return True


def compare(frame, elements, localized=False, wifi_back=None, allowed_actions=None, direct_touch=False,
            header_return=None, display=None, locale='zh-CN', touch=False, round_inset=None, notes=None,
            verified_app_viewports=False, flash4=False, verified_tiny_wifi=False):
    expected = frame['content_regions']
    indexed = {'app': [], 'column': [], 'description-reader': [], 'information': []}
    area = 'column' if frame['scene'] == '43-current-job' else 'app'
    inventory_actions = documented_inventory_actions(frame, elements, locale)
    for element in elements:
        kind, bounds, _, _, focus, _ = element
        if kind in ('card', 'row'):
            if element not in inventory_actions:
                indexed[area].append((bounds, focus == 1))
        elif kind in indexed:
            indexed[kind].append((bounds, bool(focus) if focus >= 0 else False))
    diff = []
    for kind, actual in indexed.items():
        planned = [(r['bounds'], bool(r.get('selected'))) for r in expected if r['kind'] == kind]
        if frame['mode'] == 'micro' and kind in {'app', 'column'} and not planned:
            continue  # The reference manifest records two-line layouts as text.
        if len(planned) != len(actual):
            if kind == 'app' and verified_app_viewports:
                continue
            diff.append(f'{kind} 数量 {len(planned)}→{len(actual)}')
        elif planned != actual and not (
                (kind == 'description-reader' and checked_description_metadata(frame, elements, locale)) or
                (kind == 'information' and checked_information_layout(frame, elements, round_inset, locale)) or
                (kind == 'app' and (checked_round_inventory(frame, elements, round_inset, locale) or
                                    checked_narrow_list_header(frame, elements, locale) or
                                    checked_static_app_cards(frame, elements, display, locale) or
                                    checked_micro_app_row(frame, elements, locale)))):
            diff.append(f'{kind} 坐标或选中态')
    if frame['scene'] in INVENTORY_COUNTER_SCENES:
        actual_page = [e[5] for e in elements if e[0] == 'page']
        parts = frame['content_parts']
        expected_page = [f'{frame["content_part"]}/{parts}'] if parts > 1 else []
        if actual_page != expected_page and not reference_item_counter(frame, elements):
            diff.append('页码')
    controls = [] if direct_touch else [e for e in elements if e[0] == 'control']
    ref_controls = [] if direct_touch else frame['action_labels']
    reference_indices = None
    voice_bounds = touch_footer_voice(frame, elements, touch, locale)
    if header_return and not direct_touch:
        old_return, return_voice = header_return
        reference_indices = [i for i in range(len(ref_controls)) if i != old_return]
        ref_controls = [ref_controls[i] for i in reference_indices]
        voice_bounds = voice_bounds or return_voice
    if voice_bounds:
        controls = [e for e in controls if e[1] != voice_bounds]
    if wifi_back and not ref_controls:
        # The old reference omitted the entire return target. Keep comparing
        # the page's other elements even when it supplies no matching button.
        controls = [e for e in controls if e[1] != wifi_back]
    if len(controls) != len(ref_controls):
        diff.append(f'控件数量 {len(ref_controls)}→{len(controls)}')
    else:
        native_rail = checked_native_action_rail(frame, ref_controls, controls, elements, touch, round_inset,
                                                 voice_bounds, locale)
        if ref_controls:
            text = [e for e in elements if e[0] in {'text', 'clip-text'}]
            layout_diffs = action_layout_differences(frame, ref_controls, controls, text, reference_indices)
            diff.extend(d for d in layout_diffs if not native_rail or d != '同排控件间距')
        if native_rail and notes is not None:
            notes.append(native_rail)
        for ref, actual in zip(ref_controls, controls):
            wrong_focus = actual[4] >= 0 and bool(ref['selected']) != bool(actual[4])
            if (ref['control_bounds'] != actual[1] and not native_rail) or (wrong_focus and not touch_cancel_is_secondary(
                    frame, ref, actual, controls, touch)):
                diff.append('控件坐标或焦点')
                break
        if not localized:
            for ref, actual in zip(ref_controls, controls):
                labels = {ref['action'], ref['label']} | ACTION_NAMES.get(ref['action'], set())
                if allowed_actions and ref['action'] in allowed_actions:
                    labels.add(allowed_actions[ref['action']])
                if actual[5] not in labels:
                    diff.append('控件操作有差异')
                    break
    extra_text_boxes = [e[1] for e in inventory_actions]
    if frame['scene'] in LOCAL_INVENTORY_SCENES and not any(r['kind'] == 'information' for r in expected):
        extra_text_boxes.extend(e[1] for e in elements if e[0] == 'list-information')
    if frame['scene'] == '02-empty-installed':
        extra_text_boxes.extend(e[1] for e in elements if e[0] in {'column-key-hint', 'navigation-hint'})
    if wifi_back:
        extra_text_boxes.append(wifi_back)
    if voice_bounds:
        extra_text_boxes.append(voice_bounds)
    if direct_touch:
        extra_text_boxes.extend(e[1] for e in elements if e[0] == 'control')
    if header_return and not touch:
        extra_text_boxes.extend(e[1] for e in elements if e[0] in {'back-key-hint', 'column-key-hint'})
    fonts = sorted({size for kind, (l, t, r, b), size, *_ in elements
                    if kind in {'text', 'clip-text'} and (size in frame['font_sizes'] or not any(
                        left <= l < r <= right and top <= t < b <= bottom
                        for left, top, right, bottom in extra_text_boxes))})
    virtual_labels = ([frame['action_labels'][header_return[0]]] if
                      header_return and frame['scene'] in ROOT_MARKET_PLACEHOLDERS | {'28-full-description', '23-empty-results'}
                      else [])
    if frame['scene'] == '02-empty-installed' and direct_touch:
        virtual_labels = frame['action_labels']
    absent_virtual_fonts = {r['font_px'] for r in virtual_labels}
    wanted_fonts = set(frame['font_sizes']) - (absent_virtual_fonts - set(fonts))
    if set(fonts) != wanted_fonts and not (verified_tiny_wifi and fonts == [12] and wanted_fonts <= {10, 11, 12}):
        if checked_compact_list_captions(frame, elements, fonts, flash4, round_inset, locale):
            if notes is not None:
                notes.append('采用同一字源的 12 像素说明字号，标题、固件名和操作保持各自层级。')
        else:
            diff.append(f'字号 {frame["font_sizes"]}→{fonts}')
    rings = [e for e in elements if e[0] == 'ring' and not any(
        a[0] == 'icon' and a[1][0] <= e[1][0] < e[1][2] <= a[1][2]
        and a[1][1] <= e[1][1] < e[1][3] <= a[1][3] for a in elements)]
    if len(rings) != len(frame['progress_indicators']):
        if not (checked_static_progress(frame, elements, display, locale) or
                checked_fitting_progress_ring(frame, elements, display, locale)):
            diff.append(f'进度环数量 {len(frame["progress_indicators"])}→{len(rings)}')
    if frame['progress_percent'] is not None and rings and rings[0][2] != frame['progress_percent']:
        diff.append('进度值')
    percentages = [int(value) for e in elements if e[0] in {'text', 'clip-text'}
                   for value in re.findall(r'(\d+)%', e[5])]
    if frame['progress_percent'] is not None and percentages != [frame['progress_percent']]:
        diff.append('百分比文案或出现次数')
    if checked_compact_recovery(frame, elements, locale):
        diff = [gap for gap in diff if gap not in {'同排控件间距', '控件坐标或焦点'}]
    return diff


def localized_layout(frame, name, path, languages, *, touch=False, mode='', network=None, display=None,
                     round_inset=None, flash4=False):
    if not name:
        return {}
    checks = {}
    for locale, names in languages.items():
        capture = path.parent / locale / f'{name}.tsv'
        if name not in names or not capture.is_file():
            checks[locale] = ['此语言无同名分屏']
            continue
        elements = trace(capture)
        _, wifi_back, _, direct_touch = spec_adjustments(frame, elements, touch, mode, locale, network)
        header_return = (touch_header_return(frame, elements, touch, locale) or
                         physical_return_reference(frame, elements, touch, mode, locale))
        paginated_apps = checked_local_app_viewports(frame, path.parent / locale, names, round_inset, touch, locale)
        tiny_wifi = checked_tiny_wifi_reflow(frame, path.parent / locale, names, mode, locale)
        gaps = compare(frame, elements, localized=True, wifi_back=wifi_back, direct_touch=direct_touch,
                       header_return=header_return, display=display, locale=locale, touch=touch,
                       round_inset=round_inset, verified_app_viewports=paginated_apps,
                       flash4=flash4, verified_tiny_wifi=tiny_wifi)
        checks[locale] = ['有布局差异' if gaps else '布局检查通过', *gaps]
    return checks


def checked_tiny_wifi_reflow(frame, path, available, mode, locale):
    if (frame['scene'] != '05-wifi-setup' or mode != 'single-key' or
            (frame.get('original_width'), frame.get('original_height')) != (64, 64) or
            not set(frame['font_sizes']) & {10, 11} or 'WIFI SETUP' not in available):
        return False
    parts = ['WIFI SETUP', *sorted(name for name in available if name.startswith('WIFI SETUP page '))]
    if len(parts) < 2:
        return False
    words = ui_strings(locale)
    rendered = [trace(path / f'{name}.tsv') for name in parts]
    safe = all([e[5] for e in elements if e[0] == 'control'] == [words['Back']] and
               all(e[2] == 12 for e in elements if e[0] == 'text') for elements in rendered)
    return safe and not adjusted_scene_findings('05-wifi-setup', rendered[0], rendered, 'one', locale=locale)


def card_colors(reference_png, actual_png, frame, elements, rounded=False, touch=False):
    expected = [r for r in frame['content_regions'] if r['kind'] in {'app', 'column'}]
    inventory_actions = documented_inventory_actions(frame, elements, 'zh-CN')
    actual = [e for e in elements if e[0] == 'card' and e not in inventory_actions]
    with Image.open(reference_png).convert('RGB') as reference, Image.open(actual_png).convert('RGB') as capture:
        def sample(image, bounds):
            x1, y1, x2, y2 = bounds
            return image.getpixel((max(x1, x2 - 2), (y1 + y2) // 2))

        def rgb565(color):
            return tuple((c * n + 127) // 255 * 255 // n for c, n in zip(color, (31, 63, 31)))

        differences = []
        # Outside the glass the reference draws a surround. Check the UI
        # surface inside the circle, above the centered header.
        origin = (reference.width // 2, 12) if rounded else (0, 0)
        if capture.getpixel(origin) != rgb565(reference.getpixel(origin)):
            differences.append('背景色')
        if expected and len(expected) == len(actual):
            for r, e in zip(expected, actual):
                wanted = rgb565(sample(reference, r['bounds']))
                if sample(capture, e[1]) != wanted:
                    differences.append('卡片填色')
                    break
        return differences


def source_profile(config):
    w, h, touch, rounded, inset, mono, animated, _ = config
    return (f'{w}x{h}-' + ('touch' if touch else 'keys') + ('-round' if rounded else '')
            + (f'-inset{inset}' if inset else '') + ('-mono' if mono else '') + ('' if animated else '-static'))


def reference_alignment_gaps(totals, locale_totals, framebuffer_images_compared):
    statuses = ('有可比差异', '规格调整验证失败', '缺对应帧', '缺参考配置',
                '规格内调整 · 待补参考', '缺宿主语言')
    gaps = [state for state in statuses if totals.get(state)]
    if any(counts.get('有布局差异') or counts.get('此语言无同名分屏') or counts.get('规格状态检查失败')
           for counts in locale_totals.values()):
        gaps.append('多语言布局待核')
    if not framebuffer_images_compared:
        gaps.append('未对照像素图')
    return gaps


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference', type=Path, help='Directory containing apple-system/light and apple-system/dark.')
    parser.add_argument('captures', type=Path, help='Directory of --elements host captures for light/dark and input variants.')
    parser.add_argument('--capture-prefix', default='', help='Prefix for current light/dark frame directories.')
    parser.add_argument('--require-alignment', action='store_true',
                        help='Return a failure after writing the audit if structural gaps remain.')
    parser.add_argument('--trace-audit', action='store_true',
                        help='Compare recorded elements without framebuffer images.')
    parser.add_argument('--output', type=Path, help='Write audit files to a different directory')
    args = parser.parse_args()
    root = args.output or args.captures
    root.mkdir(parents=True, exist_ok=True)
    reference = args.reference.resolve()
    reference_link = root / 'reference'
    if not reference_link.exists() and not reference_link.is_symlink():
        reference_link.symlink_to(reference, target_is_directory=True)
    if reference_link.resolve() != reference:
        raise ValueError(f'{reference_link} must point to {reference}')
    theme_dirs = {theme: args.capture_prefix + theme for theme in ('light', 'dark')}
    if root.resolve() != args.captures.resolve():
        for folder in theme_dirs.values():
            target = (args.captures / folder).resolve()
            link = root / folder
            if not link.exists() and not link.is_symlink():
                link.symlink_to(target, target_is_directory=True)
            if link.resolve() != target:
                raise ValueError(f'{link} must point to {target}')
    profile_data = []
    catalog = profiles()
    display_configs = {profile_name(config): config for config in catalog}
    inputs = {board['id']: board for group in catalog.values() for board in group}
    fallback_notes = {'single-key': '按键降级时使用单键和一页模式',
                      'no-pointer': '触控不可用时使用实体输入和一页模式'}
    manifests = {theme: json.loads((root / theme_dirs[theme] / 'boards.json').read_text())
                 for theme in ('light', 'dark')}
    for entry in manifests['light']['profiles']:
        fallback = entry.get('runtime_fallback')
        if not entry['boards'] and not fallback:
            raise ValueError(f'invalid empty capture profile: {entry["profile"]}')
        config = entry.get('display_config') or display_configs[entry['display_profile']]
        w, h, touch, rounded, inset, mono, animated, flash4 = config
        boards = entry['boards']
        profile_data.append(dict(id=entry['profile'], reference=source_profile(config), size=[w, h],
                                 screen_class=boards[0]['screen_class'] if boards else screen_class(w, h),
                                 display_profile=entry['display_profile'],
                                 touch=touch, rounded=rounded, inset=inset, mono=mono, animated=animated,
                                 page_mode='one' if fallback else boards[0]['page_mode'], flash4=flash4,
                                 fallback_for=fallback,
                                 runtime_fallbacks={b['id']: fallback_notes[mode] for b in boards
                                                    if (mode := inputs[b['id']].get('input_fallback'))},
                                 boards={fallback: ('single-key' if inputs[fallback]['input_fallback'] == 'single-key'
                                                    else inputs[fallback]['input'])} if fallback else
                                 {b['id']: b['input'] for b in boards}))
    refs = {theme: {p['profile']: p for p in json.loads(
        (args.reference / 'apple-system' / theme / 'screenshots.json').read_text())} for theme in ('light', 'dark')}
    totals = Counter()
    locale_totals = {}
    adjusted_with_differences = 0
    observed_differences = Counter()
    replacement_checks = Counter()
    reports = {}
    per_scene = {}
    results = {}
    with ((root / 'reference-pages.csv').open('w', encoding='utf-8-sig', newline='') as f,
          (root / 'localized-layout.csv').open('w', encoding='utf-8-sig', newline='') as languages):
        writer = csv.writer(f)
        localized_writer = csv.writer(languages)
        writer.writerow(('配色', '显示配置', '物理输入', '参考场景', '参考帧', '正式宿主帧', '检查结果', '规格依据', '元素差异'))
        localized_writer.writerow(('语言', '配色', '显示配置', '物理输入', '参考场景', '参考帧', '正式宿主帧', '结果', '元素差异'))
        for profile in profile_data:
            for theme in ('light', 'dark'):
                if profile['mono'] and theme == 'dark':
                    continue
                source = refs[theme].get(profile['reference'])
                if source is None:
                    # New touch pairings may have no matching reference. Keep
                    # every official frame available in the browser and CSV.
                    source = {'frames': [], 'strategy': '此显示与触控组合没有参考稿'}
                for mode in sorted(set(profile['boards'].values())):
                    folder = f"{theme_dirs[theme]}/{profile['id']}/zh-CN"
                    path = root / folder
                    implemented = {p.stem for p in path.glob('*.tsv')}
                    assert implemented, path
                    report = root / theme_dirs[theme] / 'boards.json'
                    if report not in reports:
                        manifest = json.loads(report.read_text())
                        reports[report] = {p['profile']: p
                                           for p in manifest['profiles']}
                    entry = reports[report][profile['id']]
                    locales = entry.get('localized_scenes', {})
                    missing_locales = set(LANGUAGES) - locales.keys()
                    for locale in sorted(missing_locales):
                        totals['缺宿主语言'] += 1
                        localized_writer.writerow((locale, theme, profile['id'], mode, '', '', '',
                                                   '缺宿主语言', ''))
                    other_languages = {locale: set(names) for locale, names in locales.items() if locale != 'zh-CN'}
                    current = set(entry['scene_names'])
                    assert current <= implemented, (path, current - implemented)
                    implemented = current
                    checks = {}
                    if not source['frames']:
                        totals['缺参考配置'] += 1
                        writer.writerow((theme, profile['id'], mode, '', '', '',
                                         '缺参考配置', source['strategy'], ''))
                    for frame in source['frames']:
                        code = frame['scene']
                        if code in REFERENCE_ONLY:
                            continue
                        inapplicable = reference_inapplicability(code, profile['page_mode'], entry)
                        name, gap = (None, None) if inapplicable else capture_name(frame, implemented, profile['touch'])
                        adapted = None
                        if not inapplicable and (gap or code in REPLACED_SCENES):
                            revised, adapted = revised_capture(frame, implemented, profile['touch'])
                            if revised:
                                name = revised
                        if not adapted:
                            name = capture_at_reference_focus(frame, name, implemented, path, profile['touch'])
                        elements = trace(path / f'{name}.tsv') if name else []
                        network = entry.get('acceptance_network')
                        display = (profile['mono'], profile['animated'])
                        round_inset = profile['inset'] if profile['rounded'] else None
                        notes, wifi_back, allowed, direct_touch = spec_adjustments(frame, elements, profile['touch'],
                                                                                mode, network=network)
                        comparison = frame
                        if code == '55-return-from-app' and name:
                            startup_name = name.replace('Return from app', 'Startup apps', 1)
                            if startup_name in implemented:
                                root_reference = returned_root_reference(
                                    frame, source['frames'], elements, trace(path / f'{startup_name}.tsv'), 'zh-CN')
                                if root_reference:
                                    comparison = root_reference
                                    notes.append('第 3 节的固件退出回小壳。此帧与同输入、同焦点的普通小壳一致，按小壳参考逐元素比较。')
                        if not inapplicable and checked_static_progress(frame, elements, display, 'zh-CN'):
                            notes.append('单色显示保留完整阶段文字及可确定进度。')
                        if not inapplicable and checked_fitting_progress_ring(frame, elements, display, 'zh-CN'):
                            notes.append('第 5 节允许按可用内容区显示进度环。原生尺寸已验证居中、阶段完整且无重叠。')
                        if not inapplicable and checked_description_metadata(frame, elements, 'zh-CN'):
                            notes.append('第 1、3 节允许版本及状态独立显示。简介链接按参考字号、同基线、版本后间距及焦点核对。')
                        if not inapplicable and checked_information_layout(frame, elements, round_inset, 'zh-CN'):
                            notes.append('已按实体键提示和实际圆弦核对四项系统信息的标签、值及行间距。')
                        if not inapplicable and checked_round_inventory(frame, elements, round_inset, 'zh-CN'):
                            notes.append('第 4 节按可见圆弦排列同高卡片，检查每张卡的边界、左右对齐、焦点和内容。')
                        if not inapplicable and checked_narrow_list_header(frame, elements, 'zh-CN'):
                            notes.append('第 4、5 节要求保留完整字形。较高的原生标题行增加 2 像素，卡片宽高、间距和焦点逐项一致。')
                        if not inapplicable and checked_micro_app_row(frame, elements, 'zh-CN'):
                            notes.append('64 像素高的屏幕沿用已确认的两行 18 像素布局，固件和系统项各占一行。')
                        if not inapplicable and checked_static_app_cards(frame, elements, display, 'zh-CN'):
                            notes.append('静态屏保留同高卡片和完整固件名称，按每行可读宽度布置。')
                        if not inapplicable and documented_inventory_actions(frame, elements, 'zh-CN'):
                            notes.append('第 1、3 节要求保留可用的联网、登记、任务或返回动作。这些行不计入固件或栏目数。')
                        if not inapplicable and checked_compact_recovery(frame, elements, 'zh-CN'):
                            notes.append('64×64 安装恢复动作改为两行，保留完整可辨的标签和相同焦点。')
                        header_return = touch_header_return(frame, elements, profile['touch'], 'zh-CN')
                        paginated_apps = checked_local_app_viewports(
                            comparison, path, implemented, round_inset, profile['touch'], 'zh-CN')
                        tiny_wifi = checked_tiny_wifi_reflow(comparison, path, implemented, mode, 'zh-CN')
                        if paginated_apps:
                            notes.append('小圆屏固件按安全可视面积分屏，全部正式视窗保留相同固件及顺序。')
                        if tiny_wifi:
                            notes.append('64×64 配网保留 12 像素字形。已在全部视窗内核对完整热点名、地址和返回入口。')
                        if header_return:
                            notes.append('触控返回位于页眉。页脚的语音独立入口不占参考稿底部动作的位置。'
                                         if header_return[1] else '触控返回位于页眉。')
                        else:
                            header_return = physical_return_reference(frame, elements, profile['touch'], mode, 'zh-CN')
                            if header_return:
                                notes.append('实体键按第 2 节返回，当前画面提供该输入对应的返回提示。')
                            elif touch_footer_voice(frame, elements, profile['touch'], 'zh-CN'):
                                notes.append('语音入口独立于本页的业务按钮。')
                        adjustment_findings = None
                        if inapplicable:
                            state, gaps = '不适用', []
                            reason = inapplicable
                        elif not name:
                            state, gaps = '缺对应帧', [gap]
                        elif adapted:
                            adjustment_findings = adjusted_state_checks(code, path, name, implemented,
                                                                        profile['page_mode'], profile['touch'])
                            if adjustment_findings is None:
                                raise ValueError(f'{path}: missing adjusted state {name}')
                            replacement_checks['checked'] += 1
                            replacement_checks['failed' if adjustment_findings else 'passed'] += 1
                            state = '规格调整验证失败' if adjustment_findings else '规格内调整 · 待补参考'
                            gaps = adjustment_findings
                        else:
                            gaps = compare(comparison, elements, wifi_back=wifi_back, allowed_actions=allowed,
                                           direct_touch=direct_touch, header_return=header_return,
                                           display=display, touch=profile['touch'], round_inset=round_inset,
                                           notes=notes, verified_app_viewports=paginated_apps,
                                           flash4=profile['flash4'], verified_tiny_wifi=tiny_wifi)
                            if not args.trace_audit:
                                gaps.extend(card_colors(args.reference / comparison['file'], path / f'{name}.png',
                                                        comparison, elements, profile['rounded'], profile['touch']))
                            for gap in gaps:
                                kind = re.split(r' (?=\[|\d+→)', gap, maxsplit=1)[0]
                                observed_differences[kind] += 1
                            state = '有可比差异' if gaps else '规格内调整' if notes else '结构检查通过'
                        if not inapplicable:
                            reason = ' '.join(([adapted] if adapted else []) + notes)
                        totals[state] += 1
                        adjusted_with_differences += int(bool(notes and gaps))
                        per_scene.setdefault(code, Counter())[state] += 1
                        writer.writerow((theme, profile['id'], mode, code, frame['part'], name, state,
                                         reason, ' · '.join(gaps)))
                        controls = [[a['action'], a['control_bounds'], a['selected']] for a in comparison['action_labels']]
                        regions = [[a['kind'], a['bounds'], bool(a.get('selected'))] for a in comparison['content_regions']]
                        localized_checks = {}
                        if adapted:
                            for locale, available in other_languages.items():
                                findings = adjusted_state_checks(code, path.parent / locale, name, available,
                                                                 profile['page_mode'], profile['touch'], locale)
                                status = ('此语言无同名分屏' if findings is None else
                                          '规格状态检查失败' if findings else '规格状态通过')
                                localized_checks[locale] = [status, *(findings or [])]
                        elif not inapplicable:
                            localized_checks = localized_layout(comparison, name, path, other_languages,
                                                                touch=profile['touch'], mode=mode, network=network,
                                                                display=display, round_inset=round_inset, flash4=profile['flash4'])
                        for locale, (layout_state, *layout_gaps) in localized_checks.items():
                            locale_totals.setdefault(locale, Counter())[layout_state] += 1
                            localized_writer.writerow((locale, theme, profile['id'], mode, code, frame['part'], name,
                                                       layout_state, ' · '.join(layout_gaps)))
                        checks.setdefault(code, []).append(dict(
                            reference=frame['file'], label=frame['label'], page=frame['content_part'],
                            comparison_reference=comparison['file'] if comparison is not frame else None,
                            focus=frame['focus_index'], name=name, state=state, gaps=gaps, reason=reason,
                            exists=bool(name), regions=controls + regions, localized_checks=localized_checks,
                            adjustment_findings=adjustment_findings))
                    results[f'{profile["id"]}|{mode}|{theme}'] = dict(scenes=checks, extras=sorted(implemented),
                                                                   localized_scenes=entry.get('localized_scenes', {}),
                                                                   strategy=source['strategy'], folder=folder)
    locales = sorted(set.intersection(*(set(p['scenes']) for manifest in manifests.values()
                                        for p in manifest['profiles'])))
    payload = dict(profiles=profile_data, results=results, totals=totals, locales=locales,
                   replacement_state_checks=replacement_checks)
    checks_path = root / 'checks.json'
    temporary = checks_path.with_suffix('.tmp')
    temporary.write_text(json.dumps(payload, ensure_ascii=False, separators=(',', ':')) + '\n')
    temporary.replace(checks_path)
    if not args.trace_audit:
        (root / 'index.html').write_text(Path(__file__).with_name('ui_review.html').read_text())
    alignment_gaps = reference_alignment_gaps(totals, locale_totals, not args.trace_audit)
    (root / 'summary.json').write_text(json.dumps(
        dict(totals=totals, scenes=per_scene, elements=observed_differences,
             replacement_state_checks=replacement_checks,
             framebuffer_images_compared=not args.trace_audit,
             localized_geometry=locale_totals, adjusted_with_differences=adjusted_with_differences,
             reference_only=REFERENCE_ONLY, alignment_gaps=alignment_gaps),
        ensure_ascii=False, indent=2) + '\n')
    with (root / 'boards.csv').open('w', encoding='utf-8-sig', newline='') as f:
        writer = csv.writer(f)
        board_data = {board['id']: board for entry in manifests['light']['profiles']
                      for board in entry['boards']}
        writer.writerow(('板型', '宽', '高', '屏幕级别', '触控', '圆屏', '单色', '支持动画', '4 MB',
                         '物理输入', '联网方式', '常驻页数', '显示与输入配置', '运行时回退'))
        for p in profile_data:
            if p['fallback_for']:
                continue
            for board, mode in sorted(p['boards'].items()):
                writer.writerow([board, *p['size'], p['screen_class'], p['touch'], p['rounded'],
                                 p['mono'], p['animated'], p['flash4'], mode, board_data[board]['network'],
                                 1 if p['page_mode'] == 'one' else 6, p['id'],
                                 p['runtime_fallbacks'].get(board, '')])
    print(json.dumps(dict(profiles=len(profile_data), boards=sum(len(p['boards']) for p in profile_data
                                                               if not p['fallback_for']),
                          scenes=len(per_scene), totals=totals), ensure_ascii=False))
    if args.require_alignment and alignment_gaps:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
