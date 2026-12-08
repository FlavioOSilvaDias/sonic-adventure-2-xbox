"""Write an SH-4 .src file as a C source of inline bodies, for tools/sh2c.py.

Usage: src2inline.py SOURCE OUT [--header FILE]...

SOURCE is a .src file of the tree that holds only code and constant pools,
as sdk/ninja/njSprite.src. OUT gets a C source that tools/sh2c.py reads as
it reads a source with #pragma inline_asm bodies: one body for each
function SOURCE exports, under the head a --header FILE's prototype gives
it, the header included. Each body holds all of SOURCE's code, and opens with a branch to the
function's own label, so a function reaches any code it shares with
another, which sh2c.py's one C function per body couldn't otherwise.

- .EQU constants take their values in the operands, as SHC's assembler
  reads them: H'.. hexadecimal, and the C operators * / + - << >> & | ~.
- .EXPORT, .IMPORT, .SECTION, .EQU and .END lines go, and every comment;
  labels, instructions and the pools' .DATA lines stay.
- each local label, ?name, takes its scope's number, since the body holds
  every function's, and SHC scopes a local label between global ones.

It fails on an exported function no header declares, and on a .RES, whose
storage each body's copy of the file would split.
"""

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sh2c import PROTOTYPE  # noqa: E402

EQU = re.compile(r'^(\w+):?\s+\.EQU\s+(.+?)\s*(?:;.*)?$', re.I)
EXPORT = re.compile(r'^\s+\.EXPORT\s+(\w+)', re.I)
DROPPED = re.compile(r'^\s+\.(EXPORT|IMPORT|SECTION|END)\b', re.I)


def value(text, constants):
    """an .EQU expression's value"""
    text = re.sub(r"H'([0-9A-Fa-f]+)", r'0x\1', text)
    text = re.sub(r'\b[A-Za-z_]\w*\b', lambda m: str(constants[m[0]]) if m[0] in constants else m[0], text)
    return int(eval(text, {'__builtins__': {}}))  # noqa: S307: the tree's own constants


def scoped(code):
    """code with each local label, ?name, renamed for its scope, the lines
    between two global labels, as SHC's assembler scopes it: so that two
    functions' ?loop stay two labels in a body that holds both"""
    out, scope = [], 0
    for line in code:
        if re.match(r'^[A-Za-z_]\w*:', line):
            scope += 1
        out.append(re.sub(r'\?(\w+)', lambda m: f'?{m[1]}_s{scope}', line))
    return out


def heads(paths):
    """each prototype's head and its header, by its function's name"""
    found = {}
    for path in paths:
        text = Path(path).read_text(encoding='utf-8', errors='replace')
        for match in PROTOTYPE.finditer(text):
            ret, name, params = match.groups()
            found.setdefault(name, (f'{ret.strip()} {name}({" ".join(params.split()) or "void"})', Path(path).name))
    return found


def main():
    parser = argparse.ArgumentParser(usage=__doc__.split('\n\n')[1])
    parser.add_argument('source')
    parser.add_argument('out')
    parser.add_argument('--header', action='append', default=[])
    args = parser.parse_args()
    lines = Path(args.source).read_text(encoding='utf-8', errors='replace').splitlines()
    constants, exports, code = {}, [], []
    for line in lines:
        bare = line.split(';')[0].rstrip()
        if not bare.strip():
            continue
        if re.match(r'^\s+\.RES', bare, re.I):
            raise SystemExit(f'src2inline.py: {args.source}: a .RES, which each body would copy: {line.strip()}')
        match = EQU.match(bare)
        if match:
            constants[match[1]] = value(match[2], constants)
            continue
        match = EXPORT.match(bare)
        if match:
            exports.append(match[1])
            continue
        if DROPPED.match(bare):
            continue
        code.append(bare)
    code = scoped(code)
    names = sorted(constants, key=len, reverse=True)
    pattern = re.compile(r'(?<![\w?])(' + '|'.join(map(re.escape, names)) + r')\b') if names else None

    def substitute(line):
        if pattern is None or re.match(r'^[?\w]+:', line):
            return line
        line = pattern.sub(lambda m: str(constants[m[1]]), line)
        # an operand the constants made an expression of numbers, as
        # #QACR1-QACR0 or @(SP_SX+4,R4), takes its value
        arithmetic = r'[-(~]*[0-9][0-9xXa-fA-F+\-*/()<>&|~ ]*[+\-*/<>&|~][0-9xXa-fA-F+\-*/()<>&|~ ]*'
        line = re.sub(r'#(' + arithmetic + r')(?=,|$)', lambda m: '#' + str(value(m[1], {})), line)
        line = re.sub(r'@\((' + arithmetic + r'),', lambda m: '@(' + str(value(m[1], {})) + ',', line)
        return line

    found = heads(args.header)
    names = [symbol[1:] if symbol.startswith('_') else symbol for symbol in exports]
    for name in names:
        if name not in found:
            raise SystemExit(f'src2inline.py: {args.source}: no header declares {name}')
    # each head's header, for the types it names
    out = [f'/* written by tools/src2inline.py from {args.source} */', '#include <ninja.h>']
    out += [f'#include <{header}>' for header in sorted({found[name][1] for name in names})] + ['']
    for symbol, name in zip(exports, names):
        out += [f'#pragma inline_asm({name})', found[name][0], '{',
                f'        BRA         {symbol}', '        NOP']
        out += [substitute(line) for line in code]
        out += ['}', '']
    Path(args.out).write_text('\n'.join(out) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
