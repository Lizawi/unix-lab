#!/usr/bin/env python3
"""Build Module.symvers with the REAL symbol CRCs of the running kernel
(read from __ksymtab/__kcrctab via /proc/kcore)."""
import struct, sys

syms = {}
for line in open('/proc/kallsyms'):
    a, t, n = line.split()[:3]
    syms[n] = int(a, 16)

f = open('/proc/kcore', 'rb')
eh = f.read(64)
phoff, = struct.unpack_from('<Q', eh, 0x20)
phentsize, phnum = struct.unpack_from('<HH', eh, 0x36)
segs = []
for i in range(phnum):
    f.seek(phoff + i * phentsize)
    p_type, p_flags, p_off, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = \
        struct.unpack('<IIQQQQQQ', f.read(56))
    if p_type == 1:
        segs.append((p_vaddr, p_filesz, p_off))

def read(addr, size):
    for va, sz, off in segs:
        if va <= addr and addr + size <= va + sz:
            f.seek(off + addr - va)
            return f.read(size)
    raise ValueError(hex(addr))

def cstr(addr):
    out = b''
    while True:
        chunk = read(addr + len(out), 64)
        i = chunk.find(b'\0')
        if i >= 0:
            return (out + chunk[:i]).decode()
        out += chunk

lines = []
for sec, kind in (('', 'EXPORT_SYMBOL'), ('_gpl', 'EXPORT_SYMBOL_GPL')):
    st, en = syms['__start___ksymtab' + sec], syms['__stop___ksymtab' + sec]
    crc0 = syms['__start___kcrctab' + sec]
    n = (en - st) // 12
    tab = read(st, n * 12)
    crcs = read(crc0, n * 4)
    for i in range(n):
        vo, no, nso = struct.unpack_from('<iii', tab, i * 12)
        ent = st + i * 12
        name = cstr(ent + 4 + no)
        ns = cstr(ent + 8 + nso) if nso else ''
        crc, = struct.unpack_from('<I', crcs, i * 4)
        lines.append(f'0x{crc:08x}\t{name}\tvmlinux\t{kind}\t{ns}\n')

open(sys.argv[1], 'w').writelines(lines)
print(f'{len(lines)} symbols written to {sys.argv[1]}')
