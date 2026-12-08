"""Write a stage's content assembly, tools/content.py's, for x86.

Usage: pccontent.py IN OUT

tools/content.py writes data for GNU as on the SH-4, where a C name
carries a leading underscore, as _versus_sonic_1_land for C's
versus_sonic_1_land. i386 ELF spells C names as C does, so OUT takes IN
with one leading underscore off each name outside a quoted string, as
.global _versus_sonic_1_land and .long _shared_texture. The directives
themselves, .long, .incbin, .balign and the rest, read alike on both.
"""

import re
import sys

NAME = re.compile(r'(?<![\w.$])_([A-Za-z_]\w*)')
QUOTED = re.compile(r'("(?:[^"\\]|\\.)*")')


def convert(line):
    """the line with each name outside quotes lacking its leading underscore"""
    parts = QUOTED.split(line)
    return ''.join(p if i % 2 else NAME.sub(r'\1', p) for i, p in enumerate(parts))


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__.split('\n\n')[1])
    with open(sys.argv[1], encoding='utf-8') as f:
        lines = f.read().splitlines()
    with open(sys.argv[2], 'w', encoding='utf-8') as f:
        f.write('\n'.join(convert(line) for line in lines) + '\n')


if __name__ == '__main__':
    main()
