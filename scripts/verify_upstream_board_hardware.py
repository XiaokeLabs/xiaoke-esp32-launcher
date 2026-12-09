#!/usr/bin/env python3
"""Trace exact Core variants to locked upstream board sources and compare explicit values."""
import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
import hashlib
from itertools import product
import json
import math
import operator
from pathlib import Path
import re
import subprocess
import tarfile
from zipfile import ZipFile

from analyze_base_eligibility import verified_exclusions
from build_board import upstream_cpu_240mhz, upstream_qio

ROOT = Path(__file__).resolve().parents[1]
DEFINE = re.compile(r'^[ \t]*#[ \t]*define[ \t]+([A-Z][A-Za-z_0-9]*)[ \t]+([^/\n]+)', re.MULTILINE)
CPP_COMMENT = re.compile(r'/\*.*?\*/|//[^\n]*', re.S)
UPSTREAM_KCONFIG = 'main/Kconfig.projbuild'
UPSTREAM_CMAKE = 'main/CMakeLists.txt'
UPSTREAM_SETTINGS = 'main/settings.cc'
UPSTREAM_COMPONENTS = 'main/idf_component.yml'
UPSTREAM_SPI_DISPLAY = 'main/display/lcd_display.cc'
COMMON_EPD = 'main/display/epd_display/epd_display.cc'
EPD_29_HEADER = 'main/display/epd_display/epd_display_2_9.h'
CODEC_HEADERS = {f'{codec}AudioCodec': f'main/audio/codecs/{codec.lower()}_audio_codec.h'
                 for codec in ('Box', 'Es8311', 'Es8388', 'Es8389')}
CODEC_HEADERS.update(
    Tcamerapluss3AudioCodec='main/boards/lilygo/t-cameraplus-s3/tcamerapluss3_audio_codec.h',
    Tcircles3AudioCodec='main/boards/lilygo/t-circle-s3/tcircles3_audio_codec.h',
    WaveshareAudioCodec='main/boards/waveshare/esp32-s3-touch-lcd-7c/waveshare_audio_codec.h',
    NoAudioCodecSimplex='main/audio/codecs/no_audio_codec.h',
)


def hardware_path(name):
    return (name in {UPSTREAM_KCONFIG, UPSTREAM_CMAKE, UPSTREAM_SETTINGS, UPSTREAM_COMPONENTS, UPSTREAM_SPI_DISPLAY,
                     COMMON_EPD, EPD_29_HEADER} or
            name in CODEC_HEADERS.values() or
            name.startswith('sdkconfig.defaults') or
            name.startswith('main/boards/') and
            (Path(name).suffix in {'.h', '.json', '.cc', '.cpp'} or Path(name).name.startswith('README')))


def source_tree(path, commit):
    prefix = f'xiaozhi-esp32-{commit}/'
    if path.is_dir():
        head = subprocess.check_output(['git', '-C', str(path), 'rev-parse', 'HEAD'], text=True).strip()
        if head != commit:
            raise ValueError(f'upstream HEAD {head} differs from lock {commit}')
        if subprocess.check_output(['git', '-C', str(path), 'status', '--porcelain', '--untracked-files=no',
                                    '--', 'main/boards', UPSTREAM_KCONFIG, UPSTREAM_CMAKE, UPSTREAM_SETTINGS,
                                    UPSTREAM_COMPONENTS, UPSTREAM_SPI_DISPLAY,
                                    COMMON_EPD, EPD_29_HEADER,
                                    'sdkconfig.defaults*',
                                    *CODEC_HEADERS.values()], text=True):
            raise ValueError('upstream checkout contains modified hardware files')
        tracked = subprocess.check_output(['git', '-C', str(path), 'ls-files'], text=True).splitlines()
        return {name: (path / name).read_bytes() for name in tracked if hardware_path(name)}
    files = {}
    with tarfile.open(path, 'r:gz') as archive:
        for member in archive:
            if member.name != prefix.rstrip('/') and not member.name.startswith(prefix):
                raise ValueError('archive root differs from locked upstream commit')
            name = member.name.removeprefix(prefix)
            if member.isfile() and hardware_path(name):
                files[name] = archive.extractfile(member).read()
    if 'sdkconfig.defaults' not in files:
        raise ValueError('archive is missing upstream SDK defaults')
    return files


def verify_file_blobs(tree, files, commit):
    manifest = json.loads(tree.read_text())
    if manifest.get('sha') != commit or manifest.get('truncated') is not False:
        raise ValueError('Git tree is incomplete or differs from the upstream lock')
    index = {entry['path']: entry['sha'] for entry in manifest['tree']
             if entry['type'] == 'blob' and hardware_path(entry['path'])}
    if missing := index.keys() - files.keys():
        raise ValueError(f'upstream hardware source is missing {len(missing)} locked files')

    for name, payload in files.items():
        blob = hashlib.sha1(f'blob {len(payload)}\0'.encode() + payload).hexdigest()
        if blob != index.get(name):
            raise ValueError(f'{name}: file differs from the locked upstream Git blob')


def local_headers(source, entry, settings=None):
    headers = {}
    def visit(path):
        if path in headers or path not in source:
            return
        body = active_variant_source(source[path], settings) if settings else source[path]
        headers[path] = body
        code = CPP_COMMENT.sub('', body.decode('utf-8', errors='replace'))
        for name in re.findall(r'^\s*#\s*include\s+"([^"\n]+\.h)"', code, re.MULTILINE):
            child = Path(name)
            if not child.is_absolute() and '..' not in child.parts:
                visit((Path(path).parent / child).as_posix())
    visit(entry)
    return headers


@dataclass(frozen=True)
class ConfigChoice:
    name: str
    members: frozenset[str]
    enabled_if: tuple[str, ...]
    default: str | None


def display_choices(kconfig):
    choices = []
    for indent, name, body in re.findall(r'^([ \t]*)choice[ \t]+([A-Za-z_0-9]+)[ \t]*\n(.*?)^\1endchoice\b',
                                         kconfig.decode('utf-8'), re.MULTILINE | re.DOTALL):
        blocks = re.split(r'^[ \t]*config[ \t]+([A-Za-z_0-9]+)[ \t]*\n', body, flags=re.MULTILINE)
        header = blocks[0]
        options = dict(zip(blocks[1::2], blocks[2::2]))
        defaults = re.findall(r'^[ \t]*default[ \t]+(.+)$', header, re.MULTILINE)
        choice = defaults[0].strip() if len(defaults) == 1 else None
        # Only infer a default when it is unconditional within this choice
        # and the member itself has no visibility conditions.
        # An indented choice may inherit a parent condition. Explicit SDK
        # selections still establish which siblings are disabled.
        default = (f'CONFIG_{choice}' if not indent and choice in options and
                   not re.search(r'^[ \t]*(?:optional|(?:bool|prompt).*\bif)\b', header, re.MULTILINE) and
                   not re.search(r'^[ \t]*(?:depends on|(?:bool|prompt).*\bif)\b',
                                 options[choice], re.MULTILINE)
                   else None)
        choices.append(ConfigChoice(name, frozenset(f'CONFIG_{option}' for option in options),
                                    tuple(re.findall(r'^[ \t]*depends on[ \t]+(.+)$', header, re.MULTILINE)),
                                    default))
    return choices


def disabled_kconfig_defaults(kconfig, choices):
    text = kconfig.decode('utf-8')
    blocks = re.split(r'^[ \t]*(?:config|menuconfig)[ \t]+([A-Za-z_0-9]+)[ \t]*\n', text, flags=re.MULTILINE)
    definitions = Counter(blocks[1::2])
    reverse_dependencies = set(re.findall(r'^[ \t]*(?:select|imply)[ \t]+([A-Za-z_0-9]+)', text, re.MULTILINE))
    choice_members = {symbol for choice in choices for symbol in choice.members}
    entries = [(name, re.split(r'^[ \t]*(?:choice|endchoice|menu|endmenu|if|endif|source|comment)\b',
                               body, maxsplit=1, flags=re.MULTILINE)[0])
               for name, body in zip(blocks[1::2], blocks[2::2])]
    return {f'CONFIG_{name}' for name, body in entries
            if definitions[name] == 1 and name not in reverse_dependencies and f'CONFIG_{name}' not in choice_members
            and re.search(r'^[ \t]*bool\b', body, re.MULTILINE)
            and re.findall(r'^[ \t]*(?:default|def_bool|def_tristate)[ \t]+(.+)$', body, re.MULTILINE) == ['n']}


def board_directory_routes(cmake):
    routes = defaultdict(set)
    blocks = re.split(r'^[ \t]*(?:if|elseif)\(([A-Za-z0-9_]+)\)[ \t]*(?:#[^\n]*)?\n|^[ \t]*(?:else|endif)\(',
                      cmake.decode('utf-8'), flags=re.MULTILINE)
    for symbol, body in zip(blocks[1::2], blocks[2::2]):
        if not symbol or not symbol.startswith('CONFIG_BOARD_TYPE_'):
            continue
        dirs = set(re.findall(r'^[ \t]*set\(BOARD_DIR\s+"([^"\n]+)"\)', body, re.MULTILINE))
        routes[symbol].update(dirs)
    return routes


def matches_board_route(build, board_dir, symbol, routes, members):
    explicit = {m[1] for line in build.get('sdkconfig_append', [])
                if (m := re.fullmatch(r'(CONFIG_BOARD_TYPE_[A-Za-z0-9_]+)=y', line.strip())) and m[1] in members}
    return symbol in members and routes.get(symbol) == {board_dir} and explicit in (set(), {symbol})


def condition_value(expr, symbol_value, defined_value=None):
    """Evaluate the boolean subset. Unknown symbols or syntax stay unknown."""
    tokens = re.findall(r'\w+|\|\||&&|[^\s]', expr)
    index = 0

    def operand():
        nonlocal index
        if index == len(tokens):
            raise ValueError
        token = tokens[index]
        index += 1
        if token == '!':
            value = operand()
            return not value if value is not None else None
        if token == '(':
            value = chain('||')
            if index == len(tokens) or tokens[index] != ')':
                raise ValueError
            index += 1
            return value
        if token in ('y', 'n', '1', '0'):
            return token in ('y', '1')
        if token == 'defined' and defined_value is not None:
            parenthesized = index < len(tokens) and tokens[index] == '('
            index += parenthesized
            if index == len(tokens) or not re.fullmatch(r'[A-Za-z_]\w*', tokens[index]):
                raise ValueError
            name = tokens[index]
            index += 1
            if parenthesized:
                if index == len(tokens) or tokens[index] != ')':
                    raise ValueError
                index += 1
            return defined_value(name)
        if re.fullmatch(r'[A-Za-z_]\w*', token):
            return symbol_value(token)
        raise ValueError

    def chain(joiner):
        nonlocal index
        term = operand if joiner == '&&' else lambda: chain('&&')
        values = [term()]
        while index < len(tokens) and tokens[index] == joiner:
            index += 1
            values.append(term())
        decisive = joiner == '||'
        return decisive if decisive in values else None if None in values else not decisive

    try:
        result = chain('||')
        return result if index == len(tokens) else None
    except ValueError:
        return None


def variant_settings(build, choices, *, sdk_defaults=(), disabled_defaults=(), board=None, target=None):
    settings = dict.fromkeys(disabled_defaults, False)
    for line in [*sdk_defaults, *build.get('sdkconfig_append', [])]:
        line = line.strip()
        if match := re.fullmatch(r'(CONFIG_[A-Za-z_0-9]+)=([yn])', line):
            settings[match[1]] = match[2] == 'y'
        elif match := re.fullmatch(r'# (CONFIG_[A-Za-z_0-9]+) is not set', line):
            settings[match[1]] = False
    if board:
        settings.setdefault(board, True)
    if target:
        settings[f'CONFIG_IDF_TARGET_{target.upper()}'] = True
    for choice in choices:
        selected = {symbol for symbol in choice.members if settings.get(symbol) is True}
        if len(selected) > 1:
            raise ValueError(f'{build["name"]}: conflicting upstream display choices {sorted(selected)}')
        if selected:
            settings.update((symbol, False) for symbol in choice.members - selected)
    # Some panel choices depend on a preceding choice's default.
    changed = True
    while changed:
        changed = False
        for choice in choices:
            if (not choice.default or settings.get(choice.default) is not None or
                    not all(condition_value(expr, lambda s: settings.get(f'CONFIG_{s}')) is True
                            for expr in choice.enabled_if)):
                continue
            settings.update((member, member == choice.default) for member in choice.members)
            changed = True
    return settings


@dataclass
class SourceBranch:
    active: bool
    entry: dict[str, tuple]
    pending: bool
    exits: list[dict]


def active_variant_source(payload, settings, local_selectors=None):
    """Keep every possible branch unless the exact variant rules it out."""
    unknown = (None, None)
    inputs = {name: (value, value) for name, value in settings.items()}
    if local_selectors:
        inputs.update({name: (False, False) for name in local_selectors})
    macros = inputs.copy()

    def defined(name):
        return macros.get(name, unknown)[0]

    def match_condition(directive, expr):
        if directive in ('ifdef', 'ifndef'):
            value = defined(expr)
            return not value if directive == 'ifndef' and value is not None else value
        return condition_value(expr, lambda name: macros.get(name, unknown)[1], defined)

    def merge(alternatives):
        facts = {}
        for name in set().union(*alternatives):
            states = [branch.get(name, unknown) for branch in alternatives]
            presence, value = zip(*states)
            facts[name] = (presence[0] if len(set(presence)) == 1 else None,
                           value[0] if len(set(value)) == 1 else None)
        return facts

    code = CPP_COMMENT.sub(lambda match: '\n' * match[0].count('\n') or ' ',
                           payload.decode('utf-8', errors='replace'))
    result, stack = [], []
    active = True
    for line in code.splitlines():
        directive = re.match(r'^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b\s*(.*)$', line)
        if not directive:
            if active:
                result.append(line)
                if mutation := re.match(r'^\s*#\s*(define|undef)[ \t]+([A-Za-z_]\w*)(.*)$', line):
                    op, name, tail = mutation.groups()
                    value = re.fullmatch(r'([01])|\(\s*([01])\s*\)', tail.strip())
                    macros[name] = ((True, (value[1] or value[2]) == '1' if value else None)
                                    if op == 'define' else (False, False))
                elif re.match(r'^\s*#\s*include\b', line):
                    # An unexpanded include can change file-local macros.
                    macros = {name: fact for name, fact in macros.items() if name in inputs}
            continue
        kind, expr = directive.groups()
        if kind in ('if', 'ifdef', 'ifndef'):
            match = match_condition(kind, expr.strip())
            stack.append(SourceBranch(active, macros.copy(), active and match is not True, []))
            active = active and match is not False
        else:
            if not stack:
                return payload
            branch = stack[-1]
            if active:
                branch.exits.append(macros)
            if kind == 'endif':
                if branch.pending:
                    branch.exits.append(branch.entry)
                macros = merge(branch.exits) if branch.exits else branch.entry.copy()
                active = branch.active
                stack.pop()
            else:
                macros = branch.entry.copy()
                match = True if kind == 'else' else match_condition(kind, expr.strip())
                active = branch.pending and match is not False
                branch.pending &= match is not True
    if stack:
        return payload
    if local_selectors is not None:
        local_selectors.update((name, defined(name)) for name in local_selectors)
    return '\n'.join(result).encode()


# These selectors are private to the pinned board headers. The hashes bind
# the assumption about compiler inputs to the reviewed source structure.
PRIVATE_PANEL_SELECTORS = {
    'main/boards/chd/chd-esp32s3-box/config.h': (
        '1500c7c6dae73a4ac62806c6d102ff15aaf2b1fab673938862a67931ad92a310',
        ('USE_LCD_2_8', 'USE_LCD_3_5', 'USE_LCD_3_5_TFT', 'USE_LCD_ST7789_320X240_2_8',
         'USE_LCD_ST7796_480X320_3_5', 'USE_LCD_ST7796_480X320_3_5_TFT'),
    ),
    'main/boards/lilygo/t-cameraplus-s3/pin_config.h': (
        'd2f4899eeaef8ad7cf68f1db0da03b2189ecdbe8fb5d8a4c1b35af49428fbfdc',
        ('T_CameraPlus_S3_V1_0_V1_1', 'T_CameraPlus_S3_V1_2'),
    ),
    'main/boards/espressif/esp32-s3-korvo-2-v3.0/config.h': (
        '350471ee917d64460cdbcf1698d6861113bd43c9d17a0fc3cbffa83864f42df2',
        ('LCD_TYPE_ILI9341_SERIAL',),
    ),
    'main/boards/espressif/esp32-s3-korvo-2-v3.0-rndis/config.h': (
        '350471ee917d64460cdbcf1698d6861113bd43c9d17a0fc3cbffa83864f42df2',
        ('LCD_TYPE_ILI9341_SERIAL',),
    ),
    'main/boards/waveshare/esp32-s3-audio-board/config.h': (
        'ca48ec52964ee3611d414af14e9889a5b179a13c94a093e163c2f7dd0487fdb7',
        ('LCD_TYPE_JD9853_SERIAL', 'LCD_TYPE_ST7789_SERIAL'),
    ),
}
SELECTED_DISPLAY_METHODS = {
    'LCD_TYPE_ILI9341_SERIAL': ('InitializeIli9341Display', 'InitializeSt7789Display'),
    'LCD_TYPE_JD9853_SERIAL': ('InitializeJd9853Display', 'InitializeSt7789Display'),
}


