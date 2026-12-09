import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'contracts'))
from layout import partition_csv, base_update_source_csv, layout_id, capacities, UPSTREAM_COMMIT
from artifact import validate_image, validate_partition_table, TYPES, SUBTYPES
spec_matrix = importlib.util.spec_from_file_location(
    'base_board_matrix', ROOT/'scripts/validate_base_board_matrix.py')
base_board_matrix = importlib.util.module_from_spec(spec_matrix)
spec_matrix.loader.exec_module(base_board_matrix)


def table_binary(csv):
    data = b''
    for row in csv.splitlines():
        if row.startswith('#'): continue
        name, kind, sub, offset, size, flags = row.split(',')
        data += struct.pack('<HBBII16sI',0x50aa,TYPES[kind],SUBTYPES[sub],int(offset,0),int(size,0),name.encode(),0)
    return data + b'\xff'*32


def image():
    data = bytearray(512)
    data[0] = 0xe9
    struct.pack_into('<H',data,12,9)
    struct.pack_into('<I',data,32,0xabcd5432)
    data[48:53] = b'1.0.0'
    data[144:150] = b'v6.1.0'
    return data


class ContractTests(unittest.TestCase):
    def test_every_base_variant_has_screen_input_network_and_ui_contract(self):
        self.assertEqual(base_board_matrix.validate(), [])

    def test_mismatched_board_memory_and_exit_contracts_are_rejected(self):
        # 清单用于 App 构建；Flash 或退出键与真实端口不一致时必须在构建前失败。
        # 在临时目录模拟清单损坏，不修改当前板卡源码/生成物。
        catalog = json.loads((ROOT/'catalog/base-boards.json').read_text())
        entry = catalog['variants'][0]
        adapter = json.loads((ROOT/'main/boards/adapters.json').read_text())[entry['name']]
        source = ROOT/'main/boards'/adapter['directory']
        port = json.loads((source/'port.json').read_text())
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root/'catalog').mkdir()
            board = root/'main/boards'/adapter['directory']
            board.mkdir(parents=True)
            (root/'catalog/base-boards.json').write_text(json.dumps({'variants': [entry]}))
            (root/'main/boards/adapters.json').write_text(json.dumps({entry['name']: adapter}))
            for name in ('base_board.cc', 'board_config.h', 'board.cmake', 'sdkconfig.defaults'):
                (board/name).touch()
            target = board/'port.json'
            with patch.object(base_board_matrix, 'ROOT', root):
                target.write_text(json.dumps(port))
                self.assertEqual(base_board_matrix.validate(), [])
                for section, key, value in (
                        ('memory', 'flash_mb', 32), ('memory', 'psram', 'none'),
                        ('controls', 'exit_gpio', 54), ('screen', 'safe_inset_px', -1),
                        ('screen', 'safe_inset_px', 10000), ('screen', 'safe_inset_px', '48')):
                    with self.subTest(section=section, key=key):
                        broken = json.loads(json.dumps(port))
                        broken[section][key] = value
                        target.write_text(json.dumps(broken))
                        self.assertTrue(base_board_matrix.validate())
                broken = json.loads(json.dumps(port))
                broken['variants'] = []
                target.write_text(json.dumps(broken))
                self.assertTrue(base_board_matrix.validate())

                # 无独立 GPIO 的板必须提供原生退出途径，不能用 -1 静默取消退出。
                entry['exit_gpio'] = -1
                (root/'catalog/base-boards.json').write_text(json.dumps({'variants': [entry]}))
                native = json.loads(json.dumps(port))
                native['controls']['exit_gpio'] = -1
                native['controls']['navigation'] = ['touch']
                target.write_text(json.dumps(native))
                self.assertTrue(base_board_matrix.validate())
                native['controls']['exit_method'] = 'touch-hold-3s'
                target.write_text(json.dumps(native))
                self.assertEqual(base_board_matrix.validate(), [])
                native['controls']['navigation'] = ['buttons']
                target.write_text(json.dumps(native))
                self.assertTrue(base_board_matrix.validate())
                native['controls']['exit_method'] = 'adc-ok-hold-3s'
                target.write_text(json.dumps(native))
                self.assertTrue(base_board_matrix.validate())
                native['controls']['navigation'] = ['adc-keys']
                target.write_text(json.dumps(native))
                self.assertEqual(base_board_matrix.validate(), [])
                for method, capability in (('adc-set-hold-3s', 'adc-keys'),
                                           ('expander-key-hold-3s', 'expander-keys'),
                                           ('head-touch-hold-3s', 'head-touch')):
                    native['controls']['exit_method'] = method
                    native['controls']['navigation'] = [capability]
                    target.write_text(json.dumps(native))
                    self.assertEqual(base_board_matrix.validate(), [])
                    native['controls']['navigation'] = ['buttons']
                    target.write_text(json.dumps(native))
                    self.assertTrue(base_board_matrix.validate())
                native['controls']['exit_method'] = 'unknown'
                target.write_text(json.dumps(native))
                self.assertTrue(base_board_matrix.validate())

    def test_base_update_can_outgrow_initial_app_placeholder(self):
        # 4MB 板上 factory 固定 2MiB，初始 app 仅 1MiB；Base 更新仍可
        # 使用完整动态池，不能在源表里宣称镜像位于一个装不下它的分区。
        initial = partition_csv(4)
        for image_size in (512, 0x100001, 0x1e0000):
            source = base_update_source_csv(4, image_size)
            rows = [s for s in source.splitlines() if s.startswith('app,')]
            size = int(rows[0].split(',')[4], 0)
            self.assertGreaterEqual(size, image_size)
            self.assertEqual(size % 0x10000, 0)
            self.assertEqual([s for s in source.splitlines() if not s.startswith('app,')],
                             [s for s in initial.splitlines() if not s.startswith('app,')])
        self.assertEqual(initial, partition_csv(4))
        for size in (0, -1, 0x1e0001):
            with self.assertRaises(ValueError): base_update_source_csv(4, size)

    def test_all_layouts_are_aligned_disjoint_and_fit_flash(self):
        for flash in (4,8,16,32):
            with self.subTest(flash=flash):
                csv=partition_csv(flash)
                end=0x9000
                for row in csv.splitlines():
                    if row.startswith('#'): continue
                    name,kind,sub,start,size,_=row.split(',')
                    start,size=int(start,0),int(size,0)
                    self.assertGreaterEqual(start,end)
                    self.assertEqual(start % (0x10000 if kind=='app' else 4096),0)
                    self.assertEqual(size%4096,0)
                    end=start+size
                self.assertLessEqual(end,flash*0x100000)
                self.assertEqual(capacities(flash)["dynamic_end"], flash*0x100000)
                self.assertGreater(capacities(flash)["dynamic_end"] - end, 0)
                self.assertIn('app,app,ota_0,',csv)
                validate_partition_table(table_binary(csv),csv)
                self.assertEqual(layout_id(csv),hashlib.sha256(csv.encode()).hexdigest())
        self.assertEqual((ROOT/'partitions.csv').read_text(),partition_csv(16))
        with self.assertRaises(ValueError): partition_csv(2)

    def test_effective_table_mismatch_is_rejected(self):
        csv=partition_csv(16)
        for data in (table_binary(partition_csv(8)),bytes(512),table_binary(csv)[:-64]):
            with self.assertRaises(ValueError): validate_partition_table(data,csv)

    def test_wrong_chip_merged_sdk_and_capacity_are_rejected(self):
        self.assertEqual(validate_image(image(),'esp32s3',512),('1.0.0','v6.1.0'))
        for mutation in ('chip','descriptor','sdk','merged','size'):
            with self.subTest(mutation=mutation):
                data=image(); limit=512
                if mutation=='chip': data[12]=5
                if mutation=='descriptor': data[32]=0
                if mutation=='sdk': data[147]=ord('0')
                if mutation=='merged': data=b'\xff'*512+data
                if mutation=='size': limit=511
                with self.assertRaises(ValueError): validate_image(data,'esp32s3',limit)

    def test_s31_official_sdk_version_forms(self):
        for sdk in ('v6.1', 'v6.1-12-g9a97f6c5', 'v6.1.0'):
            data = bytearray(image())
            struct.pack_into('<H', data, 12, 0x20)
            data[144:176] = sdk.encode().ljust(32, b'\0')
            self.assertEqual(validate_image(data, 'esp32s31', 512)[1], sdk)
        data[144:176] = b'v6.0.3'.ljust(32, b'\0')
        with self.assertRaises(ValueError):
            validate_image(data, 'esp32s31', 512)

    def test_upstream_catalog_and_real_adapter_boundary(self):
        upstream=json.loads((ROOT/'catalog/xiaozhi-boards.json').read_text())
        self.assertEqual(upstream['upstream_commit'],UPSTREAM_COMMIT)
        self.assertEqual(len(upstream['variants']),200)
        self.assertEqual(len({v['board'] for v in upstream['variants']}),165)
        self.assertEqual(len({v['name'] for v in upstream['variants']}),200)
        self.assertEqual(sum(v['sdk_compatible'] for v in upstream['variants']),200)
        c=json.loads((ROOT/'catalog/base-boards.json').read_text())
        base_names={v['name'] for v in c['variants']}
        self.assertTrue(base_names)
        self.assertTrue(all(v['status'] in ('implemented', 'verified') and v['display'] and v['input'] and v['network']
                            and v.get('sdk_compatible', True) for v in c['variants']))
        adapters=json.loads((ROOT/'main/boards/adapters.json').read_text())
        self.assertEqual(base_names,set(adapters))
        for v in c['variants']:
            self.assertTrue((ROOT/'main/boards'/adapters[v['name']]['directory']/'board_config.h').is_file())
        # The implementation catalog records actual adapters, not hardware
        # certification. New ports never need a Hub/model-name whitelist.
        upstream_by_name={v['name']:v for v in upstream['variants']+upstream.get('local_variants',[])}
        self.assertTrue(base_names <= set(upstream_by_name))
        self.assertTrue(all(upstream_by_name[name].get('sdk_compatible', False) for name in base_names))
        for name, adapter in adapters.items():
            self.assertEqual('CONFIG_'+adapter['kconfig'], upstream_by_name[name]['config'], name)


if __name__=='__main__': unittest.main()
