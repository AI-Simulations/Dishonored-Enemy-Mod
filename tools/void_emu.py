"""Rebuilds the engine's runtime type tables without starting the game: runs the exe's static initializers in an emulator
(calls are skipped; the string-interning helper returns its argument) and saves the resulting .data section.
void_emu.py d2|do <out.bin>"""
import sys, struct, numpy as np, x64
from unicorn import *
from unicorn.x86_const import *
def run(game, out):
    x64.load(game); I = bytearray(x64.IMG); B = x64.B; TX = x64.TX; pe = x64.pe
    rd = [s for s in pe.sections if s.Name.startswith(b'.rdata')][0]; da = [s for s in pe.sections if s.Name.startswith(b'.data')][0]
    # the CRT initializer table: the longest run of pointers into .text inside .rdata
    a = np.frombuffer(bytes(I[rd.VirtualAddress:rd.VirtualAddress + rd.Misc_VirtualSize // 8 * 8]), '<u8'); ok = (a >= B + TX[0]) & (a < B + TX[1])
    best = (0, 0); i = 0; n = len(a)
    edges = np.flatnonzero(np.diff(np.concatenate(([0], ok.view(np.int8), [0]))))
    for s, e in zip(edges[::2], edges[1::2]):
        if e - s > best[1] - best[0]: best = (s, e)
    inits = [int(v) - B for v in a[best[0]:best[1]]]
    print('initializers', len(inits), 'table at', hex(rd.VirtualAddress + best[0] * 8))
    intern = None
    # the interning helper is the most called function from the initializers
    from collections import Counter
    cnt = Counter(); patches = []
    for f in inits:
        lo, hi = x64.func(f)
        if lo != f: hi = f + 0x40
        for ins in x64.md.disasm(bytes(I[f:hi]), f):
            if ins.mnemonic == 'call':
                if ins.bytes[0] == 0xE8: t = ins.address + 5 + struct.unpack('<i', ins.bytes[1:5])[0]; cnt[t] += 1; patches.append((ins.address, ins.size, t))
                else: patches.append((ins.address, ins.size, None))
    intern = cnt.most_common(1)[0][0]; print('intern helper', hex(intern), cnt.most_common(4))
    simple = {}
    def is_simple(t):  # a tiny wrapper around the interning helper: let it run
        if t not in simple:
            lo, hi = x64.func(t); ok = lo == t and hi - lo <= 0x40
            if ok:
                for ins in x64.md.disasm(bytes(I[lo:hi]), lo):
                    if ins.mnemonic == 'call' and not (ins.bytes[0] == 0xE8 and ins.address + 5 + struct.unpack('<i', ins.bytes[1:5])[0] == intern): ok = False
                    if ins.mnemonic.startswith('j') and ins.mnemonic != 'jmp' and False: ok = False
            if not ok and bytes(I[t:t + 7]) == b'\x48\x8d\x05' + bytes(I[t + 3:t + 7]) and bytes(I[t + 7:t + 14]) == b'\x48\x89\x01\x48\x8b\xc1\xc3': ok = True
            simple[t] = ok
        return simple[t]
    for adr, size, t in patches:
        if t is not None and t != intern and is_simple(t): continue
        I[adr:adr + size] = (b'\x48\x89\xd0' if t == intern else b'\x31\xc0').ljust(size, b'\x90')
    I[intern:intern + 4] = b'\x48\x89\xd0\xc3'
    mu = Uc(UC_ARCH_X86, UC_MODE_64); size = (len(I) + 0xfff) & ~0xfff
    mu.mem_map(B, size); mu.mem_write(B, bytes(I)); STK = 0x10000000; mu.mem_map(STK, 0x200000); RET = 0x20000000; mu.mem_map(RET, 0x1000); mu.mem_write(RET, b'\xf4')
    TEB = 0x30000000; mu.mem_map(TEB, 0x10000); mu.reg_write(UC_X86_REG_GS_BASE, TEB)
    bad = 0
    for f in inits:
        sp = STK + 0x100000; mu.mem_write(sp, struct.pack('<Q', RET)); mu.reg_write(UC_X86_REG_RSP, sp)
        for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9): mu.reg_write(r, 0)
        try: mu.emu_start(B + f, RET, count=3000000)
        except UcError as e: bad += 1
    print('failed', bad)
    open(out, 'wb').write(bytes(mu.mem_read(B + da.VirtualAddress, da.Misc_VirtualSize))); print('data rva', hex(da.VirtualAddress))
if __name__ == '__main__': run(sys.argv[1], sys.argv[2])
