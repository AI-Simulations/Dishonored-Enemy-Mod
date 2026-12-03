"""Reads UE3 objects out of the running test game (no writes) into test/out/objects.pkl. First pass: raw object headers + memory."""
import ctypes, os, pickle, struct, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); OUT = os.path.join(ROOT, "test", "out")
pid = int(open(os.path.join(OUT, "pid")).read())
k = ctypes.WinDLL("kernel32"); k.OpenProcess.restype = ctypes.c_void_p
h = k.OpenProcess(0x410, False, pid)
class MBI(ctypes.Structure): _fields_=[("base",ctypes.c_uint64),("ab",ctypes.c_uint64),("ap",ctypes.c_uint32),("pad",ctypes.c_uint32),("size",ctypes.c_uint64),("state",ctypes.c_uint32),("prot",ctypes.c_uint32),("type",ctypes.c_uint32),("p2",ctypes.c_uint32)]
k.VirtualQueryEx.argtypes=[ctypes.c_void_p,ctypes.c_uint64,ctypes.POINTER(MBI),ctypes.c_size_t]
k.ReadProcessMemory.argtypes=[ctypes.c_void_p,ctypes.c_uint64,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)]
a=0; regs=[]; f=open(os.path.join(OUT,"mem.bin"),"wb")
while a < 0x100000000:
    m=MBI()
    if not k.VirtualQueryEx(h,a,ctypes.byref(m),ctypes.sizeof(m)): break
    if m.state==0x1000 and not m.prot&0x101 and m.prot&0xEE and m.type in (0x20000,0x1000000) and not (m.prot & 0x400):
        b=ctypes.create_string_buffer(m.size); n=ctypes.c_size_t()
        if k.ReadProcessMemory(h,m.base,b,m.size,ctypes.byref(n)) and n.value:
            regs.append((m.base,n.value,f.tell())); f.write(b.raw[:n.value])
    a=m.base+m.size
pickle.dump(regs,open(os.path.join(OUT,"regs.pkl"),"wb")); print(len(regs),f.tell())
