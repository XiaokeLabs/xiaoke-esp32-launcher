#!/usr/bin/env python3
"""Pack the pinned upstream digit recordings as 8 kHz mono IMA ADPCM."""

import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[1]
COMMIT = "a78ca19d5bc9a12ee0853b9f509530276d36aa03"
UPSTREAM_LOCALE = {
    "en": "en-US", "de": "de-DE", "es": "es-ES", "fr": "fr-FR",
    "ja": "ja-JP", "ko": "ko-KR", "ru": "ru-RU", "pt-BR": "pt-BR",
    "zh-CN": "zh-CN", "zh-TW": "zh-TW",
}
STEPS = (
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34,
    37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157,
    173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598,
    658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878,
    2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
)


def encode(source):
    pcm = subprocess.run(
        ["ffmpeg", "-v", "error", "-i", "pipe:0", "-ac", "1", "-ar", "8000",
         "-c:a", "pcm_s16le", "-f", "s16le", "pipe:1"],
        input=source, capture_output=True, check=True,
    ).stdout
    samples = [value for (value,) in struct.iter_unpack("<h", pcm)]
    audible = [i for i, value in enumerate(samples) if abs(value) > 256]
    samples = samples[max(0, audible[0] - 120):audible[-1] + 161]
    index = 0
    predictor = samples[0]
    encoded = bytearray(struct.pack("<Hh", len(samples), predictor))
    for position, sample in enumerate(samples[1:]):
        step = STEPS[index]
        diff = abs(sample - predictor)
        nibble = 8 if sample < predictor else 0
        delta = step >> 3
        for mask in (4, 2, 1):
            if diff >= step:
                nibble |= mask
                delta += step
                diff -= step
            step >>= 1
        predictor = max(-32768, min(32767, predictor + (-delta if nibble & 8 else delta)))
        index = max(0, min(88, index + (-1, -1, -1, -1, 2, 4, 6, 8)[nibble & 7]))
        if position % 2:
            encoded[-1] |= nibble << 4
        else:
            encoded.append(nibble)
    return encoded


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--out", type=Path, default=ROOT / "main/voice/registration")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    manifest = {"repository": "https://github.com/78/xiaozhi-esp32", "commit": COMMIT,
                "license": "MIT", "license_file": "licenses/xiaozhi-MIT.txt", "locales": {}}
    with tarfile.open(args.archive, "r:gz") as archive:
        license_text = archive.extractfile(f"xiaozhi-esp32-{COMMIT}/LICENSE").read()
        if license_text != (ROOT / manifest["license_file"]).read_bytes():
            raise ValueError("The checked-in MIT license differs from the pinned upstream license")
        manifest["license_sha256"] = hashlib.sha256(license_text).hexdigest()
        for locale, upstream in UPSTREAM_LOCALE.items():
            clips, hashes = [], {}
            for digit in range(10):
                path = f"main/assets/locales/{upstream}/{digit}.ogg"
                source = archive.extractfile(f"xiaozhi-esp32-{COMMIT}/{path}").read()
                clips.append(encode(source))
                hashes[path] = hashlib.sha256(source).hexdigest()
            output = b"".join(clips)
            (args.out / f"{locale}.bin").write_bytes(output)
            manifest["locales"][locale] = {
                "sources": hashes, "sha256": hashlib.sha256(output).hexdigest(),
            }
    (args.out / "UPSTREAM.json").write_text(json.dumps(manifest, indent=2) + "\n")


if __name__ == "__main__":
    main()
