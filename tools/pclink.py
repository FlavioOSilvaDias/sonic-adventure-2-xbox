"""Link the port's images for x86, each at its Dreamcast base, by make dc's inputs.

Usage: pclink.py OUT [--drop PATTERN]... [--add IMAGE=OBJECT]... [--stubs]

For each image make dc links, pclink.py links the port's objects for its
inputs with ld.lld for i386, to OUT/IMAGE/final.elf, and writes
OUT/report.txt (XBOX.md#architecture):

- Inputs: build/dc/census/IMAGE.in, make dc's list, each build/dc/P.o
  moved to build/pc/P.o, pc.mk's object of the same source. A stage's
  content, build/dc/content/IMAGE.o, and CHAO's banks,
  build/dc/census/chao-bank-objects.o, move the same way. An input whose
  object the port doesn't build stays out, and what it defines stays
  unbound. --drop leaves out each input whose path from build/pc/ matches
  PATTERN, as fnmatch reads it, for the SDK the port layer replaces; --add
  links OBJECT into IMAGE after its inputs.
- RAM: the console reaches its 16 MiB at both 0x0c000000 and 0x8c000000.
  The port has one view, at 0x0c000000. Each image's data starts at its
  Dreamcast image's base in that view: its .head first, as the loader reads
  a record there, then .rodata, .data and .bss, so the data stays inside
  the area the memory contract gives the image. The port layer's own data
  lies apart, at PORT_DATA, in the port's memory. CHAO's banks keep their
  addresses (build/dc/census/chao-bank-objects.ld, its names as
  tools/pccontent.py writes them for x86).
- Code: x86's code is up to twice the SH-4's, whose 16-bit instructions the
  areas were cut to, so .text links apart, in a code area past CODE_BASE:
  one for each base, since images of one base never live together.
- Imports: 1ST_READ.BIN links first. Each other image binds its names to
  1ST_READ.BIN's, and a Chao area to CHAO's as well, by a script of
  PROVIDE lines, which bind only a name the image takes and doesn't
  define. What stays unbound is listed in the report, image by
  image, with the count of images that leave each name unbound.
- Stubs: with --stubs, every name an image leaves unbound takes a stub in
  1ST_READ.BIN, which the images then link again to bind: a function,
  where make dc's images define the name as code, that has
  port_unimplemented(name) log it and returns 0, or else storage of make
  dc's size for it, 32-byte aligned. OUT/stubs/1st_read.s holds them. The
  report lists the names as before.
"""

import argparse
import collections
import concurrent.futures
import fnmatch
import re
import subprocess
from pathlib import Path

from pccontent import convert
from sh_elf import ElfTables

MAIN = '1st_read'
CHAO = 'chao'
CENSUS = Path('build/dc/census')
IMAGES = Path('build/dc/images')
# where the port layer's own data and BSS lie (1ST_READ.BIN's objects of
# build/pc/port/): in the port's memory past its lists, video memory,
# renderer and movie room (xbox/port/port.h), so that they take none of
# the console's area, which 1ST_READ.BIN's data must leave by 0x0c300000
PORT_DATA = 0x0ec00000
# where the code areas start, past the console's RAM, and each one's room
CODE_BASE = 0x10000000
CODE_ROOM = 0x01000000
VIEW_BIT = 0x80000000


def x86_address(value):
    """an address of the console's RAM in the port's one view"""
    return value & ~VIEW_BIT if 0x8c000000 <= value < 0x8d000000 else value


def image_names():
    """make dc's images: each census list but the partial links'"""
    return sorted(p.stem for p in CENSUS.glob('*.in') if '-' not in p.stem)


def dc_base(name):
    """the image's base: its .head's address, or for 1ST_READ.BIN its first load"""
    elf = ElfTables(IMAGES / f'{name}.elf', (IMAGES / f'{name}.elf').read_bytes())
    heads = [s.address for s in elf.sections if s.name in ('.head', '.resident_header')]
    if len(heads) != 1:
        raise SystemExit(f'pclink.py: {name}: no one .head or .resident_header')
    return x86_address(heads[0])


