#!/usr/bin/env python3
import subprocess

for program, prefix in [('./program1', ''), ('./program2', ''), ('./program2', '0\n')]:
    for args in ['0 1 2', '0 0 0.1', '1 0 0.1', '0 1 0', '0 1 -1', '0 1 nan', '0 1 inf']:
        result = subprocess.run([program], input=prefix + '1 ' + args + '\n',
                                text=True, capture_output=True, timeout=3)
        assert result.returncode == 1 and result.stderr and not result.stdout, (program, args, result)
    result = subprocess.run([program], input=prefix + '1 0 1 1\n', text=True,
                            capture_output=True, timeout=3)
    assert result.returncode == 0 and result.stdout and not result.stderr, result
    print(f'PASS: {program}, library {2 if prefix else 1}, 8 CLI cases')
