#!/usr/bin/env python3
"""Exact upstream identities for the public Core release; local ports stay buildable."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def upstream_identities(root: Path = ROOT) -> dict[str, dict]:
    snapshot = json.loads((root / 'catalog/public-board-identities.json').read_text())
    if (snapshot.get('schema_version') != 1
            or snapshot.get('source') != 'https://github.com/78/xiaozhi-esp32'
            or not re.fullmatch(r'[0-9a-f]{40}', snapshot.get('commit', ''))):
        raise ValueError('Invalid upstream board identity snapshot')
    identities = {}
    paths = set()
    for item in snapshot['configs']:
        path = Path(item['path'])
        if (path.as_posix() in paths or path.is_absolute() or '..' in path.parts
                or path.parts[:2] != ('main', 'boards') or path.name != 'config.json'):
            raise ValueError('Invalid or duplicate upstream config path')
        paths.add(path.as_posix())
        content = item['content'].encode('utf-8')
        blob = b'blob ' + str(len(content)).encode() + b'\0' + content
        if hashlib.sha1(blob).hexdigest() != item['git_blob_sha1']:
            raise ValueError(f'Upstream config bytes differ: {path}')
        config = json.loads(content)
        for build in config.get('builds', []):
            name = build['name']
            if name in identities:
                raise ValueError(f'Duplicate upstream build name: {name}')
            identities[name] = dict(name=name, type=config['type'], target=config['target'],
                                    source=snapshot['source'], commit=snapshot['commit'],
                                    config_path=path.as_posix())
    return identities


def public_variants(root: Path = ROOT) -> list[dict]:
    identities = upstream_identities(root)
    variants = json.loads((root / 'catalog/base-boards.json').read_text())['variants']
    local = {row['name'] for row in json.loads((root / 'catalog/local-boards.json').read_text())['variants']}
    policy = json.loads((root / 'catalog/public-board-identities.json').read_text())
    excluded = policy['excluded_local_variants']
    if len(excluded) != len(set(excluded)) or set(excluded) != local:
        raise ValueError('Public exclusions must exactly match the local hardware catalog')
    names = [row['name'] for row in variants]
    if len(names) != len(set(names)) or not local <= set(names) or local & identities.keys():
        raise ValueError('Invalid local/public board identities')
    selected = []
    for row in variants:
        if row['name'] in local:
            continue
        identity = identities.get(row['name'])
        if identity is None or identity['target'] != row['target']:
            raise ValueError(f"Public board is absent from upstream or has a different chip: {row['name']}")
        selected.append({**row, 'board_type': identity['type'],
                         'board_identity_commit': identity['commit']})
    return selected


def validate_public_headers(root: Path = ROOT) -> list[str]:
    adapters = json.loads((root / 'main/boards/adapters.json').read_text())
    errors = []
    for row in public_variants(root):
        header = root / 'main/boards' / adapters[row['name']]['directory'] / 'board_config.h'
        types = re.findall(r'^#define\s+BOARD_TYPE_STR\s+"([^"]+)"', header.read_text(), re.M)
        if types != [row['board_type']]:
            errors.append(f"{row['name']}: BOARD_TYPE_STR differs from upstream {row['board_type']}")
        # Drivers may receive the type through a config object or a base-class
        # constructor. Check those literals too; a corrected header alone does
        # not change Board::type() in such drivers.
        literals = []
        for source in [*header.parent.glob('*.cc'), *header.parent.glob('*.cpp'),
                       *header.parent.glob('*.hpp')]:
            text = source.read_text()
            for pattern in (r'\.type\s*=\s*"([^"]+)"',
                            r'PackedSpiConfig\s+\w+\s*\{\s*"([^"]+)"',
                            r'(?:LcdEvBoard|RgbBoard|OledBoard)\s*\(\s*"([^"]+)"',
                            r'const char\s*\*\s*type\(\)\s*const\s*override\s*\{\s*return\s*"([^"]+)"'):
                literals.extend(re.findall(pattern, text))
        if any(value != row['board_type'] for value in literals):
            errors.append(f"{row['name']}: runtime board type differs from upstream {row['board_type']}")
    return errors


if __name__ == '__main__':
    errors = validate_public_headers()
    if errors:
        raise SystemExit('\n'.join(errors))
    print(json.dumps(public_variants(), ensure_ascii=False, indent=2))
