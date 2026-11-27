#!/usr/bin/env python3
"""Create a reproducible console transcript and a complete strace log."""
import os
from pathlib import Path
import select
import signal
import subprocess
import sys
import tempfile

exe = os.path.abspath(sys.argv[1])
out = Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryFile() as diagnostics:
    p = subprocess.Popen(['strace', '-f', '-yy', '-s', '128', '-o', str(out / 'lab1.log'), exe],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=diagnostics)
    transcript = []
    def command(text):
        transcript.append('> ' + text.replace('\n', '\n> '))
        p.stdin.write((text + '\n').encode()); p.stdin.flush()
        if not select.select([p.stdout], [], [], 10)[0]: raise RuntimeError('Demo timeout')
        answer = p.stdout.readline().decode().strip()
        transcript.append(answer)
        return answer
    try:
        command('create 10 -1')
        victim = int(command('create 20 10').split(': ')[1])
        command('create 30 20')
        command('create 40 -1')
        command('exec 30\nabracadabra\nabra')
        command('exec 40\naaaa\naa')
        command('pingall')
        transcript.append(f'> kill -9 {victim}  # из другого процесса')
        os.kill(victim, signal.SIGKILL)
        command('pingall')
        command('exec 10\nabc\nb')
        command('exec 30\nabc\nb')
        command('remove 40')
        p.stdin.close()
        p.wait(timeout=10)
        if p.returncode: raise RuntimeError(f'exit {p.returncode}')
    finally:
        if p.poll() is None:
            p.terminate(); p.wait(timeout=10)
    diagnostics.seek(0)
    text = '\n'.join(transcript) + '\n\nDiagnostics (stderr):\n' + diagnostics.read().decode()
    (out / 'demo.log').write_text(text)
    print(text)
