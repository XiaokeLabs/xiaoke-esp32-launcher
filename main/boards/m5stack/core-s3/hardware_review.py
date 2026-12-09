"""Verify the amplifier reset route from the codec and expander sources."""
import re

from verify_upstream_board_hardware import CPP_COMMENT


def compare_expander_audio(checks, upstream, codec, core, codec_path):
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
