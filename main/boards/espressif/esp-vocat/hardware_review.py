"""Audit the hardware evidence for this adapter."""
import re

from verify_upstream_board_hardware import CPP_COMMENT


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


def review_audio(checks, evidence):
    compare_vocat_audio(checks, evidence.macros, evidence.board_code, evidence.core_source)
