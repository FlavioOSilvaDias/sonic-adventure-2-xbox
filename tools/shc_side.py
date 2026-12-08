"""Print a C source with each #ifdef NONMATCHING block cut to its #else
side, and each #ifdef DREAMCAST to its own: the shipped side.

Usage: shc_side.py [--plain] SOURCE

A Ninja source holds its shipped body as #ifdef DREAMCAST, #ifdef
NONMATCHING, the non-matching C, #else, the body. The cut gives the body,
which pc.mk splits and tools/sh2c.py translates for the port
(config/pc.mk's PC_SH2C), and xbox/test/all.sh splits and translates for
a test's SH-4 run. Other conditionals are kept as they are.

With --plain, a NONMATCHING block whose side names no SH4ZAM (zam_, shz_,
SHZ_) keeps that side and drops its #else: the port's sides that are C of
their own, as njDraw.c's draws, or that pass a body its arguments where the
shipped side leaves them in the caller's registers, as njDirectClipLit.c's
light_environment. pc.mk's translation for the port takes it; the tests,
which run the shipped assembly, don't.
"""

import re

import sys


ZAM = re.compile(r'zam|shz_|SHZ_')


def plain_blocks(lines):
    """the line numbers of each #ifdef NONMATCHING whose side, to its #else
    or #endif, names no SH4ZAM"""
    found = set()
    for start, line in enumerate(lines):
        if line.strip() != '#ifdef NONMATCHING':
            continue
        depth, side = 0, []
        for line2 in lines[start + 1:]:
            s = line2.strip()
            if s.startswith('#if'):
                depth += 1
            elif s.startswith('#endif'):
                if depth == 0:
                    break
                depth -= 1
            elif s == '#else' and depth == 0:
                break
            side.append(line2)
        if not ZAM.search(''.join(side)):
            found.add(start)
    return found


def shc_side(lines, plain=False):
    """lines, each #ifdef GCC block reduced to its #else part"""
    out, stack = [], []  # each open conditional: [kind, kept]
    keep = plain_blocks(lines) if plain else set()
    for number, line in enumerate(lines):
        s = line.strip()
        kept = all(k for _, k in stack)
        if s == '#ifdef NONMATCHING' and number in keep:
            stack.append(['plain', True])
            continue
        if s == '#else' and stack and stack[-1][0] == 'plain':
            stack[-1] = ['plain-else', False]
            continue
        if s in ('#ifdef GCC', '#ifdef NONMATCHING'):
            stack.append(['gcc', False])
            continue
        if s == '#ifdef DREAMCAST':
            stack.append(['dreamcast', True])
            continue
        if s.startswith('#if'):
            stack.append(['other', True])
            if kept:
                out.append(line)
            continue
        if s == '#else' and stack and stack[-1][0] == 'gcc':
            stack[-1] = ['gcc-else', True]
            continue
        if s.startswith('#el') and stack and stack[-1][0] == 'other':
            if all(k for _, k in stack[:-1]):
                out.append(line)
            continue
        if s == '#else' and stack and stack[-1][0] == 'dreamcast':
            stack[-1] = ['dreamcast-else', False]
            continue
        if s.startswith('#endif') and stack:
            kind, _ = stack.pop()
            if kind == 'other' and all(k for _, k in stack):
                out.append(line)
            continue
        if kept:
            out.append(line)
    return out


def main():
    plain = sys.argv[1:2] == ['--plain']
    with open(sys.argv[-1], encoding='utf-8') as source:
        sys.stdout.write(''.join(shc_side(source.readlines(), plain)))


if __name__ == '__main__':
    main()
