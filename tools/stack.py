"""Return addresses on a thread's stack of the test game (hang debugging). stack.py <tid>"""
import ctypes, sys, os, struct
from ctypes import wintypes as w
k = ctypes.WinDLL("kernel32", use_last_error=True); pid = int(open(os.path.join(os.path.dirname(__file__), "..", "test", "out", "pid")).read()); tid = int(sys.argv[1])
k.OpenThread.restype = k.OpenProcess.restype = w.HANDLE
t = k.OpenThread(0x1FFFFF, False, tid); p = k.OpenProcess(0x1FFFFF, False, pid)
ctx = ctypes.create_string_buffer(716); struct.pack_into("<I", ctx, 0, 0x1003F)
k.Wow64SuspendThread(w.HANDLE(t)); k.Wow64GetThreadContext(w.HANDLE(t), ctx); k.ResumeThread(w.HANDLE(t))
eip, esp = struct.unpack_from("<I", ctx, 184)[0], struct.unpack_from("<I", ctx, 196)[0]
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t(); k.ReadProcessMemory(w.HANDLE(p), ctypes.c_void_p(a), b, n, ctypes.byref(g)); return b.raw[:g.value]
print("eip", hex(eip), "esp", hex(esp)); out = []
s = rd(esp, 0x3000)
for i in range(0, len(s) - 3, 4):
    v = struct.unpack_from("<I", s, i)[0]
    if 0x401000 <= v < 0xf93000:
        c = rd(v - 7, 7)
        if len(c) == 7 and (c[2] == 0xE8 or c[5] == 0xFF or c[4] == 0xFF or c[1] == 0xFF): out.append(hex(v))
print(*out[:70])
