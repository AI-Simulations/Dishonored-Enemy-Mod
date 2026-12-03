"""Hidden, muted Dishonored 1 session for tests. Usage: hidden_run.py <seconds> [--dll build/enemy_mode.dll] [--save dir] [-- game args]
Takes E:/ports/GAME_LOCK, uses DXVK on its own desktop, and restores the user's d3d9.dll, config and saves.
Writes test/out/pid while the game runs; create test/out/stop to end the run early. Lines of test/out/cmd.txt go to the mod's test channel."""
import argparse, ctypes, os, re, shutil, subprocess, sys, time
from ctypes import wintypes as w
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = r"E:\Dishonored - Complete Collection\Dishonored\Binaries\Win32"
DOC = os.path.expanduser(r"~\Documents\My Games\Dishonored\DishonoredGame")
DXVK = r"E:\ports\mw3-mod\ref\dxvk\dxvk-3.2\x32\d3d9.dll"
LOCK = r"E:\ports\GAME_LOCK"; OUT = os.path.join(ROOT, "test", "out"); STASH = os.path.join(ROOT, "test", "stash")
ap = argparse.ArgumentParser(); ap.add_argument("seconds", type=float); ap.add_argument("--dll"); ap.add_argument("--saves"); ap.add_argument("--ini"); ap.add_argument("args", nargs="*")
opt = ap.parse_args()
class SI(ctypes.Structure):
    _fields_ = [("cb", w.DWORD), ("r1", w.LPWSTR), ("lpDesktop", w.LPWSTR), ("title", w.LPWSTR), ("x", w.DWORD), ("y", w.DWORD), ("xs", w.DWORD), ("ys", w.DWORD),
        ("xc", w.DWORD), ("yc", w.DWORD), ("fill", w.DWORD), ("flags", w.DWORD), ("show", w.WORD), ("r2", w.WORD), ("r3", ctypes.c_void_p), ("i", w.HANDLE), ("o", w.HANDLE), ("e", w.HANDLE)]
class PI(ctypes.Structure):
    _fields_ = [("hProcess", w.HANDLE), ("hThread", w.HANDLE), ("pid", w.DWORD), ("tid", w.DWORD)]
u = ctypes.WinDLL("user32", use_last_error=True); k = ctypes.WinDLL("kernel32", use_last_error=True)
u.CreateDesktopW.restype = w.HANDLE; u.CreateDesktopW.argtypes = [w.LPCWSTR, w.LPCWSTR, ctypes.c_void_p, w.DWORD, w.DWORD, ctypes.c_void_p]
k.CreateProcessW.argtypes = [w.LPCWSTR, w.LPWSTR, ctypes.c_void_p, ctypes.c_void_p, w.BOOL, w.DWORD, ctypes.c_void_p, w.LPCWSTR, ctypes.POINTER(SI), ctypes.POINTER(PI)]
k.SetProcessAffinityMask.argtypes = [w.HANDLE, ctypes.c_size_t]; k.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]
k.TerminateProcess.argtypes = [w.HANDLE, w.UINT]; k.GetExitCodeProcess.argtypes = [w.HANDLE, ctypes.POINTER(w.DWORD)]
from pycaw.pycaw import AudioUtilities
def running(): return "Dishonored.exe" in subprocess.run(["tasklist", "/fi", "imagename eq Dishonored.exe"], capture_output=True, text=True).stdout
end = time.time() + 7000
while True:
    try: os.mkdir(LOCK); break
    except FileExistsError: pass
    if time.time() > end: sys.exit("no lock")
    time.sleep(0.2)
open(os.path.join(LOCK, "owner"), "w").write("dishonored-enemy-mod tests")
MODS = os.path.join(BIN, "NativeMods"); swapped = []
def swap(path, new):
    s = os.path.join(STASH, os.path.basename(path))
    if os.path.exists(s): raise SystemExit("stash not empty: " + s)
    if os.path.exists(path): shutil.move(path, s)
    swapped.append((path, s))
    if new: shutil.copy2(new, path)
