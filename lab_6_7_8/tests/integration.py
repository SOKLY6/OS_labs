#!/usr/bin/env python3
"""Black-box tests: real Linux processes and ZeroMQ, no external Python packages."""
import glob
import os
import random
import select
import signal
import subprocess
import sys
import tempfile
import time
import unittest

EXE = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './controller')
LARGE = '--large' in sys.argv
sys.argv = sys.argv[:1]

class App:
    def __init__(self):
        self.before = set(glob.glob('/tmp/oslab-*'))
        self.err = tempfile.TemporaryFile()
        self.p = subprocess.Popen([EXE], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=self.err, start_new_session=True)
        self.buffer = b''
        self.pids = []
    def send(self, command):
        self.p.stdin.write((command + '\n').encode())
        self.p.stdin.flush()
    def line(self, timeout=6):
        deadline = time.monotonic() + timeout
        while b'\n' not in self.buffer:
            left = deadline - time.monotonic()
            if left <= 0 or not select.select([self.p.stdout], [], [], left)[0]:
                raise AssertionError('Response timeout')
            chunk = os.read(self.p.stdout.fileno(), 65536)
            if not chunk:
                self.err.seek(0)
                raise AssertionError('Unexpected EOF: ' + self.err.read().decode(errors='replace'))
            self.buffer += chunk
        value, self.buffer = self.buffer.split(b'\n', 1)
        return value.decode()
    def create(self, node, parent=-1):
        self.send(f'create {node} {parent}')
        value = self.line()
        assert value.startswith('Ok: '), value
        pid = int(value[4:]); self.pids.append(pid)
        print(f'create id={node} parent={parent} pid={pid}', flush=True)
        return pid
    def close(self):
        if self.p.stdin and not self.p.stdin.closed:
            self.p.stdin.close()
        try:
            self.p.wait(timeout=8)
        except subprocess.TimeoutExpired:
            os.killpg(self.p.pid, signal.SIGKILL)
            self.p.wait()
            raise AssertionError('Shutdown timeout')
        self.err.seek(0)
        diagnostics = self.err.read().decode(errors='replace')
        self.err.close()
        self.p.stdout.close()
        assert self.p.returncode == 0, diagnostics
        assert 'runtime error:' not in diagnostics and 'ERROR: AddressSanitizer' not in diagnostics, diagnostics
        for pid in self.pids:
            assert not os.path.exists(f'/proc/{pid}'), f'Child/zombie remains: {pid}'
        assert set(glob.glob('/tmp/oslab-*')) == self.before, 'IPC directory leaked'