def inputs(name, drops):
    """the port's objects for make dc's inputs to the image, and those it lacks"""
    objects, missing = [], []
    for word in (CENSUS / f'{name}.in').read_text().split():
        if not word.startswith('build/dc/'):
            continue
        pc = Path('build/pc') / word[len('build/dc/'):]
        rel = str(pc.relative_to('build/pc'))
        if any(fnmatch.fnmatch(rel, d) for d in drops):
            continue
        (objects if pc.exists() else missing).append(str(pc))
    return objects, missing


BANK = re.compile(r'(\.\w+) (0x[0-9a-f]+) \(NOLOAD\) : \{')


def bank_script(text):
    """CHAO's bank script for ld.lld: the SH-4's C names lose their leading
    underscore, which i386's don't carry, and each place in a bank, an
    offset from its start to GNU ld, becomes the address ld.lld reads"""
    lines, start = [], None
    for line in text.splitlines():
        line = convert(line)
        opened = BANK.match(line.strip())
        if opened:
            start = opened[2]
        elif line.strip() == '}':
            start = None
        elif start:
            line = re.sub(r'^(\s*)\. = (0x[0-9a-f]+);', rf'\1. = {start} + \2;', line)
            line = re.sub(r'ASSERT\(\. == ', f'ASSERT(. - {start} == ', line)
        lines.append(line)
    return '\n'.join(lines)


def script(name, base, code):
    """the image's linker script"""
    banks = ''
    if name == CHAO:
        banks = bank_script((CENSUS / 'chao-bank-objects.ld').read_text())
    port = ''
    if name == MAIN:
        port = f'''  .port_data {PORT_DATA:#x} : {{ *port/*.o(.rodata .rodata.* .data .data.*) }}
  .port_bss (NOLOAD) : {{ *port/*.o(.bss .bss.* COMMON) }}
'''
    return f'''SECTIONS
{{
{port}  . = {base:#x};
  .head : {{ KEEP(*(.head)) }}
  .rodata : {{ *(.rodata .rodata.*) }}
  .data : {{ *(.data .data.*) *(.resident.*) *(DSG*) }}
  .bss (NOLOAD) : {{ *(EXCLUDE_FILE(*chao-bank-objects.o) .bss .bss.* COMMON) }}
  _end = .;
  end = .;
{banks}
  . = {code:#x};
  .text : {{ *(.text .text.*) *(PSG*) }}
  /* what ld.lld makes for the names that stay unbound, until stubs take
     their place */
  .plt : {{ *(.plt .iplt) }}
  .got : {{ *(.got .got.plt .igot .igot.plt) }}
  .rel.dyn : {{ *(.rel.dyn) }}
  .rel.plt : {{ *(.rel.plt) }}
  .dynsym : {{ *(.dynsym) }}
  .dynstr : {{ *(.dynstr) }}
  .hash : {{ *(.hash .gnu.hash) }}
  .dynamic : {{ *(.dynamic) }}
  /DISCARD/ : {{ *(.comment) *(.note .note.*) *(.eh_frame) }}
  .unexpected : {{ INPUT_SECTION_FLAGS(SHF_ALLOC) *(*) }}
}}
ASSERT(SIZEOF(.unexpected) == 0, "unplaced storage");
ASSERT(SIZEOF(.text) <= {CODE_ROOM:#x}, "code past its area");
'''


def imports(providers):
    """a script that binds each global the providers define, the first's
    first, where the image references it and defines none of its own"""
    seen, lines = set(), []
    for provider in providers:
        listed = subprocess.run(['llvm-nm', '--defined-only', '-g', provider], capture_output=True, text=True,
                                check=True).stdout
        for line in listed.splitlines():
            value, _, symbol = line.split()
            if symbol in seen or symbol in ('end', '_end'):
                continue
            seen.add(symbol)
            lines.append(f'PROVIDE({symbol} = 0x{value});')
    return '\n'.join(lines) + '\n'


UNDEFINED = re.compile(r'undefined symbol: (\S+)')