def active_board_headers(source, prefix, settings):
    headers = local_headers(source, prefix + 'config.h', settings)
    if not settings:
        return headers, {}
    selectors = {}
    for path in headers:
        if path not in PRIVATE_PANEL_SELECTORS:
            continue
        digest, names = PRIVATE_PANEL_SELECTORS[path]
        if hashlib.sha256(source[path]).hexdigest() != digest:
            continue
        compiler_inputs = (source.get(UPSTREAM_CMAKE, b''), source.get(prefix + 'config.json', b''))
        tokens = re.compile(rb'(?:\b|-D)(?:' + b'|'.join(name.encode() for name in names) + rb')\b')
        if any(tokens.search(CPP_COMMENT.sub('', item.decode()).encode()) for item in compiler_inputs):
            continue
        local = dict.fromkeys(names)
        headers[path] = active_variant_source(source[path], settings, local)
        selectors.update((name, value) for name, value in local.items() if value is not None)
    return headers, selectors


def active_board_code(payload, settings, selectors):
    if not re.search(rb'^\s*#\s*include\s+"config\.h"', payload, re.MULTILINE):
        selectors = {}
    active = active_variant_source(payload, {**settings, **selectors}) if settings else payload
    for selector, methods in SELECTED_DISPLAY_METHODS.items():
        if selector not in selectors:
            continue
        selected, discarded = methods if selectors[selector] else methods[::-1]
        code = active.decode()
        if (len(re.findall(rf'\b{selected}\s*\(\s*\)\s*;', code)) != 1 or
                len(re.findall(rf'\b{discarded}\b', code)) != 1):
            continue
        method = re.search(rf'^([ \t]*)void\s+{discarded}\s*\(\s*\)\s*\{{.*?^\1\}}',
                           code, re.MULTILINE | re.DOTALL)
        if method:
            active = (code[:method.start()] + code[method.end():]).encode()
    return active


def numeric_macros(source):
    expressions = defaultdict(set)
    if source:
        for name, value in DEFINE.findall(source.decode('utf-8', errors='replace')):
            value = value.strip()
            while value.startswith('(') and value.endswith(')'):
                value = value[1:-1].strip()
            if cast := re.fullmatch(r'static_cast\s*<\s*gpio_num_t\s*>\s*\(\s*(\w+)\s*\)', value):
                value = cast[1]
            expressions[name].add(value)

    def resolve(value, stack):
        if value in ('false', 'true', 'GPIO_NUM_NC'):
            return {'false': {0}, 'true': {1}, 'GPIO_NUM_NC': {-1}}[value]
        if re.fullmatch(r'GPIO_NUM_\d+', value):
            return {int(value.removeprefix('GPIO_NUM_'))}
        if re.fullmatch(r'-?\d+', value):
            return {int(value)}
        if re.fullmatch(r'-?0[xX][0-9a-fA-F]+', value):
            return {int(value, 16)}
        if re.fullmatch(r'\d+(?:\s*\*\s*\d+)+', value):
            return {math.prod(map(int, value.split('*')))}
        if re.fullmatch(r'\w+(?:\s*\*\s*\w+)+', value):
            factors = [resolve(factor.strip(), stack) for factor in value.split('*')]
            return {math.prod(values) for values in product(*factors)}
        if value not in expressions or value in stack:
            return set()
        return set().union(*(resolve(member, stack | {value}) for member in expressions[value]))

    return {key: values for key in expressions if (values := resolve(key, set()))}


# Use matching physical fields rather than deriving GPIO from an on-screen key label.
PANEL = {
    'width': ('DISPLAY_WIDTH', 'LCD_H_RES', 'QSPI_LCD_H_RES', 'EXAMPLE_LCD_H_RES'),
    'height': ('DISPLAY_HEIGHT', 'LCD_V_RES', 'QSPI_LCD_V_RES', 'EXAMPLE_LCD_V_RES'),
    'mirror_x': ('DISPLAY_MIRROR_X',),
    'mirror_y': ('DISPLAY_MIRROR_Y',),
    'swap_xy': ('DISPLAY_SWAP_XY',),
    'offset_x': ('DISPLAY_OFFSET_X',),
    'offset_y': ('DISPLAY_OFFSET_Y',),
    'backlight': ('DISPLAY_BACKLIGHT_PIN', 'DISPLAY_BL', 'QSPI_PIN_NUM_LCD_BL'),
    'backlight_active_low': ('DISPLAY_BACKLIGHT_OUTPUT_INVERT',),
    'clock_hz': ('DISPLAY_SPI_SCLK_HZ',),
    'invert': ('DISPLAY_INVERT_COLOR',),
    'spi_mode': ('DISPLAY_SPI_MODE',),
    'sclk': ('DISPLAY_CLK_PIN', 'DISPLAY_SCLK_PIN', 'DISPLAY_SPI_SCLK_PIN',
             'DISPLAY_SPI_SCK_PIN', 'DISPLAY_SCLK', 'DISPLAY_CLK_GPIO', 'LCD_SCLK_PIN',
             'QSPI_PIN_NUM_LCD_PCLK', 'EXAMPLE_PIN_NUM_LCD_PCLK',
             'EPD_SCK_PIN', 'RLCD_SCK_PIN', 'DISPLAY_QSPI_SCLK_PIN', 'BSP_SPI3_HOST_PCLK'),
    'mosi': ('DISPLAY_MOSI_PIN', 'DISPLAY_SPI_MOSI_PIN', 'DISPLAY_MOSI_GPIO',
             'DISPLAY_MOSI', 'LCD_MOSI_PIN', 'DISPLAY_DATA0_PIN',
             'QSPI_PIN_NUM_LCD_DATA0', 'EXAMPLE_PIN_NUM_LCD_DATA0', 'EPD_MOSI_PIN', 'RLCD_MOSI_PIN',
             'DISPLAY_QSPI_D0_PIN', 'BSP_SPI3_HOST_DATA0'),
    'dc': ('DISPLAY_DC_PIN', 'DISPLAY_SPI_DC_PIN', 'DISPLAY_DC', 'DISPLAY_DC_GPIO',
           'EPD_DC_PIN', 'RLCD_DC_PIN'),
    'cs': ('DISPLAY_CS_PIN', 'DISPLAY_SPI_CS_PIN', 'DISPLAY_CS', 'DISPLAY_CS_GPIO',
           'QSPI_PIN_NUM_LCD_CS', 'EPD_CS_PIN', 'RLCD_CS_PIN', 'DISPLAY_QSPI_CS_PIN'),
    'reset': ('DISPLAY_RST_PIN', 'DISPLAY_RESET_PIN', 'DISPLAY_SPI_RESET_PIN', 'DISPLAY_RST_GPIO',
              'DISPLAY_RST', 'DISPLAY_RES', 'LCD_RST_PIN', 'LCD_RST_GPIO',
              'QSPI_PIN_NUM_LCD_RST', 'PIN_NUM_LCD_RST', 'EXAMPLE_PIN_NUM_LCD_RST',
              'EPD_RST_PIN', 'RLCD_RST_PIN', 'DISPLAY_QSPI_RESET_PIN'),
    'data1': ('QSPI_PIN_NUM_LCD_DATA1', 'EXAMPLE_PIN_NUM_LCD_DATA1', 'DISPLAY_DATA1_PIN',
              'DISPLAY_QSPI_D1_PIN', 'BSP_SPI3_HOST_DATA1'),
    'data2': ('QSPI_PIN_NUM_LCD_DATA2', 'EXAMPLE_PIN_NUM_LCD_DATA2', 'DISPLAY_DATA2_PIN',
              'DISPLAY_QSPI_D2_PIN', 'BSP_SPI3_HOST_DATA2'),
    'data3': ('QSPI_PIN_NUM_LCD_DATA3', 'EXAMPLE_PIN_NUM_LCD_DATA3', 'DISPLAY_DATA3_PIN',
              'DISPLAY_QSPI_D3_PIN', 'BSP_SPI3_HOST_DATA3'),
}
TOUCH = {
    'sda': ('TP_PIN_NUM_SDA', 'TP_PIN_NUM_TP_SDA', 'TOUCH_I2C_SDA_PIN', 'TOUCH_SDA_GPIO', 'TOUCH_SDA_PIN',
            'LCD_TP_SDA', 'I2C_Touch_SDA_PIN', 'BSP_TOUCH_I2C_SDA'),
    'scl': ('TP_PIN_NUM_SCL', 'TP_PIN_NUM_TP_SCL', 'TOUCH_I2C_SCL_PIN', 'TOUCH_SCL_GPIO', 'TOUCH_SCL_PIN',
            'LCD_TP_SCL', 'I2C_Touch_SCL_PIN', 'BSP_TOUCH_I2C_SCL'),
    'interrupt': ('TP_PIN_NUM_INT', 'TP_PIN_NUM_TP_INT', 'TOUCH_INT_GPIO', 'TOUCH_INT_PIN', 'DISPLAY_TOUCH_INT_PIN',
                  'TP_INT_PIN', 'TP_INT', 'TOUCH_INT'),
    'reset': ('TP_PIN_NUM_RST', 'TP_PIN_NUM_TP_RST', 'TOUCH_RST_GPIO', 'TOUCH_RST_PIN', 'DISPLAY_TOUCH_RST_PIN',
              'TP_RST_PIN', 'TP_RST', 'TOUCH_RST'),
    'address_select_gpio': ('BSP_LCD_TOUCH_INT',),
}
AUDIO_CODEC = {
    'sda': ('AUDIO_CODEC_I2C_SDA_PIN',),
    'scl': ('AUDIO_CODEC_I2C_SCL_PIN',),
    'mclk': ('AUDIO_I2S_GPIO_MCLK',),
    'pa': ('AUDIO_CODEC_PA_PIN', 'AUDIO_CODEC_GPIO_PA', 'AUDIO_CODEC_I2C_PA_EN', 'BSP_PA_PIN'),
}
AUDIO_DUPLEX = {
    'bclk': ('AUDIO_I2S_GPIO_BCLK',),
    'ws': ('AUDIO_I2S_GPIO_WS',),
    'dout': ('AUDIO_I2S_GPIO_DOUT',),
    'din': ('AUDIO_I2S_GPIO_DIN',),
}
AUDIO_SIMPLEX = {
    'bclk': ('AUDIO_I2S_SPK_GPIO_BCLK',),
    'ws': ('AUDIO_I2S_SPK_GPIO_LRCK',),
    'dout': ('AUDIO_I2S_SPK_GPIO_DOUT',),
    'mic_bclk': ('AUDIO_I2S_MIC_GPIO_SCK',),
    'mic_ws': ('AUDIO_I2S_MIC_GPIO_WS',),
    'din': ('AUDIO_I2S_MIC_GPIO_DIN',),
}
PANEL_INITIALIZERS = {
    'esp_lcd_panel_io_spi_config_t': {
        'pclk_hz': 'clock_hz', 'spi_mode': 'spi_mode', 'cs_gpio_num': 'cs', 'dc_gpio_num': 'dc',
    },
    'esp_lcd_panel_dev_config_t': {'reset_gpio_num': 'reset'},
    'esp_lcd_rgb_panel_config_t': {'pclk_hz': 'clock_hz'},
    'spi_bus_config_t': {'mosi_io_num': 'mosi', 'data0_io_num': 'mosi', 'sclk_io_num': 'sclk',
                         'data1_io_num': 'data1', 'data2_io_num': 'data2', 'data3_io_num': 'data3',
                         'miso_io_num': 'data1', 'quadwp_io_num': 'data2', 'quadhd_io_num': 'data3'},
    'esp_lcd_touch_config_t': {'rst_gpio_num': 'touch.reset', 'int_gpio_num': 'touch.interrupt'},
}
PANEL_CALLS = {'invert_color': ('invert',), 'swap_xy': ('swap_xy',), 'mirror': ('mirror_x', 'mirror_y')}


def compare_fields(section, core, macros, fields):
    checks = []
    for field, keys in fields.items():
        if type(core.get(field)) not in (int, bool):
            continue
        used = [key for key in keys if key in macros]
        values = set().union(*(macros[key] for key in used))
        expected = sorted(values)
        matched = (len(values) == 1 and core[field] in values)
        status = ('equal' if matched else 'different' if values and core[field] not in values
                  else 'conditional' if values else 'unresolved')
        checks.append({'field': section + '.' + field, 'core': core[field],
                       'upstream_candidates': expected, 'symbols': used, 'status': status})
    return checks


def audio_checks(voice, name, macros, sources=(), codec_arguments=None):
    profiles = voice.get('profiles', {})
    profile = profiles.get(name)
    if profile is None:
        profile = next(iter(profiles.values())) if len(profiles) == 1 else voice
    pins = {**profile, **profile.get('pins', {})}
    codec = profile.get('codec', '')
    # Separate microphone and speaker clocks are distinct from duplex I2S.
    if codec == 'I2sSimplex':
        fields = AUDIO_SIMPLEX
    elif codec.startswith(('Es', 'Aw')) or codec in ('RawSpeaker', 'I2sDuplex'):
        fields = {**AUDIO_CODEC, **AUDIO_DUPLEX}
    else:
        fields = {}
    checks = compare_fields('audio', pins, macros, fields)
    if any(c['status'] == 'unresolved' and c['field'] in ('audio.sda', 'audio.scl') for c in checks):
        attach_panel_initializers([c for c in checks if c['status'] == 'unresolved'],
                                  audio_i2c_bus_values(sources, macros))
    if codec_arguments:
        attach_panel_initializers([c for c in checks if c['status'] == 'unresolved'],
                                  audio_constructor_pins(sources, macros, codec_arguments))
    if codec == 'Es8311':
        # The fifth argument is the MCLK pin, even when the board header
        # describes a GPIO that the constructor deliberately leaves unused.
        constructors = []
        for path, payload in sources:
            code = CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace'))
            for args in re.findall(r'\bstatic\s+Es8311AudioCodec\s+\w+\s*\(([^;()]*)\)\s*;', code):
                parts = [part.strip() for part in args.split(',')]
                if len(parts) >= 11:
                    constructors.append((path, parts[4]))
        if constructors and all(mclk == 'GPIO_NUM_NC' for _, mclk in constructors):
            for check in checks:
                if check['field'] == 'audio.mclk':
                    check.update(status='runtime-match' if check['core'] == -1 and pins.get('use_mclk') is False
                                 else 'runtime-different', runtime_candidates=[-1],
                                 runtime_sources=sorted({path for path, _ in constructors}))
    return checks


def explicit_sdk_options(overrides):
    # Upstream examples use both string flash sizes and Kconfig choices.
    options = dict(line.strip().split('=', 1) for line in overrides if line.startswith('CONFIG_') and '=' in line)
    result = {}
    sizes = {int(m[1]) for key, value in options.items()
             if (m := re.fullmatch(r'CONFIG_ESPTOOLPY_FLASHSIZE_(\d+)MB', key)) and value == 'y'}
    if m := re.fullmatch(r'"?(\d+)MB"?', options.get('CONFIG_ESPTOOLPY_FLASHSIZE', '')):
        sizes.add(int(m[1]))
    if len(sizes) == 1:
        result['flash_mb'] = sizes.pop()
    modes = [mode for mode in ('quad', 'oct', 'hex') if options.get(f'CONFIG_SPIRAM_MODE_{mode.upper()}') == 'y']
    if options.get('CONFIG_SPIRAM') == 'n':
        result['psram'] = 'none'
    elif len(modes) == 1:
        result['psram'] = modes[0]
    flash_modes = [mode for mode in ('opi', 'qio', 'qout', 'dio', 'dout')
                   if options.get(f'CONFIG_ESPTOOLPY_FLASHMODE_{mode.upper()}') == 'y']
    if len(flash_modes) == 1:
        result['flash_mode'] = flash_modes[0]
    for field, symbol in (('psram_speed_mhz', r'CONFIG_SPIRAM_SPEED_(\d+)M'),
                          ('cpu_mhz', r'CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_(\d+)'),
                          ('flash_freq_mhz', r'CONFIG_ESPTOOLPY_FLASHFREQ_(\d+)M'),
                          ('p4_min_revision', r'CONFIG_ESP32P4_REV_MIN_(\d+)')):
        values = [int(match[1]) for key, enabled in options.items()
                  if enabled == 'y' and (match := re.fullmatch(symbol, key))]
        if len(values) == 1:
            result[field] = values[0]
    return result