class Integration(unittest.TestCase):
    def setUp(self): self.app = App()
    def tearDown(self): self.app.close()
    def expect(self, command, response):
        self.app.send(command)
        self.assertEqual(self.app.line(), response)
    def test_commands_and_search_edges(self):
        a = self.app
        self.expect('pingall', 'Ok: -1')
        a.create(10)
        for command, result in [
            ('create 10 -1', 'Error: Already exists'),
            ('create 11 999', 'Error: Parent not found'),
            ('remove 999', 'Error: Not found'),
            ('create -1 -1', 'Error: Invalid command'),
            ('create 9999999999999999 -1', 'Error: Invalid command'),
            ('remove 10 extra', 'Error: Invalid command'),
            ('exec 999\nabc\na', 'Error:999: Not found'),
            ('exec 10\nabracadabra\nabra', 'Ok:10: 0;7'),
            ('exec 10\naaaa\naa', 'Ok:10: 0;1;2'),
            ('exec 10\nabc\nabc', 'Ok:10: 0'),
            ('exec 10\nabc\nc', 'Ok:10: 2'),
            ('exec 10\nabc\nabcdef', 'Ok:10: -1'),
            ('exec 10\nabc\nz', 'Ok:10: -1'),
            ('exec 10\nabc\n', 'Error:10: Empty text or pattern'),
            ('exec 10\n\na', 'Error:10: Empty text or pattern'),
            ('exec 10\na b\na', 'Error:10: Alphabet must be A-Za-z0-9'),
            ('exec 10\nabc\nа', 'Error:10: Alphabet must be A-Za-z0-9')]:
            self.expect(command, result)
    def test_insert_remove_and_recreate(self):
        a = self.app
        a.create(10); a.create(30, 10); a.create(20, 10)
        self.expect('exec 30\nabcabc\nabc', 'Ok:30: 0;3')
        self.expect('remove 20', 'Ok')
        self.expect('exec 30\nabcabc\nabc', 'Ok:30: 0;3')
        self.expect('remove 10', 'Ok')
        self.expect('exec 30\nx\nx', 'Ok:30: 0')
        a.create(10, 30)
        self.expect('remove 10', 'Ok')
        self.expect('remove 30', 'Ok')
        self.expect('pingall', 'Ok: -1')
    def test_kill_internal_parent_survives(self):
        a = self.app
        a.create(10); victim = a.create(20, 10); a.create(30, 20); a.create(40)
        os.kill(victim, signal.SIGKILL)
        self.expect('pingall', 'Ok: 20;30')
        self.expect('create 50 20', 'Error: Parent is unavailable')
        self.expect('remove 20', 'Error: Node is unavailable')
        self.expect('exec 30\na\na', 'Error:30: Node is unavailable')
        self.expect('exec 10\na\na', 'Ok:10: 0')
        self.expect('exec 40\nb\nb', 'Ok:40: 0')
    def test_async_stop_resume(self):
        a = self.app
        slow = a.create(10); a.create(20)
        os.kill(slow, signal.SIGSTOP)
        a.send('exec 10\nabc\na\nexec 20\nabc\nb')
        self.assertEqual(a.line(), 'Ok:20: 1')
        a.send('pingall')
        self.assertEqual(a.line(), 'Ok: 10')
        os.kill(slow, signal.SIGCONT)
        self.assertEqual(a.line(), 'Ok:10: 0')
        self.expect('pingall', 'Ok: -1')
    def test_kill_during_request(self):
        a = self.app
        pid = a.create(10)
        os.kill(pid, signal.SIGSTOP)
        a.send('exec 10\nabc\na')
        time.sleep(0.05)
        os.kill(pid, signal.SIGKILL)
        self.assertEqual(a.line(), 'Error:10: Node is unavailable')
    def test_random_search_oracle(self):
        self.app.create(0)
        rng = random.Random(10)
        for _ in range(60):
            text = ''.join(rng.choice('ab01') for _ in range(rng.randint(1, 100)))
            pattern = ''.join(rng.choice('ab01') for _ in range(rng.randint(1, 8)))
            positions = [str(i) for i in range(len(text)) if text.startswith(pattern, i)]
            self.expect(f'exec 0\n{text}\n{pattern}', 'Ok:0: ' + (';'.join(positions) or '-1'))
    def test_eof_incomplete_and_signal_cleanup(self):
        self.app.create(10)
        self.app.send('exec 10\nabc')
        self.app.p.stdin.close()
        self.assertEqual(self.app.line(), 'Error:10: Incomplete request at EOF')
    def test_sigterm_with_stopped_child(self):
        pid = self.app.create(10)
        os.kill(pid, signal.SIGSTOP)
        self.app.p.send_signal(signal.SIGTERM)
    def test_actual_compute_async(self):
        a = self.app
        a.create(10); a.create(20)
        a.send('exec 10\n' + 'a' * 10000000 + '\nb\nexec 20\nabc\nb')
        self.assertEqual(a.line(), 'Ok:20: 1')
        self.assertEqual(a.line(20), 'Ok:10: -1')
    @unittest.skipUnless(LARGE, 'use --large to test the 10^8 boundary')
    def test_maximum_length(self):
        a = self.app
        a.create(10)
        a.send('exec 10\n' + 'a' * 100000000 + '\nb')
        self.assertEqual(a.line(40), 'Ok:10: -1')
        a.send('exec 10\n' + 'a' * 100000001 + '\nb')
        self.assertTrue(a.line(40).startswith('Error:10:'))
        self.expect('exec 10\na\na', 'Ok:10: 0')

if __name__ == '__main__': unittest.main(verbosity=2)
