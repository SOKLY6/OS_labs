#!/usr/bin/env python3
import glob
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe = os.path.abspath(sys.argv[1])
source = Path(__file__).with_suffix('.c')
for mode in ('spawn', 'socket'):
    before = set(glob.glob('/tmp/oslab-*'))
    with tempfile.TemporaryDirectory() as directory:
        lib = directory + '/failure.so'
        args = ['cc', '-shared', '-fPIC', '-Wall', '-Wextra', '-Werror', str(source), '-o', lib]
        if mode == 'spawn': args.append('-DFAIL_SPAWN')
        subprocess.run(args, check=True)
        result = subprocess.run([exe], input='create 10 -1\npingall\n', text=True,
                                capture_output=True, timeout=8,
                                env=dict(os.environ, LD_PRELOAD=lib))
        assert result.returncode == 0, result.stderr
        lines = result.stdout.splitlines()
        expected = 'posix_spawn:' if mode == 'spawn' else 'zmq_socket:'
        assert len(lines) == 2 and lines[0].startswith('Error: ' + expected), lines
        assert lines[1] == 'Ok: -1', lines
        assert set(glob.glob('/tmp/oslab-*')) == before, 'IPC resources leaked'
        print(mode + ': PASS — ' + lines[0])