def memory_checks(source, variant, build):
    current = {}
    target = variant['target']
    layers = (
        ('sdkconfig.defaults', source.get('sdkconfig.defaults', b'').decode().splitlines()),
        (f'sdkconfig.defaults.{target}', source.get(f'sdkconfig.defaults.{target}', b'').decode().splitlines()),
        ('config.json/sdkconfig_append', build.get('sdkconfig_append', [])),
    )
    for filename, lines in layers:
        for field, expected in explicit_sdk_options([line.strip() for line in lines]).items():
            current[field] = (expected, filename)
    if current.get('psram', ('',))[0] == 'none':
        current.pop('psram_speed_mhz', None)
    return [{'field': 'memory.' + field, 'core': variant.get(field),
             'upstream_candidates': [expected], 'upstream_source': filename,
             'status': 'unresolved' if variant.get(field) is None else
             'equal' if variant.get(field) == expected else 'different'}
            for field, (expected, filename) in current.items()]


def launcher_memory_options(root, directory, variant):
    options = {}
    if upstream_qio(variant):
        options['flash_mode'] = 'qio'
    if upstream_cpu_240mhz(variant):
        options['cpu_mhz'] = 240
    for path in (root/'sdkconfig.defaults', directory/'sdkconfig.defaults',
                 directory/f"sdkconfig.{variant['name']}.defaults"):
        if path.is_file():
            options.update(explicit_sdk_options(path.read_text().splitlines()))
    return {**options, **variant}


def sdk_eligible(constraint, version):
    if not constraint:
        return True
    compare = {'<': operator.lt, '>': operator.gt, '<=': operator.le,
               '>=': operator.ge, '==': operator.eq}
    def levels(value):
        return tuple(int(part) for part in (value.split('.') + ['0', '0'])[:3])
    condition = re.fullmatch(r'(<=|>=|==|<|>)\s*(\d+\.\d+(?:\.\d+)?)', constraint.strip())
    if condition is None:
        raise ValueError(f'unsupported upstream SDK constraint {constraint!r}')
    return compare[condition[1]](levels(version), levels(condition[2]))


def upstream_inventory(source, sdk_version):
    variants = {}
    for path, contents in source.items():
        if not path.startswith('main/boards/') or not path.endswith('/config.json'):
            continue
        config = json.loads(contents)
        for build in config.get('builds', []):
            name = build['name']
            if name in variants:
                raise ValueError(f'duplicate upstream release name {name}')
            constraint = build.get('idf_version', config.get('idf_version'))
            variants[name] = {'board': path.removeprefix('main/boards/').removesuffix('/config.json'),
                              'target': config.get('target'), 'sdk_constraint': constraint,
                              'sdk_eligible': sdk_eligible(constraint, sdk_version)}
    return variants


def runtime_panel_gaps(sources):
    number = r'(-?(?:0[xX][0-9a-fA-F]+|\d+))'
    pattern = rf'\besp_lcd_panel_set_gap\([^,\n]+,\s*{number}\s*,\s*{number}\s*\)'
    def number_value(value):
        return int(value, 16 if value.lstrip('-').lower().startswith('0x') else 10)
    return [(path, number_value(x), number_value(y)) for path, text in sources
            for x, y in re.findall(pattern, text.decode('utf-8', errors='replace'))]


def record_initializer(found, field, path, expression, macros):
    candidate = found[field]
    candidate['files'].add(path)
    value = expression.strip()
    while value.startswith('(') and value.endswith(')'):
        value = value[1:-1].strip()
    if cast := re.fullmatch(r'static_cast\s*<\s*gpio_num_t\s*>\s*\(\s*(\w+)\s*\)', value):
        value = cast[1]
    if value in macros:
        candidate['values'].update(macros[value])
    elif re.fullmatch(r'GPIO_NUM_\d+', value):
        candidate['values'].add(int(value.removeprefix('GPIO_NUM_')))
    elif value == 'GPIO_NUM_NC':
        candidate['values'].add(-1)
    elif re.fullmatch(r'-?\d+(?:\s*\*\s*\d+)*', value):
        candidate['values'].add(math.prod(map(int, value.split('*'))))
    else:
        candidate['unknown'].add(expression.strip())


def panel_initializer_values(sources, macros, headers=()):
    found = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    types = '|'.join(PANEL_INITIALIZERS)
    pattern = re.compile(rf'\b({types})\s+(\w+)\s*(?:(?:=\s*)?\{{([^;]*)\}}|=\s*(\w+\([^;]*\)))\s*;')
    for path, content in sources:
        code = CPP_COMMENT.sub('', content.decode('utf-8', errors='replace'))
        local = numeric_macros(content)
        symbols = {key: macros.get(key, set()) | local.get(key, set()) for key in macros.keys() | local.keys()}
        lcd_spi_hosts = set(re.findall(
            r'\besp_lcd_new_panel_io_spi\(\s*(?:\(esp_lcd_spi_bus_handle_t\)\s*)?(\w+)\s*,', code))
        lcd_spi_io = list(re.finditer(r'\besp_lcd_new_panel_io_spi\([^,;]+,\s*&\s*(\w+)\s*,', code))
        lcd_spi_buses = {config for host, config in re.findall(
            r'\bspi_bus_initialize\(\s*(\w+)\s*,\s*&\s*(\w+)\s*,', code) if host in lcd_spi_hosts}
        touch_calls = list(re.finditer(r'\besp_lcd_touch_new_\w+\(\s*\w+\s*,\s*&\s*(\w+)\s*,', code))
        rgb_panels = set(re.findall(r'\besp_lcd_new_rgb_panel\(\s*&\s*(\w+)\s*,', code))
        initializers = list(pattern.finditer(code))
        variables = Counter(match[2] for match in initializers)
        for call in re.finditer(r'\besp_lcd_new_panel_(st7701|gc9503)\([^,;]+,\s*&\s*(\w+)\s*,', code):
            driver, config = call.groups()
            if variables[config] != 1:
                continue
            device = next(m for m in initializers if m[2] == config)
            if device.end() > call.start() or device[1] != 'esp_lcd_panel_dev_config_t':
                continue
            vendors = set(re.findall(r'\.vendor_config\s*=\s*&\s*(\w+)\b', device[3] or ''))
            vendors.update(re.findall(rf'\b{config}\.vendor_config\s*=\s*&\s*(\w+)\s*;',
                                      code[device.end():call.start()]))
            if len(vendors) != 1:
                continue
            vendor, = vendors
            rgb = re.findall(rf'\b{driver}_vendor_config_t\s+{vendor}\s*=\s*\{{([^;]+)\}};',
                             code[:call.start()])
            if len(rgb) == 1:
                rgb_panels.update(re.findall(r'\.rgb_config\s*=\s*&\s*(\w+)\b', rgb[0]))
        for match in initializers:
            initializer, variable, body, factory = match.groups()
            if initializer == 'spi_bus_config_t' and variable not in lcd_spi_buses:
                continue
            if initializer == 'esp_lcd_rgb_panel_config_t' and variable not in rgb_panels:
                continue
            fields = PANEL_INITIALIZERS[initializer]
            names = '|'.join(fields)
            assignments = re.findall(rf'\.({names})\s*=\s*([^,\n}}]+)', body or '')
            if initializer == 'esp_lcd_rgb_panel_config_t':
                rgb_clock_macros(found, path, body or '', headers, symbols)
            if initializer == 'esp_lcd_touch_config_t':
                stop = next((other.start() for other in initializers if other[2] == variable and
                             other.start() > match.end()), len(code))
                calls = [call for call in touch_calls if call[1] == variable and match.end() <= call.start() < stop]
                if not calls:
                    continue
                assignments.extend(re.findall(rf'\b{variable}\.(\w+)\s*=\s*([^;]+);',
                                              code[match.end():calls[-1].start()]))
            elif initializer == 'esp_lcd_panel_io_spi_config_t':
                stop = next((other.start() for other in initializers if other[2] == variable and
                             other.start() > match.end()), len(code))
                calls = [call for call in lcd_spi_io if call[1] == variable and match.end() <= call.start() < stop]
                if not calls and (factory or variables[variable] > 1):
                    continue
                if calls or variables[variable] == 1:
                    writes_end = calls[-1].start() if calls else stop
                    assignments.extend(re.findall(rf'\b{variable}\.(\w+)\s*=\s*([^;]+);',
                                                  code[match.end():writes_end]))
            elif variables[variable] == 1:
                # Boards can use the same SPI handle with different settings
                # for probe and operation. Keep both rather than comparing
                # a probe-only clock against the Core steady-state clock.
                updates = re.findall(rf'\b{variable}\.(\w+)\s*=\s*([^;]+);', code[match.end():])
                assignments.extend(updates)
            for name, expression in assignments:
                if name in fields:
                    record_initializer(found, fields[name], path, expression, symbols)
    return found


def lcd_spi_host_checks(sources, headers, adapter, core_source):
    devices = {'SPI2_HOST', 'SPI3_HOST'}
    aliases = defaultdict(set)
    for _, raw in [*headers, *sources]:
        for name, host in re.findall(rb'^\s*#\s*define\s+(\w+)[ \t]+(SPI[23]_HOST)\b', raw, re.M):
            aliases[name.decode()].add(host.decode())
    matches = defaultdict(set)
    for path, raw in sources:
        code = CPP_COMMENT.sub('', raw.decode(errors='replace'))
        for symbol in re.findall(
                r'\besp_lcd_new_panel_io_spi\(\s*(?:\(esp_lcd_spi_bus_handle_t\)\s*)?(\w+)\s*,', code):
            for host in ({symbol} if symbol in devices else aliases.get(symbol, ())):
                matches[host].add(path)
    if not matches:
        return []
    explicit = set(re.findall(r'\bSPI[23]_HOST\b', CPP_COMMENT.sub('', core_source)))
    core = explicit.pop() if len(explicit) == 1 else adapter.get('lcd_spi_host', 'SPI2_HOST')
    return [{
        'field': 'panel.spi_host', 'core': core, 'upstream_candidates': sorted(matches),
        'runtime_sources': sorted(set().union(*matches.values())),
        'status': ('conditional' if len(matches) > 1 else
                   'runtime-match' if core in matches else 'runtime-different'),
    }]


def rgb_clock_macros(found, path, body, headers, macros):
    timing = re.findall(r'\.timings\s*=\s*(\w+)\(\s*\)', body)
    for name in timing:
        headers_with_clock = []
        for header, raw in headers:
            text = CPP_COMMENT.sub('', raw.decode())
            text = re.sub(r'\\[ \t]*\n', '', text)
            for expansion in re.findall(rf'^\s*#\s*define\s+{name}\(\)[ \t]+([^\n]+)', text, re.M):
                headers_with_clock.extend((header, value) for value in re.findall(
                    r'\.pclk_hz\s*=\s*([^,}}]+)', expansion))
        if not headers_with_clock:
            record_initializer(found, 'clock_hz', path, name + '()', macros)
            continue
        for header, value in headers_with_clock:
            record_initializer(found, 'clock_hz', header, value, macros)
            found['clock_hz']['files'].add(path)


def pinned_spi_defaults(root, dependency_source, sources, macros, driver):
    packages = {'nv3023': ('78', '==', 'files'),
                'gc9a01': ('espressif', '~', 'sha256')}
    namespace, selector, hashes_key = packages[driver]
    name = 'esp_lcd_' + driver
    factory = driver.upper() + '_PANEL_IO_SPI_CONFIG'
    used_factory = []
    for path, raw in sources:
        code = CPP_COMMENT.sub('', raw.decode())
        for declaration in re.finditer(
                rf'\besp_lcd_panel_io_spi_config_t\s+(\w+)\s*=\s*{factory}\([^;]+\);', code):
            config = declaration[1]
            scope = code[declaration.end():]
            next_declaration = re.search(rf'\besp_lcd_panel_io_spi_config_t\s+{config}\b', scope)
            if next_declaration:
                scope = scope[:next_declaration.start()]
            creates = list(re.finditer(rf'\besp_lcd_new_panel_io_spi\([^,;]+,\s*&{config}\s*,', scope))
            if creates:
                writes = scope[:creates[-1].start()]
                used_factory.append((path, config, writes))
    defaults = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    if not used_factory:
        return defaults
    component = root / 'components' / name
    lock = json.loads((component / 'UPSTREAM.json').read_text())
    source = dependency_source.decode()
    versions = re.findall(rf'^\s*{namespace}/{name}:\s*{re.escape(selector)}([\d.]+)[ \t]*$', source, re.M)
    if versions != [lock['version']]:
        return defaults
    # Espressif's release list has a single published version satisfying ~2.0.4.
    if driver == 'gc9a01' and lock['version'] != '2.0.4':
        return defaults
    filename = f'include/{name}.h'
    header = (component / filename).read_bytes()
    if hashlib.sha256(header).hexdigest() != lock[hashes_key][filename]:
        return defaults
    text = re.sub(r'\\[ \t]*\n', '', CPP_COMMENT.sub('', header.decode()))
    tables = re.findall(rf'^\s*#\s*define\s+{factory}\([^)]*\)[ \t]+([^\n]+)', text, re.M)
    if len(tables) != 1:
        return defaults
    for prop, field in (('pclk_hz', 'clock_hz'), ('spi_mode', 'spi_mode')):
        values = re.findall(rf'\.{prop}\s*=\s*([^,}}]+)', tables[0])
        if len(values) != 1 or any(re.search(rf'\b{config}\.{prop}\b', writes)
                                   for _, config, writes in used_factory):
            continue
        relpath = (component / filename).relative_to(root).as_posix()
        record_initializer(defaults, field, relpath, values[0], macros)
        defaults[field]['files'].update({UPSTREAM_COMPONENTS, *(path for path, _, _ in used_factory)})
    return defaults


def st77916_table_inversion(code, table):
    arrays = re.findall(rf'\bst77916_lcd_init_cmd_t\s+{table}\[\]\s*=\s*\{{(.*?)^\}};', code, re.M | re.S)
    if len(arrays) != 1:
        return None
    lines = re.findall(r'^\s*\{(0x[0-9a-f]{2})\s*,([^\n]*)', arrays[0], re.M | re.I)
    commands = [int(value, 16) for value, _ in lines]
    previous = [commands[i - 1] for i, value in enumerate(commands) if value == 0x11 and i]
    bank_writes = [params for value, params in lines if int(value, 16) == 0xf0]
    if (len(previous) == 1 and commands.count(0x11) == 1 and previous[0] in (0x20, 0x21) and
            (not bank_writes or re.search(r'\{\s*0x00\s*\}', bank_writes[-1])) and not any(
                value in (0x20, 0x21, 0xf0) for value in commands[commands.index(0x11) + 1:])):
        return previous[0] == 0x21
    return None


def pinned_st77916_inversion(root, dependency_source):
    component = root / 'components/esp_lcd_st77916'
    lock = json.loads((component / 'UPSTREAM.json').read_text())
    versions = re.findall(rb'^\s*espressif/esp_lcd_st77916:\s*\^([\d.]+)[ \t]*$', dependency_source, re.M)
    if versions != [lock['version'].encode()] or lock['origin'] != 'pinned Xiaozhi dependency cache':
        return None
    member = 'esp_lcd_st77916_spi.c'
    raw = (component / member).read_bytes()
    if hashlib.sha256(raw).hexdigest() != lock['files'][member]:
        return None
    code = CPP_COMMENT.sub('', raw.decode())
    if not re.search(r'if\s*\(st77916->init_cmds\)\s*\{[^{}]*\}\s*else\s*\{'
                     r'\s*init_cmds\s*=\s*vendor_specific_init_default\s*;', code):
        return None
    value = st77916_table_inversion(code, 'vendor_specific_init_default')
    return (value, (component / member).relative_to(root).as_posix()) if value is not None else None


