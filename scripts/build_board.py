#!/usr/bin/env python3
"""Build one Base variant from the pinned upstream board catalog."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import ssl
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'contracts'))
from layout import partition_csv, layout_id, IDF_VERSION, FACTORY_GROWTH_RESERVE
from sdk import verify_sdk

LANGUAGE_SYMBOLS = {
    'en': 'EN', 'zh-CN': 'ZH_CN', 'ja': 'JA', 'zh-TW': 'ZH_TW', 'ko': 'KO',
    'de': 'DE', 'fr': 'FR', 'es': 'ES', 'pt-BR': 'PT_BR', 'ru': 'RU',
}


def board_screen(name, adapter, port=None):
    if port is None:
        port = json.loads((ROOT / 'main/boards' / adapter['directory'] / 'port.json').read_text())
    screen = {**port['screen'], **port.get('screen_variants', {}).get(name, {})}
    screen.setdefault('monochrome', screen['driver'] == 'ssd1306')
    return screen


def board_themes(name, adapter):
    return ('mono',) if board_screen(name, adapter)['monochrome'] else ('light', 'dark')


def release_version(value):
    # esp_app_desc_t reserves 32 bytes including the terminating NUL.
    if len(value) > 31 or not re.fullmatch(
            r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)'
            r'(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?'
            r'(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?', value):
        raise argparse.ArgumentTypeError('release version must be SemVer, at most 31 ASCII bytes')
    prerelease = value.split('+', 1)[0].partition('-')[2]
    if any(part.isdigit() and len(part) > 1 and part.startswith('0')
           for part in prerelease.split('.')):
        raise argparse.ArgumentTypeError('numeric prerelease identifiers cannot have leading zeroes')
    return value


def verify_base_board_contract(name: str) -> None:
    """Fail closed if a board was added without the complete Base UI contract."""
    spec = importlib.util.spec_from_file_location(
        'xiaoke_base_board_matrix', ROOT / 'scripts' / 'validate_base_board_matrix.py')
    if spec is None or spec.loader is None:
        raise ValueError('cannot load Base board contract validator')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    errors = module.validate()
    if errors:
        relevant = [error for error in errors if error.startswith(name + ':')]
        raise ValueError('; '.join(relevant or errors))


def verify_hardware_profile(sdkconfig, variant, flash_mb):
    """Reject silently ignored defaults before packaging a board-specific bin."""
    options = dict(line.split('=', 1) for line in sdkconfig.read_text().splitlines()
                   if line.startswith('CONFIG_') and '=' in line)
    if options.get('CONFIG_IDF_TARGET') != json.dumps(variant['target']):
        raise ValueError('Configured chip differs from the selected board')
    if options.get('CONFIG_ESPTOOLPY_FLASHSIZE') != json.dumps(f'{flash_mb}MB'):
        raise ValueError('Configured Flash differs from the board profile')
    if upstream_qio(variant) and options.get('CONFIG_ESPTOOLPY_FLASHMODE_QIO') != 'y':
        raise ValueError('Configured Flash must use the upstream Quad I/O mode')
    if upstream_cpu_240mhz(variant) and options.get('CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ') != '240':
        raise ValueError('Configured CPU clock must match the upstream 240 MHz default')
    if variant.get('flash_mode') == 'opi' and any(options.get(key) != 'y' for key in (
            'CONFIG_ESPTOOLPY_OCT_FLASH', 'CONFIG_ESPTOOLPY_FLASHMODE_OPI',
            'CONFIG_ESPTOOLPY_FLASH_SAMPLE_MODE_DTR')):
        raise ValueError('Configured Flash must use Octal SPI in DTR mode')
    expected = variant.get('psram', 'none')
    actual = 'none'
    if options.get('CONFIG_SPIRAM') == 'y':
        actual = next((mode for mode in ('quad', 'oct', 'hex')
                       if options.get('CONFIG_SPIRAM_MODE_'+mode.upper()) == 'y'), 'unknown')
    if actual != expected:
        raise ValueError(f'PSRAM profile {expected} became {actual}; review target-specific Kconfig choices')


def is_upstream_board(variant):
    local_catalog = json.loads((ROOT / 'catalog/local-boards.json').read_text())
    return all(row['name'] != variant.get('name') for row in local_catalog['variants'])


def upstream_qio(variant):
    return (variant.get('flash_mode') != 'opi' and
            variant['target'] in {'esp32c5', 'esp32c6', 'esp32p4', 'esp32s3', 'esp32s31'} and
            is_upstream_board(variant))


def upstream_cpu_240mhz(variant):
    return variant['target'] in {'esp32c5', 'esp32s3'} and is_upstream_board(variant)



def verify_language_profile(sdkconfig, language):
    """Never label/package an image as a locale Kconfig did not compile."""
    selected = set(re.findall(r'^CONFIG_I18N_DEFAULT_LANG_([A-Z_]+)=y$',
                              sdkconfig.read_text(), re.MULTILINE))
    if language not in LANGUAGE_SYMBOLS:
        raise ValueError('Unsupported complete screen locale: ' + language)
    expected = LANGUAGE_SYMBOLS[language]
    if selected != {expected}:
        raise ValueError(f'Configured language {sorted(selected)} differs from {language}')


def language_profile_inputs(language):
    """Inputs that can change a bin's translated strings or selected glyphs."""
    if language not in LANGUAGE_SYMBOLS:
        raise ValueError('Unsupported complete screen locale: ' + language)
    inputs = {ROOT/'i18n/scripts/gen_device_i18n.py',
              ROOT/'scripts/generate_language_font.py',
              ROOT/'scripts/generate_ui_symbols.py',
              ROOT/'scripts/generate_language_assets.py',
              ROOT/'scripts/compress_base_font.py',
              ROOT/'i18n/locales/en.json',
              ROOT/'i18n/locales'/f'{language}.json'}
    # Include generated language assets, metadata and advances along with the
    # original atlases; changing any reviewed font input invalidates this bin.
    inputs.update((ROOT/'main/ui/fonts').glob('*.json'))
    inputs.update((ROOT/'main/ui/fonts').glob('*.hpp'))
    inputs.update((ROOT/'main/ui/fonts/device').glob('*.bin'))
    return inputs


