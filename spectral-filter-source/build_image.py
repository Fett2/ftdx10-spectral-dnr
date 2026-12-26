#!/usr/bin/env python3
"""build_image.py - rebuild the spectral filter DSP file, end to end.

Part of the FTDX10 Spectral DNR project.
Copyright (C) 2026 the FTDX10 Spectral DNR project contributors.
SPDX-License-Identifier: GPL-3.0-or-later

This is the practical form of BUILD.md: it runs the documented steps -
compile, assemble, link twice, extract, insert, repack - with TI's codegen
tools, and writes a rebuilt DSP .SFL. Nothing else in this folder needs a
script.

Inputs:
  --input      Yaesu's original FTDX10_IFDSP_V0120.SFL (202402 release).
               Its SHA-256 is checked against the value pinned below
               before anything is built: the patch offsets depend on that
               exact file.
  --src        folder with all sources (default: this folder)
  --link       linker command file (default: dsp_link.cmd in --src)
  --toolchain  directory with cl6x, asm6x, lnk6x, dis6x
  --work       scratch directory (created; safe to delete afterwards)
  --out        copy the result here (only on a match)
  --attempts   whole-build retries (default 10; cl6x -O3 codegen is not
               deterministic run to run - see BUILD.md step 1)

A build is accepted only when its SHA-256 equals the released
FTDX10_IFDSP_V0152.SFL value pinned below; then the script exits 0. If no
attempt matches it says so plainly and exits non-zero.

Container format (period-43 additive key, CRC-32 tag, AIS records) is
re-implemented here on purpose: this script must run on its own.
"""
import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys

# ---- container format -----------------------------------------------------
KEY = bytes([
    0x1e, 0x27, 0x1b, 0x12, 0x11, 0x16, 0x19, 0x17,
    0x24, 0x25, 0x29, 0x1c, 0x0d, 0x0b, 0x06, 0x04,
    0x03, 0x01, 0x02, 0x05, 0x07, 0x0c, 0x0e, 0x0f,
    0x18, 0x1d, 0x20, 0x22, 0x2a, 0x2b, 0x08, 0x09,
    0x0a, 0x10, 0x13, 0x14, 0x15, 0x1a, 0x1f, 0x21,
    0x28, 0x23, 0x26,
])
SALT = b'\xa6\xec\x9e\x13'
PAYLOAD_OFF = 0x240
TAG_RE = re.compile(rb'^([A-Z]{2}) +(\d+) +([0-9A-Fa-f]{8})\b')

# The Yaesu input this build is written against; its SHA-256 is checked
# before anything else runs:
INPUT_SHA = '9475d929979c006dacea54e09d63800ccc66da85c46f67bc9d873c273a2de678'

# The released output: a build is accepted only when it reproduces this.
RELEASE_SHA = '278f89d9af28a0ee97d175987a44bddac8246054a9fefa3ee4d346035ce142ef'

# Patch sites inside the input payload (valid exactly for the SHA-pinned
# input above):
CALLP_VA = 0x1180CEA8    # the DNR dispatch call site this build retargets
VER52_OFF = 0xB01D       # payload byte that reports the DSP version ...
VER52_VAL = 0x1A         # ... written with this value: reports V01-52
TAIL_BASE = 0x11832B00   # first free address after Yaesu's image
CANARY = 0x1183FFC0      # reserved word: the image must stay below this
LOAD_SECS = ['.text', '.gate', '.far', '.const', '.cinit']
AIS_SECTION = 0x58535901
AIS_JUMPCLOSE = 0x58535906
AIS_HDR = 0x24

CFLAGS = ['-mv6740', '--mem_model:data=far', '--mem_model:const=far',
          '--fp_mode=strict', '-O3']


def deobfuscate(enc):
    return bytes((c - KEY[i % len(KEY)]) & 0xFF for i, c in enumerate(enc))


