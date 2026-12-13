#!/usr/bin/env python3
"""Embed complete UI licenses and preserve all checked-in notices in releases."""
import argparse
import gzip
import hashlib
import io
import json
from pathlib import Path
import shutil
import struct
import zipfile
import zlib

BEGIN = b'XIAOKE_THIRD_PARTY_NOTICES_BEGIN\n'
END = b'XIAOKE_THIRD_PARTY_NOTICES_END\n'
SYMBOL = 'xiaoke_ui_license_notices'
MAGIC = b'XIAOKE_UI_LICENSES_GZIP_V1\0'
HEADER = struct.Struct('<II32s')  # uncompressed bytes, gzip bytes, uncompressed SHA256
LICENSE_NAMES = {'license', 'license.txt', 'notice', 'notice.txt', 'copying', 'copying.txt'}
UI_LICENSE_FILES = (
    'LICENSE', 'main/ui/fonts/LICENSE.txt', 'licenses/Adafruit-GFX-BSD.txt',
    'main/network/wifi_portal/LICENSE', 'licenses/Feather-MIT.txt', 'licenses/NotoSansSC-OFL.txt', 'licenses/NotoSans-OFL.txt',
    'licenses/xiaozhi-MIT.txt', 'licenses/qrcodegen-MIT.txt',
)
REQUIRED = (*UI_LICENSE_FILES, 'NOTICE', 'main/ui/fonts/SOURCE.json',
            'main/ui/fonts/ASCII-SOURCE.json', 'licenses/Adafruit-GFX-README.md',
            'main/network/wifi_portal/SOURCE.json', 'main/network/wifi_portal/ICONS-SOURCE.json',
            'main/ui/fonts/DEVICE-FONT-SOURCES.json', 'main/voice/registration/UPSTREAM.json')


def inputs(root):
    root = Path(root)
    for relative in REQUIRED:
        if not (root / relative).is_file():
            raise ValueError('Missing required release license/provenance: ' + relative)
    paths = {root / 'LICENSE', root / 'NOTICE', root / 'main/voice/registration/UPSTREAM.json'}
    paths.update(p for p in (root / 'licenses').rglob('*') if p.is_file())
    for directory in ('main/ui/fonts', 'main/network/wifi_portal', 'main/voice',
                      'components', 'optional_components'):
        paths.update(p for p in (root / directory).rglob('*')
                     if p.is_file() and p.name.lower() in LICENSE_NAMES)
    # Keep current font and portal provenance alongside their licenses.
    paths.update((root / 'main/ui/fonts').glob('*.json'))
    paths.update((root / 'main/network/wifi_portal').glob('*.json'))
    return sorted(paths, key=lambda path: path.relative_to(root).as_posix())


def payload(root):
    root = Path(root)
    files = inputs(root)
    groups = {}
    provenance = []
    for path in files:
        relative = path.relative_to(root).as_posix()
        data = path.read_bytes()
        provenance.append(dict(path=relative, bytes=len(data), sha256=hashlib.sha256(data).hexdigest()))
        # C++ normalizes source line endings. Preserve the text, and group
        # identical license bodies without repeating the Apache license 30 times.
        text = data.decode('utf-8').replace('\r\n', '\n').rstrip() + '\n'
        groups.setdefault(text, []).append(relative)
    pieces = [BEGIN.decode(), 'XiaoKe Launcher — complete checked-in license and provenance texts\n',
              'Font Software remains under its stated font license. These notices do not relicense the application.\n\n']
    for text, paths in sorted(groups.items(), key=lambda item: item[1][0]):
        pieces += ['=' * 72 + '\n', 'Files (identical text):\n',
                   ''.join('  ' + path + '\n' for path in paths), '-' * 72 + '\n', text, '\n']
    pieces.append(END.decode())
    return ''.join(pieces).encode('utf-8'), provenance


