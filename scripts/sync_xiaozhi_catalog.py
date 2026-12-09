#!/usr/bin/env python3
"""Read the pinned upstream board matrix. Catalog presence never means ported/tested."""
import argparse
import hashlib
import shutil
import importlib.util
import json
from pathlib import Path
import os
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "contracts"))
from layout import UPSTREAM_COMMIT, IDF_VERSION
from sdk import LOCK


def collect(upstream):
    sha = subprocess.check_output(["git", "-C", str(upstream), "rev-parse", "HEAD"], text=True).strip()
    if sha != UPSTREAM_COMMIT:
        raise ValueError(f"Expected upstream {UPSTREAM_COMMIT}, got {sha}; review and update the lock first")
    spec = importlib.util.spec_from_file_location("xiaozhi_build", upstream / "scripts/build.py")
    module = importlib.util.module_from_spec(spec)
    previous_cwd = Path.cwd()
    try:
        spec.loader.exec_module(module)  # Upstream build.py selects its own working directory.
        eligible = module._collect_variants(idf_version=tuple(map(int, IDF_VERSION.split("."))))
        all_variants = module._collect_variants(idf_version=(6, 1, 0))
    finally:
        os.chdir(previous_cwd)
    ids = {(v['board'], v['name']) for v in eligible}
    adapters = json.loads((ROOT / 'main/boards/adapters.json').read_text())
    result = []
    for v in all_variants:
        entry = {key: v[key] for key in ('board', 'name', 'type', 'target', 'config', 'full_name')}
        entry['sdk_compatible'] = (v['board'], v['name']) in ids
        entry['base_adapter'] = adapters.get(v['name'])
        entry['status'] = 'adapter_available' if entry['base_adapter'] else 'needs_base_port'
        if not entry['sdk_compatible']:
            entry['status'] = 'blocked_sdk_requirement'
        entry['hardware_verified'] = False
        result.append(entry)
    # Keep the locked upstream inventory intact. User-reviewed hardware
    # variants have a separate namespace/provenance and cannot shadow it.
    local_path = ROOT/'catalog/local-boards.json'
    local_variants = []
    if local_path.is_file():
        local = json.loads(local_path.read_text())
        if local.get('schema_version') != 1 or local.get('upstream_commit') != sha:
            raise ValueError('Local hardware variants belong to another upstream baseline')
        known = {v['name']:v for v in result}
        for entry in local['variants']:
            name = entry['name']; parent = known.get(entry.get('parent_upstream_variant'))
            if (name in known or any(v['name']==name for v in local_variants) or not parent
                    or entry.get('source_kind') != 'local_user_hardware'
                    or entry['target'] != parent['target'] or name not in adapters
                    or entry.get('config') != 'CONFIG_'+adapters[name]['kconfig']):
                raise ValueError('Invalid or shadowed local hardware identity: '+name)
            local_variants.append({**entry, 'sdk_compatible':parent['sdk_compatible'],
                'base_adapter':adapters[name], 'status':'adapter_available', 'hardware_verified':False})
    return {'schema_version': 1, 'source': 'https://github.com/78/xiaozhi-esp32',
            'upstream_commit': sha, 'idf_version': IDF_VERSION, 'sdk_commit': LOCK['commit'],
            'board_count': len({v['board'] for v in result}), 'variant_count': len(result),
            'idf_compatible_variant_count': len(eligible), 'variants': result,
            'local_variants':local_variants, 'local_variant_count':len(local_variants)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('upstream', nargs='?', type=Path)
    parser.add_argument('--from-catalog', type=Path,
                        help='Reuse a generated upstream catalog for the locked SDK and upstream commits')
    parser.add_argument('--output', type=Path, default=ROOT / 'catalog/xiaozhi-boards.json')
    parser.add_argument('--app-root', type=Path, action='append',
                        help='Export the Core matrix into an App checkout; repeat for Xiaozhi/NES/Arcade repos')
    parser.add_argument('--new-board', action='append', default=[],
                        help='Extend existing exports with freshly built boards and preserve verified, unchanged entries')
    args = parser.parse_args()
    if bool(args.upstream) == bool(args.from_catalog):
        parser.error('Select an upstream checkout or --from-catalog')
    if args.new_board and not args.app_root:
        parser.error('--new-board requires existing App exports')
    if args.from_catalog:
        result = json.loads(args.from_catalog.read_text())
        if (result.get('schema_version'), result.get('upstream_commit'), result.get('sdk_commit'),
                result.get('idf_version')) != (1, UPSTREAM_COMMIT, LOCK['commit'], IDF_VERSION):
            parser.error('Generated upstream catalog does not match the locks')
    else:
        result = collect(args.upstream.resolve())
    revisions = {}
    recovery_layouts = {}
    display_profiles = {}
    adapters = json.loads((ROOT/"main/boards/adapters.json").read_text())
    base_data = (ROOT/'catalog/base-boards.json').read_bytes()
    previous = {}
    if args.app_root:
        base = json.loads(base_data)
        supported = {row['name'] for row in result['variants'] + result['local_variants']
                     if row['sdk_compatible']}
        if {row['name'] for row in base['variants']} - supported:
            parser.error('Generated upstream catalog is missing an exact Core variant')
        new = set(args.new_board)
        unchanged = {v['name']: v for v in base['variants'] if v['name'] not in new}
        if new - {v['name'] for v in base['variants']}:
            parser.error('--new-board must name an exact Core board')
        for app_root in args.app_root:
            app_config = app_root/'xiaoke'
            if not app_config.is_dir():
                parser.error(f'--app-root must contain a xiaoke/ catalog directory: {app_root}')
            if not new:
                continue
            old_data = (app_config/'base-boards.json').read_bytes()
            old = json.loads(old_data)
            contract = json.loads((app_config/'core-contract.json').read_text())
            if (contract['core_catalog_sha256'] != hashlib.sha256(old_data).hexdigest()
                    or contract['sdk_commit'] != LOCK['commit'] or contract['upstream_commit'] != UPSTREAM_COMMIT
                    or {v['name']: v for v in old['variants'] if v['name'] not in new} != unchanged):
                parser.error(f'Existing export differs outside --new-board: {app_root}')
            for key in ('chip_revisions', 'recovery_layouts', 'display_profiles'):
                if set(contract[key]) - new != set(unchanged):
                    parser.error(f'Existing {key} evidence is incomplete: {app_root}')
            previous[app_root] = contract
        for variant in base['variants']:
            if new and variant['name'] not in new:
                continue
            port=json.loads((ROOT/'main/boards'/adapters[variant['name']]['directory']/'port.json').read_text())
            display_profiles[variant['name']]={**port['screen'],**port.get('screen_variants',{}).get(variant['name'],{})}

            directory = ROOT/'build/idf-6.1'/variant['name']/f"{variant['flash_mb']}mb"
            evidence = json.loads((directory/'base-build.json').read_text())
            if not evidence.get('firmware_built') or evidence.get('sdk_commit') != LOCK['commit']:
                parser.error('Build the current Core variant before exporting its hardware contract: '+variant['name'])
            text = (directory/'sdkconfig').read_text()
            options = dict(line.split('=',1) for line in text.splitlines() if line.startswith('CONFIG_') and '=' in line)
            prefix = 'CONFIG_'+variant['target'].upper()+'_REV_MIN_'
            selected = [key+'=y' for key,value in options.items() if key.startswith(prefix) and key[len(prefix):].isdigit() and value=='y']
            selector = 'CONFIG_'+variant['target'].upper()+'_SELECTS_REV_LESS_V3'
            if selector in options or '# '+selector+' is not set' in text:
                selected.insert(0,selector+'='+options.get(selector,'n'))
            if not selected:
                parser.error('Missing exact silicon revision choice: '+variant['name'])
            revisions[variant['name']] = {'minimum':int(options['CONFIG_ESP_REV_MIN_FULL']),
                'maximum':int(options['CONFIG_ESP_REV_MAX_FULL']),'sdkconfig':selected}
            artifact=ROOT/'dist'/variant['name']/f"{variant['flash_mb']}mb"
            csv=(artifact/'partitions.csv').read_bytes()
            recovery=json.loads((artifact/'factory/recovery.json').read_text())
            if hashlib.sha256(csv).hexdigest()!=recovery['layout_id'] or recovery['supported_boards']!=[variant['name']]:
                parser.error('Invalid recovery layout evidence: '+variant['name'])
            factory=next(line.split(',') for line in csv.decode().splitlines() if line.startswith('factory,'))
            offset,size=int(factory[3],0),int(factory[4],0)
            if offset!=0x20000 or not 0x100000<=size<=0x200000 or size%0x10000:
                parser.error('Invalid protected factory boundary: '+variant['name'])
            recovery_layouts[variant['name']]={'factory_offset':offset,'factory_size':size,
                'layout_id':recovery['layout_id'],'recovery_sha256':recovery['sha256'],
                'app_size_alignment':evidence.get('app_size_alignment',0x10000),
                'source_envelope_version':evidence.get('source_envelope_version',1),
                'core_update_version':evidence.get('core_update_version',0),
                'factory_growth_reserve':evidence.get('factory_growth_reserve',0)}
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n')
    for app_root in args.app_root or []:
        app_config = app_root/'xiaoke'
        if (app_config/'build_app.py').is_file():
            (app_config/'boards.json').write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n')
        (app_config/'base-boards.json').write_bytes(base_data)
        old = previous.get(app_root, {})
        (app_config/'core-contract.json').write_text(json.dumps({
            'schema_version':1,'core_catalog_sha256':hashlib.sha256(base_data).hexdigest(),
            'protocol_version':2,'sdk_commit':LOCK['commit'],
            'upstream_commit':UPSTREAM_COMMIT,
            'chip_revisions': {**old.get('chip_revisions', {}), **revisions},
            'recovery_layouts': {**old.get('recovery_layouts', {}), **recovery_layouts},
            'display_profiles': {**old.get('display_profiles', {}), **display_profiles}},indent=2)+'\n')
        destination=app_config/'contracts/app_contract.py' if (app_config/'build_app.py').is_file() else app_root/'scripts/app_contract.py'
        destination.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(ROOT/'contracts/app_contract.py',destination)
    print(f"Catalog: {result['board_count']} boards / {result['variant_count']} variants, "
          f"{result['idf_compatible_variant_count']} eligible for IDF {IDF_VERSION}; "
          f"{result['local_variant_count']} separately reviewed local variants")

if __name__ == '__main__':
    main()
