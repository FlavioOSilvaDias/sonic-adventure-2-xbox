"""Choose the side of each #ifdef NONMATCHING that the Xbox port compiles.

Usage: xbox_sides.py --overlay DIR    write DIR's sources and overlay.yaml
       xbox_sides.py --print SOURCE   print one source as the port reads it

The port defines NONMATCHING for the repairs its sides hold, but takes none
of SH4ZAM's code (XBOX.md#how-the-port-is-made). A NONMATCHING side is a
speed-up where a comment in it opens a sentence with "faster:", as the
Dreamcast port's tags do, or where its code names SH4ZAM (shz_, SHZ_, zam_,
ZAM_). What an #ifdef DREAMCAST inside the side holds doesn't count, since the
port compiles its #else. The port takes the #else side in place of a speed-up, or nothing
where there is none, and keeps every other side.

config/xbox_sides.txt overrides the rule, a row each:

    PATH  SIDE  TEXT

SIDE is shipped, for the #else side, or port, for the NONMATCHING one. TEXT
runs to the line's end, and names each conditional of PATH whose
NONMATCHING side holds it, or, where that side holds no code, whose #else
side does, spaces and comment stars aside. A row that names none fails, so
that a change of the source shows.

A cut line is left empty, so that lines keep their numbers. --overlay writes
the sources the choice changes under DIR, and DIR/overlay.yaml, by which
Clang (-ivfsoverlay) reads each in its original's place. It leaves a file
whose text stands, and removes one the choice no longer makes.
"""

import json
import re
import sys
from pathlib import Path

ROOTS = ('src', 'sdk', 'modules', 'engine')
TABLE = Path('config/xbox_sides.txt')
ZAM = re.compile(r'\b(?:shz_|SHZ_|zam_|ZAM_)\w')
COMMENT = re.compile(r'/\*.*?\*/', re.S)
FASTER = re.compile(r'\bfaster:')
DIRECTIVE = re.compile(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b')
GUARD = re.compile(r'\s*#\s*ifdef\s+NONMATCHING\b')
CONSOLE = re.compile(r'\s*#\s*ifdef\s+DREAMCAST\b')


def plain(text):
    """text without its spaces and its comments' stars, as TEXT is matched"""
    return re.sub(r'[\s*]+', '', text)


def table():
    """the rows of TABLE, as {PATH: [[SIDE, TEXT, where, used]]}"""
    found = {}
    for number, line in enumerate(TABLE.read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip() or line.startswith('#'):
            continue
        fields = line.split(None, 2)
        if len(fields) != 3 or fields[1] not in ('shipped', 'port'):
            sys.exit(f'{TABLE}:{number}: not a row: PATH shipped|port TEXT')
        found.setdefault(fields[0], []).append([fields[1], plain(fields[2]), f'{TABLE}:{number}', False])
    return found


def speed_up(side):
    """whether side, a NONMATCHING side's text, is a speed-up"""
    return bool(FASTER.search(side) or ZAM.search(COMMENT.sub('', side)))


def portable(lines):
    """lines without what each #ifdef DREAMCAST among them holds"""
    gone = set()
    for start, middle, end in guards(lines, CONSOLE):
        gone.update(range(start, end if middle is None else middle))
    return '\n'.join(line for number, line in enumerate(lines) if number not in gone)


def guards(lines, guard=GUARD):
    """each conditional guard matches as (its line, its #else's or None, its #endif's), the outer ahead of the inner"""
    found, stack = [], []
    for number, line in enumerate(lines):
        match = DIRECTIVE.match(line)
        if not match:
            continue
        word = match[1]
        if word.startswith('if'):
            stack.append([number, None, bool(guard.match(line))])
        elif word in ('else', 'elif'):
            if stack[-1][1] is None:
                stack[-1][1] = number
        else:
            start, middle, wanted = stack.pop()
            if wanted:
                found.append((start, middle, number))
    return sorted(found)


def choose(path, text, rows=()):
    """text, path's, as the port reads it"""
    lines = text.split('\n')
    cut_to = -1
    for start, middle, end in guards(lines):
        if start < cut_to:
            continue
        side = lines[start + 1:end if middle is None else middle]
        drop, bare = speed_up(portable(side)), plain('\n'.join(side))
        if middle is not None and not plain(COMMENT.sub('', '\n'.join(side))):
            bare += plain('\n'.join(lines[middle + 1:end]))
        for row in rows:
            if row[1] in bare:
                drop, row[3] = row[0] == 'shipped', True
        if drop:
            last = end if middle is None else middle
            cut = [start, *range(start + 1, last + 1), end]
            for number in cut:
                lines[number] = ''
            cut_to = last
    for row in rows:
        if not row[3]:
            sys.exit(f'{row[2]}: no NONMATCHING side of {path} holds this text')
    return '\n'.join(lines)


def main():
    rows = table()
    if sys.argv[1:2] == ['--print'] and len(sys.argv) == 3:
        path = sys.argv[2]
        sys.stdout.write(choose(path, Path(path).read_text(encoding='utf-8'), rows.get(path, ())))
        return
    if sys.argv[1:2] != ['--overlay'] or len(sys.argv) != 3:
        sys.exit(__doc__)
    out, made = Path(sys.argv[2]), []
    paths = sorted(path for root in ROOTS for path in Path(root).rglob('*.[ch]') if path.is_file())
    for path in paths:
        name = path.as_posix()
        text = path.read_text(encoding='utf-8')
        chosen = choose(name, text, rows.pop(name, ())) if 'NONMATCHING' in text else text
        if chosen == text:
            continue
        copy = out / path
        made.append((name, copy))
        if not copy.exists() or copy.read_text(encoding='utf-8') != chosen:
            copy.parent.mkdir(parents=True, exist_ok=True)
            copy.write_text(chosen, encoding='utf-8')
    if rows:
        sys.exit(f'{TABLE}: no such source: {", ".join(rows)}')
    keep = {copy for _, copy in made}
    for old in out.rglob('*.[ch]'):
        if old not in keep:
            old.unlink()
    root = Path.cwd()
    overlay = {'version': 0, 'case-sensitive': 'true', 'use-external-names': 'false', 'roots': [
        {'type': 'file', 'name': str(root / name), 'external-contents': str(root / copy)} for name, copy in made]}
    (out / 'overlay.yaml').write_text(json.dumps(overlay, indent=0) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
