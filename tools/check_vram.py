"""Reject direct Thumb calls across mGBA's two VRAM instruction banks.

Check the linked image because lld can share a branch thunk even when
the original calls have no direct dependency between banks.
"""
import re
import subprocess
import sys

def check(lines):
    for line in lines:
        match = re.search(r'^\s*([\da-f]+):.*\bbl\s+0x([\da-f]+)', line, re.I)
        if match:
            src, dst = (int(x, 16) for x in match.groups())
            if src >> 24 == dst >> 24 == 6 and (src ^ dst) & 0x10000:
                raise SystemExit('VRAM bank crossing: ' + line.strip())

if __name__ == '__main__':
    command = ['llvm-objdump', '-d', '--section=.fast0', '--section=.fast1',
               '--section=.fast2', '--section=.fast3', sys.argv[1]]
    check(subprocess.check_output(command, text=True).splitlines())
