import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import struct, pefile, re
from capstone import *
EXE = r"E:\Dishonored - Complete Collection\Dishonored\Binaries\Win32\Dishonored.exe"
_p = pefile.PE(EXE, fast_load=True); IMG = _p.get_memory_mapped_image(); B = 0x400000
md = Cs(CS_ARCH_X86, CS_MODE_32); TEXT = (0x401000, 0xF92A00)
def dis(a, n=0x200, stop=True):
    r = []
    for i in md.disasm(IMG[a - B:a - B + n], a):
        s = "%x %s %s" % (i.address, i.mnemonic, i.op_str); r.append(s)
        if stop and i.mnemonic == "int3": break
    return r
def d32(a): return struct.unpack("<I", IMG[a - B:a - B + 4])[0]
def callers(a):
    out = []; t = IMG[0x1000:0xb92a00]
    i = t.find(b"\xe8")
    while i >= 0:
        if i + 5 <= len(t) and (0x401000 + i + 5 + struct.unpack("<i", t[i+1:i+5])[0]) & 0xffffffff == a: out.append(0x401000 + i)
        i = t.find(b"\xe8", i + 1)
    return out
def refs(v):
    b = struct.pack("<I", v); out = []; i = IMG.find(b)
    while i >= 0: out.append(B + i); i = IMG.find(b, i + 1)
    return out
def wstr(s):
    b = s.encode("utf-16le") + b"\0\0"; i = IMG.find(b); out = []
    while i >= 0: out.append(B + i); i = IMG.find(b, i + 1)
    return out
