"""More static helpers for the Void exes on top of x64.py: RTTI vtables, call targets, string users."""
import struct, re, x64
from x64 import *
def vtables(cls):
    """RVAs of the vtables of class cls (MSVC RTTI)."""
    I = x64.IMG; B = x64.B
    t = I.find(b'.?AV' + cls.encode() + b'@@\0')
    if t < 0: return []
    td = t - 16; out = []
    pat = struct.pack('<I', td); i = -1
    while (i := I.find(pat, i + 1)) >= 0:
        col = i - 12
        if struct.unpack_from('<I', I, col)[0] != 1: continue
        for p in x64.ptrs(col): out.append((p + 8, struct.unpack_from('<I', I, col + 4)[0]))
    return out
def vt(rva, n=40):
    I = x64.IMG; r = []
    for i in range(n):
        f = x64.q(rva + 8 * i) - x64.B
        if not (x64.TX[0] <= f < x64.TX[1]): break
        r.append(f)
    return r
def summary(f, limit=0x600):
    a, b = x64.func(f); L = x64.dis(f, min(max(b - f, 16), limit))
    ss = [m.group(0) for l in L for m in [re.search(r'"[^"]+"', l)] if m][:5]
    calls = [l.split(' call ')[1] for l in L if ' call ' in l][:10]
    return hex(f), hex(b - a), ss, calls
def users(text):
    """functions that reference the string"""
    r = []
    for a in x64.strs(text):
        for v in x64.xrefs(a): r.append((v, x64.func(v)[0]))
    return r

def cvar(name):
    """RVA of the static idCVar object registered under name (its integer value is at +0x28, float at +0x2c)."""
    import re
    for a in x64.strs(name):
        for v in x64.xrefs(a):
            lo, hi = x64.func(v); t = []
            for l in x64.dis(lo, hi - lo):
                m = re.search(r'\[rip [+-] 0x[0-9a-f]+\].*; ([0-9a-f]+)', l)
                if m and ' mov ' in l and int(m.group(1), 16) >= x64.TX[1]: t.append(int(m.group(1), 16))
            t = sorted(set(t)); best = []
            for x in t:
                c = [y for y in t if 0 <= y - x < 0x60]
                if len(c) > len(best): best = c
            if best: return best[0]
    return None
def statobj(cls):
    """RVA of the static instance of cls: the atexit thunk 'lea rcx,[obj]; jmp destructor'."""
    I = x64.IMG; out = []
    for a, off in vtables(cls):
        for x in x64.xrefs(a):
            lo, hi = x64.func(x)
            for c in x64.xrefs(lo):
                if I[c - 1] == 0xE9 and I[c - 8:c - 5] == b'\x48\x8d\x0d': out.append(c - 1 + struct.unpack_from('<i', I, c - 5)[0])
    return sorted(set(out))
def readers(rva):
    return sorted(set(x64.func(v)[0] for d in (0, 1, 4) for v in x64.xrefs(rva - d)))
_vt = None
def owner(f):
    """classes whose vtable holds function f: [(class, slot)]"""
    global _vt
    import struct
    I = x64.IMG; B = x64.B; out = []
    for p in x64.ptrs(f):
        # walk back to the start of the vtable: the qword before it points to an RTTI locator
        for k in range(0, 400):
            col = x64.q(p - 8 * k - 8) - B
            if x64.TX[1] <= col < len(I) - 0x18 and struct.unpack_from('<I', I, col)[0] == 1 and struct.unpack_from('<I', I, col + 0x14)[0] == col:
                td = struct.unpack_from('<I', I, col + 12)[0]; e = I.find(b'\0', td + 16); out.append((I[td + 16:e].decode('latin1'), k)); break
    return out