def firmware_payload(root):
    """Keep the UI's complete, readable licenses within the 4 MB factory budget.

    All checked-in component notice files remain in release sidecars and ZIPs.
    This block covers the UI assets changed in this remediation, plus Core MIT.
    """
    root = Path(root)
    inputs(root)  # Fail closed on missing mandatory license/provenance files.
    font = json.loads((root / 'main/ui/fonts/SOURCE.json').read_text())
    ascii_font = json.loads((root / 'main/ui/fonts/ASCII-SOURCE.json').read_text())
    portal = json.loads((root / 'main/network/wifi_portal/SOURCE.json').read_text())
    icons = json.loads((root / 'main/network/wifi_portal/ICONS-SOURCE.json').read_text())
    if hashlib.sha256((root / 'licenses/Feather-MIT.txt').read_bytes()).hexdigest() != icons['license_sha256']:
        raise ValueError('Feather license differs from its reviewed upstream provenance')
    digits = json.loads((root / 'main/voice/registration/UPSTREAM.json').read_text())
    if (digits['license_file'] != 'licenses/xiaozhi-MIT.txt' or
            hashlib.sha256((root / digits['license_file']).read_bytes()).hexdigest() != digits['license_sha256']):
        raise ValueError('Registration audio license differs from its pinned upstream provenance')
    device_font = json.loads((root / 'main/ui/fonts/DEVICE-FONT-SOURCES.json').read_text())
    for source in device_font['sources'].values():
        license_file = source['license_file']
        if license_file not in UI_LICENSE_FILES or hashlib.sha256((root / license_file).read_bytes()).hexdigest() != source['license_sha256']:
            raise ValueError('Noto device font license differs from its reviewed upstream provenance')
    texts = [BEGIN.decode(), 'XiaoKe Launcher — UI asset licenses\n',
             'Font Software remains under its stated font license. These notices do not relicense the application.\n',
             'XiaoKe Pixel CJK, regional language assets and headings: derived from Adobe Source Han Sans SC, TC and K.\n',
             'Source font SHA256: ' + font['source_sha256'] + '\n',
             'XiaoKe ASCII 5x7: derived from Adafruit GFX, commit ' + ascii_font['upstream_commit'] + '.\n',
             'Wi-Fi portal: ' + portal['repository'] + ', commit ' + portal['commit'] + '.\n',
             'Wi-Fi portal icons: ' + icons['upstream'] + ', commit ' + icons['upstream_commit'] + '.\n',
             'Registration digit recordings: ' + digits['repository'] + ', commit ' + digits['commit'] + '.\n\n']
    for name in ('TC-SOURCE.json', 'K-SOURCE.json'):
        regional = json.loads((root / 'main/ui/fonts' / name).read_text())
        texts += [regional['source_url'] + '\n', 'Source font SHA256: ' + regional['source_sha256'] + '\n']
    texts += ['XiaoKe UI: derived from Noto Sans and the regional Noto Sans CJK families.\n']
    for source in device_font['sources'].values():
        texts += [source['source_url'] + '\n', 'Source font SHA256: ' + source['source_sha256'] + '\n']
    for relative in UI_LICENSE_FILES:
        texts += ['File: ' + relative + '\n', (root / relative).read_text().replace('\r\n', '\n').rstrip() + '\n\n']
    # Upstream explicitly requires only the text above this statement. Keep the
    # complete README in sidecars; omit unrelated Arduino installation guidance
    # from the constrained firmware payload.
    readme = (root / 'licenses/Adafruit-GFX-README.md').read_text().replace('\r\n', '\n')
    required = 'All text above must be included in any redistribution.'
    if required not in readme:
        raise ValueError('Adafruit redistribution notice changed; review the required README text')
    texts += ['File: licenses/Adafruit-GFX-README.md (required redistribution preamble)\n',
              readme[:readme.index(required) + len(required)] + '\n', END.decode()]
    return ''.join(texts).encode('utf-8')


def stored_payload(root):
    """Deterministic standard gzip; --extract verifies and prints the full text."""
    text = firmware_payload(root)
    stream = io.BytesIO()
    with gzip.GzipFile(filename='', mode='wb', fileobj=stream, compresslevel=9, mtime=0) as output:
        output.write(text)
    compressed = stream.getvalue()
    return MAGIC + HEADER.pack(len(text), len(compressed), hashlib.sha256(text).digest()) + compressed


def emit_cpp(root, destination):
    data = stored_payload(root)
    rows = ['// Generated by scripts/package_ui_licenses.py; complete licenses in standard gzip.',
            '// View: python3 scripts/package_ui_licenses.py --extract firmware.bin',
            'extern "C" __attribute__((used))',
            'const unsigned char ' + SYMBOL + '[] = {']
    rows += ['    ' + ', '.join('0x%02x' % byte for byte in data[i:i+20]) + ','
             for i in range(0, len(data), 20)]
    source = '\n'.join([*rows, '};', ''])
    path = Path(destination)
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text() != source:
        path.write_text(source)
    return len(data)


def verify_embedded(image, root):
    expected = stored_payload(root)
    data = Path(image).read_bytes() if isinstance(image, (Path, str)) else image
    if expected not in data:
        raise ValueError('Firmware is missing the current complete UI license metadata; reconfigure and rebuild before packaging')
    return hashlib.sha256(expected).hexdigest()