def st77916_inversion(sources, fallback=None):
    """Read an explicit DCS inversion command immediately before sleep-out."""
    found = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    for path, raw in sources:
        code = CPP_COMMENT.sub('', raw.decode())
        configurations = re.findall(r'\bst77916_vendor_config_t\s+(\w+)\s*=\s*\{([^;]*)\};', code)
        for config, body in configurations:
            tables = re.findall(r'\.init_cmds\s*=\s*(\w+)\s*,', body)
            changes = re.findall(rf'\b{config}\.init_cmds\s*=\s*([^;]+);', code)
            if len(tables) > 1 or any(not re.fullmatch(r'\w+', table.strip()) for table in changes):
                continue
            link = re.findall(rf'\b(\w+)\.vendor_config\s*=\s*&{config}\s*;', code)
            if len(link) != 1:
                continue
            panel_config, = link
            panel = re.findall(rf'\besp_lcd_new_panel_st77916\([^,]+,\s*&{panel_config},\s*&(\w+)\)', code)
            if len(panel) != 1 or not re.search(rf'\besp_lcd_panel_init\(\s*{panel[0]}\s*\)', code):
                continue
            values = {st77916_table_inversion(code, table.strip()) for table in tables + changes}
            if None in values or (not tables and fallback is None):
                continue
            candidate = found['invert']
            if not tables:
                values.add(fallback[0])
                candidate['files'].update((fallback[1], UPSTREAM_COMPONENTS))
            candidate['values'].update(values)
            candidate['files'].add(path)
    return found


def epaper_transfer_values(sources, macros, shared_driver=None):
    found = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    code = {path: CPP_COMMENT.sub('', payload.decode()) for path, payload in sources}
    driver = r'Custom(?:Epd|Lcd)Display'
    installed = {name for text in code.values() for name in re.findall(rf'\bnew\s+({driver})\s*\(', text)}
    if shared_driver and shared_driver.get(COMMON_EPD) and shared_driver.get(EPD_29_HEADER):
        includes_29 = [path for path, text in code.items() if re.search(r'\bnew\s+EpdDisplay_2_9\s*\(', text)]
        header = CPP_COMMENT.sub('', shared_driver[EPD_29_HEADER].decode())
        if (len(includes_29) == 1 and re.search(r'\bEpdDisplay_2_9\s*:\s*public EpdDisplay\b', header) and
                'using EpdDisplay::EpdDisplay;' in header and 'spi_port_init' not in header):
            installed.add('EpdDisplay')
            code[COMMON_EPD] = CPP_COMMENT.sub('', shared_driver[COMMON_EPD].decode())
    for path, text in code.items():
        for name in installed:
            for method in re.findall(rf'^\s*void\s+{name}::spi_port_init\(\)\s*\{{(.*?)^\}}', text, re.M | re.S):
                configured = re.findall(r'\bspi_bus_add_device\([^,;]+,\s*&(\w+)\s*,', method)
                if len(configured) != 1:
                    continue
                options, = configured
                if not re.search(rf'\bspi_device_interface_config_t\s+{options}\s*=\s*\{{\s*\}};', method):
                    continue
                for prop, field in (('clock_speed_hz', 'clock_hz'), ('mode', 'spi_mode')):
                    for value in re.findall(rf'\b{options}\.{prop}\s*=\s*([^;]+);', method):
                        record_initializer(found, field, path, value, macros)
                        if path == COMMON_EPD:
                            found[field]['files'].update([EPD_29_HEADER, *includes_29])
    return found


def compare_panel_probe_clock(checks, probe, sources, macros):
    """Trace the probe and operating clocks through the two IO creations."""
    clock = next((check for check in checks if check['field'] == 'panel.clock_hz'), None)
    if not clock or type(probe.get('clock_hz')) is not int or 'initializer' not in clock:
        return
    initial = clock['initializer']
    if len(initial['sources']) != 1 or initial['unresolved_expressions']:
        return
    path, = initial['sources']
    code = CPP_COMMENT.sub('', dict(sources)[path].decode())
    setups = list(re.finditer(r'\besp_lcd_panel_io_spi_config_t\s+(\w+)\s*=\s*\{([^;]+)\};', code))
    if len(setups) != 1:
        return
    setup, = setups
    configs = re.escape(setup[1])
    creates = list(re.finditer(
        rf'\besp_lcd_new_panel_io_spi\([^,;]+,\s*&{configs},\s*&(\w+)\s*\)', code))
    if len(creates) != 2 or creates[0][1] != creates[1][1] or creates[0].start() < setup.end():
        return
    first, last = creates
    handle = re.escape(first[1])
    reads = list(re.finditer(rf'\besp_lcd_panel_io_rx_param\(\s*{handle}\s*,', code))
    panels = list(re.finditer(rf'\besp_lcd_new_panel_(?!io_)\w+\(\s*{handle}\s*,', code))
    updates = list(re.finditer(rf'\b{configs}\.pclk_hz\s*=\s*([^;]+);', code))
    probe_values = re.findall(r'\.pclk_hz\s*=\s*([^,}]+)', setup[2])
    if (len(probe_values) != 1 or len(updates) != 1 or len(reads) != 1 or len(panels) != 1 or
            not first.end() < reads[0].start() < updates[0].start() < last.start() < panels[0].start()):
        return
    frequencies = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    record_initializer(frequencies, 'probe', path, probe_values[0], macros)
    record_initializer(frequencies, 'operation', path, updates[0][1], macros)
    if any(row['unknown'] or len(row['values']) != 1 for row in frequencies.values()):
        return
    probe_hz, = frequencies['probe']['values']
    operation_hz, = frequencies['operation']['values']
    if {probe_hz, operation_hz} != set(initial['candidates']):
        return
    clock.update(status='runtime-match' if (probe_hz, operation_hz) == (probe['clock_hz'], clock['core'])
                 else 'runtime-different', operating_clock_hz=operation_hz, probe_clock_hz=probe_hz,
                 core_probe_clock_hz=probe['clock_hz'], runtime_sources=[path])


def record_i2c_bus_pins(found, domain, path, code, buses, macros):
    buses.update(bus for handle, bus in re.findall(
        r'\b(\w+)\s*=\s*i2c_bus_get_internal_bus_handle\(\s*(\w+)\s*\)\s*;', code)
                     if handle in buses)
    connections = defaultdict(list)
    for call in re.finditer(r'\bi2c_new_master_bus\(\s*&\s*(\w+)\s*,\s*&\s*(\w+)\s*\)', code):
        if call[2] in buses:
            connections['i2c_master_bus_config_t', call[1]].append(call)
    for call in re.finditer(r'\b(\w+)\s*=\s*i2c_bus_create\(\s*\w+\s*,\s*&\s*(\w+)\s*\)', code):
        if call[1] in buses:
            connections['i2c_config_t', call[2]].append(call)
    declarations = list(re.finditer(r'\b(i2c_master_bus_config_t|i2c_config_t)\s+(\w+)'
                                    r'\s*(?:(?:=\s*)?\{([^;]*)\})?\s*;',
                                    code))
    repeated_configs = Counter((match[1], match[2]) for match in declarations)
    for match in declarations:
        kind, config, body = match.groups()
        calls = connections.get((kind, config))
        if not calls or repeated_configs[kind, config] != 1:
            continue
        for name in ('sda', 'scl'):
            pin = f'{name}_io_num'
            values = re.findall(rf'\.{pin}\s*=\s*([^,\n}}]+)', body or '')
            for call in calls:
                values += re.findall(rf'\b{config}\.{pin}\s*=\s*([^;]+);', code[match.end():call.start()])
            for expression in values:
                record_initializer(found, f'{domain}.{name}', path, expression, macros)


def audio_i2c_bus_values(sources, macros):
    found = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    codecs = r'(?:Es8311|Es8388|Es8389|Aw88298|Box|Waveshare|Sensecap)AudioCodec'
    for path, content in sources:
        code = CPP_COMMENT.sub('', content.decode('utf-8', errors='replace'))
        buses = set(re.findall(rf'\bstatic\s+{codecs}\s+\w+\s*\(\s*(\w+)\s*,', code))
        local = numeric_macros(content)
        symbols = {key: macros.get(key, set()) | local.get(key, set()) for key in macros.keys() | local.keys()}
        record_i2c_bus_pins(found, 'audio', path, code, buses, symbols)
    return found


def audio_gpio_arguments(source):
    signatures = {}
    for codec, path in CODEC_HEADERS.items():
        text = CPP_COMMENT.sub('', source.get(path, b'').decode('utf-8', errors='replace'))
        declarations = re.findall(rf'\b{codec}\s*\(([^();]+)\)\s*;', text)
        roles = {'mclk': 'mclk', 'bclk': 'bclk', 'ws': 'ws', 'din': 'din', 'dout': 'dout', 'pa_pin': 'pa',
                 'spkr_bclk': 'bclk', 'spkr_lrclk': 'ws', 'spkr_data': 'dout',
                 'spk_bclk': 'bclk', 'spk_ws': 'ws', 'spk_dout': 'dout', 'mic_sck': 'mic_bclk', 'mic_din': 'din',
                 'mic_bclk': 'mic_bclk', 'mic_ws': 'mic_ws', 'mic_data': 'din'}
        for declaration in declarations:
            parameters = [part.strip() for part in declaration.split(',')]
            pins = {}
            for index, parameter in enumerate(parameters):
                match = re.fullmatch(r'gpio_num_t\s+(\w+)', parameter)
                if match and match[1] in roles:
                    pins[index] = 'audio.' + roles[match[1]]
            if pins:
                signatures.setdefault(codec, []).append(
                    (path, sum('=' not in part for part in parameters), len(parameters), pins))
    return signatures


def audio_constructor_pins(sources, macros, signatures):
    found = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    for path, content in sources:
        text = CPP_COMMENT.sub('', content.decode('utf-8', errors='replace'))
        local = numeric_macros(content)
        symbols = {key: macros.get(key, set()) | local.get(key, set()) for key in macros.keys() | local.keys()}
        active = re.findall(r'\bstatic\s+(\w+AudioCodec\w*)\s+\w+\s*\(([^;]*)\)\s*;', text)
        declared = {name for name, _ in active}
        for derived in re.findall(r'\bclass\s+(\w+)\s*:\s*public\s+BoxAudioCodec\b', text):
            if derived not in declared:
                continue
            constructors = re.findall(rf'\b{derived}\([^();]*\)\s*:\s*BoxAudioCodec\(([^;()]+)\)', text)
            if len(constructors) == 1:
                active.append(('BoxAudioCodec', constructors[0]))
        for codec, args in active:
            if codec not in signatures:
                continue
            parts = [part.strip() for part in args.split(',')]
            candidates = [signature for signature in signatures[codec] if signature[1] <= len(parts) <= signature[2]]
            if len(candidates) != 1:
                for _, _, _, pins in signatures[codec]:
                    for field in pins.values():
                        found[field]['unknown'].add(f'{path}: {codec} constructor overload')
                continue
            header, _, _, pins = candidates[0]
            for index, field in pins.items():
                if index >= len(parts) or '(' in args or ')' in args:
                    found[field]['unknown'].add(f'{path}: {codec} constructor overload or expression')
                    continue
                record_initializer(found, field, path, parts[index], symbols)
                found[field]['files'].add(header)
    return found


def touch_i2c_bus_values(sources, macros, amoled_helper=b''):
    found = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    board_sources = {path: CPP_COMMENT.sub('', content.decode('utf-8', errors='replace'))
                     for path, content in sources}
    drivers = set()
    direct = set()
    for text in board_sources.values():
        # Follow only constructors which pass the board's bus handle
        # through to the actual I2cDevice registration.
        drivers.update(re.findall(r'\b((?:Cst816[sdx]|Ft6336))\s*\(i2c_master_bus_handle_t\s+(\w+)\s*,'
                                  r'[^();]+\)\s*:\s*I2cDevice\(\s*\2\s*,', text, re.I))
        for cls, definition in re.findall(r'^\s*class\s+(TouchDriver|TouchpadDriver)\s*\{(.*?)^\};',
                                          text, re.M | re.S):
            for name, arg, method in re.findall(
                    r'\bbool\s+(Init|Initialize)\(i2c_master_bus_handle_t\s+(\w+)\s*,[^()]+\)\s*\{(.*?)^    \}',
                    definition, re.M | re.S):
                if re.search(rf'\bi2c_master_bus_add_device\(\s*{arg}\s*,', method):
                    direct.add((cls, name))
    for path, code in board_sources.items():
        touch_io = set(re.findall(r'\besp_lcd_touch_new_i2c_\w+\(\s*(\w+)\s*,', code))
        touch_bus = {bus for bus, io in re.findall(
            r'\besp_lcd_new_panel_io_i2c(?:_v2)?\(\s*(\w+)\s*,\s*&\s*\w+\s*,\s*&\s*(\w+)\s*\)',
            code) if io in touch_io}
        pointers = set(re.findall(r'\blv_indev_set_type\(\s*(\w+)\s*,\s*LV_INDEV_TYPE_POINTER\s*\)', code))
        touch_devices = {dev for indev, dev in re.findall(
            r'\blv_indev_set_user_data\(\s*(\w+)\s*,\s*(\w+)\s*\)', code) if indev in pointers}
        touch_bus.update(bus for bus, dev in re.findall(
            r'\bi2c_master_bus_add_device\(\s*(\w+)\s*,\s*&\s*\w+\s*,\s*&\s*(\w+)\s*\)',
            code) if dev in touch_devices)
        if drivers:
            names = '|'.join(sorted(name for name, _ in drivers))
            touch_bus.update(re.findall(rf'\bnew\s+(?:{names})\(\s*(\w+)\s*,', code))
        for cls, method in direct:
            for instance in re.findall(rf'\b{cls}\s+(\w+)\s*;', code):
                touch_bus.update(re.findall(rf'\b{instance}\.{method}\(\s*(\w+)\s*,', code))
        if ('#include "boards/waveshare/amoled_2_06_touch.h"' in code and
                re.search(rb'esp_lcd_new_panel_io_i2c\(bus,', amoled_helper) and
                re.search(rb'gpio_set_level\(reset,\s*0\)', amoled_helper) and
                re.search(rb'\.int_gpio_num\s*=\s*interrupt\b', amoled_helper)):
            for bus, reset, interrupt in re.findall(
                    r'\bAddAmoled206Touch\(\s*(\w+)\s*,\s*(\w+)\s*,\s*(\w+)\s*\)', code):
                touch_bus.add(bus)
                for field, gpio in (('touch.reset', reset), ('touch.interrupt', interrupt)):
                    record_initializer(found, field, path, gpio, macros)
                    found[field]['files'].add('main/boards/waveshare/amoled_2_06_touch.h')
        record_i2c_bus_pins(found, 'touch', path, code, touch_bus, macros)
    return found


def attach_polled_touch_gpio(checks, sources):
    """Identify the two-wire runtime route without inferring the PCB pinout."""
    verified_wires = {row['field'] for row in checks if row['status'] in ('equal', 'runtime-match')}
    if not {'touch.sda', 'touch.scl'} <= verified_wires:
        return
    paths = set()
    files = {}
    for path, raw in sources:
        code = CPP_COMMENT.sub('', raw.decode())
        files[path] = code
        if re.search(r'\b(?:esp_lcd_touch_new_\w+|gpio_isr_handler_add|gpio_set_intr_type)\b', code):
            return
        if re.search(r'\b(?:\w*(?:TOUCH|TP)_\w*(?:RST|RESET|IRQ|INT)\w*|(?:touch|tp)_\w*(?:rst|reset|irq|int)\w*)\b', code):
            return
        devices = set(re.findall(r'\bi2c_master_bus_add_device\(\w+,\s*&\w+,\s*&(\w+)\)', code))
        for indev, device in re.findall(r'\blv_indev_set_user_data\(\s*(\w+),\s*(\w+)\)', code):
            if device not in devices or not re.search(rf'\blv_indev_set_type\({indev},\s*LV_INDEV_TYPE_POINTER\)', code):
                continue
            for callback in re.findall(rf'\blv_indev_set_read_cb\({indev},\s*(\w+)\)', code):
                reader = re.search(rf'\bvoid\s+{callback}\(([^)]*)\)\s*\{{(.*?)^    \}}', code, re.S | re.M)
                if not reader or not (arg := re.search(r'lv_indev_t\s*\*\s*(\w+)', reader[1])):
                    continue
                if (handle := re.search(rf'\b(\w+)\s*=\s*\(i2c_master_dev_handle_t\)\s*'
                                       rf'lv_indev_get_user_data\({arg[1]}\)', reader[2])) and re.search(
                        rf'\bi2c_master_transmit_receive\({handle[1]},', reader[2]):
                    paths.add(path)
        if all(re.search(pattern, code) for pattern in (
                r'\bTouchDriver\s+touch_;', r'\btouch_\.Init\(', r'\bself->touch_\.Read\(',
                r'\bxTaskCreatePinnedToCore\(TouchTask,', r'\bi2c_master_transmit_receive\(dev_,',
                r'\bi2c_master_bus_add_device\(bus,\s*&cfg,\s*&dev_\)')):
            paths.add(path)
    combined = '\n'.join(files.values())
    periodic_drivers = (
        (r'\bft6336_\s*=\s*new Ft6336\(', r'\bft6336_->UpdateTouchPoint\(',
         r'\bboard->PollTouchpad\(', r'\besp_timer_start_periodic\('),
        (r'\bcst816d_\s*=\s*new Cst816d\(', r'\btouchpad->UpdateTouchPoint\(', r'\bxTaskCreate\('),
        (r'\bcst816d_\s*=\s*new Cst816x\(', r'\bcst816d_->InitCst816d\(',
         r'\bcst816x->UpdateTouchPoint\(', r'\bxTaskCreate\(touchpad_daemon,'),
    )
    for route in periodic_drivers:
        if all(re.search(step, combined) for step in route):
            paths.update(path for path, code in files.items() if any(re.search(step, code) for step in route))
    if paths:
        for check in checks:
            if check['status'] == 'unresolved' and check['field'] in ('touch.reset', 'touch.interrupt'):
                check.update(status='runtime-match' if check['core'] == -1 else 'runtime-different',
                             upstream_role='polled-i2c-without-dedicated-gpio', runtime_candidates=[-1],
                             runtime_sources=sorted(paths))