def obfuscate(plain):
    return bytes((c + KEY[i % len(KEY)]) & 0xFF for i, c in enumerate(plain))


def crc32(data):
    import zlib
    return zlib.crc32(data) & 0xFFFFFFFF


def rewrite_tag(tag, total, crc):
    m = TAG_RE.match(tag)
    if not m:
        raise ValueError('unrecognised tag line')
    s0, s1 = m.span(2)
    size_s = str(total).encode()
    d = len(size_s) - (s1 - s0)
    if d > 0:
        tag = tag[:s0 - d] + size_s + tag[s1:]
    elif d < 0:
        tag = tag[:s0] + b' ' * -d + size_s + tag[s1:]
    else:
        tag = tag[:s0] + size_s + tag[s1:]
    m = TAG_RE.match(tag)
    c0, c1 = m.span(3)
    return tag[:c0] + f'{crc:08X}'.encode() + tag[c1:]


def repack(original, new_payload_plain):
    enc = obfuscate(new_payload_plain)
    crc = crc32(enc + SALT)
    total = PAYLOAD_OFF + len(enc)
    return (original[:0x200]
            + rewrite_tag(original[0x200:PAYLOAD_OFF], total, crc) + enc)


def parse_ais(payload):
    """Walk the AIS record stream; return ([(payload_off, dst, len)], jc_off)."""
    assert payload[0xC:0x10] == b'TIPA', 'payload has no TIPA/AIS header'
    off = 8 + AIS_HDR
    secs = []
    while off + 8 <= len(payload):
        cmd, = struct.unpack_from('<I', payload, off)
        if cmd == AIS_SECTION:
            _, dst, ln = struct.unpack_from('<III', payload, off)
            secs.append((off, dst, ln))
            off += 12 + ln
        elif cmd == AIS_JUMPCLOSE:
            return secs, off
        else:
            raise ValueError(f'unexpected AIS record {cmd:#x} at payload+{off:#x}')
    raise ValueError('no Jump&Close record found')


# ---- toolchain helpers ----------------------------------------------------
def run(cmd, cwd):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    bad = [l for l in (r.stdout + r.stderr).splitlines()
           if re.search(r'ERROR!|error:|fatal', l)]
    if r.returncode != 0 or bad:
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        sys.exit('command failed (rc=%d): %s' % (r.returncode, cmd))
    return r


def dis6x(p, cwd, tc):
    d = subprocess.run([f'{tc}/dis6x', '-v6740', p], cwd=cwd,
                       capture_output=True, text=True)
    if d.returncode != 0:
        sys.exit(f'dis6x {p} failed: {d.stdout}{d.stderr}')
    return [l for l in d.stdout.splitlines()
            if not l.startswith('Disassembly of')]


def coff_sections(path):
    """TI-COFF version 2 section table (cgt6x 7.3.4 output): 48-byte
    entries starting at the first '.text' name; an entry with dataoff 0
    is uninitialised (zero at load)."""
    data = open(path, 'rb').read()
    assert struct.unpack_from('<H', data, 0)[0] == 0xC2, 'not TI-COFF v2'
    base = data.index(b'.text\0\0\0', 20, 0x200)
    out = {}
    for i in range(64):
        off = base + 48 * i
        name = data[off:off + 8].split(b'\0')[0].decode(errors='replace')
        if not name:
            break
        vaddr, = struct.unpack_from('<I', data, off + 8)
        size, = struct.unpack_from('<I', data, off + 16)
        dptr, = struct.unpack_from('<I', data, off + 20)
        flags, = struct.unpack_from('<I', data, off + 40)
        if dptr and dptr + size > len(data):
            sys.exit(f'COFF section {name}: data window outside file')
        out[name] = (vaddr, size,
                     data[dptr:dptr + size] if dptr else b'\0' * size,
                     dptr, flags)
    return out


