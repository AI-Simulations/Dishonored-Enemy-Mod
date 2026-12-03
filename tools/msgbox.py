"""Prints the text of the dialogs open on the hidden test desktop. msgbox.py [--close]"""
import ctypes, sys
from ctypes import wintypes as w
u = ctypes.WinDLL("user32")
u.OpenDesktopW.restype = w.HANDLE
d = u.OpenDesktopW("DishTests", 0, False, 0x1FF)
P = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
def text(h): b = ctypes.create_unicode_buffer(4096); u.GetWindowTextW(h, b, 4096); return b.value
def cls(h): b = ctypes.create_unicode_buffer(256); u.GetClassNameW(h, b, 256); return b.value
found = []
def top(h, _):
    if cls(h) == "#32770":
        kids = []
        u.EnumChildWindows(h, P(lambda c, _: kids.append(text(c)) or True), 0)
        print("DIALOG", text(h), "|", " / ".join(k for k in kids if k)); found.append(h)
    return True
u.EnumDesktopWindows(d, P(top), 0)
if "--close" in sys.argv:
    for h in found: u.PostMessageW(h, 0x10, 0, 0)
