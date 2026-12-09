"""Audit the hardware evidence for this adapter."""
import re

from verify_upstream_board_hardware import CPP_COMMENT, config_branches, config_value, numeric_macros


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


def review_audio(checks, evidence):
    compare_otto_wiring(checks, evidence.headers, evidence.board_code, evidence.core_source)
