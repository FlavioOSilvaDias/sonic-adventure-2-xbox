"""Rewrite SH-4 assembly's memory pair moves for qemu-sh4: pairs.py IN OUT

Under FPSCR.SZ, which FSCHG turns, FMOV moves a pair of FPU registers.
To or from memory, the SH-4 moves the pair's first register at the lower
address, as KallistiOS loads matrices, and as make gcc's side of
njPushMatrix, which runs on the console, loads the same matrices by
singles. qemu-sh4 moves each pair the other way about.

OUT gets IN with each run from one FSCHG to the next that moves pairs only
to or from memory rewritten: each FSCHG becomes a NOP, which keeps the code's
length even, and each pair move two single moves in order, under FRCHG
where the pair is XDn, so that FRn names XFn. Under SZ, FRn names DRn for
an even n and XDn-1 for an odd one, as the instruction's encoding does.
A run that moves a pair between registers too, which qemu-sh4 runs as the
SH-4 does, stays as it is. A move through @Rn becomes two singles, the
second at Rn + 4 by an ADD before it and one after. The tool fails where a
run moves a pair by a form it doesn't rewrite, @(R0,Rn), naming the line.
A move in a delayed branch's slot goes ahead of the branch, which then
takes no slot: BT/S and BF/S become BT and BF, and the rest keep a NOP.

A run that moves nothing, as a loop's FSCHG back on ahead of its branch to
the row whose pairs an earlier run rewrote (mpeg_matrix.src), turns SZ for
moves the file's order doesn't put in it. Where every run that moves
something is rewritten, each move runs as singles whatever SZ holds, so
such a run's two FSCHGs become NOPs too; otherwise it stays as it is.
"""

import re
import sys

FSCHG = re.compile(r'^(\s*)FSCHG\b', re.I)
FMOV = re.compile(r'^(\s*)FMOV(?:\.S)?\s+([^,\s]+)\s*,\s*([^\s!;]+)', re.I)
DELAYED = re.compile(r'^(\s*)(BT/S|BF/S|BRA|BSR|JMP|JSR|RTS|BRAF|BSRF)\b', re.I)
REGISTER = re.compile(r'(FR|DR|XD)(\d+)$', re.I)


def pair(name):
    """('XD' or 'DR', first register's number) for a register under SZ"""
    kind, n = REGISTER.fullmatch(name).groups()
    kind, n = kind.upper(), int(n)
    if kind == 'FR':
        return ('XD', n - 1) if n % 2 else ('DR', n)
    return kind, n


def expand(indent, src, dst, where):
    """a memory pair move's lines as singles"""
    plain = re.fullmatch(r'@(R\d+)', src if src.startswith('@') else dst, re.I)
    if plain:
        # through @Rn, the pair's second float at Rn + 4, which an ADD
        # reaches and an ADD restores: ADD leaves T as it was
        rn = plain[1]
        if src.startswith('@'):
            kind, n = pair(dst)
            one, two = f'FMOV.S      @{rn},FR{n}', f'FMOV.S      @{rn},FR{n + 1}'
        else:
            kind, n = pair(src)
            one, two = f'FMOV.S      FR{n},@{rn}', f'FMOV.S      FR{n + 1},@{rn}'
        moves = [f'{indent}{one}', f'{indent}ADD         #4,{rn}', f'{indent}{two}', f'{indent}ADD         #-4,{rn}']
    elif src.startswith('@'):
        if not re.fullmatch(r'@R\d+\+', src, re.I):
            raise SystemExit(f'{where}: no rewrite of a pair load from {src}')
        kind, n = pair(dst)
        moves = [f'{indent}FMOV.S      {src},FR{n}', f'{indent}FMOV.S      {src},FR{n + 1}']
    else:
        if not re.fullmatch(r'@-R\d+', dst, re.I):
            raise SystemExit(f'{where}: no rewrite of a pair store to {dst}')
        kind, n = pair(src)
        moves = [f'{indent}FMOV.S      FR{n + 1},{dst}', f'{indent}FMOV.S      FR{n},{dst}']
    if kind == 'XD':
        moves = [f'{indent}FRCHG'] + moves + [f'{indent}FRCHG']
    return moves


def main():
    """Read IN, write OUT."""
    if len(sys.argv) != 3:
        raise SystemExit(__doc__.split('\n\n')[0])
    with open(sys.argv[1], encoding='utf-8') as f:
        lines = f.read().splitlines()
    # the runs, from one FSCHG to the next, in the file's order: whether
    # each that moves something is rewritten decides the empty ones
    runs, i = [], 0
    while i < len(lines):
        if not FSCHG.match(lines[i]):
            i += 1
            continue
        end = next((j for j in range(i + 1, len(lines)) if FSCHG.match(lines[j])), None)
        if end is None:
            break
        moves = [FMOV.match(lines[j]) for j in range(i + 1, end) if FMOV.match(lines[j])]
        runs.append((moves, all(m[2].startswith('@') or m[3].startswith('@') for m in moves)))
        i = end + 1
    all_rewritten = all(memory for moves, memory in runs if moves)
    out, i = [], 0
    while i < len(lines):
        if not FSCHG.match(lines[i]):
            out.append(lines[i])
            i += 1
            continue
        end = next((j for j in range(i + 1, len(lines)) if FSCHG.match(lines[j])), None)
        if end is None:
            out += lines[i:]
            break
        moves = [(j, FMOV.match(lines[j])) for j in range(i + 1, end) if FMOV.match(lines[j])]
        memory = [m for _, m in moves if m[2].startswith('@') or m[3].startswith('@')]
        if not moves and all_rewritten:
            out.append(FSCHG.sub(r'\1NOP', lines[i]))
            out += lines[i + 1:end]
            out.append(FSCHG.sub(r'\1NOP', lines[end]))
            i = end + 1
            continue
        if not moves or len(memory) != len(moves):
            out += lines[i:end + 1]
            i = end + 1
            continue
        out.append(FSCHG.sub(r'\1NOP', lines[i]))
        for j in range(i + 1, end):
            match = FMOV.match(lines[j])
            if match:
                moves = expand(match[1], match[2], match[3], f'{sys.argv[1]}:{j + 1}')
                branch = DELAYED.match(out[-1]) if out else None
                if branch:
                    # a move in a branch's delay slot goes ahead of the
                    # branch, which runs it first: BT/S and BF/S become BT
                    # and BF, as the moves leave T alone, and any other
                    # keeps a NOP in its slot
                    line = out.pop()
                    out += moves
                    if branch[2].upper() in ('BT/S', 'BF/S'):
                        out.append(line.replace(branch[2], branch[2][:2], 1))
                    else:
                        out += [line, f'{match[1]}NOP']
                else:
                    out += moves
            else:
                out.append(lines[j])
        out.append(FSCHG.sub(r'\1NOP', lines[end]))
        i = end + 1
    with open(sys.argv[2], 'w', encoding='utf-8') as f:
        f.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    main()