def panel_display_dimensions(sources, macros):
    """Read dimensions passed to the installed display, including file-local macros."""
    found = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    constructor = r'\bdisplay_\s*=\s*new\s+'
    dimensions = r'\s*([^,;]+),\s*([^,);]+)'
    patterns = (re.compile(constructor + r'(?:\w*LcdDisplay|CustomEpdDisplay)\s*\(\s*\w+\s*,\s*\w+\s*,' + dimensions),
                re.compile(constructor + r'CustomMatrixDisplay\s*\(' + dimensions + r'\)'))
    for path, payload in sources:
        code = CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace'))
        local = numeric_macros(payload)
        symbols = {key: macros.get(key, set()) | local.get(key, set()) for key in macros.keys() | local.keys()}
        for pattern in patterns:
            for width, height in pattern.findall(code):
                record_initializer(found, 'width', path, width, symbols)
                record_initializer(found, 'height', path, height, symbols)
    return found


def panel_runtime_flags(sources, macros):
    flags = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    aliases = {**macros, 'true': {1}, 'false': {0}, '1': {1}, '0': {0}}
    names = '|'.join(PANEL_CALLS)
    for path, payload in sources:
        code = CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace'))
        for method, tail in re.findall(rf'\besp_lcd_panel_({names})\s*\([^,;]+,([^);]+)\)', code):
            fields = PANEL_CALLS[method]
            args = tail.split(',')
            if len(fields) != len(args):
                continue
            for field, expr in zip(fields, args):
                value = expr.strip()
                candidate = flags[field]
                candidate['files'].add(path)
                if value in aliases and aliases[value] <= {0, 1}:
                    candidate['values'].update(aliases[value])
                else:
                    candidate['unknown'].add(value)
    return flags


def attach_panel_initializers(checks, initializers):
    for check in checks:
        field = check['field'].removeprefix('panel.')
        if field not in initializers:
            continue
        candidate = initializers[field]
        values = candidate['values']
        check['initializer'] = {'candidates': sorted(values), 'sources': sorted(candidate['files']),
                                'unresolved_expressions': sorted(candidate['unknown'])}
        if candidate['unknown'] or not values:
            continue
        if values == {check['core']}:
            check['status'] = 'runtime-match' if check['status'] != 'equal' else 'equal'
        elif len(values) > 1 and check['core'] in values:
            check['status'] = 'conditional'
        else:
            check['status'] = 'runtime-different'


def attach_documented_touch_bus(checks, files):
    """Use a GPIO table only where it explicitly identifies a touch bus."""
    values = defaultdict(set)
    sources = defaultdict(set)
    pattern = re.compile(r'^\s*\|\s*(?:GPIO|IO)\s*(\d+)\s*\|\s*I2C\s+(SDA|SCL)\s*\|'
                         r'\s*音频\s*\+\s*触摸共用\s*\|\s*$', re.MULTILINE)
    for path, payload in files:
        for pin, role in pattern.findall(payload.decode('utf-8', errors='replace')):
            field = 'touch.' + role.lower()
            values[field].add(int(pin))
            sources[field].add(path)
    if any(len(values[field]) != 1 for field in ('touch.sda', 'touch.scl')):
        return
    for check in checks:
        field = check['field']
        if check['status'] == 'unresolved' and values[field]:
            check.update(status='documented-wiring-match' if check['core'] in values[field] else 'different',
                         upstream_candidates=sorted(values[field]), documented_sources=sorted(sources[field]))


def compare_indirect_backlight(checks, upstream, macros=None):
    """Prove an expander or panel command owns brightness instead of a PWM GPIO."""
    pwm = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    mechanisms = []
    for path, raw in upstream:
        code = CPP_COMMENT.sub('', raw.decode())
        for _, pin, inverted in re.findall(r'\bGetBacklight\(\)[^{]*\{\s*static\s+PwmBacklight\s+(\w+)'
                                           r'\(\s*([^,]+),\s*([^);]+)\);\s*return\s*&\1\s*;', code):
            record_initializer(pwm, 'backlight', path, pin, macros or {})
            record_initializer(pwm, 'backlight_active_low', path, inverted,
                               {**(macros or {}), 'false': {0}, 'true': {1}})
        for method, arg, body in re.findall(r'\bvoid\s+(\w+)\(uint8_t\s+(\w+)\)\s*\{([^{}]+)\}', code):
            command = re.search(r'\buint32_t\s+(\w+)\s*=\s*0x51\s*;', body)
            param = re.search(rf'\buint8_t\s+(\w+)\s*=\s*{arg}\s*;', body)
            if (command and param and re.search(rf'\besp_lcd_panel_io_tx_param\(\w+,\s*{command[1]},\s*'
                                               rf'&{param[1]},\s*1\s*\);', body) and
                    re.search(rf'\b{method}\(\w+\)\s*;\s*return true;', code)):
                mechanisms.append((path, 'panel-brightness-command'))
        for name, body in re.findall(r'^\s*class\s+(\w+)\s*:\s*public Backlight\s*\{(.*?)^\};', code, re.M | re.S):
            refs = re.findall(rf'\b(\w+)\s*=\s*new\s+{name}\s*\(', code)
            if len(refs) != 1 or not re.search(rf'\bGetBacklight\(\)[^{{]*\{{\s*return {refs[0]}\s*;', code):
                continue
            if 'custom_io_expander_set_pwm(' in body:
                mechanisms.append((path, 'expander-pwm'))
            elif '0x51' in body and 'esp_lcd_panel_io_tx_param(' in body:
                mechanisms.append((path, 'panel-brightness-command'))
    attach_panel_initializers([row for row in checks if row['status'] == 'unresolved'], pwm)
    check = next((item for item in checks if item['field'] == 'panel.backlight' and item['status'] == 'unresolved'), None)
    if check and not pwm and len(mechanisms) == 1:
        path, method = mechanisms[0]
        check.update(status='runtime-match' if check['core'] == -1 else 'runtime-different',
                     reason='no dedicated MCU PWM GPIO', upstream_role=method, runtime_sources=[path])


def attach_active_panel_reset(checks, driver, sources):
    if not driver or not re.fullmatch(r'[a-z0-9_]+', driver):
        return
    constructor = re.compile(r'\besp_lcd_new_panel_' + driver + r'\(\s*[^,;]+,\s*&\s*(\w+)\s*,')
    paths = set()
    assignments = set()
    for path, payload in sources:
        code = CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace'))
        declarations = list(re.finditer(
            r'\besp_lcd_panel_dev_config_t\s+(\w+)\s*(?:=\s*)?\{([^;]*)\}\s*;', code))
        for call in constructor.finditer(code):
            config = next((item for item in reversed(declarations) if item.end() <= call.start()), None)
            if not config or config[1] != call[1]:
                return
            updates = re.findall(rf'\b{config[1]}\.reset_gpio_num\s*=\s*([^;]+);',
                                 code[config.end():call.start()])
            designated = re.findall(r'\.reset_gpio_num\s*=\s*([^,}]+)', config[2])
            values = (designated + updates)
            if not values:
                return
            assignments.update(value.strip() for value in values)
            paths.add(path)
    if assignments != {'GPIO_NUM_NC'}:
        return
    for check in checks:
        if check['field'] == 'panel.reset':
            check.update(status='runtime-match' if check['core'] == -1 else 'runtime-different',
                         runtime_candidates=[-1], runtime_sources=sorted(paths), active_driver=driver)


def compare_magiclick_display(checks, upstream, core):
    # The adapter port describes the default ST7735. Compare both branches
    # using the values passed to the display by each project's factory.
    fields = {'offset_x': 'offset_x', 'offset_y': 'offset_y', 'mirror_x': 'mirror_x',
              'mirror_y': 'mirror_y', 'swap_xy': 'swap_xy', 'invert': 'invert_color', 'spi_mode': 'spi_mode'}
    profiles = defaultdict(lambda: defaultdict(set))
    files = defaultdict(set)
    for path, payload in upstream:
        code = CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace'))
        used = set()
        if re.search(r'new\s+SpiLcdDisplay\([^;]+config\.offset_x,\s*config\.offset_y,', code):
            used.update(('offset_x', 'offset_y'))
        if re.search(r'\besp_lcd_panel_mirror\(\s*\w+,\s*config\.mirror_x,\s*config\.mirror_y\)', code):
            used.update(('mirror_x', 'mirror_y'))
        for field, fn in (('invert', 'invert_color'), ('swap_xy', 'swap_xy')):
            if re.search(rf'\besp_lcd_panel_{fn}\(\s*\w+,\s*config\.{fn}\)', code):
                used.add(field)
        if re.search(r'\bio_config\.spi_mode\s*=\s*config\.spi_mode\s*;', code):
            used.add('spi_mode')
        for body in re.findall(r'\breturn\s+DisplayConfig\s*\{([^}]+)\}', code):
            profile = re.search(r'\.use_gc9107\s*=\s*(true|false)\s*,', body)
            if not profile:
                return
            for field in used:
                value = re.search(rf'\.{fields[field]}\s*=\s*(-?\d+|true|false)\s*,', body)
                profiles[field][profile[1]].add(config_value(value[1]) if value else None)
                files[field].add(path)
    code = CPP_COMMENT.sub('', core)
    if not re.search(r'gc9107\s*\?\s*esp_lcd_new_panel_gc9a01\s*:\s*esp_lcd_new_panel_st7789', code):
        return
    for check in checks:
        field = check['field'].removeprefix('panel.')
        variants = profiles.get(field)
        if not variants or set(variants) != {'true', 'false'} or any(None in values for values in variants.values()):
            continue
        options = re.findall(rf'\.{field}\s*=\s*([^,]+)\s*,', code)
        if len(options) != 1 or (actual := config_branches(options[0], 'gc9107')) is None:
            continue
        by_panel = {'gc9107': sorted(variants['true']), 'st7735': sorted(variants['false'])}
        match = by_panel == {'gc9107': [actual[0]], 'st7735': [actual[1]]} and check['core'] == actual[1]
        check.update(status='runtime-match' if match else 'runtime-different', runtime_candidates=by_panel,
                     core_runtime_values=dict(zip(by_panel, actual)), runtime_sources=sorted(files[field]))


def config_value(value):
    if value in ('true', 'false'):
        return int(value == 'true')
    return int(value.removeprefix('GPIO_NUM_').replace('NC', '-1'))


def config_branches(expr, selector):
    scalar = r'(?:GPIO_NUM_)?(?:-?\d+|NC)|true|false'
    expr = expr.strip()
    if match := re.fullmatch(rf'{selector}\s*\?\s*({scalar})\s*:\s*({scalar})', expr):
        return tuple(map(config_value, match.groups()))
    if re.fullmatch(rf'(?:!?{selector}|{scalar})', expr):
        if expr in (selector, '!' + selector):
            return (1, 0) if expr == selector else (0, 1)
        value = config_value(expr)
        return value, value
    return None


def compare_vocat_audio(checks, macros, upstream, core):
    core = CPP_COMMENT.sub('', core)
    if not re.search(r'\brevision_\s*=\s*revision\s*;', core):
        return
    for path, payload in upstream:
        code = CPP_COMMENT.sub('', payload.decode())
        alternate = re.search(r'\bvoid ApplyV12Pins\(\)\s*\{([^{}]+)\}', code)
        codec = re.search(r'\bstatic BoxAudioCodec\s+\w+\(([^;]+)\);', code)
        if not alternate or not codec or len(re.findall(r'\bApplyV12Pins\(\);', code)) != 2 or not re.search(
                r'\bpcb_version\s*=\s*DetectPcbVersion\(\);', code):
            continue
        for check in checks:
            symbol = {'audio.din': 'AUDIO_I2S_GPIO_DIN', 'audio.pa': 'AUDIO_CODEC_PA_PIN'}.get(check['field'])
            if check['status'] != 'unresolved' or symbol not in {arg.strip() for arg in codec[1].split(',')}:
                continue
            initial = re.findall(rf'\bgpio_num_t\s+{symbol}\s*=\s*(\w+)\s*;', code)
            revised = re.findall(rf'\b{symbol}\s*=\s*(\w+)\s*;', alternate[1])
            if len(initial) != 1 or len(revised) != 1 or any(len(macros.get(pin, ())) != 1 for pin in initial + revised):
                continue
            expected = [next(iter(macros[pin])) for pin in initial + revised]
            field = check['field'].split('.')[1]
            pin = re.search(rf'\bc\.{field}\s*=\s*revision_\s*==\s*1\s*\?\s*(\d+)\s*:\s*(\d+)\s*;', core)
            if pin:
                actual = [int(pin[2]), int(pin[1])]
                revisions = ('1.0', '1.2')
                match = expected == actual and check['core'] == actual[0]
                check.update(status='runtime-match' if match else 'runtime-different',
                             runtime_candidates=dict(zip(revisions, expected)),
                             core_runtime_values=dict(zip(revisions, actual)), runtime_sources=[path])


def compare_expander_audio(checks, upstream, codec, core):
    codec_path = 'main/boards/m5stack/core-s3/cores3_audio_codec.cc'
    driver = CPP_COMMENT.sub('', codec.decode())
    if not all(term in driver for term in ('aw88298_cfg.reset_pin = GPIO_NUM_NC;', 'aw88298_codec_new(&aw88298_cfg)')):
        return
    if not re.search(r'\bc\.pa\s*=\s*-1\s*;', CPP_COMMENT.sub('', core)):
        return
    for path, payload in upstream:
        code = CPP_COMMENT.sub('', payload.decode())
        if all(re.search(step, code) for step in (
                r'\bnew Aw9523\(i2c_bus_,\s*0x58\)', r'\bInitializeAw9523\(\);',
                r'\bstatic CoreS3AudioCodec\s+\w+\([^;]+\bAUDIO_CODEC_AW88298_ADDR\b',
                r'\bvoid ResetAw88298\(\)\s*\{[^{}]+\bWriteReg\(0x02,\s*0b00000111\);')):
            for check in checks:
                if check['field'] == 'audio.pa' and check['status'] == 'unresolved':
                    check.update(status='runtime-match' if check['core'] == -1 else 'runtime-different',
                                 upstream_role='aw9523-amplifier-reset', runtime_candidates=[-1],
                                 runtime_sources=[path, codec_path])


