"""Writes the engine's class layouts as text from a .data image made by void_emu.py (or dumped from the running game).
void_types.py d2|do <data.bin> <out.txt>      Lines: "class Name : Super size" then "  +offset size type name"."""
import sys, struct, x64
def run(game, data, out):
    x64.load(game); I = x64.IMG; B = x64.B
    da = [s for s in x64.pe.sections if s.Name.startswith(b'.data')][0]; DB = da.VirtualAddress; D = open(data, 'rb').read(); DE = DB + len(D)
    rd = [s for s in x64.pe.sections if s.Name.startswith(b'.rdata')][0]; R0 = rd.VirtualAddress; R1 = R0 + rd.Misc_VirtualSize
    def text(v, empty=False):
        r = v - B
        if not (R0 <= r < R1): return None
        e = I.find(b'\0', r, r + 300)
        if e < 0 or (e == r and not empty): return '' if e == r and empty else None
        t = I[r:e]
        return t.decode('latin1') if all(31 < c < 127 for c in t) else None
    q = lambda r: struct.unpack_from('<Q', D, r - DB)[0]; d = lambda r: struct.unpack_from('<I', D, r - DB)[0]
    classes = {}
    for r in range(DB, DE - 0x40, 8):
        v = q(r)
        if not (B + R0 <= v < B + R1): continue
        m = q(r + 0x28) - B
        if not (DB <= m < DE - 0x48): continue
        name = text(v); sup = text(q(r + 8), True)
        if not name or sup is None or not (name[0].isalpha() or name[0] == '_'): continue
        mt = text(q(m), True); mn = text(q(m + 0x10), True)
        if mt is None or mn is None: continue
        mem = []
        while m < DE - 0x48:
            t = text(q(m), True); o = text(q(m + 8), True); n = text(q(m + 0x10), True)
            if not t or n is None or not n: break
            mem.append((d(m + 0x18), d(m + 0x1c), t + (o or ''), n)); m += 0x48
            if len(mem) > 3000: break
        if name not in classes or len(mem) > len(classes[name][2]): classes[name] = (sup, d(r + 0x10), mem)
    with open(out, 'w') as f:
        for n in sorted(classes):
            sup, size, mem = classes[n]; f.write('class %s : %s %x\n' % (n, sup, size))
            for o, s, t, m in mem: f.write('  +%x %x %s %s\n' % (o, s, t, m))
    print(len(classes), 'classes', sum(len(c[2]) for c in classes.values()), 'members')
if __name__ == '__main__': run(*sys.argv[1:4])