pi = PI()
try:
    if running(): raise SystemExit("game runs")
    os.makedirs(OUT, exist_ok=True); os.makedirs(STASH, exist_ok=True)
    if os.listdir(STASH): raise SystemExit("stash not empty: an earlier run did not restore")
    for f in ("stop", "cmd.txt", "pid"):
        if os.path.exists(os.path.join(OUT, f)): os.remove(os.path.join(OUT, f))
    shutil.copytree(DOC, os.path.join(STASH, "doc"), ignore=shutil.ignore_patterns("Logs"))
    swap(os.path.join(BIN, "d3d9.dll"), DXVK)
    for f in ("enemy_mode.dll", "enemy_mode.ini", "enemy_mode.log"): swap(os.path.join(MODS, f), None)
    if opt.dll: shutil.copy2(opt.dll, os.path.join(MODS, "enemy_mode.dll"))
    if opt.ini: shutil.copy2(opt.ini, os.path.join(MODS, "enemy_mode.ini"))
    if opt.saves: shutil.copytree(opt.saves, os.path.join(DOC, "SaveData"), dirs_exist_ok=True)
    p = os.path.join(DOC, "Config", "DishonoredEngine.ini"); raw = open(p, "rb").read()
    enc = "utf-16" if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else "latin-1"; t = raw.decode(enc)
    t = re.sub(r"(?m)^Fullscreen=.*?(\r?)$", r"Fullscreen=False\1", t); t = re.sub(r"(?m)^ResX=.*?(\r?)$", r"ResX=1280\1", t); t = re.sub(r"(?m)^ResY=.*?(\r?)$", r"ResY=720\1", t)
    t = re.sub(r"(?m)^StartupMovies=.*\r?\n", "", t); t = re.sub(r"(?m)^bForceNoStartupMovies=.*?(\r?)$", r"bForceNoStartupMovies=true\1", t)
    t = re.sub(r"(?m)^bForceNoMovies=.*?(\r?)$", r"bForceNoMovies=true\1", t)
    open(p, "wb").write(t.encode(enc))
    os.environ.update(DISHMOD_TEST_DIR=OUT, DXVK_LOG_PATH=OUT, DXVK_STATE_CACHE_PATH=OUT, DXVK_FRAME_RATE="40", __COMPAT_LAYER="RunAsInvoker")
    desk = u.CreateDesktopW("DishTests", None, None, 0, 0x10000000, None)
    si = SI(); si.cb = ctypes.sizeof(si); si.lpDesktop = "DishTests"
    if not k.CreateProcessW(None, ctypes.create_unicode_buffer(subprocess.list2cmdline([os.path.join(BIN, "Dishonored.exe"), *opt.args])), None, None, False, 0x4000, None, BIN, ctypes.byref(si), ctypes.byref(pi)):
        raise SystemExit("start error %d" % ctypes.get_last_error())
    k.SetProcessAffinityMask(pi.hProcess, 0xFF); open(os.path.join(OUT, "pid"), "w").write(str(pi.pid)); t0 = time.time(); last = 0
    while time.time() - t0 < opt.seconds and not os.path.exists(os.path.join(OUT, "stop")):
        if k.WaitForSingleObject(pi.hProcess, 100) == 0: break
        if time.time() - last > (0.1 if time.time() - t0 < 30 else 5):
            last = time.time()
            try:
                for s in AudioUtilities.GetAllSessions():
                    if s.ProcessId == pi.pid: s.SimpleAudioVolume.SetMute(1, None)
            except Exception: pass
    code = w.DWORD(); k.GetExitCodeProcess(pi.hProcess, ctypes.byref(code)); print("ran %.0fs exit 0x%x" % (time.time() - t0, code.value), flush=True)
finally:
    if pi.hProcess:
        try:
            for s in AudioUtilities.GetAllSessions():
                if s.ProcessId == pi.pid: k.TerminateProcess(pi.hProcess, 1); s.SimpleAudioVolume.SetMute(0, None)
        except Exception: pass
        k.TerminateProcess(pi.hProcess, 1); k.WaitForSingleObject(pi.hProcess, 8000)
    if os.path.exists(os.path.join(OUT, "pid")): os.remove(os.path.join(OUT, "pid"))
    for f in ("enemy_mode.log", "enemy_mode.ini"):
        if os.path.exists(os.path.join(MODS, f)): shutil.copy2(os.path.join(MODS, f), os.path.join(OUT, "last_" + f))
    for path, s in reversed(swapped):
        for _ in range(20):
            try:
                if os.path.exists(path): os.remove(path)
                if os.path.exists(s): shutil.move(s, path)
                break
            except OSError: time.sleep(0.5)
    if not opt.dll or True:
        doc = os.path.join(STASH, "doc")
        if os.path.exists(doc) and swapped:
            for sub in os.listdir(doc):
                shutil.rmtree(os.path.join(OUT, "doc_" + sub), ignore_errors=True)
                if os.path.exists(os.path.join(DOC, sub)): shutil.move(os.path.join(DOC, sub), os.path.join(OUT, "doc_" + sub))
                shutil.copytree(os.path.join(doc, sub), os.path.join(DOC, sub))
            shutil.rmtree(doc)
    try: os.remove(os.path.join(LOCK, "owner")); os.rmdir(LOCK)
    except OSError: pass
    print("restored", flush=True)