def link(out, name, base, code, objects, providers):
    """link one image; its unbound names"""
    folder = out / name
    folder.mkdir(parents=True, exist_ok=True)
    (folder / 'image.ld').write_text(script(name, base, code))
    (folder / 'inputs.txt').write_text('\n'.join(objects) + '\n')
    command = ['ld.lld', '-m', 'elf_i386', '--no-pie', '-T', str(folder / 'image.ld'), '-o',
               str(folder / 'final.elf'), '--warn-unresolved-symbols', '--error-limit=0',
               '-Map', str(folder / 'final.map'), f'@{folder / "inputs.txt"}']
    if providers:
        (folder / 'imports.ld').write_text(imports(providers))
        command += ['-T', str(folder / 'imports.ld')]
    result = subprocess.run(command, capture_output=True, text=True, check=False)
    (folder / 'link.log').write_text(result.stdout + result.stderr)
    if result.returncode:
        raise SystemExit(f'pclink.py: {name}: ld.lld failed\n{result.stderr[-3000:]}')
    return sorted(set(UNDEFINED.findall(result.stderr)))


SECTION_ROW = re.compile(r'\]\s+(\S+)\s+\S+\s+([0-9a-f]{8})\s+[0-9a-f]+\s+([0-9a-f]+)')


def sizes(path):
    """the bytes of the data, from the base to the end, and of the code, by
    llvm-readelf, since tools/sh_elf.py reads SH ELF alone"""
    listed = subprocess.run(['llvm-readelf', '-S', '--wide', str(path)], capture_output=True, text=True,
                            check=True).stdout
    found = {m[1]: (int(m[2], 16), int(m[3], 16)) for m in SECTION_ROW.finditer(listed)}
    data = [found[n] for n in ('.head', '.rodata', '.data', '.bss') if n in found and found[n][1]]
    span = max(a + z for a, z in data) - min(a for a, _ in data) if data else 0
    return span, found.get('.text', (0, 0))[1]


def code_extent(path, area):
    """the bytes from the code area's start to the end of the image's last
    segment in it, by llvm-readelf: what the area must hold for it"""
    listed = subprocess.run(['llvm-readelf', '-l', '--wide', str(path)], capture_output=True, text=True,
                            check=True).stdout
    end = area
    for row in listed.splitlines():
        part = row.split()
        if len(part) >= 6 and part[0] == 'LOAD':
            vaddr, memsz = int(part[2], 16), int(part[5], 16)
            if area <= vaddr < area + CODE_ROOM:
                end = max(end, vaddr + memsz)
    return end - area


def dc_size(name):
    """the Dreamcast image's bytes from its base to its end, code and data"""
    path = IMAGES / f'{name}.elf'
    elf = ElfTables(path, path.read_bytes())
    alloc = [s for s in elf.sections if s.flags & 2 and s.size and not s.name.startswith('.chao_')]
    return max(s.address + s.size for s in alloc) - min(s.address for s in alloc)