def parse_map(path):
    """lnk6x map: section table lines and the global symbol table."""
    txt = open(path).read()
    secs = {}
    for name, org, ln in re.findall(
            r'^(\.\w+)\s+\d+\s+([0-9a-f]{8})\s+([0-9a-f]{8})', txt, re.M):
        secs[name] = [int(org, 16), int(ln, 16)]
    syms = {}
    for addr, sym in re.findall(r'^([0-9a-f]{8})\s+(\S+)$', txt, re.M):
        if sym not in syms:
            syms[sym] = int(addr, 16)
    return secs, syms


def rts_contributions(map_path):
    """Bytes placed from rts6740.lib members, by output section.

    lnk6x SECTION ALLOCATION MAP lines look like:
      '.text      0    11832b00    000072c0'          output section header
      '                  118372c0    00000700     rts6740.lib : pow.obj (.text:_pow)'
      '                  118379c0    000005a0                 : divd.obj (.text:__divd)'
      '                  11838980    00000240     nr2_gate.obj (.text)'
    The library name is printed only on the first member line; following
    '   : obj.obj (...)' lines belong to it until a non-library object.
    Returns {output section: {'members': {obj: bytes}, 'total': bytes}}.
    """
    out, cur, in_rts = {}, None, False
    hdr = re.compile(r'^(\.\w+)\s+\d+\s+[0-9a-f]{8}\s+[0-9a-f]{8}')
    unit = re.compile(r'^\s+([0-9a-f]{8})\s+([0-9a-f]{8})\s+(.*)$')
    for line in open(map_path):
        m = hdr.match(line)
        if m:
            cur = m.group(1)
            in_rts = False
            continue
        m = unit.match(line)
        if not m or cur is None:
            continue
        size, rest = int(m.group(2), 16), m.group(3)
        if 'rts6740.lib :' in rest:
            in_rts = True
        elif rest.startswith(':'):
            pass                       # continuation of the last library
        else:
            in_rts = False
            continue
        if not in_rts:
            continue
        mem = re.search(r'(\S+\.obj)\s*\(', rest)
        if not mem:
            continue
        d = out.setdefault(cur, {'members': {}, 'total': 0})
        d['members'][mem.group(1)] = d['members'].get(mem.group(1), 0) + size
        d['total'] += size
    return out


