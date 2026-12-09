#!/usr/bin/env python3
"""Check real Core recovery/OTA artifacts and both legacy/new target geometries.

Run in the locked IDF environment. This does not access Hub or flash a device.
Allocation checks use an otherwise empty pool; installed Apps may need removal.
"""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'contracts'))
from artifact import validate_image, validate_partition_table
from layout import recommended_factory_size
from sdk import verify_sdk
from verify_voice_packages import verify
from verify_app_compatibility import compile_gate


def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('variants', nargs='*')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    sdk = Path(os.environ['IDF_PATH'])
    sdk_commit = verify_sdk(sdk)
    module_path = sdk/'components/partition_table/gen_esp32part.py'
    spec = importlib.util.spec_from_file_location('locked_idf_partition_parser', module_path)
    official = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(official)
    catalog = {v['name']: v for v in json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']}
    names = args.variants or list(catalog)
    if len(names) != len(set(names)) or not set(names) <= set(catalog):
        parser.error('Choose unique exact Core variants')
    budgets = json.loads((ROOT/'catalog/factory-budgets.json').read_text())['variants']
    version = re.search(r'set\(PROJECT_VER "([^"]+)"\)', (ROOT/'CMakeLists.txt').read_text()).group(1)
    results = verify(names)
    with tempfile.TemporaryDirectory(prefix='xiaoke-core-ota-') as temporary:
        folder = Path(temporary)
        gate = compile_gate(folder)
        for row in results:
            name = row['variant']; profile = catalog[name]; budget = budgets[name]
            directory = ROOT/'dist'/name/f"{profile['flash_mb']}mb"
            build = ROOT/'build/idf-6.1'/name/f"{profile['flash_mb']}mb"
            evidence = json.loads((build/'base-build.json').read_text())
            recovery = json.loads((directory/'factory/recovery.json').read_text())
            meta = json.loads((directory/'base.json').read_text())
            source = (directory/'base.bin').read_bytes()
            raw = source[meta['install']['app']['source_offset']:][:meta['install']['app']['image_size']]
            raw_version, _ = validate_image(raw, profile['target'], row['factory_size'])
            assert raw_version == meta['version'] == recovery['version'] == version, name
            assert meta['id'] == 'xiaoke-base' and meta['install']['partitions'] == [], name
            assert evidence['core_update_version'] == recovery['core_update_version'] == 1, name
            assert evidence['factory_budget'] == budget, name
            assert evidence['factory_size'] == recovery['factory_size'] == row['factory_size'] == budget['factory_size'], name
            reserve = 0 if profile['flash_mb'] == 4 else 128*1024
            assert evidence['factory_growth_reserve'] == recovery['factory_growth_reserve'] == reserve, name
            assert len(raw) + reserve <= row['factory_size'], name
            assert recommended_factory_size(len(raw), profile['flash_mb'], row['factory_size']) == row['factory_size'], name
            source_csv = (directory/'base-source-partitions.csv').read_bytes()
            assert sha(source_csv) == meta['layout_id'], name
            validate_partition_table(source[0x8000:0x9000], source_csv.decode())
            table = official.PartitionTable.from_binary(source[0x8000:0x9000])
            table.verify()
            source_factory = next(p for p in table if p.name == 'factory')
            assert source_factory.offset == 0x20000 and source_factory.size == 0x200000, name
            assert meta['install']['app']['source_offset'] == 0x220000, name
            full = (directory/'factory/full.bin').read_bytes()
            official.PartitionTable.from_binary(full[0x8000:0x9000]).verify()
            index = folder/'ota.json'; index.write_text(json.dumps({'version': 2, 'base': meta}))
            source_table = folder/'source.bin'; source_table.write_bytes(source[0x8000:0x9000])
            alignment = evidence['app_size_alignment']
            def run(factory, align, board=name, target=profile['target'], accepted=1):
                subprocess.run([str(gate),str(index),board,target,str(profile['flash_mb']*0x100000),
                    str(accepted),str(factory),str(align),str(source_table),meta['sha256'],
                    meta['base_code'],meta['language'],meta['theme']],check=True,stdout=subprocess.DEVNULL)
            run(row['factory_size'], alignment)
            # Older Core required its source factory to equal the live 2MiB
            # factory. Preserve that exact envelope and its 64KiB allocation.
            run(0x200000, 0x10000)
            run(row['factory_size'], alignment, board='wrong-board', accepted=0)
            run(row['factory_size'], alignment, target='esp32c3' if profile['target']!='esp32c3' else 'esp32s3', accepted=0)
            row.update(core_version=version,core_update_version=1,factory_growth_reserve=reserve,
                factory_headroom=row['factory_size']-len(raw),source_layout_sha256=meta['layout_id'],
                current_target_source_and_allocation_checked=True,legacy_2m_envelope_and_allocation_checked=True,
                sdk_partition_md5_checked=True,temporary_slot_bytes=(len(raw)+alignment-1)&~(alignment-1),
                build_evidence_sha256=sha((build/'base-build.json').read_bytes()))
        # Ensure the actual locked SDK reader rejects a damaged checksum.
        damaged = bytearray(source_table.read_bytes())
        marker = damaged.index(official.MD5_PARTITION_BEGIN)
        damaged[marker+16] ^= 1
        try:
            official.PartitionTable.from_binary(bytes(damaged))
        except official.InputError:
            pass
        else:
            raise AssertionError('Official SDK accepted damaged partition MD5')
    report = {'schema_version':1,'sdk_commit':sdk_commit,'core_version':version,'packages':results,
        'factory_policy_sha256':sha((ROOT/'catalog/factory-budgets.json').read_bytes()),
        'checks':['actual recovery/raw/merged digests and image match','frozen readable factory tier and initial growth reserve',
                  'locked SDK source/recovery partition MD5 validation and damaged-MD5 rejection',
                  'production manifest and source geometry for current factory and legacy 2MiB factory',
                  'production empty-pool temporary OTA allocation','wrong-board and wrong-target rejection'],
        'allocation_scope':'Otherwise empty dynamic pool; no automatic App deletion and no claim that an occupied device always has OTA space',
        'hardware_verified':False,'live_cloud_verified':False,'flashed':False,'hub_modified':False}
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print('Verified',len(results),'Core recovery/OTA packages and current/legacy source envelopes')


if __name__ == '__main__':
    main()
