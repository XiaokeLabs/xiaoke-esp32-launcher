"""Host-side checks for protocol v2 source artifacts; device esp_ota_end verifies the image."""
import re
import struct

CHIPS = {'esp32': 0x00, 'esp32c3': 0x05, 'esp32s3': 0x09,
         'esp32c6': 0x0d, 'esp32p4': 0x12, 'esp32c5': 0x17, 'esp32s31': 0x20}
TYPES = {'app': 0, 'data': 1}
SUBTYPES = {'factory': 0, 'ota_0': 0x10, 'ota': 0, 'phy': 1, 'nvs': 2, 'spiffs': 0x82}


def launcher_image_identity(data, base_code):
    offset = 24 + 8 + 256  # Image header, first segment header, ESP-IDF app descriptor.
    if len(data) < offset + 74:
        raise ValueError('Launcher image is missing its upgrade identity')
    marker, identity, code = struct.unpack_from('<8sB65s', data, offset)
    if (marker != b'XKOTA001' or identity != 2 or not base_code
            or b'\0' not in code or code.split(b'\0', 1)[0] != base_code.encode()):
        raise ValueError('Launcher image identity differs from the selected launcher code')
    return identity


def validate_image(data, target, capacity):
    if len(data) < 288 or data[0] != 0xe9 or struct.unpack_from('<H', data, 12)[0] != CHIPS[target]:
        raise ValueError('Expected a raw application binary for the selected chip')
    if len(data) > capacity:
        raise ValueError('Application exceeds partition capacity')
    if struct.unpack_from('<I', data, 32)[0] != 0xabcd5432:
        raise ValueError('Missing ESP-IDF app descriptor; merged flash images are forbidden')
    version = data[48:80].split(b'\0', 1)[0].decode('ascii')
    idf = data[144:176].split(b'\0', 1)[0].decode('ascii')
    if not version or not re.fullmatch(r'v6\.1(?:\.\d+)?(?:[-+].*)?', idf):
        raise ValueError(f'Invalid version or SDK outside IDF 6.1.x: {idf}')
    return version, idf


def validate_complete_recovery(manifest, size):
    recovery = manifest.get('recovery')
    if (not isinstance(recovery, dict) or recovery.get('full_image') is not True
            or type(recovery.get('flash_offset')) is not int or recovery['flash_offset'] != 0
            or type(recovery.get('flash_size')) is not int or recovery['flash_size'] != size
            or type(manifest.get('size')) is not int or manifest['size'] != size or size <= 0):
        raise ValueError('Invalid complete recovery image metadata')


def validate_clean_recovery(image, app):
    """Persistent settings, boot handoff and all space after the launcher start erased."""
    end = 0x20000 + len(app)
    if not app or image[0x20000:end] != app:
        raise ValueError('Recovery contains a different app')
    for start, stop in ((0x9000, 0x20000), (end, len(image))):
        if image.count(b'\xff', start, stop) != stop - start:
            raise ValueError('Recovery contains data outside its boot and launcher regions')


def validate_partition_table(data, csv):
    expected = []
    for row in csv.splitlines():
        if not row or row.startswith('#'): continue
        name, kind, sub, offset, size, flags = row.split(',')
        expected.append((TYPES[kind], SUBTYPES[sub], int(offset, 0), int(size, 0), name, 0))
    actual = []
    for offset in range(0, len(data) - 31, 32):
        magic, kind, sub, start, size, label, flags = struct.unpack_from('<HBBII16sI', data, offset)
        if magic in (0xffff, 0xebeb): break
        if magic != 0x50aa: raise ValueError('Invalid partition table binary')
        actual.append((kind, sub, start, size, label.split(b'\0', 1)[0].decode('ascii'), flags))
    if actual != expected:
        raise ValueError('Effective built partition table differs from the shared layout')