# ---- one build attempt ----------------------------------------------------
def attempt(args, att):
    W = os.path.join(args.work, f'att{att}')
    os.makedirs(os.path.join(W, 'aud'), exist_ok=True)
    tc, src = args.toolchain, args.src

    # 1. compile the C sources (shipped/-k pairs until their listings
    #    agree: cl6x -O3 codegen is not deterministic run to run)
    objs = []
    for s in ['nr2_dsp.c', 'nr2_gate.c', 'nr2_anchor.c']:
        o = s.replace('.c', '.obj')
        for pair in range(1, 13):
            run([f'{tc}/cl6x', *CFLAGS, '-i', f'{tc}/../include',
                 '-I', src, '-c', f'{src}/{s}'], cwd=W)
            run([f'{tc}/cl6x', *CFLAGS, '-k', '-i', f'{tc}/../include',
                 '-I', src, '-c', f'{src}/{s}'], cwd=f'{W}/aud')
            if dis6x(o, W, tc) == dis6x(o, f'{W}/aud', tc):
                break
            os.remove(f'{W}/{o}')
            for f in os.listdir(f'{W}/aud'):
                if f.startswith(o.replace('.obj', '')):
                    os.remove(f'{W}/aud/{f}')
        else:
            sys.exit(f'{s}: shipped/-k pair never agreed in 12 tries')
        # object-level B14 census: the image must never write the data
        # page register (B14)
        if any('B14' in l for l in dis6x(o, W, tc)):
            sys.exit(f'{o}: B14 references - build flags wrong')
        objs.append(o)

    # 2. dispatcher with placeholder immediates, then both link passes
    def asm_disp(gate, ctl):
        text = open(f'{src}/nr2_disp.asm').read()
        text = re.sub(r'GATE_ADDR\s+\.equ\s+\S+',
                      f'GATE_ADDR .equ    0x{gate:08X}', text)
        text = re.sub(r'CTL_ADDR\s+\.equ\s+\S+',
                      f'CTL_ADDR  .equ    0x{ctl:08X}', text)
        p = f'{W}/nr2_disp.asm'
        open(p, 'w').write(text)
        run([f'{tc}/asm6x', '-mv6740', p, '-o', f'{W}/nr2_disp.obj'], cwd=W)

    asm_disp(TAIL_BASE, TAIL_BASE)
    shutil.copyfile(args.link, f'{W}/link.cmd')

    def link(mapname, outname):
        run([f'{tc}/lnk6x', '-c', '-e', '_main',
             '-m', f'{W}/{mapname}', '-o', f'{W}/{outname}',
             f'{W}/nr2_disp.obj', f'{W}/nr2_gate.obj',
             f'{W}/nr2_dsp.obj', f'{W}/nr2_anchor.obj',
             '-stack', '0x400',
             '-i', f'{tc}/../lib', '-l', 'rts6740.lib',
             f'{W}/link.cmd'], cwd=W)

    link('mapA.txt', 'nr2A.out')
    secsA, symsA = parse_map(f'{W}/mapA.txt')
    asm_disp(secsA['.gate'][0], symsA['_nr2_ctl'])   # pass-B immediates
    link('mapB.txt', 'nr2B.out')
    secsB, symsB = parse_map(f'{W}/mapB.txt')
    for s in LOAD_SECS:
        if secsA.get(s) != secsB.get(s):
            sys.exit(f'section {s} moved between link passes '
                     f'({secsA.get(s)} vs {secsB.get(s)})')
    for sym in ('_nr2_disp', '_nr2_ctl'):
        if symsA.get(sym) != symsB.get(sym):
            sys.exit(f'symbol {sym} moved between link passes')

    # image-level B14 census
    b14 = sum('B14' in l for l in dis6x(f'{W}/nr2B.out', W, tc))
    if b14:
        sys.exit(f'nr2B.out: {b14} B14 references')

    DISP = symsB['_nr2_disp']
    GATE = secsB['.gate'][0]
    CTL = symsB['_nr2_ctl']

    # 5. extract the load sections from the COFF, cross-checked against
    #    the map, and evaluate the linker's cinit window symbols
    coff = coff_sections(f'{W}/nr2B.out')
    blobs = {}
    for s in LOAD_SECS:
        if s not in coff or s not in secsB:
            sys.exit(f'section {s} missing ({s in coff}, {s in secsB})')
        vaddr, size, content, dptr, flags = coff[s]
        if [vaddr, size] != secsB[s]:
            sys.exit(f'COFF vs map disagree on {s}: '
                     f'{vaddr:#x}/{size:#x} vs {secsB[s][0]:#x}/{secsB[s][1]:#x}')
        blobs[s] = (vaddr, content)
    if not (secsB['.text'][0] <= DISP < secsB['.text'][0] + secsB['.text'][1]):
        sys.exit('dispatcher not inside .text')
    if GATE != secsB['.gate'][0] or DISP % 4 or GATE % 4:
        sys.exit('misaligned gate/dispatcher entry')
    end = max(a + len(d) for a, d in blobs.values())
    if end > CANARY:
        sys.exit(f'load end {end:#x} beyond canary {CANARY:#x}')
    cbase, cbytes = blobs['.const']
    if not (cbase <= CTL and CTL + 16 <= cbase + len(cbytes)):
        sys.exit('nr2_ctl outside .const')
    if cbytes[CTL - cbase:CTL - cbase + 16] != b'\0' * 16:
        sys.exit('nr2_ctl boot bytes are not 16 zero bytes')
    for sym, sec in (('___nr2_cst_lo', '.const'), ('___nr2_cst_hi', '.const'),
                     ('___nr2_far_lo', '.far'), ('___nr2_far_hi', '.far')):
        want = (secsB[sec][0] if sym.endswith('lo')
                else secsB[sec][0] + secsB[sec][1])
        if symsB.get(sym) != want:
            sys.exit(f'window symbol {sym}: {symsB.get(sym):#x} != {want:#x}')
    # every cinit record must land inside one of the two windows
    windows = [(symsB['___nr2_cst_lo'], symsB['___nr2_cst_hi']),
               (symsB['___nr2_far_lo'], symsB['___nr2_far_hi'])]
    cinit = coff['.cinit'][2]
    p = 0
    while True:
        n, = struct.unpack_from('<I', cinit, p)
        if n == 0:
            if p + 4 != len(cinit):
                sys.exit('.cinit has bytes after the terminator')
            break
        dst, = struct.unpack_from('<I', cinit, p + 4)
        if not any(a <= dst and dst + n <= b for a, b in windows):
            sys.exit(f'cinit record {dst:#x}+{n:#x} outside the windows')
        p = (p + 8 + n + 7) & ~7

    # 6. insert into the DSP file
    raw = open(args.input, 'rb').read()
    payload = bytearray(deobfuscate(raw[PAYLOAD_OFF:]))
    secs, jc = parse_ais(bytes(payload))
    hits = [s for s in secs if s[1] <= CALLP_VA < s[1] + s[2]]
    if len(hits) != 1:
        sys.exit('CALLP site not in exactly one AIS record')
    off, dst, ln = hits[0]
    foff = off + 12 + (CALLP_VA - dst)
    word, = struct.unpack_from('<I', payload, foff)
    if DISP % 4 != CALLP_VA % 4:
        sys.exit('dispatcher misaligned for cst21')
    pce = CALLP_VA & ~0x1F
    nd = (DISP - pce) // 4
    if not (-1 << 20 <= nd < 1 << 20):
        sys.exit('dispatcher outside cst21 range (+-2 MiB)')
    new_word = (word & ~0x0FFFFF80) | ((nd & 0x1FFFFF) << 7)
    struct.pack_into('<I', payload, foff, new_word)

    # report V01-52: one byte of the payload's version field
    payload[VER52_OFF] = VER52_VAL

    ins = bytearray()
    loaded = [(d, l) for _, d, l in secs]
    for s in LOAD_SECS:
        d0, data = blobs[s]
        data = bytes(data) + b'\0' * ((-len(data)) % 4)
        for o0, l0 in loaded:
            if d0 < o0 + l0 and o0 < d0 + len(data):
                sys.exit(f'new {s} overlaps loaded {o0:#x}+{l0:#x}')
        if not (0x11800000 <= d0 and d0 + len(data) <= 0x11840000):
            sys.exit(f'new {s} outside MLRAM')
        loaded.append((d0, len(data)))
        ins += struct.pack('<III', AIS_SECTION, d0, len(data)) + data
    payload = bytearray(payload[:jc] + ins + payload[jc:])
    payload[0:4] = len(payload).to_bytes(4, 'little')
    payload[4:8] = (sum(payload[8:]) & 0xFFFFFFFF).to_bytes(4, 'little')
    if len(payload) - 8 > 0x30000:
        sys.exit('NOR footprint beyond SA9')
    out = repack(raw, bytes(payload))

    # the jump&close target and dispatcher must re-decode from the output
    secs2, jc2 = parse_ais(deobfuscate(out[PAYLOAD_OFF:]))
    w2, = struct.unpack_from('<I', deobfuscate(out[PAYLOAD_OFF:]), foff)
    c2 = (w2 >> 7) & 0x1FFFFF
    c2s = c2 - (1 << 21) if c2 & (1 << 20) else c2
    if pce + 4 * c2s != DISP:
        sys.exit('output CALLP does not land on the dispatcher')
    open(f'{W}/out.SFL', 'wb').write(out)
    return W, f'{W}/out.SFL', out, secsB, symsB


