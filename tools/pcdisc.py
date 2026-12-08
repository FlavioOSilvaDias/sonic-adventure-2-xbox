"""Write the port's x86 images as the disc's files, for the port's hosts.

Usage: pcdisc.py LINK OUT

For each image tools/pclink.py linked under LINK but 1ST_READ.BIN, OUT gets
the file the disc holds the image in, at its path on the disc, as
config/'s tables give it: the image's data, from its base to the end of
its BSS, the BSS as zeros, as make dc's tools/dc_publish.py packs an
overlay, PRS-compressed by build/prskit where the disc's file is a .PRS.
CHAO's banks, which lie past its data at fixed addresses, the archives the
loader reads to them fill. The image's code stays in LINK/IMAGE/final.elf,
which the host loads into the image's code area as the file opens.
OUT/images.txt names each file's image, a line each. The host loads
1ST_READ.BIN itself, from its ELF.
"""

import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import config  # noqa: E402

CODE_BASE = 0x10000000
DATA_SECTIONS = ('.head', '.rodata', '.data', '.bss')


def data_bytes(elf):
    """the image's data: its data sections from the first's start to the
    last's end, each stored section's bytes, the rest zeros"""
    out = subprocess.run(['llvm-readelf', '-S', '-W', str(elf)], capture_output=True, text=True,
                         check=True).stdout
    sections = []
    for line in out.splitlines():
        fields = line.replace('[ ', '[').split()
        if len(fields) > 6 and fields[0].startswith('[') and fields[1] in DATA_SECTIONS:
            kind, address, offset, size = fields[2], int(fields[3], 16), int(fields[4], 16), int(fields[5], 16)
            if size and address < CODE_BASE:
                sections.append((fields[1], kind, address, offset, size))
    start = min(address for _, _, address, _, _ in sections)
    end = max(address + size for _, _, address, _, size in sections)
    raw = elf.read_bytes()
    data = bytearray(end - start)
    for _, kind, address, offset, size in sections:
        if kind == 'PROGBITS':
            data[address - start:address - start + size] = raw[offset:offset + size]
    return bytes(data)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__.split('\n\n')[1])
    link, out = Path(sys.argv[1]), Path(sys.argv[2])
    names = []
    for image in config.images():
        if image == config.MAIN or not (link / image / 'final.elf').exists():
            continue
        path = config.Image(image).file
        data = data_bytes(link / image / 'final.elf')
        target = out / path
        target.parent.mkdir(parents=True, exist_ok=True)
        if path.upper().endswith('.PRS'):
            with tempfile.NamedTemporaryFile(suffix='.bin') as raw:
                raw.write(data)
                raw.flush()
                subprocess.run(['build/prskit', 'compress', raw.name, str(target)], check=True)
        else:
            target.write_bytes(data)
        names.append((path.upper(), image))
    (out / 'images.txt').write_text(''.join(f'{path} {image}\n' for path, image in names))
    print(f'pcdisc.py: {len(names)} files under {out}')


if __name__ == '__main__':
    main()
