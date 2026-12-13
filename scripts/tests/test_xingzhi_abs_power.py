"""Check power hold and the motor idle state on the Nologo ABS 2.0 board."""

import json
from pathlib import Path
import re
import unittest


class XingzhiAbsPowerTests(unittest.TestCase):
    def test_power_control_precedes_motor_off(self):
        board = Path(__file__).resolve().parents[2] / 'main/boards/nologo/xingzhi-abs-2.0'
        config = json.loads((board / 'port.json').read_text(encoding='utf-8'))
        source = (board / 'base_board.cc').read_text(encoding='utf-8')
        # Upstream config.h names GPIO47 Power_Control and GPIO3 VIBRATING_MOTOR_PIN.
        expected = [[47, 1], [3, 0]]
        self.assertEqual(config['power_outputs'], expected)
        self.assertEqual(config['power']['outputs'], expected)
        body = source.split('void InitializePower() override', 1)[1].split('}', 1)[0]
        calls = re.findall(r'SetOutput\(\s*(\d+)\s*,\s*(true|false)\s*\)', re.sub(r'//.*', '', body))
        self.assertEqual([[int(pin), int(value == 'true')] for pin, value in calls], expected)


if __name__ == '__main__':
    unittest.main()