def dc_kinds():
    """each name make dc's images define, as (code, size), from sh-elf-nm"""
    found = {}
    out = subprocess.run(['tools/sh-elf/bin/sh-elf-nm', '--defined-only', '-S', *map(str, IMAGES.glob('*.elf'))],
                         capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        fields = line.split()
        if len(fields) == 4:
            name = fields[3][1:] if fields[3].startswith('_') else fields[3]
            found.setdefault(name, (fields[2] in 'Tt', int(fields[1], 16)))
        elif len(fields) == 3 and not line.endswith(':'):
            name = fields[2][1:] if fields[2].startswith('_') else fields[2]
            found.setdefault(name, (fields[1] in 'Tt', 0))
    return found


def write_stubs(names, out):
    """the stubs of names, assembled: OUT/stubs/1st_read.o"""
    kinds = dc_kinds()
    directory = out / 'stubs'
    directory.mkdir(parents=True, exist_ok=True)
    lines = ['# written by tools/pclink.py: the names nothing defines yet', '    .text']
    data = []
    for k, name in enumerate(sorted(names)):
        code, size = kinds.get(name, (True, 0))
        if code:
            lines += [f'    .globl {name}', f'{name}:', f'    pushl $stub_name_{k}', '    call port_unimplemented',
                      '    addl $4, %esp', '    xorl %eax, %eax', '    ret']
            data += [f'stub_name_{k}: .asciz "{name}"']
        else:
            lines += [f'    .globl {name}', f'    .comm {name}, {max(size, 4)}, 32']
    lines += ['    .section .rodata'] + data
    source = directory / '1st_read.s'
    source.write_text('\n'.join(lines) + '\n')
    obj = directory / '1st_read.o'
    subprocess.run(['clang', '--target=i386-elf', '-c', '-o', str(obj), str(source)], check=True)
    return str(obj)


def main():
    parser = argparse.ArgumentParser(usage=__doc__.split('\n\n')[1])
    parser.add_argument('out', type=Path)
    parser.add_argument('--drop', action='append', default=[])
    parser.add_argument('--add', action='append', default=[])
    parser.add_argument('--stubs', action='store_true')
    args = parser.parse_args()
    added = collections.defaultdict(list)
    for entry in args.add:
        image, _, obj = entry.partition('=')
        added[image].append(obj)

    names = image_names()
    bases = {n: dc_base(n) for n in names}
    code_areas = {b: CODE_BASE + i * CODE_ROOM for i, b in enumerate(sorted(set(bases.values())))}
    plan = {}
    for name in names:
        objects, missing = inputs(name, args.drop)
        plan[name] = (objects + added[name], missing)

    out = args.out
    unbound = {}

    def run(name, providers):
        objects, _ = plan[name]
        base = bases[name]
        return link(out, name, base, code_areas[base], objects, providers)

    def run_all():
        found = {MAIN: run(MAIN, [])}
        main_elf = str(out / MAIN / 'final.elf')
        found[CHAO] = run(CHAO, [main_elf])
        chao_elf = str(out / CHAO / 'final.elf')
        rest = [n for n in names if n not in (MAIN, CHAO)]
        with concurrent.futures.ThreadPoolExecutor(8) as pool:
            futures = {n: pool.submit(run, n, [main_elf, chao_elf] if n.startswith('chaostg') else [main_elf])
                       for n in rest}
            for n, f in futures.items():
                found[n] = f.result()
        return found

    unbound = run_all()
    if args.stubs:
        free = {s for found in unbound.values() for s in found} - {'port_unimplemented'}
        plan[MAIN][0].append(write_stubs(free, out))
        still = run_all()
        leftover = {s for found in still.values() for s in found}
        if leftover:
            raise SystemExit(f'pclink.py: unbound after the stubs: {" ".join(sorted(leftover))}')

    counts = collections.Counter(s for names_ in unbound.values() for s in names_)
    lines = [f'{len(names)} images linked; {sum(1 for n in names if unbound[n])} with unbound names, '
             f'{len(counts)} names in all', '',
             'image          base        data      dc size   code      unbound  missing objects']
    for name in names:
        data, code = sizes(out / name / 'final.elf')
        lines.append(f'{name:14} {bases[name]:#010x}  {data:#9x} {dc_size(name):#9x}  {code:#9x} '
                     f'{len(unbound[name]):6}   {len(plan[name][1])}')
    lines += ['', 'unbound names, by the count of images that leave them unbound:']
    lines += [f'{c:4} {s}' for s, c in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))]
    lines += ['', 'missing objects:']
    lines += [f'{n}: {m}' for n in names for m in plan[n][1]]
    (out / 'report.txt').write_text('\n'.join(lines) + '\n')
    # the code areas: their end, which the PC host maps the areas up to,
    # and each one's start and the most code an image of it holds, a page
    # rounded, which the Xbox's host backs alone: CODE_ROOM each would take
    # 48 MB of its 64
    largest = collections.Counter()
    for name in names:
        area = code_areas[bases[name]]
        largest[area] = max(largest[area], code_extent(out / name / 'final.elf', area))
    area_lines = [f'area {area:#x} {(largest[area] + 0xfff) & ~0xfff:#x}' for area in sorted(code_areas.values())]
    (out / 'code_areas.txt').write_text(f'end {max(code_areas.values()) + CODE_ROOM:#x}\n' + '\n'.join(area_lines) + '\n')
    print(lines[0])


if __name__ == '__main__':
    main()
