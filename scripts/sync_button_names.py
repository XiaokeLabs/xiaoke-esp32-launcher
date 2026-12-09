#!/usr/bin/env python3
"""Record physical BOOT/RST names from pinned board definitions, never pin folklore."""
import argparse
import hashlib
import json
import re
from pathlib import Path
from board_usage import ROOT, _sources


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app-root', type=Path, required=True)
    args = parser.parse_args()
    native = json.loads((args.app_root/'xiaoke/boards.json').read_text())
    variants = {v['name']: v for v in native['variants']+native['local_variants']}
    adapters = json.loads((ROOT/'main/boards/adapters.json').read_text())
    rows = {}
    for variant in json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']:
        name = variant['name']
        folder = ROOT/'main/boards'/adapters[name]['directory']
        port = json.loads((folder/'port.json').read_text())
        source = _sources(folder)
        constants = {k: int(v) for k, v in re.findall(r'#define\s+(\w+)\s+(-?\d+)\b', source)}
        def pin(field, default=-1):
            values = re.findall(r'\.'+field+r'\s*=\s*(-?\w+)', source)
            resolved = {int(v) if re.fullmatch(r'-?\d+', v) else constants.get(v, -1) for v in values}
            if len(resolved) > 1:
                raise ValueError(name+': ambiguous '+field)
            return next(iter(resolved), default)
        physical, evidence = {}, []
        for header in sorted((args.app_root/'main/boards'/variants[name]['board']).glob('*.h')):
            matches = re.findall(r'#\s*define\s+(BOOT_BUTTON_(?:GPIO|PIN)|(?:RST|RESET)_BUTTON_(?:GPIO|PIN))\s+(?:GPIO_NUM_)?(\d+)\b', header.read_text())
            for macro, number in matches:
                number = int(number)
                label = 'BOOT' if macro.startswith('BOOT') else 'RST'
                if number in physical and physical[number] != label:
                    raise ValueError(name+': ambiguous physical name')
                physical[number] = label
            if matches:
                evidence.append(dict(source=str(header.relative_to(args.app_root)), sha256=hashlib.sha256(header.read_bytes()).hexdigest()))
        controls = port['controls']
        action = pin('action', controls['exit_gpio'])
        back = pin('back')
        pins = dict(confirm=action, previous=pin('up'), next=pin('down'), back=back if back >= 0 else action, exit=controls['exit_gpio'])
        labels = {role: physical.get(number, '') for role, number in pins.items()}
        labels['fallback'] = physical.get(action, '')
        if controls['kind'] in ('adc-keypad-and-button', 'keyboard-and-button', 'rotary-and-expander-button'):
            labels['confirm'] = ''  # The primary confirm control is not this fallback GPIO key.
        if controls['kind']=='keyboard-and-button':
            labels.update(confirm='Enter',back='Delete')
        for role, label in controls.get('labels', {}).items():
            if label in ('BOOT', 'RST'):
                labels[role] = label
        physical_inputs={v for v in (action,pin('up'),pin('down'),back) if v>=0}
        back_direction=0
        if len(physical_inputs)==3 and back>=0 and back!=action and ((pin('up')>=0)!=(pin('down')>=0)):
            back_direction=-1 if pin('up')<0 else 1
        dedicated_back = (back >= 0 and back != action and controls['kind'] != 'ok-and-back-buttons'
                          or controls['kind'] in ('keyboard-and-button', 'adc-six-key', 'adc-keypad-and-button'))
        rows[name] = dict(labels=labels, physical_sources=evidence,back_direction=back_direction,
                          selection_back=controls['kind']=='ok-and-back-buttons',
                          dedicated_back=controls.get('dedicated_back', dedicated_back),
                          voice_button=action >= 0 or back >= 0 or controls['kind'] not in ('touch-only', 'touch', 'touch-and-head-sensor'))
    output = ROOT/'catalog/button-names.json'
    output.write_text(json.dumps(dict(schema_version=1, source_commit=native['upstream_commit'], boards=rows), indent=2)+'\n')
    print('Recorded physical button names for', len(rows), 'exact boards')


if __name__ == '__main__':
    main()