def write_sidecars(root, destination):
    root, destination = Path(root), Path(destination)
    data, records = payload(root)
    embedded = firmware_payload(root)
    stored = stored_payload(root)
    destination.mkdir(parents=True, exist_ok=True)
    legal = destination / 'legal'
    # Only this generated directory is replaced; no binary or user files are removed.
    if legal.exists():
        shutil.rmtree(legal)
    legal.mkdir()
    for record in records:
        target = legal / record['path']
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(root / record['path'], target)
    (destination / 'THIRD_PARTY_NOTICES.txt').write_bytes(data)
    shutil.copyfile(Path(__file__), destination / 'extract-ui-licenses.py')
    image_name = 'full.bin' if destination.name == 'factory' else 'base.bin'
    (destination / 'LICENSES-README.txt').write_text(
        'Complete UI asset licenses are stored in firmware as standard gzip metadata.\n'
        'View and verify the full embedded text using only Python standard library:\n'
        'python3 extract-ui-licenses.py --extract ' + image_name + '\n'
        'All checked-in license/provenance files are also copied verbatim under legal/.\n'
        'THIRD_PARTY_NOTICES.txt is the complete readable checked-in notice bundle.\n')
    (legal / 'index.json').write_text(json.dumps(dict(
        schema_version=2, embedded_symbol=SYMBOL,
        embedded_encoding='deterministic-gzip-with-lengths-and-sha256-v1',
        embedded_stored_bytes=len(stored), embedded_stored_sha256=hashlib.sha256(stored).hexdigest(),
        embedded_text_sha256=hashlib.sha256(embedded).hexdigest(),
        embedded_text_bytes=len(embedded), embedded_scope='complete UI asset licenses and XiaoKe Launcher MIT',
        third_party_notices_sha256=hashlib.sha256(data).hexdigest(),
        third_party_notices_bytes=len(data), files=records), ensure_ascii=False, indent=2) + '\n')


def archive(root, paths, destination):
    root = Path(root)
    with zipfile.ZipFile(destination, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=6) as output:
        files = set()
        for relative in paths:
            path = root / relative
            if path.is_dir():
                files.update(p for p in path.rglob('*') if p.is_file())
            elif path.is_file():
                files.add(path)
            else:
                raise ValueError('Missing release package member: ' + relative)
        for path in sorted(files):
            info = zipfile.ZipInfo(path.relative_to(root).as_posix(), (1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            info.file_size = path.stat().st_size
            with path.open('rb') as source, output.open(info, 'w') as member:
                shutil.copyfileobj(source, member)


def package_sidecars(root, output, core_kind='both'):
    output = Path(output)
    if core_kind in ('ota', 'both'):
        verify_embedded(output / 'base.bin', root)
        write_sidecars(root, output)
        optional = ['font-profile.json'] if (output / 'font-profile.json').is_file() else []
        archive(output, ['base.bin', 'base.json', 'partitions.csv', 'base-source-partitions.csv', 'build.json',
                         'THIRD_PARTY_NOTICES.txt', 'LICENSES-README.txt', 'extract-ui-licenses.py', 'legal', *optional],
                output / 'base-with-licenses.zip')
    if core_kind in ('factory', 'both'):
        factory = output / 'factory'
        verify_embedded(factory / 'full.bin', root)
        write_sidecars(root, factory)
        archive(factory, [p.name for p in factory.iterdir() if p.is_file() or p.name == 'legal'],
                output / 'factory-with-licenses.zip')


def extract(image):
    data = Path(image).read_bytes() if isinstance(image, (Path, str)) else image
    offset = data.find(MAGIC)
    if offset >= 0:
        offset += len(MAGIC)
        if len(data) - offset < HEADER.size:
            raise ValueError('Truncated UI license metadata header')
        plain_size, gzip_size, digest = HEADER.unpack_from(data, offset)
        offset += HEADER.size
        compressed = data[offset:offset + gzip_size]
        if len(compressed) != gzip_size:
            raise ValueError('Truncated UI license gzip payload')
        try:
            decoder = zlib.decompressobj(16 + zlib.MAX_WBITS)
            text = decoder.decompress(compressed) + decoder.flush()
        except zlib.error as error:
            raise ValueError('Invalid UI license gzip payload') from error
        if not decoder.eof or decoder.unused_data or decoder.unconsumed_tail:
            raise ValueError('UI license gzip length does not match its complete single stream')
        if len(text) != plain_size or hashlib.sha256(text).digest() != digest:
            raise ValueError('UI license text length or SHA256 does not match the embedded metadata')
        if not text.startswith(BEGIN) or not text.endswith(END):
            raise ValueError('UI license text markers are incomplete')
        return text.decode('utf-8')
    # Read already-built earlier firmware too; new builds always use gzip above.
    start = data.find(BEGIN)
    end = data.find(END, start)
    if start < 0 or end < 0:
        raise ValueError('No complete XiaoKe license block found in image')
    return data[start:end + len(END)].decode('utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--emit-cpp', type=Path)
    mode.add_argument('--verify-image', type=Path)
    mode.add_argument('--extract', type=Path)
    args = parser.parse_args()
    if args.emit_cpp:
        print('Embedded license bytes:', emit_cpp(args.root, args.emit_cpp))
    elif args.verify_image:
        print('Embedded license SHA256:', verify_embedded(args.verify_image, args.root))
    else:
        print(extract(args.extract), end='')


if __name__ == '__main__':
    main()
