#!/usr/bin/env python3
"""Build and verify the exact board, language and theme release matrix."""
import argparse
from functools import lru_cache
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from zipfile import BadZipFile, ZipFile

from build_board import LANGUAGE_SYMBOLS, ROOT
from build_voice_matrix import source_files
from artifact import (launcher_image_identity, validate_clean_recovery, validate_complete_recovery,
                      validate_image, validate_partition_table)
from layout import FACTORY_GROWTH_RESERVE, base_update_source_csv, layout_id, partition_csv
from package_ui_licenses import payload, verify_embedded


def sha256(data):
    return hashlib.sha256(data).hexdigest()


@lru_cache(maxsize=1)
def expected_notices():
    text, files = payload(ROOT)
    return sha256(text), files


def verify_notices(archive, license_digest):
    notice_digest, expected_files = expected_notices()
    index = json.loads(archive.read('legal/index.json'))
    if (index['files'] != expected_files or index['embedded_stored_sha256'] != license_digest
            or index['third_party_notices_sha256'] != notice_digest
            or sha256(archive.read('THIRD_PARTY_NOTICES.txt')) != notice_digest):
        raise ValueError('Packaged notices differ from the reviewed license files')
    for record in expected_files:
        data = archive.read('legal/' + record['path'])
        if len(data) != record['bytes'] or sha256(data) != record['sha256']:
            raise ValueError('Packaged license differs from the repository: ' + record['path'])


def verify_packages(folder, row, target, core_kind='both'):
    identity = {'supported_boards': [row['board']], 'language': row['language'], 'theme': row['theme']}
    hashes = {}
    common = None
    for kind, archive_name, manifest_name, image_name, hash_key in (
            ('ota', 'base', 'base.json', 'base.bin', 'base_sha256'),
            ('factory', 'factory', 'recovery.json', 'full.bin', 'recovery_sha256')):
        if core_kind not in (kind, 'both'):
            continue
        with ZipFile(folder / (archive_name + '-with-licenses.zip')) as archive:
            if archive.testzip():
                raise ValueError('Release ZIP has corrupt members')
            meta = json.loads(archive.read(manifest_name))
            if meta.get('target') != target or any(meta.get(k) != v for k, v in identity.items()):
                raise ValueError('Release metadata differs from the requested variant')
            image = archive.read(image_name)
            if len(image) != meta['size'] or sha256(image) != meta['sha256']:
                raise ValueError('Packaged image size or digest differs from release metadata')
            if kind == 'ota':
                slot = meta['install']['app']
                offset = slot['source_offset']
                app = image[offset:offset + slot['image_size']]
                if len(app) != slot['image_size'] or sha256(app) != slot['sha256']:
                    raise ValueError('Update contains a different app')
                csv = archive.read('partitions.csv').decode()
            else:
                if len(image) != row['flash_mb'] << 20:
                    raise ValueError('Recovery image does not cover the exact flash capacity')
                validate_complete_recovery(meta, len(image))
                app = archive.read('factory.bin')
                validate_clean_recovery(image, app)
                csv = partition_csv(row['flash_mb'], meta['factory_size'])
                if meta['layout_id'] != layout_id(csv):
                    raise ValueError('Recovery partition table differs from its metadata')
                validate_partition_table(image[0x8000:0x9000], csv)
            partition = next((line.split(',') for line in csv.splitlines() if line.startswith('factory,')), None)
            if not partition or int(partition[3], 0) != 0x20000:
                raise ValueError('Partition table has no matching factory entry')
            capacity = int(partition[4], 0)
            if meta.get('factory_size', capacity) != capacity:
                raise ValueError('Factory capacity differs from the partition table')
            if kind == 'ota':
                source = base_update_source_csv(row['flash_mb'], len(app), capacity)
                if (meta.get('layout_id') != layout_id(source) or offset != 0x20000 + capacity
                        or archive.read('base-source-partitions.csv') != source.encode()):
                    raise ValueError('Update source layout differs from the configured factory')
                validate_partition_table(image[0x8000:0x9000], source)
            validate_image(app, target, capacity)
            ota_identity = meta.get('ota_identity')
            if ota_identity != 2 or row.get('ota_identity', 2) != 2:
                raise ValueError('Package uses a different Launcher OTA identity')
            if launcher_image_identity(app, meta.get('base_code', '')) != ota_identity:
                raise ValueError('Package manifest differs from the Launcher image identity')
            remaining = capacity - len(app)
            if remaining < (0 if row['flash_mb'] == 4 else FACTORY_GROWTH_RESERVE):
                raise ValueError('Required factory growth reserve is missing')
            licenses = verify_embedded(app, ROOT)
            if verify_embedded(image, ROOT) != licenses:
                raise ValueError('Firmware image licenses differ')
            verify_notices(archive, licenses)
            result = dict(app_sha256=sha256(app), image_bytes=len(app), factory_free_bytes=remaining,
                          licenses_sha256=licenses)
            if common is not None and (common != result or version != meta.get('version')):
                raise ValueError('Update and recovery contain different builds')
            common, version = result, meta.get('version')
            hashes[hash_key] = meta['sha256']
    return {**common, **hashes}


