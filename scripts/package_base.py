#!/usr/bin/env python3
"""Package the initial factory image and a Launcher-style Base update artifact."""
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'contracts'))
sys.path.insert(0, str(ROOT / 'scripts'))
from board_usage import usage
from package_ui_licenses import verify_embedded, package_sidecars
from artifact import launcher_image_identity, validate_image, validate_partition_table
from layout import partition_csv, base_update_source_csv, layout_id, capacities
from public_board_matrix import upstream_identities

TRANSITION_PROJECT_NAME = 'xiaoke_esp32_core'


def package(build, variant, target, flash_mb, factory_size=None, app_size_alignment=0x10000, language='en', deployment=None, hub_url=None, *, theme='light', output_dir=None, core_kind='both'):
    if core_kind not in ('factory', 'ota', 'both'):
        raise ValueError(f'Unsupported Core package: {core_kind}')
    if theme not in {'light', 'dark', 'mono'}:
        raise ValueError(f'Unsupported UI theme: {theme}')
    csv = partition_csv(flash_mb, factory_size)
    flash = json.loads((build / 'flasher_args.json').read_text())
    table = build / flash['partition-table']['file']
    validate_partition_table(table.read_bytes(), csv)
    raw = build / flash['app']['file']
    data = raw.read_bytes()
    subprocess.run([sys.executable, str(ROOT / 'scripts/generate_ascii_font.py'), '--check'], check=True)
    verify_embedded(data, ROOT)
    config = (build / 'sdkconfig').read_text()
    identity_setting = re.search(r'^CONFIG_XIAOKE_BASE_CODE=(.+)$', config, re.MULTILINE)
    if not identity_setting:
        raise ValueError('Build is missing the Hub base code')
    base_code = json.loads(identity_setting.group(1))
    ota_identity = launcher_image_identity(data, base_code)
    version, idf = validate_image(data, target, capacities(flash_mb, factory_size)['factory'],
                                 project_name=TRANSITION_PROJECT_NAME if ota_identity == 1 else None)
    if int(flash['app']['offset'], 0) != 0x20000:
        raise ValueError('Base factory flash offset differs from the install protocol')

    font_profile = build / 'esp-idf/main/language-font/ui-language-font.json'
    font_metadata = json.loads(font_profile.read_text())
    if font_metadata.get('languages') != [language] or font_metadata.get('locale_missing_glyphs'):
        raise ValueError('Firmware font profile differs from its selected complete language')
    for name, digest in font_metadata['generated_sha256'].items():
        if hashlib.sha256((font_profile.parent / name).read_bytes()).hexdigest() != digest:
            raise ValueError('Build-local language font changed after configuration')

    output = output_dir
    if output is None:
        output = ROOT / 'dist' / variant / f'{flash_mb}mb'
        if language != 'en': output = output / language
        if theme == 'dark': output = output / 'themes' / theme
        if deployment: output = output / 'deployments' / deployment
    output.mkdir(parents=True, exist_ok=True)
    factory = output / 'factory'
    identity = upstream_identities(ROOT).get(variant)
    board_metadata = ({'board_name': variant, 'board_type': identity['type'],
                       'board_identity_commit': identity['commit']} if identity else {})
    local_catalog = json.loads((ROOT / 'catalog/local-boards.json').read_text())
    local_board = next((row for row in local_catalog['variants'] if row['name'] == variant), None)
    launcher_name = 'XiaoKe Launcher'
    if local_board:
        launcher_name = f'小壳版 {launcher_name}'
        board_metadata['description'] = f"{local_board['display_name']}（{variant}）"
    if core_kind in ('ota', 'both'):
        shutil.copyfile(font_profile, output / 'font-profile.json')
        # OTA Base 更新也必须是合并源镜像：把同一个 raw Base 放到 app 源偏移，
        # 这样设备端可以复用 App 的 Range/动态分区安装器。
        merged = build / 'base-merged.bin'
        # Keep OTA sources consumable by legacy installers. This bookkeeping
        # factory is not written to the device; full recovery uses the new budget.
        app_offset = 0x220000
        source_csv = base_update_source_csv(flash_mb, len(data))
        source_file = build / 'base-update-source.csv'
        source_table = build / 'base-update-partition-table.bin'
        source_file.write_text(source_csv)
        idf_path = Path(os.environ['IDF_PATH'])
        subprocess.run([sys.executable, str(idf_path/'components/partition_table/gen_esp32part.py'),
                        '--flash-size', f'{flash_mb}MB', str(source_file), str(source_table)], check=True)
        validate_partition_table(source_table.read_bytes(), source_csv)
        source_app_size = next(int(line.split(',')[4], 0) for line in source_csv.splitlines() if line.startswith('app,'))
        pairs = []
        for offset, source in sorted((int(k, 0), v) for k, v in flash['flash_files'].items()):
            if offset == 0x20000:
                pairs.extend([hex(app_offset), str(build / source)])
            elif offset == 0x8000:
                pairs.extend([hex(offset), str(source_table)])
            else:
                pairs.extend([hex(offset), str(build / source)])
        subprocess.run([sys.executable, '-m', 'esptool', '--chip', target, 'merge-bin', '-o', str(merged),
                        '--flash-size', f'{flash_mb}MB', *pairs], check=True)
        merged_data = merged.read_bytes()
        if merged_data[app_offset:app_offset + len(data)] != data:
            raise ValueError('Merged Base bytes differ from the declared application digest')
        profile_path = ('' if language == 'en' else f'/{language}') + (
            '/themes/dark' if theme == 'dark' else '')
        manifest = {
            **board_metadata, 'base_code':base_code,
            'ota_identity': ota_identity,
            'schema_version': 2, 'language': language, 'languages': [language], 'theme': theme, 'themes': [theme], 'usage': usage(variant),
            'id': 'xiaoke-base', 'name': launcher_name, 'version': version,
            'supported_boards': [variant], 'target': target, 'layout_id': layout_id(source_csv),
            'factory_size': capacities(flash_mb, factory_size)['factory'],
            'bin_url': f'https://xiaoke.click/artifacts/base/{version}/{variant}/{flash_mb}mb{profile_path}/base.bin',
            'size': len(merged_data), 'sha256': hashlib.sha256(merged_data).hexdigest(),
            'install': {'app': {'source_offset': app_offset, 'image_size': len(data),
                                'partition_size': source_app_size,
                                'sha256': hashlib.sha256(data).hexdigest()}, 'partitions': []}}
        if ota_identity == 1:
            manifest['ota_cleanup'] = 1
        if flash_mb == 32:
            # OTA replaces the factory app, while full recovery installs the 32 MiB bootloader.
            manifest['min_flash_size'] = flash_mb << 20
        shutil.copyfile(merged, output / 'base.bin')
        if hub_url: manifest['hub_url'] = hub_url
        (output / 'base.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
        (output / 'partitions.csv').write_text(csv)
        (output / 'base-source-partitions.csv').write_text(source_csv)

    if core_kind in ('factory', 'both'):
        factory.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(font_profile, factory / 'font-profile.json')
        shutil.copyfile(raw, factory / 'factory.bin')
        # 首次刷写包仍保留 bootloader、初始分区表、otadata 和 factory。
        files = {}
        for address, source in flash['flash_files'].items():
            filename = Path(source).name
            shutil.copyfile(build / source, factory / filename)
            files[address] = filename
        flash['flash_files'] = files
        for key in ('app', 'partition-table', 'bootloader', 'otadata'):
            if key in flash and 'file' in flash[key]: flash[key]['file'] = Path(flash[key]['file']).name
        (factory / 'flasher_args.json').write_text(json.dumps(flash, indent=2) + '\n')
        # Web Serial 的恢复文件从 0 写到 Flash 尾部。FF 填充会清除旧动态表、
        # NVS 和应用残留，恢复结果与首次安装一致；不能误用 App 的合并源包。
        full = factory / 'full.bin'
        full_pairs = []
        for address, source in sorted(files.items(), key=lambda item: int(item[0], 0)):
            full_pairs.extend([address, str(factory / source)])
        subprocess.run([sys.executable, '-m', 'esptool', '--chip', target, 'merge-bin',
                        '-o', str(full), '--target-offset', '0', '--pad-to-size', f'{flash_mb}MB',
                        '--flash-size', f'{flash_mb}MB', *full_pairs], check=True)
        full_data = full.read_bytes()
        if len(full_data) != flash_mb * 0x100000:
            raise ValueError('Recovery full.bin must cover the complete Flash')
        recovery = {
            **board_metadata, 'base_code':base_code,
            'ota_identity': ota_identity,
            'schema_version': 2, 'language': language, 'languages': [language], 'theme': theme, 'themes': [theme], 'usage': usage(variant), 'id': 'xiaoke-recovery', 'name': f'{launcher_name} recovery',
            'version': version, 'supported_boards': [variant], 'target': target,
            'layout_id': layout_id(csv), 'size': len(full_data),
            'app_size_alignment':app_size_alignment, 'core_update_version':1,
            'factory_size':capacities(flash_mb,factory_size)['factory'],
            'factory_growth_reserve':0 if flash_mb==4 else 128*1024,
            'sha256': hashlib.sha256(full_data).hexdigest(),
            'recovery': {'full_image': True, 'flash_offset': 0, 'flash_size': len(full_data)}}
        if hub_url: recovery['hub_url'] = hub_url
        (factory / 'recovery.json').write_text(json.dumps(recovery, ensure_ascii=False, indent=2) + '\n')
    (output / 'build.json').write_text(json.dumps({'variant': variant, 'target': target, 'idf': idf, 'language': language, 'theme': theme,
        'layout_id': layout_id(csv), 'hardware_verified': False}, indent=2) + '\n')
    package_sidecars(ROOT, output, core_kind)
    return output
