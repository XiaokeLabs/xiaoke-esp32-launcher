"""Build-time App/Core compatibility checks. No firmware HAL or runtime dependency."""
import hashlib
import json
import os
import re
import struct
from pathlib import Path

IDENTITY_PREFIX = b'XIAOKE_APP_IDENTITY_V1:'


def check_image_digest(raw):
    """Check segment bounds, ESP checksum and the mandatory appended SHA256."""
    if len(raw) < 32 or not 1 <= raw[1] <= 16 or raw[23] != 1:
        raise ValueError('Missing ESP image segments/appended digest')
    end = 24
    checksum = 0xef
    for _ in range(raw[1]):
        if end+8 > len(raw):
            raise ValueError('Truncated ESP segment')
        length = struct.unpack_from('<I', raw, end+4)[0]
        end += 8
        if length > len(raw)-end:
            raise ValueError('Truncated ESP segment data')
        for byte in raw[end:end+length]:
            checksum ^= byte
        end += length
    digest_offset = (end+16) & ~15
    if (digest_offset+32 != len(raw) or raw[digest_offset-1] != checksum or
            hashlib.sha256(raw[:digest_offset]).digest() != raw[digest_offset:]):
        raise ValueError('ESP image checksum/digest/length mismatch')


def _json(path):
    return json.loads(Path(path).read_text(encoding='utf-8'))


def load_base_profile(app_root, name, catalog_path=None):
    root = Path(app_root).resolve()
    if not re.fullmatch(r'[a-z0-9][a-z0-9._-]{0,95}', name):
        raise ValueError('Invalid exact board variant')
    path = Path(catalog_path) if catalog_path else root/'xiaoke/base-boards.json'
    declaration = _json(root/'xiaoke/core-contract.json')
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != declaration['core_catalog_sha256']:
        raise ValueError('Core catalog export is stale or modified; synchronize it from Core')
    core = Path(os.environ.get('XIAOKE_CORE_ROOT', root.parent/'xiaoke-esp32-launcher'))
    if core.is_dir():
        if (core/'catalog/base-boards.json').read_bytes() != data:
            raise ValueError('App catalog differs from the current Core catalog')
        if _json(core/'contracts/sdk-lock.json')['commit'] != declaration['sdk_commit']:
            raise ValueError('App/Core SDK commits differ')
    lock = root/'xiaoke/contracts/sdk-lock.json'
    if not lock.exists():
        lock = root/'scripts/sdk-lock.json'
    if _json(lock)['commit'] != declaration['sdk_commit'] or declaration['protocol_version'] != 2:
        raise ValueError('App SDK/install contract differs from Core')
    catalog = json.loads(data)
    matches = [v for v in catalog['variants'] if v['name'] == name]
    if len(matches) != 1 or not matches[0].get('sdk_compatible', False):
        raise ValueError('Board is not an eligible exact Core variant: '+name)
    profile = dict(matches[0])
    if profile['target'] not in {'esp32','esp32s3','esp32c3','esp32c5','esp32c6','esp32p4','esp32s31'} or profile['flash_mb'] not in (4,8,16,32) or profile['psram'] not in {'none','quad','oct','hex'}:
        raise ValueError('Invalid exported hardware profile')
    revision = declaration.get('chip_revisions',{}).get(name)
    if not revision or not 0 <= revision['minimum'] <= revision['maximum'] <= 65535 or not revision['sdkconfig']:
        raise ValueError('Missing exact Core silicon revision; synchronize the hardware contract')
    profile['chip_revision'] = revision
    return profile


def check_port(port, profile):
    for key in ('name','target','flash_mb','psram','psram_mb','flash_mode'):
        if port.get(key) != profile.get(key):
            raise ValueError('App hardware differs from Core: '+key)


def check_config(config, profile, board_symbol=None):
    values = dict(line.split('=',1) for line in Path(config).read_text().splitlines()
                  if line.startswith('CONFIG_') and '=' in line)
    if values.get('CONFIG_IDF_TARGET') != json.dumps(profile['target']):
        raise ValueError('Configured target differs from the exact Core board')
    if values.get('CONFIG_ESPTOOLPY_FLASHSIZE') != json.dumps(str(profile['flash_mb'])+'MB'):
        raise ValueError('Configured Flash differs from the exact Core board')
    if profile.get('flash_mode') == 'opi' and any(values.get(key) != 'y' for key in (
            'CONFIG_ESPTOOLPY_OCT_FLASH', 'CONFIG_ESPTOOLPY_FLASHMODE_OPI',
            'CONFIG_ESPTOOLPY_FLASH_SAMPLE_MODE_DTR')):
        raise ValueError('Configured Flash must use Octal SPI in DTR mode')
    psram = 'none'
    if values.get('CONFIG_SPIRAM') == 'y':
        psram = next((mode for mode in ('quad','oct','hex')
                      if values.get('CONFIG_SPIRAM_MODE_'+mode.upper()) == 'y'), 'unknown')
    if psram != profile['psram']:
        raise ValueError('Configured PSRAM differs from the exact Core board')
    revision = profile['chip_revision']
    if (values.get('CONFIG_ESP_REV_MIN_FULL') != str(revision['minimum']) or
            values.get('CONFIG_ESP_REV_MAX_FULL') != str(revision['maximum'])):
        raise ValueError('Configured silicon revision range differs from Core')
    if board_symbol:
        selected = [k for k,v in values.items() if k.startswith('CONFIG_BOARD_TYPE_') and v == 'y']
        if selected != ['CONFIG_'+board_symbol]:
            raise ValueError('Configured native board identity differs from Core')
    return values


def check_image_identity(raw, profile, app_id):
    if raw.count(IDENTITY_PREFIX) != 1:
        raise ValueError('Missing or ambiguous compiled App board identity')
    start = raw.index(IDENTITY_PREFIX)+len(IDENTITY_PREFIX)
    end = raw.find(b'\0', start, start+512)
    if end < 0:
        raise ValueError('Truncated compiled App board identity')
    try:
        identity = json.loads(raw[start:end])
    except (ValueError, UnicodeError) as error:
        raise ValueError('Invalid compiled App board identity') from error
    expected = {'schema':1,'app':app_id,'board':profile['name'],'target':profile['target'],
                'flash':str(profile['flash_mb'])+'MB','psram':profile['psram'],
                'exit_gpio':profile['exit_gpio']}
    if identity != expected:
        raise ValueError('Compiled App identity differs from Core or package label')
    return identity


def check_image_revision(raw, profile):
    if len(raw) < 24:
        raise ValueError('Truncated ESP revision header')
    minimum, maximum = struct.unpack_from('<HH',raw,15)
    revision = profile['chip_revision']
    if (minimum,maximum) != (revision['minimum'],revision['maximum']):
        raise ValueError('Compiled App silicon revision range differs from Core')
    return {'minimum':minimum,'maximum':maximum}


def check_native_exit(source, profile):
    if profile['exit_gpio'] >= 0:
        return
    directory = Path(source)
    code = '\n'.join(p.read_text(errors='replace') for p in directory.glob('*.cc'))
    # The actual board owner must consume its native input, never attach a
    # second digital reader to an ADC/touch/RGB pin.
    if not any(token in code for token in ('xiaoke_return_to_base(', 'XiaokeTouchExit ', 'XiaokeAdcExitButton(')):
        raise ValueError('No native exit-to-Base implementation for '+profile['name'])
