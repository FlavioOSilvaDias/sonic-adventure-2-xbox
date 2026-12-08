"""Write a C source's file-scope #pragma asm blocks as one SHC assembly text.

Usage: asm_blocks.py SOURCE OUT

A block at file scope, outside any function's braces, supplies whole
functions to SHC, as src/system/vector.c's vector_dot_from and
vector_distance. OUT gets each such block's lines, in order, which
build/shckit then translates for GNU as, for a test's SH-4 run of a source
that tools/split.py refuses for a block inside a function. Blocks inside a
function, and the C, are left out, and so is each block's .END: OUT ends
in one.
"""

import sys


def blocks(lines):
    """the file-scope blocks' lines"""
    out, depth, inside = [], 0, False
    for line in lines:
        s = line.strip()
        if s.startswith('#pragma asm'):
            inside = depth == 0
            continue
        if s.startswith('#pragma endasm'):
            inside = False
            continue
        if inside:
            # a block's own .END would end the text early: OUT ends once
            if s.upper() != '.END':
                out.append(line)
            continue
        if not s.startswith('#') and not s.startswith('/*') and not s.startswith('*'):
            depth += line.count('{') - line.count('}')
    return out


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__.split('\n\n')[1])
    with open(sys.argv[1], encoding='utf-8') as f:
        text = blocks(f.read().splitlines(keepends=True))
    with open(sys.argv[2], 'w', encoding='utf-8') as f:
        f.write(''.join(text) + '        .END\n')


if __name__ == '__main__':
    main()