def compare_otto_wiring(checks, headers, upstream, core):
    """Compare the two PCB wiring tables with the corresponding Core branches."""
    header = next(((path, raw.decode()) for path, raw in headers.items() if path.endswith('/config.h')), None)
    if header is None:
        return
    header_path, declarations = header
    tables = {name: body for name, body in re.findall(
        r'\bconstexpr\s+HardwareConfig\s+(CAMERA_VERSION_CONFIG|NON_CAMERA_VERSION_CONFIG)\s*=\s*\{([^}]+)\}',
        CPP_COMMENT.sub('', declarations))}
    names = ('CAMERA_VERSION_CONFIG', 'NON_CAMERA_VERSION_CONFIG')
    if set(tables) != set(names) or numeric_macros(declarations.encode()).get('OTTO_HARDWARE_VERSION') != {0}:
        return
    source = [(path, CPP_COMMENT.sub('', raw.decode())) for path, raw in upstream]
    route = (r'\bis_camera_board_\s*=\s*DetectHardwareVersion\(\);.*?'
             r'if\s*\(is_camera_board_\)\s*hw_config_\s*=\s*CAMERA_VERSION_CONFIG\s*;\s*'
             r'else\s*hw_config_\s*=\s*NON_CAMERA_VERSION_CONFIG\s*;')
    board = [(path, code) for path, code in source if re.search(route, code, re.S)]
    core = CPP_COMMENT.sub('', core)
    config = re.search(r'\bcamera_board\s*=\s*camera;\s*return\s+SpiBoardConfig\s*\{([^}]+)\}', core)
    if len(board) != 1 or config is None:
        return
    path, board_code = board[0]
    scalars = r'((?:GPIO_NUM_)?(?:-?\d+|NC))'
    panel = {'sclk': 'clk', 'mosi': 'mosi', 'dc': 'dc', 'cs': 'cs', 'reset': 'rst', 'backlight': 'backlight'}
    simplex = {'bclk': 'spk_gpio_bclk', 'ws': 'spk_gpio_lrck', 'dout': 'spk_gpio_dout',
               'mic_bclk': 'mic_gpio_sck', 'mic_ws': 'mic_gpio_ws', 'din': 'mic_gpio_din'}
    for check in checks:
        domain, field = check['field'].split('.', 1)
        if domain == 'panel' and field in panel:
            member = f'display_{panel[field]}_pin'
            if not re.search(rf'\bhw_config_\.{member}\b', board_code):
                continue
            wanted = [re.search(rf'\.{member}\s*=\s*{scalars}\s*,', tables[name]) for name in names]
            assigned = re.search(rf'\.{field}\s*=\s*([^,]+),', config[1])
            actual = config_branches(assigned[1], 'camera') if assigned else None
        elif domain == 'audio' and field in simplex:
            member = 'audio_i2s_' + simplex[field]
            if not re.search(rf'new\s+NoAudioCodecSimplex\([^;]*\bhw_config_\.{member}\b', board_code):
                continue
            voice = re.search(r'Codec::I2sSimplex;([^{}]+)if\s*\(camera_board\)\s*\{\s*'
                              r'c\.codec\s*=\s*VoiceAudioConfig::Codec::I2sDuplex;([^{}]+)\}', core)
            if not voice or not re.search(r'\.audio_use_simplex\s*=\s*true\s*,', tables[names[1]]):
                continue
            wanted = [re.search(rf'\.{member}\s*=\s*{scalars}\s*,', tables[names[1]])]
            assigned = re.search(rf'\bc\.{field}\s*=\s*{scalars}\s*;', voice[1])
            actual = (config_value(assigned[1]),) if assigned else None
            if field in {'bclk', 'ws', 'dout', 'din'}:
                member = 'audio_i2s_gpio_' + field
                if not re.search(rf'new\s+NoAudioCodecDuplex\([^;]*\bhw_config_\.{member}\b', board_code):
                    continue
                wanted.insert(0, re.search(rf'\.{member}\s*=\s*{scalars}\s*,', tables[names[0]]))
                assigned = re.search(rf'\bc\.{field}\s*=\s*{scalars}\s*;', voice[2])
                actual = (config_value(assigned[1]), *actual) if assigned and actual else None
        else:
            continue
        if actual is not None and all(wanted):
            upstream_values = tuple(config_value(match[1]) for match in wanted)
            match = actual == upstream_values and actual[-1] == check['core']
            branches = ('camera', 'non_camera') if len(actual) == 2 else ('non_camera',)
            check.update(status='runtime-match' if match else 'runtime-different',
                         runtime_candidates=dict(zip(branches, upstream_values)),
                         core_runtime_values=dict(zip(branches, actual)), runtime_sources=[header_path, path])


