#!/usr/bin/env python3
"""Export the exact-board guide registry and human-readable screen/input index.

--refresh-manifests changes only external usage metadata, never firmware bytes,
language, versions, installation geometry, hashes or historical evidence.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
from board_usage import ROOT, usage
from board_ui_tree import FAMILIES, DISPLAY, family


def outline(nodes):
    return '\n'.join('  ' * node['depth'] + '- ' + node['text'] for node in nodes)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--refresh-manifests', action='store_true')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    adapters = json.loads((ROOT/'main/boards/adapters.json').read_text())
    catalog = json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']
    rows, changed = [], []
    for variant in catalog:
        name = variant['name']
        port = json.loads((ROOT/'main/boards'/adapters[name]['directory']/'port.json').read_text())
        screen = {**port['screen'], **port.get('screen_variants', {}).get(name, {})}
        guide = usage(name)
        touch = 'touch' in port['controls'].get('navigation', [])
        rows.append(dict(board=name, screen_family=family(screen, touch),
                         width=screen['width'], height=screen['height'],
                         input=port['controls']['kind'], network=port['network']['transport'], usage=guide))
        if not args.refresh_manifests:
            continue
        folder = ROOT/'dist'/name/(str(variant['flash_mb'])+'mb')
        # Include existing language/deployment outputs, never validation archives.
        for pattern in ('base.json', 'factory/recovery.json', '*/base.json', '*/factory/recovery.json',
                        '*/deployments/*/base.json', '*/deployments/*/factory/recovery.json'):
            for path in sorted(folder.glob(pattern)):
                raw = path.read_bytes()
                data = json.loads(raw)
                if data.get('supported_boards') != [name]:
                    raise ValueError('Manifest identity mismatch: '+str(path))
                invariant = {k: v for k, v in data.items() if k != 'usage'}
                data['usage'] = guide
                path.write_text(json.dumps(data, ensure_ascii=False, indent=2)+'\n')
                assert invariant == {k: v for k, v in json.loads(path.read_text()).items() if k != 'usage'}
                changed.append(dict(path=str(path.relative_to(ROOT)), version=data['version'],
                                    before_sha256=hashlib.sha256(raw).hexdigest(),
                                    after_sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    counts = Counter(row['screen_family'] for row in rows)
    (args.output/'boards.json').write_text(json.dumps(dict(boards=rows, counts=counts), ensure_ascii=False, indent=2)+'\n')
    (args.output/'metadata-refresh.json').write_text(json.dumps(dict(
        scope='Only external operating instructions changed; firmware bytes and identity retained.',
        manifests=changed), indent=2)+'\n')
    for locale in ('en', 'zh-CN'):
        zh = locale == 'zh-CN'
        index = ['# '+('启动器屏幕交互树与逐板索引' if zh else 'Launcher screen interactions and exact-board index'), '',
                 '按屏幕类型排序。业务树共用，显示方式和输入方式按每块板生成。下列是实际菜单，不是拟议的新首页。' if zh else
                 'Ordered by screen type. Business menus are shared; presentation and inputs belong to each board. These are current menus, not a proposed new home screen.', '',
                 '| '+('屏幕类型 | 板型数' if zh else 'Screen family | Board count')+' |', '|---|---:|']
        index += [f'| {DISPLAY[locale][FAMILIES.index(group)]} | {counts[group]} |' for group in FAMILIES if counts[group]]
        for mode, heading in (('one', '一页模式' if zh else 'One-page mode'),
                              ('six', '六页模式' if zh else 'Six-page mode')):
            example = next(row for row in rows if row['usage']['page_mode'] == mode)
            index += ['', '## ' + heading, '', outline(example['usage']['tree'][locale])]
        index += ['', '## '+('逐板对应' if zh else 'Board mapping'), '',
                  '| Board | '+('屏幕及呈现 | 按键/触控 | 独立完整说明' if zh else 'Screen and presentation | Input | Full guide')+' |',
                  '|---|---|---|---|']
        details = ['# '+(f'{len(rows)} 个板型：屏幕交互树与操作' if zh else
                         f'{len(rows)} exact boards: screen tree and controls'), '',
                   '功能树以当前固件代码为准。设备语言由固件决定，切换网页语言只切换此说明。' if zh else
                   'Trees reflect current firmware code. Device language is compiled; changing website language only changes this guide.', '']
        for group in FAMILIES:
            for row in (item for item in rows if item['screen_family'] == group):
                name = row['board']
                guide = row['usage']
                filename = 'boards.zh-CN.md' if zh else 'boards.en.md'
                link = f'[{name}]({filename}#board-{name})'
                index.append(f"| {name} | {guide['display'][locale]} | {guide['steps'][locale][2]} | {link} |")
                details += [f'<a id="board-{name}"></a>', f'## {name}', '', guide['display'][locale], '',
                            '### '+('按键与基本操作' if zh else 'Controls and basics'), '']
                details += [f'{i}. {step}' for i, step in enumerate(guide['steps'][locale], 1)]
                details += ['', '### '+('屏幕操作树' if zh else 'Screen interaction tree'), '',
                            outline(guide['tree'][locale]), '']
        (args.output/f'index.{locale}.md').write_text('\n'.join(index)+'\n')
        (args.output/f'boards.{locale}.md').write_text('\n'.join(details)+'\n')
    print('Exported', len(rows), 'exact boards:', dict(counts), '; metadata files:', len(changed))


if __name__ == '__main__':
    main()
