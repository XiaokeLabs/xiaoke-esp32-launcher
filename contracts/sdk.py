"""Reproducible SDK policy shared by this repository's build entry points.

Follow Xiaozhi's recommended release branch, but never build against a moving
branch implicitly. Review sdk-lock.json when following a newer upstream SDK.
"""
import json
import subprocess
from pathlib import Path

LOCK = json.loads(Path(__file__).with_name('sdk-lock.json').read_text())


def verify_sdk(path):
    path = Path(path)
    actual = subprocess.check_output(
        ['git', '-C', str(path), 'rev-parse', 'HEAD'], text=True).strip()
    if actual != LOCK['commit']:
        raise ValueError(f"Expected ESP-IDF {LOCK['branch']} at {LOCK['commit']}, got {actual}")
    # IDF embeds git describe in app descriptors. A shallow clone without an
    # official version tag embeds only a hash, which cannot pass packaging.
    description = subprocess.check_output(
        ['git', '-C', str(path), 'describe', '--tags', '--match', 'v6.1*'],
        text=True).strip()
    if not description.startswith('v6.1'):
        raise ValueError('Fetch the official SDK version tags before building')
    # Tracked local modifications invalidate the lock too. Untracked tool and
    # Python environment caches do not affect the SDK sources.
    subprocess.run(['git', '-C', str(path), 'diff', '--quiet', 'HEAD', '--'], check=True)
    return actual


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('idf_path', type=Path)
    args = parser.parse_args()
    print(verify_sdk(args.idf_path))
