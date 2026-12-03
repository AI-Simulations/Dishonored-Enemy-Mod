"""UE3 package reader (Dishonored 1): header, names, imports, exports. upk.py <file> [regex] prints matching exports."""
import struct, sys, re, zlib
def lzo(src, n):
    out = bytearray(); ip = 0; s = src
    def cp(dist, l):
        p = len(out) - dist
        if dist >= l: out.extend(out[p:p + l])
        else:
            for k in range(l): out.append(out[p + k])
    state = 0; t = s[0]
    if t > 17: ip = 1; l = t - 17; out += s[ip:ip + l]; ip += l; state = 4 if l >= 4 else l
    while True:
        t = s[ip]; ip += 1
        if t >= 64: l = (t >> 5) + 1; d = (s[ip] << 3) + ((t >> 2) & 7) + 1; ip += 1; st = t & 3
        elif t >= 32:
            l = t & 31
            if not l:
                while not s[ip]: l += 255; ip += 1
                l += 31 + s[ip]; ip += 1
            l += 2; v = s[ip] | s[ip + 1] << 8; ip += 2; d = (v >> 2) + 1; st = v & 3
        elif t >= 16:
            l = t & 7; h = (t & 8) << 11
            if not l:
                while not s[ip]: l += 255; ip += 1
                l += 7 + s[ip]; ip += 1
            l += 2; v = s[ip] | s[ip + 1] << 8; ip += 2; d = h + (v >> 2); st = v & 3
            if d == 0: return bytes(out)
            d += 0x4000
        elif state == 0:
            l = t
            if not l:
                while not s[ip]: l += 255; ip += 1
                l += 15 + s[ip]; ip += 1
            l += 3; out += s[ip:ip + l]; ip += l; state = 4; continue
        elif state < 4: d = (s[ip] << 2) + (t >> 2) + 1; ip += 1; l = 2; st = t & 3
        else: d = (s[ip] << 2) + (t >> 2) + 0x801; ip += 1; l = 3; st = t & 3
        cp(d, l)
        state = st
        if st: out += s[ip:ip + st]; ip += st
class Upk:
    def __init__(self, path, full=False):
        f = open(path, "rb"); h = f.read(4096); i32 = lambda o: struct.unpack_from("<i", h, o)[0]
        self.ver = i32(4); o = 12; n = i32(o); o += 4 + (n if n > 0 else -n * 2); self.flags = i32(o); o += 4
        nc, no, ec, eo, ic, io, dep = struct.unpack_from("<7i", h, o); o += 28
        self.hdr = i32(8); o += 12 if self.ver >= 623 else 0; o += 4 if self.ver >= 584 else 0; o += 16; g = i32(o); o += 4 + 12 * g; o += 8  # guids, thumbnails, generations, engine, cooker
        comp, chunks = struct.unpack_from("<2i", h, o); self.comp = comp; o += 8
        if not comp: f.seek(0); self.d = f.read()
        else:
            self.d = bytearray()
            if chunks > 0 and len(h) < o + 16 * chunks: f.seek(0); h = f.read(o + 16 * chunks)
            end = max(self.hdr, 0)
            for c in range(chunks):
                uo, us, co, cs = struct.unpack_from("<4i", h, o + 16 * c)
                if uo >= end and not full: break
                f.seek(co); b = f.read(cs); tag, bs, tc, tu = struct.unpack_from("<4I", b, 0); k = (tu + bs - 1) // bs; p = 16 + 8 * k
                if len(self.d) < uo: self.d.extend(bytes(uo - len(self.d)))
                for j in range(k):
                    z, r = struct.unpack_from("<2I", b, 16 + 8 * j); self.d += zlib.decompress(b[p:p + z]) if comp == 1 else lzo(b[p:p + z], r); p += z
        d = self.d; o = no; self.names = []
        for _ in range(nc):
            n = struct.unpack_from("<i", d, o)[0]; o += 4
            if n >= 0: self.names.append(bytes(d[o:o + n - 1]).decode("latin-1")); o += n
            else: self.names.append(bytes(d[o:o - 2 * n - 2]).decode("utf-16-le")); o += -2 * n
            o += 8
        nm = lambda i, k: self.names[i] + (f"_{k-1}" if k else ""); self.imp = []; o = io
        for _ in range(ic): v = struct.unpack_from("<7i", d, o); o += 28; self.imp.append((nm(v[2], v[3]), v[4], nm(v[5], v[6])))
        self.exp = []; o = eo
        for _ in range(ec):
            v = struct.unpack_from("<3i2iiQ2i", d, o); o += 40; ef = struct.unpack_from("<i", d, o)[0]; ng = struct.unpack_from("<i", d, o + 4)[0]; o += 8 + 4 * ng + 16 + 4
            self.exp.append((v[0], v[1], v[2], nm(v[3], v[4]), v[8 - 1], v[8], ef))
    def obj(self, i): return None if i == 0 else (self.exp[i - 1][3], self.exp[i - 1][2]) if i > 0 else (self.imp[-i - 1][2], self.imp[-i - 1][1])
    def path(self, i):
        s = ""
        while i: n, i = self.obj(i); s = n + ("." + s if s else "")
        return s
if __name__ == "__main__":
    u = Upk(sys.argv[1]); r = re.compile(sys.argv[2] if len(sys.argv) > 2 else ".", re.I); print(u.ver, hex(u.comp), len(u.names), len(u.exp))
    for i, e in enumerate(u.exp):
        t = f"{u.path(e[0]).split('.')[-1]} {u.path(i+1)}"
        if r.search(t): print(i, t, hex(e[6]), e[4], e[5])
