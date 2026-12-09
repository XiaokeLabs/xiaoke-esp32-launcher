"""Exercise the firmware's phone provisioning handlers with simulated radio and NVS."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest


ROOT = Path(__file__).resolve().parents[2]
PORTAL_ORIGIN = 'http://192.168.4.1'


class WifiPortalTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        output = Path(scratch.name)
        subprocess.run([
            sys.executable, str(ROOT / 'host_test/wifi_portal/build.py'),
            '--output', str(output),
        ], check=True, cwd=ROOT, stdout=subprocess.DEVNULL)
        cls.backend = output / 'backend'

    @staticmethod
    def request(uri, body='', origin=PORTAL_ORIGIN):
        return {'uri': uri, 'body': body if isinstance(body, str) else json.dumps(body),
                'origin': origin}

    def submit(self, ssid='Test Wi-Fi', password='synthetic-correct'):
        return self.request('/submit', {'ssid': ssid, 'password': password})

    def run_requests(self, *requests):
        commands = (self.request('/__reset'), *requests)
        run = subprocess.run([self.backend], cwd=ROOT, check=True, text=True, capture_output=True,
                             input=''.join(json.dumps(command) + '\n' for command in commands))
        replies = [json.loads(line) for line in run.stdout.splitlines()]
        self.assertEqual(len(replies), len(commands))
        return replies[1:]

    @staticmethod
    def body(reply):
        return json.loads(reply['body'])

    def test_phone_retries_then_saves_and_signals_completion(self):
        bad_password, unsaved, saved, ready, state, completed, late, final, _, stored = self.run_requests(
            self.submit(password='wrong-password'),
            self.request('/exit'),
            self.submit(),
            self.request('/saved/list'),
            self.request('/__state'),
            self.request('/exit'),
            self.submit('Late competing Wi-Fi', ''),
            self.request('/__state'),
            self.request('/__reload'),
            self.request('/saved/list'),
        )
        self.assertFalse(self.body(bad_password)['success'])
        self.assertFalse(self.body(unsaved)['success'])
        self.assertTrue(self.body(saved)['success'])
        self.assertEqual(self.body(ready), ['Test Wi-Fi'])
        self.assertFalse(self.body(state)['exited'])
        self.assertTrue(self.body(completed)['success'])
        self.assertFalse(self.body(late)['success'])
        self.assertTrue(self.body(final)['handoff'])
        self.assertTrue(self.body(final)['exited'])
        self.assertEqual(self.body(stored), ['Test Wi-Fi'])

    def test_failed_persist_does_not_signal_completion_or_replace_saved_profile(self):
        _, _, failed, refused, state, stored = self.run_requests(
            self.submit('Open Wi-Fi', ''),
            self.request('/__fail_commit', 'true'),
            self.submit(),
            self.request('/exit'),
            self.request('/__state'),
            self.request('/saved/list'),
        )
        self.assertFalse(self.body(failed)['success'])
        self.assertFalse(self.body(refused)['success'])
        self.assertFalse(self.body(state)['exited'])
        self.assertEqual(self.body(state)['count'], 1)
        self.assertEqual(self.body(stored), ['Open Wi-Fi'])

    def test_oversized_or_closed_session_leaves_credentials_untouched(self):
        bad_ssid, bad_password, _, late, refused, state = self.run_requests(
            self.submit('洗' * 11),
            self.submit(password='p' * 65),
            self.request('/__exit_before_commit'),
            self.submit(),
            self.request('/exit'),
            self.request('/__state'),
        )
        for response in (bad_ssid, bad_password, late, refused):
            self.assertFalse(self.body(response)['success'])
        self.assertEqual(self.body(state)['count'], 0)
        self.assertFalse(self.body(state)['handoff'])
        self.assertFalse(self.body(state)['exited'])