# ---- main ------------------------------------------------------------------
def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument('--input', required=True,
                    help='FTDX10_IFDSP_V0120.SFL to patch')
    ap.add_argument('--src', default=here,
                    help='folder with all sources (default: this folder)')
    ap.add_argument('--link', default=None,
                    help='linker command file (default: dsp_link.cmd in '
                         '--src)')
    ap.add_argument('--toolchain', required=True,
                    help='directory with cl6x, asm6x, lnk6x, dis6x')
    ap.add_argument('--work', required=True, help='scratch directory')
    ap.add_argument('--attempts', type=int, default=10,
                    help='whole-build retries (cl6x -O3 codegen is not '
                         'deterministic run to run)')
    ap.add_argument('--out', default=None,
                    help='copy the result here (only on a match)')
    args = ap.parse_args()
    # the TI tools run with their cwd inside the work folder, so every
    # path handed to them (directly or via open()) must be absolute:
    args.input = os.path.abspath(args.input)
    args.src = os.path.abspath(args.src)
    if args.link is not None:
        args.link = os.path.abspath(args.link)
    args.toolchain = os.path.abspath(args.toolchain)
    args.work = os.path.abspath(args.work)
    if args.out is not None:
        args.out = os.path.abspath(args.out)
    if args.link is None:
        args.link = os.path.join(args.src, 'dsp_link.cmd')

    for t in ('cl6x', 'asm6x', 'lnk6x', 'dis6x'):
        if not os.path.exists(f'{args.toolchain}/{t}'):
            sys.exit(f'{args.toolchain}/{t} not found')
    for f in ('nr2_dsp.c', 'nr2_dsp.h', 'nr2_gate.c', 'nr2_gamma_2db.h',
              'nr2_disp.asm', 'nr2_anchor.c'):
        if not os.path.exists(f'{args.src}/{f}'):
            sys.exit(f'--src folder is missing {f}')
    if not os.path.exists(args.link):
        sys.exit(f'linker command file {args.link} not found')
    got = hashlib.sha256(open(args.input, 'rb').read()).hexdigest()
    if got != INPUT_SHA:
        sys.exit(f'input is not the Yaesu FTDX10_IFDSP_V0120.SFL this '
                 f'build is written against:\n  SHA-256 {got}')

    os.makedirs(args.work, exist_ok=True)
    n = max(1, args.attempts)
    last = None
    for att in range(1, n + 1):
        print(f'== attempt {att}/{n} ==')
        W, path, out, secsB, symsB = attempt(args, att)
        h = hashlib.sha256(out).hexdigest()
        last = h
        sizes = ' '.join(f'{s}={secsB[s][1]:#x}' for s in LOAD_SECS)
        print(f'attempt {att}: sections {sizes}')
        print(f'attempt {att}: dispatcher={symsB["_nr2_disp"]:#010x} '
              f'output SHA-256 {h}')
        if h == RELEASE_SHA:
            print(f'MATCH: rebuild equals the released DSP file '
                  f'(attempt {att})')
            contrib = rts_contributions(f'{W}/mapB.txt')
            print('linker-map bytes placed from rts6740.lib, by section:')
            for s in sorted(contrib):
                d = contrib[s]
                mem = ' '.join(f'{o}:{b:#x}' for o, b in
                               sorted(d['members'].items(),
                                      key=lambda x: -x[1]))
                print(f'  {s}: {d["total"]} B  {mem}')
            if args.out:
                shutil.copyfile(path, args.out)
                print('copied to', args.out)
            return
    print(f'NO MATCH: none of the {n} attempts reproduced the released '
          f'DSP file.')
    print(f'  expected SHA-256: {RELEASE_SHA}')
    if last:
        print(f'  last attempt produced: {last}')
    sys.exit(1)


if __name__ == '__main__':
    main()
