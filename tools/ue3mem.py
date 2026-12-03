"""Offline view of a Dishonored memory dump (test/out/mem.bin + regs.pkl)."""
import bisect, os, pickle, struct, mmap
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "test", "out")
regs = pickle.load(open(os.path.join(OUT, "regs.pkl"), "rb")); starts = [r[0] for r in regs]
_f = open(os.path.join(OUT, "mem.bin"), "rb"); M = mmap.mmap(_f.fileno(), 0, access=mmap.ACCESS_READ)
def rd(a, n):
    i = bisect.bisect_right(starts, a) - 1
    if i < 0 or a >= regs[i][0] + regs[i][1]: return b""
    o = regs[i][2] + a - regs[i][0]; return M[o:o + min(n, regs[i][0] + regs[i][1] - a)]
def u32(a):
    b = rd(a, 4); return struct.unpack("<I", b)[0] if len(b) == 4 else 0
def i32(a): return struct.unpack("<i", struct.pack("<I", u32(a)))[0]
def arr(a): return u32(a), u32(a + 4)
N = 0x400000 + 0x1017620; O = 0x400000 + 0x1029664
if rd(u32(u32(N)) + 0x10, 4) != b"None": N, O = O, N
nd, nc = arr(N); od, oc = arr(O)
names = []
for i in range(nc):
    p = u32(nd + 4 * i); s = rd(p + 0x10, 128).split(b"\0")[0] if p else b""; names.append(s.decode("latin-1"))
objs = [x for x in struct.unpack("<%dI" % oc, rd(od, 4 * oc)) if x]
def name(o):
    if not o: return "-"
    i = u32(o + 0x28); n = i32(o + 0x2c); return (names[i] if i < len(names) else "?") + ("_%d" % (n - 1) if n > 0 else "")
def cls(o): return u32(o + 0x30)
def cname(o): return name(cls(o))
def full(o):
    s = []
    while o: s.append(name(o)); o = u32(o + 0x24)
    return ".".join(reversed(s))