def fit_factory_image(compile_image, options, factory_size, reserve, lab_diagnostics):
    """Retry a successfully linked, oversized release without SDK log strings."""
    if compile_image(options) + reserve <= factory_size:
        return
    if reserve and not lab_diagnostics:
        # Keep the layout, checks, certificates and native fonts unchanged.
        # The changed fragment invalidates the cached sdkconfig in both directions.
        quiet = re.sub(r'^CONFIG_(?:LOG_DEFAULT_LEVEL_\w+|LOG_MAXIMUM_EQUALS_DEFAULT|'
                       r'LOG_DYNAMIC_LEVEL_CONTROL|LOG_TAG_LEVEL_IMPL_\w+|ESP_ERR_TO_NAME_LOOKUP)=.*\n?',
                       '', options, flags=re.MULTILINE)
        quiet += ('\nCONFIG_LOG_DEFAULT_LEVEL_NONE=y\nCONFIG_LOG_MAXIMUM_EQUALS_DEFAULT=y\n'
                  'CONFIG_LOG_DYNAMIC_LEVEL_CONTROL=n\nCONFIG_LOG_TAG_LEVEL_IMPL_NONE=y\n'
                  'CONFIG_ESP_ERR_TO_NAME_LOOKUP=n\n')
        print('Retrying with SDK logging disabled to retain the factory growth reserve', flush=True)
        if compile_image(quiet) + reserve <= factory_size:
            return
        # Use the compact build's link-time optimization as a final size pass.
        if compile_image(quiet, factory_lto=True) + reserve <= factory_size:
            return
    raise ValueError('Core plus required growth reserve exceeds the frozen factory budget; review a full-recovery layout')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('variant', nargs='?')
    parser.add_argument('--list', action='store_true')
    parser.add_argument('--lab-diagnostics', action='store_true', help='USB-only UI diagnostics; requires explicit Hub and CA')
    parser.add_argument('--release-version', type=release_version,
                        help='Explicit image version; output is isolated from default release artifacts')
    parser.add_argument('--base-code', default='xiaoke-esp32-core', help='Hub base code shared by full and OTA images')
    parser.add_argument('--hub-url', help='Trusted HTTPS Hub endpoint; isolated deployment output')
    parser.add_argument('--trust-ca', type=Path, help='Additional public test CA certificate, never a private key')
    parser.add_argument('--language', choices=tuple(LANGUAGE_SYMBOLS), default='en', help='Single compiled screen locale; also selects provisioning default')
    parser.add_argument('--theme', choices=('light', 'dark', 'mono'),
                        help='Single compiled screen theme (default: light on color, mono on monochrome)')
    parser.add_argument('--list-combinations', action='store_true',
                        help='Print the exact board, language and theme matrix as JSON')
    parser.add_argument('--public-only', action='store_true',
                        help='Use only exact upstream identities; keep local ports available without this flag')
    parser.add_argument('--flash-mb', type=int, choices=[4, 8, 16, 32],
                        help='Hardware Flash size; defaults to the selected board profile')
    parser.add_argument('--configure-only', action='store_true')
    parser.add_argument('--worker',type=int,choices=[0,1],help='Use a fixed isolated SDK build directory; export exact-board evidence after completion')
    parser.add_argument('--core-kind', choices=('factory', 'ota', 'both'), default='both',
                        help='Package a full image, an OTA, or both from this Core build')
    parser.add_argument('--package-dir', type=Path,
                        help='Write the two validated release ZIPs to an explicit staging directory')
    parser.add_argument('--build-dir', type=Path, help='Use an explicit reusable SDK build directory')
    args = parser.parse_args()
    if not args.base_code or len(args.base_code.encode()) > 64 or '..' in args.base_code or any(c.isspace() or c in '/\\' or ord(c)<32 for c in args.base_code):
        parser.error('Invalid Hub base code')
    if args.worker is not None and args.build_dir is not None:
        parser.error('--worker and --build-dir are mutually exclusive')
    if args.package_dir is not None and args.configure_only:
        parser.error('--package-dir requires a firmware build')
    if args.lab_diagnostics and not (args.hub_url and args.trust_ca):
        parser.error('--lab-diagnostics requires --hub-url and --trust-ca')
    deployment = None
    ca_pem = None
    if args.trust_ca and not args.hub_url:
        parser.error('--trust-ca requires an explicit --hub-url')
    if args.hub_url:
        args.hub_url = args.hub_url.rstrip('/')
        endpoint = urlsplit(args.hub_url)
        if endpoint.scheme != 'https' or not endpoint.hostname or endpoint.username or endpoint.password or endpoint.path or endpoint.query or endpoint.fragment:
            parser.error('--hub-url must be an HTTPS origin without credentials, path or query')
        if args.trust_ca:
            ca_pem = args.trust_ca.read_text()
            if 'PRIVATE KEY' in ca_pem:
                parser.error('--trust-ca accepts a public CA certificate only')
            try: ssl.PEM_cert_to_DER_cert(ca_pem)
            except ValueError: parser.error('invalid CA certificate')
        deployment = hashlib.sha256((args.hub_url+(ca_pem or '')+('lab' if args.lab_diagnostics else '')).encode()).hexdigest()[:12]
    if args.release_version:
        deployment = hashlib.sha256(((deployment or '')+'release:'+args.release_version).encode()).hexdigest()[:12]
    # 上游清单用于小智 App；Base 只能从已经完成显示、输入和网络适配的
    # adapter catalog 选择；没有真实适配器就不能生成冒充可操作设备的镜像。
    catalog = json.loads((ROOT/'catalog/base-boards.json').read_text())
    adapters = json.loads((ROOT/'main/boards/adapters.json').read_text())
    if args.public_only:
        from public_board_matrix import public_variants, validate_public_headers
        errors = validate_public_headers(ROOT)
        if errors:
            parser.error('; '.join(errors))
        catalog['variants'] = public_variants(ROOT)
    if args.list_combinations:
        rows = [{'board': entry['name'], 'flash_mb': entry['flash_mb'],
                 'language': language, 'theme': theme}
                for entry in catalog['variants']
                if entry['sdk_compatible'] and entry['name'] in adapters
                and (args.variant is None or entry['name'] == args.variant)
                for language in LANGUAGE_SYMBOLS
                for theme in board_themes(entry['name'], adapters[entry['name']])]
        if not rows:
            parser.error('No buildable board matched the selection')
        print(json.dumps(rows, indent=2))
        return
    if args.list:
        for entry in catalog['variants']:
            print(f"{entry['name']:55} {entry['target']:10} {entry['status']}")
        return
    variants = {v['name']: v for v in catalog['variants']}
    if args.variant not in variants:
        parser.error('Choose an exact upstream build.name with --list')
    variant = variants[args.variant]
    verify_base_board_contract(args.variant)
    subprocess.run([sys.executable,str(ROOT/'scripts/compress_wifi_portal.py'),'--check'],check=True)
    args.flash_mb = args.flash_mb or variant.get('flash_mb', 16)
    if not variant['sdk_compatible']:
        parser.error('This upstream variant is incompatible with the locked SDK')
    adapter = adapters.get(args.variant)
    if not adapter:
        parser.error('This variant needs a real display/input/network adapter before building Base')
    themes = board_themes(args.variant, adapter)
    args.theme = args.theme or themes[0]
    if args.theme == 'light' and themes == ('mono',):
        args.theme = 'mono'
    if args.theme not in themes:
        parser.error(f'{args.variant} supports these screen themes: {", ".join(themes)}')
    if not os.environ.get('IDF_PATH'):
        parser.error('Activate ESP-IDF 6.1.x first (IDF_PATH is not set)')
    idf_path = Path(os.environ['IDF_PATH'])
    sdk_commit = verify_sdk(idf_path)
    version = subprocess.check_output([sys.executable, str(idf_path/'tools/idf.py'), '--version'], text=True)
    if not re.search(r'\bv6\.1(?:\.\d+)?\b', version):
        parser.error('Activate ESP-IDF 6.1.x before building')
    canonical = ROOT/'build'/'idf-6.1'/args.variant/f'{args.flash_mb}mb'
    if args.language != 'en': canonical = canonical / args.language
    if args.theme == 'dark': canonical = canonical / 'themes' / args.theme
    if deployment: canonical = canonical / 'deployments' / deployment
    output = args.build_dir.resolve() if args.build_dir else (
        canonical if args.worker is None else ROOT/'.cache/base-workers'/str(args.worker)/'build')
    cmake_cache = output/'CMakeCache.txt'
    if (args.worker is not None or args.build_dir is not None) and cmake_cache.is_file():
        configured_target = re.search(r'^IDF_TARGET:[^=]+=(\S+)$',
                                      cmake_cache.read_text(), re.MULTILINE)
        if not configured_target or configured_target[1] != variant['target']:
            subprocess.run([sys.executable,str(idf_path/'tools/idf.py'),'-B',str(output),'fullclean'],cwd=ROOT,check=True)
    output.mkdir(parents=True, exist_ok=True)
    budget = json.loads((ROOT/'catalog/factory-budgets.json').read_text())['variants'][args.variant]
    if budget['flash_mb'] != args.flash_mb:
        parser.error('Factory budget differs from the exact hardware profile')
    factory_size = budget['factory_size']
    csv = partition_csv(args.flash_mb, factory_size)
    partitions = output/'partitions.csv'
    partitions.write_text(csv)
    fragment = output/'board.defaults'
    board_options = f'CONFIG_{adapter["kconfig"]}=y\n'
    board_options += 'CONFIG_XIAOKE_BASE_CODE='+json.dumps(args.base_code,ensure_ascii=False)+'\n'
    board_options += f'CONFIG_XIAOKE_LAB_DIAGNOSTICS={"y" if args.lab_diagnostics else "n"}\n'
    if args.hub_url:
        board_options += 'CONFIG_OTA_BASE_URL='+json.dumps(args.hub_url)+'\n'
    if ca_pem:
        ca_file=output/'trusted-hub-ca.pem';ca_file.write_text(ca_pem)
        board_options += 'CONFIG_MBEDTLS_CUSTOM_CERTIFICATE_BUNDLE=y\nCONFIG_MBEDTLS_CUSTOM_CERTIFICATE_BUNDLE_PATH='+json.dumps(str(ca_file))+'\n'
    else:
        board_options += 'CONFIG_MBEDTLS_CUSTOM_CERTIFICATE_BUNDLE=n\n'

    for code, symbol in LANGUAGE_SYMBOLS.items():
        board_options += f'CONFIG_I18N_DEFAULT_LANG_{symbol}={"y" if code == args.language else "n"}\n'
    if 'oled_height' in adapter:
        board_options += f'CONFIG_BASE_OLED_HEIGHT={adapter["oled_height"]}\n'
    if upstream_qio(variant):
        board_options += 'CONFIG_ESPTOOLPY_FLASHMODE_QIO=y\n'
    if upstream_cpu_240mhz(variant):
        board_options += 'CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y\n'
    # 每板内存配置独立于 App 的音频/聊天选项。C5 可以有 PSRAM，S3 也可以
    # 没有，不能仅凭芯片名称继承 S3 N16R8 的默认值。
    hardware_defaults = ROOT/'main/boards'/adapter['directory']/'sdkconfig.defaults' if adapter else None
    if hardware_defaults and hardware_defaults.is_file():
        board_options += hardware_defaults.read_text()
    else:
        board_options += 'CONFIG_SPIRAM=n\nCONFIG_SPIRAM_USE_MALLOC=n\n'
    # 同一 PCB 家族可同时包含 P4/P4X 等硅片修订；只覆盖该精确变体的
    # 启动门槛或引脚选项，公共驱动不按型号分叉。
    variant_defaults = hardware_defaults.parent / f'sdkconfig.{args.variant}.defaults'
    if variant_defaults.is_file():
        board_options += '\n' + variant_defaults.read_text()
    if args.flash_mb == 4:
        # Core exposes its local provisioning portal over HTTP and acts as a
        # TLS client for Hub/downloads/voice. Keep every CA and client cipher;
        # the unused TLS-server role is not part of any Core business flow.
        board_options += ('\nCONFIG_MBEDTLS_TLS_SERVER_AND_CLIENT=n\n'
                          'CONFIG_MBEDTLS_TLS_CLIENT_ONLY=y\n')
        if args.language == 'ja':
            # Japanese needs its complete Han and kana coverage in 4MB.
            # Core has no runtime log-level controls. Keep warnings/errors.
            board_options += ('CONFIG_LOG_DYNAMIC_LEVEL_CONTROL=n\n'
                              'CONFIG_LOG_TAG_LEVEL_IMPL_NONE=y\n')
    compact_c3 = variant['target'] == 'esp32c3' and factory_size <= 0x1c0000
    compact_p4 = variant['target'] == 'esp32p4' and factory_size <= 0x1c0000 and args.language == 'zh-CN'
    compact_diagnostics = args.flash_mb == 4 or compact_c3 or compact_p4 or budget.get('compact_diagnostics', False)
    if compact_p4:
        # Keep the native Chinese fonts and TLS client within the fixed
        # recovery layout and its 128 KiB reserve.
        board_options += ('CONFIG_LOG_DYNAMIC_LEVEL_CONTROL=n\n'
                          'CONFIG_LOG_TAG_LEVEL_IMPL_NONE=y\n')
    if compact_diagnostics:
        # The 1408 KiB factory slot on small ESP32 boards must also fit
        # the registered-device OTA client and the native display fonts.
        tiny_esp32 = variant['target'] == 'esp32' and args.flash_mb == 4 and factory_size <= 0x160000
        silent = args.language in budget.get('silent_log_languages', ())
        compact_language_logs = silent or args.language in budget.get('error_log_languages', ())
        if compact_language_logs:
            board_options += ('CONFIG_LOG_DYNAMIC_LEVEL_CONTROL=n\n'
                              'CONFIG_LOG_TAG_LEVEL_IMPL_NONE=y\n')
        level = 'ERROR' if tiny_esp32 or compact_p4 or compact_language_logs else 'WARN'
        if silent:
            level = 'NONE'
        board_options += (f'\nCONFIG_LOG_DEFAULT_LEVEL_{level}=y\n'
                          'CONFIG_LOG_MAXIMUM_EQUALS_DEFAULT=y\n')
    if compact_diagnostics or (variant['target'] == 'esp32s31' and factory_size < 2 * 1024 * 1024):
        # Keep checks/assertions active and omit their diagnostic strings.
        board_options += ('\nCONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT=y\n'
                          'CONFIG_COMPILER_OPTIMIZATION_CHECKS_SILENT=y\n'
                          'CONFIG_ESP_ERR_TO_NAME_LOOKUP=n\n')
    # 清除 choice 的旧值，显式 --flash-mb 不能留下默认 16MB 的别名。
    for capacity in (4, 8, 16, 32):
        board_options += f'CONFIG_ESPTOOLPY_FLASHSIZE_{capacity}MB={"y" if capacity == args.flash_mb else "n"}\n'
    command = [sys.executable, str(idf_path/'tools/idf.py'), '-B', str(output),
               f'-DIDF_TARGET={variant["target"]}', f'-DSDKCONFIG={output / "sdkconfig"}',
               f'-DPROJECT_VER={args.release_version or ""}',
               f'-DXIAOKE_UI_THEME={args.theme}',
               f'-DSDKCONFIG_DEFAULTS={ROOT / "sdkconfig.defaults"};{fragment}',
               f'-DXIAOKE_PARTITION_CSV={partitions}', f'-DXIAOKE_LAYOUT_ID={layout_id(csv)}',
               f'-DXIAOKE_BOARD_NAME={variant["name"]}', 'reconfigure' if args.configure_only else 'build']

    def compile_image(options, *, factory_lto=False):
        if factory_lto and 'CONFIG_IDF_TARGET_ARCH_RISCV=y' in (output/'sdkconfig').read_text().splitlines():
            options += 'CONFIG_COMPILER_SAVE_RESTORE_LIBCALLS=y\n'
        fragment.write_text(f'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="{partitions}"\n{options}'
                            f'CONFIG_ESPTOOLPY_FLASHSIZE="{args.flash_mb}MB"\n')
        # sdkconfig 比 defaults 优先。硬件 profile 更新后沿用旧 sdkconfig 会让
        # 无 PSRAM 板继续启用 PSRAM，或者把 4MB 恢复包误打成 16MB。
        # Locale changes must invalidate cached sdkconfig/build state even when
        # the selected language's Kconfig symbol did not change.
        profile_hash = hashlib.sha256((ROOT/'sdkconfig.defaults').read_bytes() + fragment.read_bytes())
        for source in sorted(language_profile_inputs(args.language)):
            profile_hash.update(str(source.relative_to(ROOT)).encode() + b'\0' + source.read_bytes() + b'\0')
        profile = profile_hash.hexdigest()
        stamp = output/'hardware-profile.sha256'
        if not stamp.is_file() or stamp.read_text().strip() != profile:
            sdkconfig = output/'sdkconfig'
            if sdkconfig.is_file():
                sdkconfig.unlink()
            stamp.write_text(profile + '\n')
        # Clear the cached CMake switch when reusing a build directory.
        lto = '-DXIAOKE_FACTORY_LTO=' + ('ON' if factory_lto else 'OFF')
        subprocess.run([*command[:-1], lto, command[-1]], cwd=ROOT, check=True)
        if args.configure_only:
            return 0
        description = json.loads((output/'project_description.json').read_text())
        return (output/(description['project_name']+'.bin')).stat().st_size

    reserve = 0 if args.flash_mb == 4 else FACTORY_GROWTH_RESERVE
    fit_factory_image(compile_image, board_options, factory_size, reserve, args.lab_diagnostics)
    verify_hardware_profile(output/'sdkconfig', variant, args.flash_mb)
    verify_language_profile(output/'sdkconfig', args.language)
    effective=(output/'sdkconfig').read_text()
    app_size_alignment=0x1000 if args.flash_mb==4 and 'CONFIG_SECURE_BOOT_V1_ENABLED=y' not in effective else 0x10000
    record = {'variant': args.variant, 'target': variant['target'], 'layout_id': layout_id(csv),
              'idf_version': version.strip(), 'sdk_commit': sdk_commit, 'flash_mb': args.flash_mb,
              'psram': variant.get('psram', 'unknown'), 'configured': True,
              'firmware_built': not args.configure_only, 'hardware_verified': False,
              'language': args.language, 'theme': args.theme, 'deployment': deployment, 'hub_url': args.hub_url, 'factory_size': factory_size,'app_size_alignment':app_size_alignment,
              'factory_growth_reserve':0 if args.flash_mb==4 else FACTORY_GROWTH_RESERVE,
              'factory_budget':budget,'core_update_version':1,'source_envelope_version':2}
    (output/'base-build.json').write_text(json.dumps(record, indent=2) + '\n')
    if not args.configure_only:
        from package_base import package
        if args.package_dir is None:
            destination = package(output, args.variant, variant['target'], args.flash_mb,
                                  factory_size, app_size_alignment, args.language, deployment,
                                  args.hub_url, theme=args.theme, core_kind=args.core_kind)
        else:
            from tempfile import TemporaryDirectory
            destination = args.package_dir.resolve()
            destination.mkdir(parents=True, exist_ok=True)
            with TemporaryDirectory(prefix='package-', dir=destination) as staging:
                package(output, args.variant, variant['target'], args.flash_mb,
                        factory_size, app_size_alignment, args.language, deployment,
                        args.hub_url, theme=args.theme, output_dir=Path(staging), core_kind=args.core_kind)
                for archive in Path(staging).glob('*-with-licenses.zip'):
                    archive.replace(destination / archive.name)
        print(f'Packaged Base at {destination}')
    if args.worker is not None:
        # Keep the real per-board SDK inputs and final binaries; the two
        # reusable workers are never used as the sole lasting evidence.
        canonical.mkdir(parents=True,exist_ok=True)
        names=['base-build.json','sdkconfig','board.defaults','hardware-profile.sha256','partitions.csv']
        if not args.configure_only:
            names += ['project_description.json','compile_commands.json','flasher_args.json',
                      description['app_bin'], description['app_elf'], description['project_name']+'.map',
                      'bootloader/bootloader.bin','partition_table/partition-table.bin']
        for filename in names:
            source=output/filename
            if source.is_file():
                destination=canonical/filename;destination.parent.mkdir(parents=True,exist_ok=True)
                shutil.copy2(source,destination)
        (canonical/'worker-evidence.json').write_text(json.dumps({'worker':args.worker,'actual_build_directory':str(output),
            'variant':args.variant,'configured_only':args.configure_only},indent=2)+'\n')

if __name__ == '__main__':
    main()