def release_fingerprint():
    files = set(source_files())
    # Firmware translation tables are generated from locale inputs at build
    # time. The checked-in multi-language table is only linked by host tools.
    files.discard(ROOT / 'main/i18n/i18n_strings.c')
    files.update((ROOT / 'catalog').glob('*.json'))
    files.update((ROOT / 'patches').rglob('*.patch'))
    files.update((ROOT / 'scripts').glob('generate_*.py'))
    extensions = {'.c', '.cc', '.cpp', '.h', '.hpp', '.s', '.S', '.ld', '.cmake', '.yml'}
    for path in (ROOT / 'components').rglob('*'):
        if path.is_file() and (path.suffix in extensions or path.name in {'CMakeLists.txt', 'Kconfig'}):
            files.add(path)
    digest = hashlib.sha256()
    for path in sorted(files):
        digest.update(str(path.relative_to(ROOT)).encode() + b'\0' + path.read_bytes() + b'\0')
    return digest.hexdigest()


def verify_receipt(record, row, source, core_kind='both'):
    """Use the same receipt contract for release collection and Hub import."""
    if not isinstance(record, dict) or any(record.get(k) != row[k] for k in ('board', 'language', 'theme')):
        raise ValueError('receipt identity differs from the requested variant')
    if record.get('ota_identity') != 2 or row.get('ota_identity', 2) != 2:
        raise ValueError('receipt uses a different Launcher OTA identity')
    if record.get('source_sha256') != source:
        raise ValueError('source fingerprint differs')
    if record.get('status') != 'passed':
        raise ValueError(record.get('error') or 'package verification did not pass')
    reserve = 0 if row['flash_mb'] == 4 else FACTORY_GROWTH_RESERVE
    hashes = ['app_sha256', 'licenses_sha256']
    if core_kind in ('both', 'ota'):
        hashes.append('base_sha256')
    if core_kind in ('both', 'factory'):
        hashes.append('recovery_sha256')
    if (type(record.get('image_bytes')) is not int or record['image_bytes'] <= 0
            or type(record.get('factory_free_bytes')) is not int
            or record['factory_free_bytes'] < reserve
            or record.get('flash_mb') != row['flash_mb']
            or not all(isinstance(record.get(k), str) and re.fullmatch('[0-9a-f]{64}', record[k])
                       for k in hashes)):
        raise ValueError('missing or invalid size, reserve or package digests')


