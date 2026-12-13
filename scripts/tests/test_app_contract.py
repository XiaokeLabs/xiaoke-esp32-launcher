"""Reject mislabeled, stale and incompatible App builds before publishing."""
import hashlib
import json
import os
from pathlib import Path
import sys
import struct
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'contracts'))
from app_contract import (IDENTITY_PREFIX, check_config, check_image_identity,
                          check_native_exit, check_port, load_base_profile, check_image_digest, check_image_revision)


class AppContractTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)/'app'
        (self.root/'xiaoke/contracts').mkdir(parents=True)
        self.profile = {'name':'test-board', 'target':'esp32s3', 'flash_mb':16,
                        'psram':'oct', 'exit_gpio':0, 'sdk_compatible':True,
                        'chip_revision':{'minimum':0,'maximum':99,'sdkconfig':['CONFIG_ESP32S3_REV_MIN_0=y']}}
        self.catalog = self.root/'xiaoke/base-boards.json'
        self.catalog.write_text(json.dumps({'variants':[self.profile]}))
        self.declaration = self.root/'xiaoke/core-contract.json'
        self.declaration.write_text(json.dumps({
            'core_catalog_sha256':hashlib.sha256(self.catalog.read_bytes()).hexdigest(),
            'sdk_commit':'locked-sdk', 'protocol_version':2,
            'chip_revisions':{'test-board':self.profile['chip_revision']}}))
        self.lock = self.root/'xiaoke/contracts/sdk-lock.json'
        self.lock.write_text(json.dumps({'commit':'locked-sdk'}))
        self.environment = patch.dict(os.environ, {'XIAOKE_CORE_ROOT':str(self.root.parent/'missing-core')})
        self.environment.start()
        self.addCleanup(self.environment.stop)

    def test_export_provenance_and_exact_subset(self):
        self.assertEqual(load_base_profile(self.root,'test-board'),self.profile)
        for name in ('other-board','../test-board','TEST-BOARD','test-board/extra'):
            with self.subTest(name=name), self.assertRaises(ValueError):
                load_base_profile(self.root,name)
        self.catalog.write_bytes(self.catalog.read_bytes()+b' ')
        with self.assertRaisesRegex(ValueError,'stale or modified'):
            load_base_profile(self.root,'test-board')

    def test_current_core_and_sdk_cannot_drift(self):
        core=self.root.parent/'missing-core'
        (core/'catalog').mkdir(parents=True)
        (core/'contracts').mkdir()
        (core/'catalog/base-boards.json').write_bytes(self.catalog.read_bytes())
        (core/'contracts/sdk-lock.json').write_bytes(self.lock.read_bytes())
        self.assertEqual(load_base_profile(self.root,'test-board'),self.profile)
        self.lock.write_text('{"commit":"old-sdk"}')
        with self.assertRaisesRegex(ValueError,'SDK/install'):
            load_base_profile(self.root,'test-board')
        self.lock.write_text('{"commit":"locked-sdk"}')
        (core/'contracts/sdk-lock.json').write_text('{"commit":"new-sdk"}')
        with self.assertRaisesRegex(ValueError,'SDK commits'):
            load_base_profile(self.root,'test-board')
        (core/'catalog/base-boards.json').write_text('{}')
        with self.assertRaisesRegex(ValueError,'current Core'):
            load_base_profile(self.root,'test-board')

    def test_hardware_and_effective_config_are_exact(self):
        check_port(self.profile,self.profile)
        for key,value in [('name','other'),('target','esp32c3'),('flash_mb',8),('psram','quad')]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                check_port({**self.profile,key:value},self.profile)
        config=self.root/'config'
        text=('CONFIG_IDF_TARGET="esp32s3"\nCONFIG_ESPTOOLPY_FLASHSIZE="16MB"\n'
              'CONFIG_SPIRAM=y\nCONFIG_SPIRAM_MODE_OCT=y\nCONFIG_BOARD_TYPE_TEST=y\n'
              'CONFIG_ESP_REV_MIN_FULL=0\nCONFIG_ESP_REV_MAX_FULL=99\n')
        config.write_text(text)
        check_config(config,self.profile,'BOARD_TYPE_TEST')
        for broken in (text.replace('esp32s3','esp32s31'),text.replace('16MB','8MB'),
                       text.replace('MODE_OCT','MODE_QUAD'),text.replace('CONFIG_SPIRAM=y',''),
                       text+'CONFIG_BOARD_TYPE_OTHER=y\n',text.replace('MIN_FULL=0','MIN_FULL=301')):
            config.write_text(broken)
            with self.assertRaises(ValueError):check_config(config,self.profile,'BOARD_TYPE_TEST')

    def test_compiled_identity_prevents_same_chip_relabeling(self):
        identity={'schema':1,'app':'test-app','board':'test-board','target':'esp32s3',
                  'flash':'16MB','psram':'oct','exit_gpio':0}
        raw=IDENTITY_PREFIX+json.dumps(identity).encode()+b'\0'
        self.assertEqual(check_image_identity(raw,self.profile,'test-app'),identity)
        for broken in (b'',raw+raw,raw[:-1],raw.replace(b'test-board',b'other-board'),
                       raw.replace(b'test-app',b'other-app'),raw.replace(b'"oct"',b'"quad"'),
                       IDENTITY_PREFIX+b'{oops}\0'):
            with self.assertRaises(ValueError):check_image_identity(broken,self.profile,'test-app')

    def test_adc_and_touch_boards_need_a_native_reboot_handler(self):
        check_native_exit(self.root,self.profile)
        native={**self.profile,'exit_gpio':-1}
        with self.assertRaises(ValueError):check_native_exit(self.root,native)
        (self.root/'board.cc').write_text('xiaoke_return_to_base()')
        with self.assertRaises(ValueError):check_native_exit(self.root,native)
        for owner in ('XiaokeAdcExitButton(config)','XiaokeTouchExit hold','esp_restart()'):
            (self.root/'board.cc').write_text(owner)
            check_native_exit(self.root,native)

    def test_corrupt_truncated_or_unsigned_images_are_rejected(self):
        raw=bytearray(64)
        raw[0]=0xe9
        raw[1]=1
        raw[23]=1
        struct.pack_into('<HH',raw,15,0,99)
        struct.pack_into('<II',raw,24,0x3c000020,8)
        raw[32:40]=b'firmware'
        checksum=0xef
        for byte in raw[32:40]:checksum^=byte
        raw=raw[:48]
        raw[-1]=checksum
        raw+=hashlib.sha256(raw).digest()
        check_image_digest(raw)
        check_image_revision(raw,self.profile)
        mismatch=bytearray(raw)
        struct.pack_into('<HH',mismatch,15,301,399)
        with self.assertRaisesRegex(ValueError,'silicon revision'):
            check_image_revision(mismatch,self.profile)
        for offset in (1,23,28,32,47,60):
            broken=bytearray(raw)
            broken[offset]^=1
            with self.subTest(offset=offset),self.assertRaises(ValueError):check_image_digest(broken)
        for broken in (raw[:-1],raw+b'extra',raw[:25]):
            with self.assertRaises(ValueError):check_image_digest(broken)

    def test_exported_checks_are_byte_identical(self):
        source=(ROOT/'contracts/app_contract.py').read_bytes()
        paths={'xiaoke-nes-app':'scripts/app_contract.py',
               'xiaoke-arcade-app':'scripts/app_contract.py'}
        for app,path in paths.items():
            sibling=ROOT.parent/app/path
            if sibling.exists():self.assertEqual(source,sibling.read_bytes(),app)


if __name__=='__main__':unittest.main()
