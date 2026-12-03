"""Writes build/sdk.txt (every class with property offsets, functions, parameters, enums) from a memory dump."""
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ue3mem import *
PR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "sdk.txt")
def ptype(p):
    t = cname(p)
    x = u32(p + 0x6c)
    if t in ("ObjectProperty", "ComponentProperty", "InterfaceProperty"): return name(x) + "*"
    if t == "ClassProperty": return "class<%s>" % name(u32(p + 0x70))
    if t == "StructProperty": return "struct " + name(x)
    if t == "ByteProperty": return "enum " + name(x) if x else "byte"
    if t == "ArrayProperty": return "array<%s>" % (ptype(x) if x else "?")
    if t == "BoolProperty": return "bool:%x" % x
    return t.replace("Property", "").lower()
def kids(s):
    c = u32(s + 0x48)
    while c: yield c; c = u32(c + 0x38)
out = []
for o in objs:
    k = cname(o)
    if k in ("Class", "ScriptStruct"):
        out.append("%s %s : %s size=%x @%x" % (k, full(o), name(u32(o + 0x44)), u32(o + 0x4c), o))
        for c in kids(o):
            ck = cname(c)
            if ck.endswith("Property"): out.append("  +%x %s %s%s" % (u32(c + 0x5c), ptype(c), name(c), "[%d]" % u32(c + 0x3c) if u32(c + 0x3c) > 1 else ""))
            elif ck == "Function":
                ps = []
                for p in kids(c):
                    if not cname(p).endswith("Property"): continue
                    fl = u32(p + 0x44)
                    if fl & 0x80: ps.append("%s%s%s %s@%x" % ("ret " if fl & 0x400 else "out " if fl & 0x100 else "", "opt " if fl & 0x10 else "", ptype(p), name(p), u32(p + 0x5c)))
                out.append("  fn %s(%s) fl=%x nat=%x size=%x @%x script=%x" % (name(c), ", ".join(ps), u32(c + 0x80), u32(c + 0x9c), u32(c + 0x4c), c, u32(c + 0x54)))
            elif ck == "State": out.append("  state " + name(c))
    elif k == "Enum":
        d, n = arr(o + 0x3c); out.append("Enum %s: %s" % (full(o), " ".join(names[u32(d + 8 * i)] if u32(d + 8 * i) < nc else "?" for i in range(n))) )
open(PR, "w").write("\n".join(out)); print(len(out))