def collect_receipts(rows, directory, source, core_kind='both'):
    keys = ('board', 'language', 'theme')
    expected = {tuple(row[k] for k in keys): row for row in rows}
    passed = {}
    failures = []
    for path in sorted(directory.rglob('verification.json')):
        try:
            record = json.loads(path.read_text())
            if not isinstance(record, dict) or not all(isinstance(record.get(k), str) for k in keys):
                raise ValueError('missing board, language or theme')
            identity = tuple(record[k] for k in keys)
            row = expected.get(identity)
            if row is None:
                raise ValueError('unexpected build ' + '/'.join(identity))
            if identity in passed:
                raise ValueError('duplicate receipt for ' + '/'.join(identity))
            verify_receipt(record, row, source, core_kind)
            passed[identity] = record
        except (OSError, ValueError) as error:
            failures.append({'receipt': str(path.relative_to(directory)), 'error': str(error)})
    return dict(source_sha256=source, expected=len(expected), passed=len(passed),
                missing=['/'.join(key) for key in sorted(expected.keys() - passed.keys())],
                failures=failures, combinations=[passed[key] for key in sorted(passed)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('boards', nargs='*', help='Exact boards to build (default: all)')
    parser.add_argument('--core-kind', choices=('factory', 'ota', 'both'), default='both')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--build-dir', type=Path, default=ROOT / '.cache/ui-matrix')
    parser.add_argument('--language', action='append', choices=LANGUAGE_SYMBOLS)
    parser.add_argument('--theme', action='append', choices=('light', 'dark', 'mono'))
    parser.add_argument('--target', action='append', help='Restrict the run to selected chip targets')
    parser.add_argument('--public-only', action='store_true',
                        help='Build or collect only upstream public board identities')
    parser.add_argument('--collect-receipts', type=Path,
                        help='Check build receipts against the selected matrix and write release-verification.json')
    args = parser.parse_args()
    builder = [sys.executable, str(ROOT / 'scripts/build_board.py')]
    if args.public_only:
        builder.append('--public-only')
    matrix = json.loads(subprocess.check_output([*builder, '--list-combinations'], cwd=ROOT))
    catalog = json.loads((ROOT / 'catalog/base-boards.json').read_text())['variants']
    targets = {board['name']: board['target'] for board in catalog}
    boards = {row['board'] for row in matrix}
    if set(args.boards) - boards:
        parser.error('Choose only exact boards from the catalog')
    if args.target and set(args.target) - set(targets.values()):
        parser.error('Choose only chip targets from the catalog')
    rows = [row for row in matrix if (not args.boards or row['board'] in args.boards)
            and (not args.language or row['language'] in args.language)
            and (not args.theme or row['theme'] in args.theme)
            and (not args.target or targets[row['board']] in args.target)]
    rows = [{**row, 'ota_identity': 2} for row in rows]
    if args.boards:
        order = {board: index for index, board in enumerate(args.boards)}
        rows.sort(key=lambda row: order[row['board']])
    else:
        rows.sort(key=lambda row: targets[row['board']])
    if not rows:
        parser.error('No supported build combinations selected')
    args.output.mkdir(parents=True, exist_ok=True)
    run_source = release_fingerprint()
    if args.collect_receipts is not None:
        report = collect_receipts(rows, args.collect_receipts, run_source, args.core_kind)
        if release_fingerprint() != run_source:
            raise SystemExit('Source changed while collecting receipts. Run collection again for current source.')
        (args.output / 'release-verification.json').write_text(json.dumps(report, indent=2) + '\n')
        print(f'{report["passed"]}/{report["expected"]} build receipts verified, '
              f'{len(report["missing"])} missing, {len(report["failures"])} invalid')
        if report['missing'] or report['failures']:
            raise SystemExit(1)
        return
    print(f'Building {len(rows)} combinations into {args.output}', flush=True)
    ok = 0
    for row in rows:
        if release_fingerprint() != run_source:
            raise SystemExit('Source changed during this run. Run the matrix again to certify current source.')
        folder = args.output / row['board'] / row['language'] / row['theme']
        folder.mkdir(parents=True, exist_ok=True)
        result = folder / 'verification.json'
        evidence = {**row, 'source_sha256': run_source}
        try:
            previous = json.loads(result.read_text())
        except (OSError, ValueError):
            previous = {}
        if previous.get('status') == 'passed' and previous.get('source_sha256') == run_source:
            try:
                verify_receipt(previous, row, run_source, args.core_kind)
                verified = verify_packages(folder, row, targets[row['board']], args.core_kind)
                if all(previous.get(key) == value for key, value in verified.items()):
                    if release_fingerprint() != run_source:
                        raise SystemExit('Source changed during this run. Run the matrix again to certify current source.')
                    ok += 1
                    print(f'{folder.relative_to(args.output)}: verified existing packages', flush=True)
                    continue
            except (OSError, ValueError, KeyError, BadZipFile):
                pass
        if shutil.disk_usage(args.output).free < 2 * 1024 ** 3:
            raise SystemExit(f'{ok}/{len(rows)} combinations verified. Run again after freeing build space.')
        result.unlink(missing_ok=True)
        with tempfile.NamedTemporaryFile(prefix='xiaoke-build-', mode='w+') as log:
            command = [*builder, row['board'], '--language', row['language'], '--theme', row['theme'],
                       '--build-dir', str(args.build_dir.resolve()), '--package-dir', str(folder.resolve()),
                       '--core-kind', args.core_kind]
            try:
                subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
                verified = verify_packages(folder, row, targets[row['board']], args.core_kind)
                if release_fingerprint() != run_source:
                    raise ValueError('Source changed during this build; rebuild before certifying it')
                evidence.update(verified, status='passed')
                ok += 1
            except (subprocess.CalledProcessError, OSError, ValueError, KeyError, BadZipFile) as error:
                log.seek(0)
                (folder / 'build.log').write_text(log.read())
                evidence.update(status='failed', error=str(error))
        temporary = result.with_suffix('.tmp')
        temporary.write_text(json.dumps(evidence, indent=2) + '\n')
        os.replace(temporary, result)
        print(f'{folder.relative_to(args.output)}: {evidence["status"]}', flush=True)
    if release_fingerprint() != run_source:
        raise SystemExit('Source changed during this run. Run the matrix again to certify current source.')
    print(f'{ok}/{len(rows)} combinations built and verified')
    if ok != len(rows):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
