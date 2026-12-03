"""Static helpers for the void-engine exes. import x64; x64.load('d2'|'do')"""
import pefile, struct, re, numpy as np, os
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
P = {'d2': r'E:\Dishonored - Complete Collection\Dishonored 2\Dishonored2.exe', 'do': r'E:\Dishonored - Complete Collection\Dishonored - Death of the Outsider\Dishonored_DO.exe'}
md = Cs(CS_ARCH_X86, CS_MODE_64)
def load(k):
    global IMG, B, pe, TX, text, rip
    pe = pefile.PE(P[k], fast_load=True); IMG = pe.get_memory_mapped_image(); B = pe.OPTIONAL_HEADER.ImageBase
    s = [s for s in pe.sections if s.Name.startswith(b'.text')][0]; TX = (s.VirtualAddress, s.VirtualAddress + s.Misc_VirtualSize)
    a = np.frombuffer(IMG[TX[0]:TX[1]], np.uint8); n = len(a) - 4
    d = a[:n].astype(np.int32) | a[1:n+1].astype(np.int32) << 8 | a[2:n+2].astype(np.int32) << 16 | a[3:n+3].astype(np.int32) << 24
    rip = d.astype(np.int64) + np.arange(n) + TX[0] + 4
def xrefs(rva): return [int(i) + TX[0] for i in np.nonzero(rip == rva)[0]]  # address of the disp32 (calls, jumps, rip-relative)
def ptrs(rva):
    b = struct.pack('<Q', B + rva); r = []; i = -1
    while (i := IMG.find(b, i + 1)) >= 0: r.append(i)
    return r
def strs(t, wide=False):
    b = b'\0' + t.encode('utf-16le' if wide else 'latin1') + b'\0'; r = []; i = -1
    while (i := IMG.find(b, i + 1)) >= 0: r.append(i + 1)
    return r
def s(rva): e = IMG.find(b'\0', rva); return IMG[rva:min(e, rva + 120)].decode('latin1')
def q(rva): return struct.unpack_from('<Q', IMG, rva)[0]
pd = None
def func(rva):
    global pd
    if pd is None:
        e = pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]; pd = np.frombuffer(IMG[e.VirtualAddress:e.VirtualAddress + e.Size // 12 * 12], '<u4').reshape(-1, 3)
    i = np.searchsorted(pd[:, 0], rva, 'right') - 1; return int(pd[i, 0]), int(pd[i, 1])
def dis(rva, n=0x100):
    out = []
    for i in md.disasm(IMG[rva:rva + n], rva):
        t = f'{i.address:x} {i.mnemonic} {i.op_str}'
        m = re.search(r'rip ([+-]) (0x[0-9a-f]+|\d+)', i.op_str)
        if m:
            a = i.address + i.size + int(m[1] + m[2], 0); x = s(a) if 0 < a < len(IMG) else ''
            t += f'  ; {a:x}' + (f' "{x[:60]}"' if len(x) > 2 and all(31 < ord(c) < 127 for c in x) else '')
        out.append(t)
    return out