def compare_spotpear_touch(checks, touch, upstream, sources, core):
    pin = 'TP_PIN_NUM_TP_INT'
    probe = [path for path, payload in upstream if re.search(
        rf'gpio_set_direction\(\s*{pin},\s*GPIO_MODE_INPUT\s*\)\s*;\s*'
        rf'int\s+(\w+)\s*=\s*gpio_get_level\(\s*{pin}\s*\)\s*;\s*'
        r'if\s*\(\s*\1\s*==\s*1\s*\)\s*\{\s*InitializeCodecI2c_Touch\(\);\s*'
        r'InitializeCst816DTouchPad\(\);', CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace')))]
    codes = [DEFINE.sub('', CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace')))
             for payload in sources]
    core = CPP_COMMENT.sub('', core)
    config = re.search(r'constexpr\s+gpio_num_t\s+kTouchPresence\s*=\s*GPIO_NUM_(\d+)\s*;', core)
    core_probe = re.search(r'gpio_set_direction\(kTouchPresence,\s*GPIO_MODE_INPUT\)\s*==\s*ESP_OK\s*&&\s*'
                           r'gpio_get_level\(kTouchPresence\)\s*==\s*1\)\s*'
                           r'TouchSpiBoard::InitializeInputs\(\);', core)
    for check in checks:
        if check['field'] == 'touch.interrupt' and probe and check['symbols'] == [pin]:
            if check['core'] == -1 and config and core_probe and (
                    check['upstream_candidates'] == [int(config[1])] and touch.get('presence_gpio') == int(config[1])):
                check.update(status='runtime-match', upstream_role='touch_presence', runtime_sources=probe)
        if check['field'] == 'touch.reset' and check['core'] == -1 and check['symbols'] == ['TP_PIN_NUM_TP_RST']:
            if not any(re.search(r'\bTP_PIN_NUM_TP_RST\b', code) for code in codes):
                check.update(status='unused-gpio-option', upstream_role='unreferenced_touch_reset')


def compare_lilygo_shared_touch_irq(checks, power, macros, upstream, core):
    gpio = power.get('touch_shared_interrupt_gpio')
    if (type(gpio) is not int or gpio < 0 or
            power.get('touch_interrupt_policy') != 'poll; do not reconfigure shared IRQ'):
        return
    shared = ('TOUCH_INT', 'SY6970_INT', 'PCF85063_INT', 'ICM20948_INT')
    if any(macros.get(name) != {gpio} for name in shared):
        return
    sources = [(path, CPP_COMMENT.sub('', data.decode('utf-8', errors='replace'))) for path, data in upstream]
    if any(re.search(r'\bTOUCH_INT\b', code) for _, code in sources):
        return
    polling = [path for path, code in sources if re.search(r'\bnew\s+Cst2xxse\s*\(\s*i2c_bus_\s*,\s*0x5[Aa]\s*\)', code)]
    core = CPP_COMMENT.sub('', core)
    if (not polling or not re.search(r'\bTouchConfig\s+kTouch\s*\{[^;]*\.interrupt\s*=\s*-1\s*,', core) or
            not re.search(r'\bTouchSpiBoard\s*\([^;]*\bkTouch\s*,\s*esp_lcd_touch_new_i2c_cst226se\s*\)', core)):
        return
    for check in checks:
        if (check['field'] == 'touch.interrupt' and check['status'] == 'different' and check['core'] == -1 and
                check['upstream_candidates'] == [gpio]):
            check.update(status='runtime-match', upstream_role='shared_irq_polled', shared_gpio=gpio,
                         shared_signals=list(shared), runtime_sources=polling)


def compare_transposed_panel(checks, screen):
    dimensions = {check['field']: check for check in checks if check['field'] in ('panel.width', 'panel.height')}
    if screen.get('orientation') != 'transposed' or len(dimensions) != 2:
        return
    dimensions = [dimensions['panel.width'], dimensions['panel.height']]
    logical = (screen['width'], screen['height'])
    physical = (screen.get('physical_width'), screen.get('physical_height'))
    core = tuple(d['core'] for d in dimensions)
    upstream = tuple(d['upstream_candidates'][0] for d in dimensions
                     if len(d['upstream_candidates']) == 1)
    if (None not in physical and logical != physical and logical == physical[::-1] and
            {core, upstream} == {logical, physical}):
        for row in dimensions:
            row.update(status='coordinate-match', logical=logical, physical=physical)


def attach_indirect_control_roles(checks, panel, touch, macros):
    for check in checks:
        if (check['field'] == 'panel.backlight_active_low' and panel.get('backlight') == -1 and
                not any(macros.get(key, {-1}) != {-1} for key in PANEL['backlight'])):
            check.update(status='unused-gpio-option', reason='no dedicated PWM backlight GPIO')
        if (check['field'] == 'touch.reset' and check['core'] == -1 and
                touch.get('reset_shared_with_panel') is True and type(panel.get('reset')) is int and
                panel['reset'] >= 0 and check['upstream_candidates'] == [panel['reset']]):
            check.update(status='shared-reset-match', shared_panel_gpio=panel['reset'])


def attach_runtime_orientation(checks, settings):
    attach_panel_initializers(checks, settings)
    for check in checks:
        if (check['status'] == 'runtime-different' and
                check['field'] in ('panel.mirror_x', 'panel.mirror_y', 'panel.swap_xy') and
                check['core'] in check['upstream_candidates']):
            # A board can pass separate rotation flags to the display wrapper
            # after initializing the panel. Keep both until the final layer is resolved.
            check['status'] = 'conditional'


def compare_panel_owned_inversion(checks, panel, driver, upstream, upstream_display, core, shared_core=''):
    if panel.get('apply_inversion') is not False or not upstream_display:
        return
    core = CPP_COMMENT.sub('', core)
    if not re.search(r'\.apply_inversion\s*=\s*false\s*,', core):
        return
    constructor = rf'\besp_lcd_new_panel_{re.escape(driver)}\b'
    explicit = (r'\b(?:esp_lcd_panel_invert_color|LCD_CMD_INVON|LCD_CMD_INVOFF)\b|'
                r'\besp_lcd_panel_io_tx_param\([^,]+,\s*0x(?:0*2[01]|0?2002[01]00)\s*,')
    if (driver == 'axs15231b' and '#include "axs15231b_board.hpp"' in core and
            re.search(r'HardwareBoard\(\)\s*:\s*Axs15231bBoard\(kConfig,\s*kTouch\)', core)):
        core += '\n' + CPP_COMMENT.sub('', shared_core)
    sources = {path: CPP_COMMENT.sub('', raw.decode()) for path, raw in upstream}
    selected = [path for path, code in sources.items() if re.search(constructor + r'\s*\(', code)]
    if not selected or not re.search(constructor, core) or re.search(explicit, core):
        return
    if any(re.search(explicit, code) for code in [*sources.values(), CPP_COMMENT.sub('', upstream_display.decode())]):
        return
    for check in checks:
        if check['field'] == 'panel.invert' and check['status'] == 'unresolved':
            check.update(status='panel-initialization-match', core_role='preserve-panel-inversion',
                         upstream_role='preserve-panel-inversion', runtime_sources=[*selected, UPSTREAM_SPI_DISPLAY])


LVGL_RELEASE = {
    'file': 'esp-lvgl-port-2.9.0.zip',
    'sha256': '2b4fc2eff25bb565ffb936f2fea0e11e08279f6dd95983738c426f2ccd2e59af',
    'source': 'https://components.espressif.com/components/espressif/esp_lvgl_port/versions/2.9.0/readme',
}
CORES3_TOUCH = {
    'file': 'm5stack-core-s3-schematic.pdf',
    'sha256': '58a15454eccb11d2668e1a9a3ad85943b9a58b104c5f1ed137b790192ec27c04',
    'source': 'https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/490/Sch_M5_CoreS3_v1.0.pdf',
    'drawing_sections': ['CTP1 M5_TOUCH_8P', 'I2C_SYS_SDA/SCL', 'AW9523B'],
    'indirect_nets': {'interrupt': 'AW9523B P1.2', 'reset': 'AW9523B P0.0'},
    'pins': {'sda': 12, 'scl': 11, 'interrupt': -1, 'reset': -1},
}
WATCHER_BSP = {
    'file': 'seeed-sensecap-watcher-bsp.c',
    'sha256': '863ddc65720174d08090d2fd93ffab6f9b830e1281cf908c01862f3335f3e0fe',
    'source': ('https://raw.githubusercontent.com/Seeed-Studio/SenseCAP-Watcher-Firmware/'
               'main/components/sensecap-watcher/sensecap-watcher.c'),
}
SENSAIR_SCHEMATIC = {
    'file': 'espressif-esp-sensairshuttle-schematic.pdf',
    'sha256': 'c47bb9a4838cf43e7f97041b078a74d2287382d0d50579c8f48531f35eab8edd',
    'source': 'https://dl.espressif.com/AE/esp-dev-kits/SCH_SCH-ESP-SensairShuttle-MainBoard-V1_0_2025-12-16.pdf',
    'drawing_sections': ['X1 LCD interface and R30 LEDK', 'Q2 LCD_3V3 power gate'],
}
ESP_HI_BOARD_MANAGER = {
    'commit': '1d1550d6f70cf97d9c7817b6bfd5994bf2ef9f0d',
    'source': ('https://github.com/espressif/esp-board-manager/tree/'
               '1d1550d6f70cf97d9c7817b6bfd5994bf2ef9f0d/esp_friends_boards/esp_hi'),
    'files': (
        {'file': 'espressif-esp-hi-board-devices.yaml',
         'sha256': 'd63c79256cad8584aa974b04b353e9bc1487e6d961d945f27590f1549efc35f5'},
        {'file': 'espressif-esp-hi-board-peripherals.yaml',
         'sha256': '269723d03bb6f547c377d035ddbf343533046601184767601f632d3c24045c7e'},
        {'file': 'espressif-esp-hi-setup-device.c',
         'sha256': 'c77a89b0359a12013c2a039bcecbc62e9cb773abc354fa1a2cf5966a3b7ad312'},
    ),
}
TOUCH_SCHEMATICS = {
    'm5stack/core-s3': CORES3_TOUCH,
    'm5stack/stackchan': CORES3_TOUCH,
    'waveshare/esp32-c6-touch-amoled-1.32': {
        'file': 'waveshare-c6-amoled-1.32-schematic.pdf',
        'sha256': '47d8228722e17e00e87175eb210603be9793d8b7392cdb90330f86e5d8894d9b',
        'source': ('https://files.waveshare.com/wiki/ESP32-C6-Touch-AMOLED-1.32/'
                   'ESP32-C6-Touch-AMOLED-1.32-Schematic.pdf'),
        'drawing_sections': ['P6 LCD connector', 'R36/R37 not populated', 'GPIO assignment'],
        'pins': {'sda': 8, 'scl': 7, 'interrupt': -1, 'reset': -1},
    },
    'waveshare/esp32-s3-touch-amoled-1.43c': {
        'file': 'waveshare-s3-amoled-1.43c-schematic.pdf',
        'sha256': '0fb3b7c99b432e603402b1a624b8a694b1ac002b17311fe258f3591e9eac9a74',
        'source': ('https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.43C/'
                   'ESP32-S3-Touch-AMOLED-1.43C-Schematic.pdf'),
        'drawing_sections': ['J4 AMOLED_1.43_Port', 'ESP32-S3-PICO-N8R8'],
        'pins': {'sda': 47, 'scl': 48, 'interrupt': 17, 'reset': 16},
    },
    'waveshare/esp32-s3-touch-amoled-1.32': {
        'file': 'waveshare-amoled-1.32-schematic.pdf',
        'sha256': '71c377428a09f31e6f956ccfa4d2344d3267c09d8190d92875a58bddd67b9b23',
        'source': ('https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.32/'
                   'ESP32-S3-Touch-AMOLED-1.32-schematic.pdf'),
        'drawing_sections': ['AMOLED_1.32_Port', 'ESP32-S3-PICO-1-N8R8', 'GPIO assignment'],
        'pins': {'sda': 47, 'scl': 48, 'interrupt': 6, 'reset': 7},
    },
    'waveshare/esp32-c6-touch-amoled-2.06': {
        'file': 'waveshare-c6-amoled-2.06-schematic.pdf',
        'sha256': '481511b71da88f57e097de727e7db5f46e5e10e5b25108cb43129fdb127b0b72',
        'source': ('https://files.waveshare.com/wiki/ESP32-C6-Touch-AMOLED-2.06/'
                   'ESP32-C6-Touch-AMOLED-2.06-Schematic-V1.0.pdf'),
        'drawing_sections': ['ESP32-C6', 'AMOLED connector', 'GPIO assignment'],
        'pins': {'sda': 8, 'scl': 7, 'interrupt': 15, 'reset': 10},
    },
}


def verified_vendor_file(folder, record):
    path = folder / record['file']
    if not path.is_file():
        return None
    if hashlib.sha256(path.read_bytes()).hexdigest() != record['sha256']:
        raise ValueError(f'Vendor evidence digest differs: {path}')
    return path


def optional_vendor_evidence(folder):
    if folder is None:
        return {}, None
    touch = {board: record for board, record in TOUCH_SCHEMATICS.items() if verified_vendor_file(folder, record)}
    package = verified_vendor_file(folder, LVGL_RELEASE)
    if package:
        with ZipFile(package) as artifact:
            version = artifact.read('esp_lvgl_port/idf_component.yml').decode()
            code = artifact.read('esp_lvgl_port/src/lvgl9/esp_lvgl_port_disp.c').decode()
        if not re.search(r'^version:\s*2\.9\.0\s*$', version, re.M):
            raise ValueError('Vendor evidence is not the expected Espressif release')
        active = re.search(r'\blvgl_port_add_disp\([^)]*\)\s*\{(.*?)^\}', code, re.M | re.S)
        zero = re.search(r'case LV_DISPLAY_ROTATION_0:[^:]*?esp_lcd_panel_mirror\(control_handle,'
                         r'\s*disp_ctx->rotation\.mirror_x,\s*disp_ctx->rotation\.mirror_y\);', code, re.S)
        if (active and 'lvgl_port_disp_rotation_update(disp_ctx);' in active[1] and zero and
                'disp_cfg->rotation' in code and 'disp_ctx->panel_handle' in code):
            return touch, LVGL_RELEASE
    return touch, None


def attach_lvgl_orientation(checks, source, upstream, macros, lvgl):
    """Follow the final rotation applied during display registration."""
    if lvgl is None or not re.search(rb'^\s*esp_lvgl_port:\s*~2\.9\.0\s*$',
                                     source.get(UPSTREAM_COMPONENTS, b''), re.M):
        return
    wrapper = CPP_COMMENT.sub('', source.get(UPSTREAM_SPI_DISPLAY, b'').decode())
    spi = re.search(r'\bSpiLcdDisplay::SpiLcdDisplay\([^)]*\).*?\{(.*?)^\}', wrapper, re.S | re.M)
    if not spi or not all(re.search(pattern, spi[1]) for pattern in (
            r'\.panel_handle\s*=\s*panel_', r'\.control_handle\s*=\s*nullptr', r'\.sw_rotate\s*=\s*0',
            r'\.mirror_x\s*=\s*mirror_x', r'\.mirror_y\s*=\s*mirror_y',
            r'lvgl_port_add_disp\(&display_cfg\)')):
        return
    code = {path: CPP_COMMENT.sub('', raw.decode()) for path, raw in upstream}
    constructors = []
    for path, text in code.items():
        for kind, args in re.findall(r'\bnew\s+(SpiLcdDisplay|ElectronEmojiDisplay)\s*\(([^;()]*)\)', text):
            parts = [arg.strip() for arg in args.split(',')]
            if len(parts) != 9:
                return
            sources = [path, UPSTREAM_SPI_DISPLAY, UPSTREAM_COMPONENTS]
            if kind == 'ElectronEmojiDisplay':
                forward = [name for name, body in code.items() if re.search(
                    r'ElectronEmojiDisplay::ElectronEmojiDisplay\([^)]*\)\s*:\s*'
                    r'SpiLcdDisplay\(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y, swap_xy\)', body)]
                if len(forward) != 1:
                    return
                sources += forward
            constructors.append((parts[6:8], sources))
    if not constructors:
        return
    for sequence, field in enumerate(('panel.mirror_x', 'panel.mirror_y')):
        for check in checks:
            if check['field'] != field or check['status'] != 'conditional':
                continue
            values = [macros.get(args[sequence], set()) for args, _ in constructors]
            if all(len(value) == 1 for value in values):
                selected = set.union(*values)
                if len(selected) == 1:
                    check.update(status='runtime-match' if check['core'] in selected else 'runtime-different',
                                 runtime_candidates=sorted(selected), vendor_evidence=lvgl,
                                 runtime_sources=sorted({path for _, files in constructors for path in files}))


def attach_schematic_touch(checks, record):
    for check in checks:
        pin = record['pins'].get(check['field'].removeprefix('touch.'))
        if check['status'] == 'unresolved' and pin is not None:
            check.update(status='documented-wiring-match' if check['core'] == pin else 'runtime-different',
                         documented_gpio=pin, vendor_evidence={key: value for key, value in record.items() if key != 'pins'})


def attach_vendor_board_settings(checks, board, folder):
    if folder is None:
        return
    if board == 'espressif/esp-hi':
        attach_esp_hi_backlight(checks, folder)
    if board == 'espressif/esp-sensairshuttle' and verified_vendor_file(folder, SENSAIR_SCHEMATIC):
        for check in checks:
            if check['field'] == 'panel.backlight' and check['status'] == 'unresolved':
                check.update(status='documented-wiring-match' if check['core'] == -1 else 'runtime-different',
                             documented_gpio=-1, upstream_role='ledk-grounded-through-r30',
                             vendor_evidence=SENSAIR_SCHEMATIC)
    if board == 'sensecap-watcher' and (path := verified_vendor_file(folder, WATCHER_BSP)):
        initializers = panel_initializer_values([(path.name, path.read_bytes())], {})
        pending = [check for check in checks if check['field'] in ('touch.interrupt', 'touch.reset') and
                   check['status'] == 'unresolved']
        attach_panel_initializers(pending, initializers)
        for check in pending:
            if check['status'] != 'unresolved':
                check['vendor_evidence'] = WATCHER_BSP


def attach_esp_hi_backlight(checks, folder):
    if not all(verified_vendor_file(folder, record) for record in ESP_HI_BOARD_MANAGER['files']):
        return
    identity = {'panel.width': 160, 'panel.height': 80, 'panel.dc': 10, 'panel.mosi': 4, 'panel.sclk': 5}
    matches = {check['field']: check['core'] for check in checks if check['status'] in ('equal', 'runtime-match')}
    if any(matches.get(field) != value for field, value in identity.items()):
        return
    for check in checks:
        if check['field'] == 'panel.backlight' and check['status'] == 'unresolved':
            check.update(status='runtime-match' if check['core'] == -1 else 'runtime-different',
                         upstream_role='vendor-display-profile-no-dedicated-mcu-pwm',
                         runtime_candidates=[-1], vendor_evidence=ESP_HI_BOARD_MANAGER)


def attach_factory_orientation(checks, sources, macros, core_source, settings_source):
    """Select the source's NVS default for a new, empty installation."""
    implementation = re.search(r'\bSettings::GetInt\([^;]+?\{(.*?)^\}', settings_source, re.S | re.M)
    if not implementation or not re.search(
            r'if\s*\(\s*nvs_get_i32\([^;]+?\)\s*!=\s*ESP_OK\s*\)\s*\{\s*return default_value\s*;',
            CPP_COMMENT.sub('', implementation[1])):
        return
    arms = []
    for path, payload in sources:
        code = CPP_COMMENT.sub('', payload.decode())
        pattern = (
            r'\bSettings\s+(\w+)\("lcd_display",\s*true\);\s*'
            r'bool\s+(\w+)\s*=\s*\1\.GetInt\("lcd_mode",\s*([01])\)\s*!=\s*0;\s*'
            r'if\s*\(\s*\2\s*\)\s*\{([^{}]+)\}\s*else\s*\{([^{}]+)\}'
        )
        for match in re.finditer(pattern, code):
            arms.append((path, match[4 if match[3] == '1' else 5].encode()))
    if len(arms) != 1:
        return
    orientation = panel_runtime_flags(arms, macros)
    for check in checks:
        if check['status'] != 'conditional' or check['field'] not in (
                'panel.mirror_x', 'panel.mirror_y', 'panel.swap_xy'):
            continue
        field = check['field'].removeprefix('panel.')
        default = orientation.get(field)
        core = re.findall(rf'\.{field}\s*=\s*(true|false)\s*,', CPP_COMMENT.sub('', core_source))
        if (default and not default['unknown'] and len(default['values']) == 1 and len(core) == 1 and
                (core[0] == 'true') == check['core']):
            value, = default['values']
            check.update(status='factory-default-match' if value == check['core'] else 'runtime-different',
                         upstream_factory_default=value,
                         runtime_sources=sorted(default['files'] | {UPSTREAM_SETTINGS}))


def packed_boot_gpio(core_source, shared):
    body = re.search(r'\bstruct PackedSpiConfig\s*\{[^}]*\bint\s+(\w+(?:\s*,\s*\w+)*)\s*;', shared)
    if not body or not re.search(r'\bPackedSpiBoard\(const PackedSpiConfig\s*&\s*(\w+)\)'
                                 r'\s*:\s*config_\(\1\)\s*,\s*input_\(\1\.action\)', shared):
        return None
    fields = [part.strip() for part in body[1].split(',')]
    options = re.findall(r'\bPackedSpiConfig\s+(\w+)\{\s*"[^"]*"\s*,([^}]+)\}', core_source)
    if len(options) != 1 or 'action' not in fields:
        return None
    name, initializers = options[0]
    settings = initializers.split(',')
    if len(settings) < len(fields) or not re.search(rf'\b\w+Board\(\s*{name}\s*[,)]', core_source):
        return None
    return config_branches(settings[fields.index('action')], 'unused')


def rgb_boot_gpio(core_source, rgb_route, ev_route):
    if not re.search(r'\bint\s+(\w+)\s*=\s*-1,[^)]*\)[^{]+\binput_\(\1\)', rgb_route):
        return None
    actual = core_source
    if '#include "../lcd-ev-common/hardware.hpp"' in core_source and re.search(
            r'\bLcdEvBoard\(\s*"[^"]+"\s*,', core_source):
        actual = ev_route
    values = re.findall(r'\bRgbBoard\(\s*(?:"[^"]+"|name)\s*,\s*(?:Screen\(\)|screen)\s*,\s*'
                        r'TouchConfig\{[^{}]*\}\s*,\s*\w+\s*,\s*(-?\d+)\s*(?:,|\))', actual)
    return int(values[0]) if len(values) == 1 else None


def compare_boot_route(port, source, macros, core_macros=None, upstream_code=(), packed_route='', rgb_routes=()):
    explicit = port.get('controls', {}).get('gpios', {}).get('boot')
    fields = {'boot': ('BOOT_BUTTON_GPIO', 'BOOT_BUTTON_PIN')}
    names = [name for name in fields['boot'] if name in macros]
    upstream = set().union(*(macros[name] for name in names))
    initialized = defaultdict(lambda: {'values': set(), 'files': set(), 'unknown': set()})
    for path, payload in upstream_code:
        code = CPP_COMMENT.sub('', payload.decode('utf-8', errors='replace'))
        for expression in re.findall(r'\bboot_button_\s*[({]\s*([^,;\n}]+?)\s*[,)}]', code):
            record_initializer(initialized, 'gpio', path, expression, macros)
    active = initialized.get('gpio')
    if explicit is not None:
        checks = compare_fields('input', {'boot': explicit}, macros, fields)
        if active:
            attach_panel_initializers(checks, {'input.boot': active})
        return checks
    if not upstream:
        return []
    report = {'field': 'input.boot', 'core': None, 'status': 'unresolved',
              'upstream_candidates': sorted(upstream), 'symbols': names}
    exit_gpio = port.get('controls', {}).get('exit_gpio')
    if packed_route and (actual := packed_boot_gpio(CPP_COMMENT.sub('', source), packed_route)):
        gpio = actual[0]
        if (gpio == actual[1] == exit_gpio and active and not active['unknown'] and
                len(active['values']) == 1):
            report.update(core=gpio, status='runtime-match' if active['values'] == upstream == {gpio}
                          else 'runtime-different', core_input_role='PackedSpiConfig.action',
                          runtime_sources=sorted(active['files']))
            return [report]
    if rgb_routes and (gpio := rgb_boot_gpio(CPP_COMMENT.sub('', source), *rgb_routes)) is not None:
        if gpio == exit_gpio and active and not active['unknown'] and len(active['values']) == 1:
            report.update(core=gpio, status='runtime-match' if active['values'] == upstream == {gpio}
                          else 'runtime-different', core_input_role='RgbBoard.action',
                          runtime_sources=sorted(active['files']))
            return [report]
    navigation = port.get('navigation', {})
    configured = port.get('display_config', {})
    assignments = defaultdict(set)
    for name, value in re.findall(r'\.(action|back|primary_alias)\s*=\s*(\w+)\s*[,;]',
                                  CPP_COMMENT.sub('', source)):
        if re.fullmatch(r'(?:GPIO_NUM_)?\d+', value):
            assignments[name].add(int(value.removeprefix('GPIO_NUM_')))
        else:
            assignments[name].update((core_macros or {}).get(value, {-1}))
    for name, values in assignments.items():
        recorded = {options[name] for options in (configured, navigation) if name in options}
        if values == upstream == recorded and min(values) >= 0:
            report.update(core=next(iter(recorded)), status='runtime-match', core_input_role=name)
            return [report]
        # Older adapters record an exit GPIO instead of individual keys.
        # Cross-check the instantiated upstream BOOT and the actual Core route.
        if (not recorded and type(exit_gpio) is int and exit_gpio >= 0 and active and
                not active['unknown'] and active['values'] == upstream == values == {exit_gpio}):
            report.update(core=exit_gpio, status='runtime-match', core_input_role=name,
                          runtime_sources=sorted(active['files']))
            return [report]
    # The Core action can use a different physical input. A different pin
    # for that action leaves the upstream BOOT role unverified.
    report['core_route_candidates'] = {role: sorted(values) for role, values in assignments.items()}
    return [report]


def compare_indirect_boot(checks, board, upstream, core, core_paths):
    report = next((row for row in checks if row['field'] == 'input.boot' and row['status'] == 'unresolved'), None)
    if not report or not upstream:
        return
    code = '\n'.join(CPP_COMMENT.sub('', raw.decode()) for _, raw in upstream)
    core = CPP_COMMENT.sub('', core)
    candidates = report['upstream_candidates']
    digital_disabled = re.findall(r'\.action\s*=\s*(-?\d+)\s*,', core) == ['-1']
    sources = [path for path, _ in upstream]
    if board in ('espressif/esp32-s3-korvo-2-v3.0', 'espressif/esp32-s3-korvo-2-v3.0-rndis'):
        if digital_disabled and candidates == [5] and all(step in code for step in (
                'boot_button_(BOOT_BUTTON_GPIO)', 'adc_cfg.adc_channel = ADC_CHANNEL_4;',
                '.unit_id = ADC_UNIT_1,', 'new AdcButton(adc_cfg)')) and all(step in core for step in (
                    'AdcInput adc_{5};', 'adc_.ReadMillivolts(mv)', 'KorvoDisplayBoard("')):
            report.update(status='shared-adc-match', core=5, upstream_role='adc-ladder-and-digital-boot-on-gpio5',
                          core_input_role='adc-ladder-only', runtime_sources=sources, core_sources=core_paths)
        return
    if any(re.search(rf'\b{re.escape(name)}\b', code) for name in report['symbols']):
        return
    if board == 'folotoy/ai-passport':
        if candidates != [-1] or not all(step in code for step in (
                'adc_cfg.adc_channel = ADC_CHANNEL_0;', 'new PassportAdcButton(adc_cfg)')) or not all(
                    step in core for step in ('AdcInput adc_{0};', 'adc_.ReadMillivolts(mv)')):
            return
        role = 'adc-ladder'
    elif board in ('waveshare/esp32-s3-touch-lcd-4.3c', 'waveshare/esp32-s3-touch-lcd-7c'):
        digital_disabled = all(re.search(pattern, core) for pattern in (
            r'HardwareBoard\(\)\s*:\s*WaveshareCh32RgbBoard\(',
            r':\s*RgbBoard\(type,\s*screen,\s*touch,\s*esp_lcd_touch_new_i2c_gt911\)',
            r'\bTouchInput::Factory factory,\s*int action\s*=\s*-1\s*,'))
        role = 'touch-without-instantiated-boot'
    elif board in ('dfrobot/df-k10', 'sensecap-watcher'):
        role = 'board-control-without-instantiated-boot'
    else:
        return
    if digital_disabled:
        report.update(status='unused-gpio-option', core=-1, upstream_role=role,
                      runtime_sources=sources, core_sources=core_paths)


def effective_panel(port, variant, adapter):
    panel = dict(port.get('display_config', {}))
    screen = port['screen']
    overrides = port.get('screen_variants', {}).get(variant, {})
    if overrides.get('orientation', screen.get('orientation')) == 'native':
        for field in ('width', 'height'):
            panel[field] = overrides.get(field, panel.get(field, screen[field]))
    if screen['driver'] in ('ssd1306', 'sh1106') and 'oled_height' in adapter:
        # build_board.py uses this override for CONFIG_BASE_OLED_HEIGHT.
        panel['height'] = adapter['oled_height']
    return panel


def audit(root, source, commit, vendors=None, *, comparison_commit=None):
    schematic_touches, lvgl = optional_vendor_evidence(vendors)
    load = lambda path: json.loads((root / path).read_text())
    catalog = load('catalog/base-boards.json')['variants']
    upstream = load('catalog/xiaozhi-boards.json')
    local = load('catalog/local-boards.json')
    if upstream['upstream_commit'] != commit or local['upstream_commit'] != commit:
        raise ValueError('hardware catalog differs from the upstream lock')
    natives = {entry['name']: entry for entry in upstream['variants']}
    inventory = upstream_inventory(source, load('contracts/sdk-lock.json')['version'])
    adapters = load('main/boards/adapters.json')
    matched_names = natives.keys() & adapters.keys() if comparison_commit else natives.keys()
    inventory_gaps = {
        'release_missing_from_catalog': sorted(
            name for name, row in inventory.items() if row['sdk_eligible'] and name not in natives
            and not comparison_commit),
        'catalog_missing_from_source': sorted(matched_names - inventory.keys()),
        'catalog_identity_mismatch': sorted(
            name for name in matched_names & inventory.keys()
            if natives[name]['target'] != inventory[name]['target'] or
            (not comparison_commit and natives[name]['board'] != inventory[name]['board'])),
    }
    overrides = {entry['name']: entry for entry in local['variants']}
    kconfig = source.get(UPSTREAM_KCONFIG, b'')
    choices = display_choices(kconfig)
    disabled_defaults = disabled_kconfig_defaults(kconfig, choices)
    board_members = next((choice.members for choice in choices if choice.name == 'BOARD_TYPE'), frozenset())
    board_routes = board_directory_routes(source.get(UPSTREAM_CMAKE, b''))
    display_members = {symbol for choice in choices
                       if (choice.name.startswith('DISPLAY_') and choice.name != 'DISPLAY_STYLE')
                       or choice.name in ('WK_ESP32S3_DEV_DISPLAY_TYPE', 'ESP32_S3_LCD_EV_BOARD_VERSION')
                       for symbol in choice.members}
    codec_arguments = audio_gpio_arguments(source)
    st77916_default = pinned_st77916_inversion(root, source.get(UPSTREAM_COMPONENTS, b''))
    code = defaultdict(list)
    for path, text in source.items():
        if path.endswith(('.cc', '.cpp')):
            code[path.rsplit('/', 1)[0] + '/'].append((path, text))
    results = []
    packed_route = (root / 'main/boards/common/packed_spi_board.hpp').read_text()
    rgb_routes = tuple((root / path).read_text() for path in
                       ('main/boards/common/rgb_board.hpp', 'main/boards/espressif/lcd-ev-common/hardware.hpp'))
    axs_route = (root / 'main/boards/common/axs15231b_board.hpp').read_text()
    for variant in catalog:
        name = variant['name']
        adapter = adapters[name]
        directory = Path('main/boards') / adapter['directory']
        port = load(directory / 'port.json')
        local_variant = overrides.get(name)
        identity = local_variant or natives.get(name)
        if not identity:
            raise ValueError(f'{name}: missing upstream or local identity')
        current = inventory.get(name) if comparison_commit and not local_variant else None
        source_board = current['board'] if current else identity['board']
        prefix = f'main/boards/{source_board}/'
        raw_config = None if local_variant else source.get(prefix + 'config.json')
        config = local_variant['native_config'] if local_variant else json.loads(raw_config) if raw_config else {}
        builds = [entry for entry in config.get('builds', []) if entry['name'] == name]
        identity_ok = (len(builds) == 1 and config.get('target') == variant['target'] == identity['target']
                       and port['source_board'] == identity['board'] and port['upstream_commit'] == commit
                       and adapter['kconfig'] == identity['config'].removeprefix('CONFIG_'))
        if local_variant:
            parent = natives.get(local_variant['parent_upstream_variant'])
            identity_ok &= bool(name not in natives and parent and
                                (port.get('source_kind') == 'local_user_hardware' or
                                 (parent['board'] == port['source_board'] and name in port.get('memory_variants', {}))))
        else:
            selection = []
            if builds:
                selector = identity['config']
                if matches_board_route(builds[0], source_board, selector, board_routes, board_members):
                    selection = [selector]
                elif comparison_commit:
                    selection = [symbol for symbol in board_members if matches_board_route(
                        builds[0], source_board, symbol, board_routes, board_members)]
            identity_ok &= len(selection) == 1
        defaults = [line for file in ('sdkconfig.defaults', f'sdkconfig.defaults.{variant["target"]}')
                    for line in source.get(file, b'').decode().splitlines()]
        settings = (variant_settings(builds[0], choices, sdk_defaults=defaults, disabled_defaults=disabled_defaults,
                                     board=selection[0], target=variant['target'])
                    if builds and not local_variant and identity_ok else {})
        headers, selectors = ({}, {}) if local_variant else active_board_headers(source, prefix, settings)
        header = source.get(prefix + 'config.h') if not local_variant else None
        macros = numeric_macros(b'\n'.join(headers.values()))
        board_code = [(path, active_board_code(text, settings, selectors))
                      for path, text in code[prefix]]
        panel = effective_panel(port, name, adapter)
        checks = compare_fields('panel', panel, macros, PANEL)
        adapter_files = sorted(p for p in (root / directory).iterdir() if p.suffix in ('.cc', '.cpp'))
        core_source = '\n'.join(path.read_text() for path in adapter_files)
        checks += lcd_spi_host_checks(board_code, headers.items(), adapter, core_source)
        core_macros = numeric_macros(b'\n'.join(path.read_bytes() for path in
                                                sorted((root / directory).glob('*.h'))))
        compare_transposed_panel(checks, {**port['screen'], **port.get('screen_variants', {}).get(name, {})})
        timing_headers = dict(headers)
        for _, text in board_code:
            for header in re.findall(rb'^\s*#\s*include\s+"(esp_lcd_gc9503\.h)"', text, re.MULTILINE):
                path = prefix + header.decode()
                if path in source:
                    timing_headers[path] = source[path]
        initializers = panel_initializer_values(board_code, macros, timing_headers.items())
        attach_panel_initializers(checks, initializers)
        if port.get('display') in ('nv3023', 'gc9a01'):
            attach_panel_initializers([check for check in checks if check['status'] == 'unresolved'],
                                      pinned_spi_defaults(root, source.get(UPSTREAM_COMPONENTS, b''), board_code,
                                                          macros, port['display']))
        if port.get('display') == 'epaper' or port['screen']['driver'].startswith(('epd', 'ssd16', 'uc81', 'jd79')):
            attach_panel_initializers([check for check in checks if check['status'] == 'unresolved'],
                                      epaper_transfer_values(board_code, macros, source))
        compare_panel_probe_clock(checks, port.get('panel_revision_probe', {}), board_code, macros)
        attach_panel_initializers([check for check in checks if check['status'] == 'unresolved'],
                                  panel_display_dimensions(board_code, macros))
        attach_active_panel_reset(checks, port.get('display'), board_code)
        attach_runtime_orientation(checks, panel_runtime_flags(board_code, macros))
        compare_panel_owned_inversion(checks, panel, port.get('display', ''), board_code,
                                      source.get(UPSTREAM_SPI_DISPLAY, b''), core_source, axs_route)
        if identity['board'] in ('electron-bot', 'waveshare/esp32-s3-audio-board'):
            attach_lvgl_orientation(checks, source, board_code, macros, lvgl)
        compare_indirect_backlight(checks, board_code, macros)
        if port.get('display') == 'st77916':
            attach_panel_initializers([check for check in checks if check['status'] == 'unresolved'],
                                      st77916_inversion(board_code, st77916_default))
        if identity['board'] in ('zhengchen/cam', 'zhengchen/cam-ml307'):
            attach_factory_orientation(checks, board_code, macros, core_source,
                                       source.get(UPSTREAM_SETTINGS, b'').decode())
        gaps = runtime_panel_gaps(board_code)
        for check in checks:
            if check['status'] != 'different' or check['field'] not in ('panel.offset_x', 'panel.offset_y'):
                continue
            axis = 1 if check['field'] == 'panel.offset_x' else 2
            runtime = {line[axis] for line in gaps}
            if runtime == {check['core']}:
                check.update(status='runtime-match', runtime_sources=sorted({line[0] for line in gaps}))
        if identity['board'] == 'magiclick/2p5':
            compare_magiclick_display(checks, board_code, core_source)
        touch = port.get('touch') or port.get('touch_config') or {}
        touch_checks = compare_fields('touch', touch, macros, TOUCH)
        attach_panel_initializers(touch_checks, initializers)
        touch_bus = touch_i2c_bus_values(board_code, macros, source.get('main/boards/waveshare/amoled_2_06_touch.h', b''))
        attach_panel_initializers(touch_checks, touch_bus)
        attach_documented_touch_bus(touch_checks, ((path, source[path]) for path in (
            prefix + 'README.md', prefix + 'README.zh-CN.md') if path in source))
        if (schematic := schematic_touches.get(identity['board'])) and identity_ok:
            attach_schematic_touch(touch_checks, schematic)
        attach_polled_touch_gpio(touch_checks, board_code)
        if identity['board'] == 'spotpear/sp-esp32-s3-1.54-muma':
            compare_spotpear_touch(touch_checks, touch, board_code,
                                   [payload for path, payload in source.items() if path.startswith(prefix)],
                                   core_source)
        if identity['board'] == 'lilygo/t-display-s3-pro-mvsrlora':
            compare_lilygo_shared_touch_irq(touch_checks, port.get('power', {}), macros, board_code, core_source)
        checks += touch_checks
        attach_indirect_control_roles(checks, panel, touch, macros)
        if identity_ok:
            attach_vendor_board_settings(checks, identity['board'], vendors)
        checks += audio_checks(port.get('voice', {}), name, macros, board_code, codec_arguments)
        if identity['board'] == 'espressif/esp-vocat':
            compare_vocat_audio(checks, macros, board_code, core_source)
        if identity['board'] == 'otto-robot':
            compare_otto_wiring(checks, headers, board_code, core_source)
        checks += compare_fields('cellular', port.get('network', {}), macros,
                                 {'uart_tx': ('ML307_TX_PIN',), 'uart_rx': ('ML307_RX_PIN',)})
        boot_source = core_source
        for include, relative in (('hardware.hpp', 'm5stack/core-s3'), ('../core-s3/hardware.hpp', 'm5stack/stackchan')):
            if adapter['directory'] == relative and f'#include "{include}"' in core_source:
                boot_source += (root / 'main/boards/m5stack/core-s3/hardware.hpp').read_text()
                compare_expander_audio(checks, board_code,
                                       source.get('main/boards/m5stack/core-s3/cores3_audio_codec.cc', b''), boot_source)
        boot_checks = compare_boot_route(port, boot_source, macros, core_macros, board_code, packed_route, rgb_routes)
        shared_boot_sources = {
            'espressif/esp32-s3-korvo-2-v3.0': ('main/boards/espressif/korvo-common/korvo_board.hpp',),
            'espressif/esp32-s3-korvo-2-v3.0-rndis': ('main/boards/espressif/korvo-common/korvo_board.hpp',),
            'waveshare/esp32-s3-touch-lcd-4.3c': ('main/boards/waveshare/rgb-ch32v003/hardware.hpp',
                                                 'main/boards/common/rgb_board.hpp'),
            'waveshare/esp32-s3-touch-lcd-7c': ('main/boards/waveshare/rgb-ch32v003/hardware.hpp',
                                               'main/boards/common/rgb_board.hpp'),
        }.get(identity['board'], ())
        if any(row['status'] == 'unresolved' for row in boot_checks):
            indirect = '\n'.join([boot_source, *((root / file).read_text() for file in shared_boot_sources)])
            compare_indirect_boot(boot_checks, identity['board'], board_code, indirect,
                                  [*(path.relative_to(root).as_posix() for path in adapter_files), *shared_boot_sources])
        checks += boot_checks
        if builds and not local_variant:
            checks += memory_checks(source, launcher_memory_options(root, root / directory, variant), builds[0])
        results.append({'board': name, 'source': 'local' if local_variant else 'upstream',
                        'source_board': source_board, 'catalog_source_board': identity['board'],
                        'identity_equal': bool(identity_ok),
                        'upstream_config_sha256': hashlib.sha256(raw_config).hexdigest() if raw_config else None,
                        'upstream_header_sha256': hashlib.sha256(header).hexdigest() if header else None,
                        'upstream_included_headers': sorted(headers.keys() - {prefix + 'config.h'}),
                        'upstream_board_config': selection[0] if not local_variant and identity_ok else identity['config'],
                        'upstream_display_choices': sorted(symbol for symbol in display_members
                                                           if settings.get(symbol) is True),
                        'checks': [] if local_variant else checks})
    counts = Counter(check['status'] for row in results for check in row['checks'])
    by_domain = defaultdict(Counter)
    for row in results:
        for check in row['checks']:
            by_domain[check['field'].split('.', 1)[0]][check['status']] += 1
    uncovered = matched_names - adapters.keys()
    reviewed = {} if comparison_commit else verified_exclusions(
        load('catalog/base-board-reviews.json'), commit, inventory, adapters,
        lambda path, _directory: source.get('main/boards/' + path))
    return {'upstream_commit': comparison_commit or commit, 'catalog_upstream_commit': commit,
            'variants': results, 'field_checks': dict(counts),
            'checks_by_domain': dict(by_domain),
            'upstream_inventory': inventory, 'upstream_inventory_gaps': inventory_gaps,
            'upstream_variants_without_core_adapter': sorted(uncovered),
            'reviewed_out_of_scope': sorted(reviewed.values(), key=lambda row: row['name']),
            'identities': dict(Counter(row['source'] + ('-equal' if row['identity_equal'] else '-different')
                                       for row in results)),
            'scope': 'Locked board routing, Kconfig choices and source fields; unresolved runtime logic, '
                     'driver timing and physical wiring require review'}


def exact_source_gaps(report):
    kinds = {'different', 'runtime-different', 'conditional', 'unresolved'}
    excluded = {review['name'] for review in report.get('reviewed_out_of_scope', ())}
    return {
        'inventory': report['upstream_inventory_gaps'],
        'missing_adapters': [name for name in report['upstream_variants_without_core_adapter'] if name not in excluded],
        'board_identity_mismatches': [v['board'] for v in report['variants'] if not v['identity_equal']],
        'field_findings': {name: count for name, count in report['field_checks'].items() if name in kinds},
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream', required=True, type=Path, help='Locked checkout or GitHub commit archive')
    parser.add_argument('--tree', type=Path, help='Verify source blobs against the locked GitHub Git tree')
    parser.add_argument('--compare-commit', help='Compare existing adapters with a different upstream commit')
    parser.add_argument('--vendor-evidence', type=Path, help='Folder containing the reviewed vendor releases and schematics')
    parser.add_argument('--require-exact', action='store_true', help='Fail on remaining field differences or gaps')
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    lock = json.loads((ROOT / 'contracts/sdk-lock.json').read_text())
    commit = lock['upstream_commit']
    source_commit = args.compare_commit or commit
    if args.compare_commit and (not re.fullmatch(r'[0-9a-f]{40}', source_commit) or not args.tree):
        parser.error('--compare-commit requires a full commit hash and its Git tree')
    source = source_tree(args.upstream, source_commit)
    if args.tree:
        verify_file_blobs(args.tree, source, source_commit)
    report = audit(ROOT, source, commit, args.vendor_evidence, comparison_commit=args.compare_commit)
    if args.tree:
        report['verified_source_blobs'] = len(source)
    gaps = exact_source_gaps(report)
    report['exact_source_gaps'] = gaps
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
    print(json.dumps({key: report[key] for key in ('identities', 'field_checks')}))
    if any(report['upstream_inventory_gaps'].values()) or not all(row['identity_equal'] for row in report['variants']):
        raise SystemExit(1)
    if args.require_exact and (gaps['missing_adapters'] or gaps['field_findings']):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
