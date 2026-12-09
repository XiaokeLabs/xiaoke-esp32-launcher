"""Install protocol v2: fixed recovery layout plus a runtime-managed free pool.

The initial table intentionally has five entries.  ``app`` is a replaceable
placeholder; the installer may resize it and append an ``assets`` SPIFFS entry
after validating the downloaded image's install description.  The four
recovery entries and their offsets never move.
"""
import hashlib

PROTOCOL_VERSION = 2
IDF_VERSION = "6.1.0"
UPSTREAM_COMMIT = "a78ca19d5bc9a12ee0853b9f509530276d36aa03"
FACTORY_GROWTH_RESERVE = 128 * 1024
FACTORY_TIERS = (0x180000, 0x1c0000, 0x200000)


def recommended_factory_size(image_size, flash_mb, compact_factory=None):
    """Provisioning budget; changing an installed boundary needs full recovery."""
    if not isinstance(image_size, int) or image_size <= 0:
        raise ValueError('A measured complete Core image is required')
    if flash_mb == 4:
        if compact_factory is None or image_size > compact_factory:
            raise ValueError('Complete Core exceeds the frozen 4 MiB factory budget')
        partition_csv(flash_mb, compact_factory)
        return compact_factory
    if flash_mb not in (8, 16, 32):
        raise ValueError('Unsupported Flash capacity')
    for size in FACTORY_TIERS:
        if image_size + FACTORY_GROWTH_RESERVE <= size:
            return size
    raise ValueError('Core plus growth reserve exceeds the reviewed factory tiers')


def partition_csv(flash_mb, factory_size=None):
    if flash_mb not in (4, 8, 16, 32):
        raise ValueError("Unsupported Flash capacity; a reviewed profile is required")
    default_factory, app_size = {4: (0x200000, 0x100000), 8: (0x200000, 0x400000),
                              16: (0x200000, 0x600000), 32: (0x200000, 0x600000)}[flash_mb]
    factory_size = default_factory if factory_size is None else factory_size
    if (not isinstance(factory_size, int) or factory_size < 0x100000 or
        factory_size > default_factory or factory_size % 0x10000):
        raise ValueError('A reviewed 64 KiB-aligned factory budget is required')
    app_offset = 0x20000 + factory_size
    rows = [("nvs", "data", "nvs", 0x9000, 0x6000),
            ("otadata", "data", "ota", 0xf000, 0x2000),
            ("phy_init", "data", "phy", 0x11000, 0x1000),
            ("factory", "app", "factory", 0x20000, factory_size),
            ("app", "app", "ota_0", app_offset, app_size)]
    return f"# xiaoke install protocol v{PROTOCOL_VERSION}\n# Name,Type,SubType,Offset,Size,Flags\n" + "".join(
        f"{name},{kind},{subtype},0x{offset:x},0x{size:x},\n"
        for name, kind, subtype, offset, size in rows)


def layout_id(csv):
    return hashlib.sha256(csv.encode()).hexdigest()


def capacities(flash_mb, factory_size=None):
    result = {line.split(',')[0]: int(line.split(',')[4], 0)
              for line in partition_csv(flash_mb, factory_size).splitlines() if not line.startswith('#')}
    result['flash_size'] = flash_mb * 0x100000
    result['dynamic_start'] = result['app'] and next(
        int(line.split(',')[3], 0) for line in partition_csv(flash_mb, factory_size).splitlines()
        if line.startswith('app,'))
    result['dynamic_end'] = result['flash_size']
    return result


def base_update_source_csv(flash_mb, image_size, factory_size=None):
    """Update source images describe the real Base size, independently of the
    initial app placeholder. The device allocates the destination dynamically;
    this source table is never flashed over the recovery partition table.
    """
    pool = capacities(flash_mb, factory_size)
    size = (image_size + 0xffff) & ~0xffff
    if image_size <= 0 or size > pool['dynamic_end'] - pool['dynamic_start']:
        raise ValueError('Base update does not fit the dynamic pool')
    rows = []
    for line in partition_csv(flash_mb, factory_size).splitlines():
        if line.startswith('app,'):
            fields = line.split(',')
            fields[4] = hex(size)
            line = ','.join(fields)
        rows.append(line)
    return '\n'.join(rows) + '\n'


def app_source_csv(flash_mb):
    """Partition table embedded in a merged Xiaozhi source artifact.

    This is deliberately different from the five-entry Base table: it tells
    the installer where the App's assets are located in the downloaded merged
    image.  The Base never flashes this table verbatim.
    """
    fixed = partition_csv(flash_mb)
    rows = [line for line in fixed.splitlines() if line and not line.startswith('#')]
    app = next(line for line in rows if line.startswith('app,'))
    app_offset = int(app.split(',')[3], 0)
    app_size = int(app.split(',')[4], 0)
    assets_offset = app_offset + app_size
    assets_size = flash_mb * 0x100000 - assets_offset
    return fixed + f"assets,data,spiffs,0x{assets_offset:x},0x{assets_size:x},\n"
