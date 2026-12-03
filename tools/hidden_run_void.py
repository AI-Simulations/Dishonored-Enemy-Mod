"""Hidden, muted Dishonored 2 / Death of the Outsider session for tests.
Usage: hidden_run_void.py d2|do <seconds> [--dll build/d2_dinput8.dll] [--ini file] [--keep-cfg] [-- game args]
Takes E:/ports/GAME_LOCK, runs the game on its own invisible desktop at 1280x720 low, muted and frame-capped, and
restores the game folder, the config and the saves byte for byte. test/void_out/pid exists while the game runs;
create test/void_out/stop to end early. tools/voidlive.py talks to the mod's test channel (cmd.txt / out.txt)."""
import argparse, ctypes, os, re, shutil, subprocess, sys, time, hashlib
from ctypes import wintypes as w
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAMES = {"d2": (r"E:\Dishonored - Complete Collection\Dishonored 2", "Dishonored2.exe", "Dishonored2", "dishonored2Config.cfg"),
         "do": (r"E:\Dishonored - Complete Collection\Dishonored - Death of the Outsider", "Dishonored_DO.exe", "Dishonored_DO", "dishonored_DOConfig.cfg")}
LOCK = r"E:\ports\GAME_LOCK"; OUT = os.path.join(ROOT, "test", "void_out"); STASH = os.path.join(ROOT, "test", "void_stash")
LOW = {"r_fullscreen": "0", "r_windowWidth": "1280", "r_windowHeight": "720", "r_displayWidth": "1280", "r_displayHeight": "720", "r_windowPosX": "0", "r_windowPosY": "0", "rs_FPSTargeted": "30", "rs_VSyncBased": "0",
       "s_MasterBus_Gain": "0", "s_Video_Gain": "0", "s_Voices_Gain": "0", "s_SFX_Gain": "0", "s_Music_Gain": "0", "r_renderQualityPresets": "0",
       "r_textureDetailsPreset": "0", "r_viewDistPreset": "0", "r_modelsQualityPreset": "0", "r_oceanQualityPreset": "0", "r_shadowQualityPreset": "0", "r_maxDynamicDecalsPreset": "0", "r_hbao": "0", "r_TAAAmount": "0", "win_pauseOnFocusLoss": "0", "in_controlInactiveWindow": "1"}
LOW_DO = {"r_mode": "177"}   # Death of the Outsider sizes its window by an index into the display's mode list, not by r_windowWidth: 177 is 1280x720 on this display ("modes" on the test channel lists them)
def tree_hash(d):
    h = hashlib.sha256()
    for r, ds, fs in os.walk(d):
        ds.sort()
        for f in sorted(fs):
            p = os.path.join(r, f); h.update(os.path.relpath(p, d).encode()); h.update(open(p, "rb").read())
    return h.hexdigest()
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("game", choices=GAMES); ap.add_argument("seconds", type=float); ap.add_argument("--dll"); ap.add_argument("--ini"); ap.add_argument("--modes", default=""); ap.add_argument("--keep-cfg", action="store_true"); ap.add_argument("args", nargs="*")
    opt = ap.parse_args(); opt.seconds = min(opt.seconds, 1400)
    DIR, EXE, DOCNAME, CFG = GAMES[opt.game]; DOC = os.path.join(os.path.expanduser(r"~\Saved Games\Arkane Studios"), DOCNAME)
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
    def cap_cpu(process, percent=65):
        # A job object with a hard CPU cap. An affinity mask is not used: the engine pins its sound and job threads to
        # all 16 logical cores and its start fails when some of them are not allowed.
        class RATE(ctypes.Structure): _fields_ = [("ControlFlags", w.DWORD), ("CpuRate", w.DWORD)]
        k.CreateJobObjectW.restype = w.HANDLE; job = k.CreateJobObjectW(None, None); r = RATE(0x1 | 0x4, percent * 100)
        k.SetInformationJobObject(w.HANDLE(job), 15, ctypes.byref(r), ctypes.sizeof(r)); k.AssignProcessToJobObject(w.HANDLE(job), process)
    def running():   # only the two Void games: Dishonored 1 belongs to another test set
        t = subprocess.run(["tasklist"], capture_output=True, text=True).stdout
        return "Dishonored2.exe" in t or "Dishonored_DO.exe" in t
    end = time.time() + 7000
    while True:
        try: os.mkdir(LOCK)
        except FileExistsError:
            if time.time() > end: sys.exit("no lock")
            time.sleep(0.2); continue
        open(os.path.join(LOCK, "owner"), "w").write("dishonored-enemy-mod void tests")
        for _ in range(40):   # the previous holder's game may still be closing
            if not running(): break
            time.sleep(0.5)
        if not running(): break
        os.remove(os.path.join(LOCK, "owner")); os.rmdir(LOCK); time.sleep(5)
    print("lock taken", flush=True)
    swapped = []; pi = PI(); doc_stash = os.path.join(STASH, "doc"); before = None
    def swap(path, new):
        s = os.path.join(STASH, os.path.basename(path))
        if os.path.exists(s): raise SystemExit("stash not empty: " + s)
        if os.path.exists(path): shutil.move(path, s)
        swapped.append((path, s))
        if new: shutil.copy2(new, path)
    try:
        if running(): raise SystemExit("game runs")
        os.makedirs(OUT, exist_ok=True); os.makedirs(STASH, exist_ok=True)
        if os.listdir(STASH): raise SystemExit("stash not empty: an earlier run did not restore")
        for f in ("stop", "restart", "cmd.txt", "cmd.run", "out.txt", "pid", "enemy_mode.log", "prints.log"):
            if os.path.exists(os.path.join(OUT, f)): os.remove(os.path.join(OUT, f))
        before = tree_hash(DOC); shutil.copytree(DOC, doc_stash)
        swap(os.path.join(DIR, "dinput8.dll"), opt.dll)
        swap(os.path.join(DIR, "enemy_mode.ini"), opt.ini)
        if not opt.keep_cfg:
            p = os.path.join(DOC, "base", CFG); t = open(p, "r", encoding="latin-1", newline="").read()
            for key, val in {**LOW, **(LOW_DO if opt.game == "do" else {})}.items():
                t, n = re.subn(r'(?m)^%s ".*?"' % key, '%s "%s"' % (key, val), t)
                if not n: t += ('' if t.endswith('\n') or not t else '\r\n') + '%s "%s"\r\n' % (key, val)   # a file without a last line end swallowed the first added key
            open(p, "w", encoding="latin-1", newline="").write(t)
        os.environ.update(VOIDMOD_TEST_DIR=OUT, __COMPAT_LAYER="RunAsInvoker")
        u.CreateDesktopW("VoidTests", None, None, 0, 0x10000000, None)
        si = SI(); si.cb = ctypes.sizeof(si); si.lpDesktop = "VoidTests"
        # --modes a,b: when the game dies within a minute it is started again in the next mode (diagnosis of a start crash).
        # A file "restart" in the output folder ends the game and starts it again with the newest DLL and ini, under the
        # same lock; the time limit covers all starts together.
        begin = time.time(); modes = opt.modes.split(","); mi = 0
        while True:
            mode = modes[mi]; os.environ["VOIDMOD_MODE"] = mode
            if "userq" in mode:   # the player's own quality settings, still windowed, small, muted and capped
                p = os.path.join(DOC, "base", CFG); t = open(os.path.join(doc_stash, "base", CFG), "r", encoding="latin-1", newline="").read()
                for key, val in LOW.items():
                    if "reset" in key.lower() or key in ("r_hbao", "r_TAAAmount"): continue
                    t, n = re.subn(r'(?m)^%s ".*?"' % key, '%s "%s"' % (key, val), t)
                    if not n: t += ('' if t.endswith('\n') or not t else '\r\n') + '%s "%s"\r\n' % (key, val)   # a file without a last line end swallowed the first added key
                open(p, "w", encoding="latin-1", newline="").write(t)
            if not k.CreateProcessW(None, ctypes.create_unicode_buffer(subprocess.list2cmdline([os.path.join(DIR, EXE), *opt.args])), None, None, False, 0x4000, None, DIR, ctypes.byref(si), ctypes.byref(pi)):
                raise SystemExit("start error %d" % ctypes.get_last_error())
            cap_cpu(pi.hProcess); open(os.path.join(OUT, "pid"), "w").write(str(pi.pid)); t0 = time.time(); last = 0; again = False
            while time.time() - begin < opt.seconds and not os.path.exists(os.path.join(OUT, "stop")):
                if k.WaitForSingleObject(pi.hProcess, 100) == 0: break
                if os.path.exists(os.path.join(OUT, "restart")): again = True; break
                if time.time() - last > (0.1 if time.time() - t0 < 40 else 5):
                    last = time.time()
                    try:
                        for s in AudioUtilities.GetAllSessions():
                            if s.ProcessId == pi.pid: s.SimpleAudioVolume.SetMute(1, None)
                    except Exception: pass
            code = w.DWORD(); k.GetExitCodeProcess(pi.hProcess, ctypes.byref(code)); print("ran %.0fs exit 0x%x" % (time.time() - t0, code.value), flush=True)
            if again:
                k.TerminateProcess(pi.hProcess, 1); k.WaitForSingleObject(pi.hProcess, 8000); k.CloseHandle(pi.hProcess); pi = PI(); os.remove(os.path.join(OUT, "pid"))
                for name, new in (("dinput8.dll", opt.dll), ("enemy_mode.ini", opt.ini)):
                    if new:
                        for _ in range(30):
                            try: shutil.copy2(new, os.path.join(DIR, name)); break
                            except OSError: time.sleep(0.3)
                os.remove(os.path.join(OUT, "restart")); continue
            if time.time() - t0 > 60 or os.path.exists(os.path.join(OUT, "stop")) or mi + 1 >= len(modes): break
            mi += 1; k.CloseHandle(pi.hProcess); pi = PI(); time.sleep(3)
    finally:
        if pi.hProcess:
            k.TerminateProcess(pi.hProcess, 1); k.WaitForSingleObject(pi.hProcess, 8000)
            try:
                for s in AudioUtilities.GetAllSessions():
                    if s.ProcessId == pi.pid: s.SimpleAudioVolume.SetMute(0, None)
            except Exception: pass
        if os.path.exists(os.path.join(OUT, "pid")): os.remove(os.path.join(OUT, "pid"))
        if os.path.exists(os.path.join(DIR, "enemy_mode.ini")): shutil.copy2(os.path.join(DIR, "enemy_mode.ini"), os.path.join(OUT, "last_enemy_mode.ini"))
        for path, s in reversed(swapped):
            for _ in range(20):
                try:
                    if os.path.exists(path): os.remove(path)
                    if os.path.exists(s): shutil.move(s, path)
                    break
                except OSError: time.sleep(0.5)
        if os.path.exists(doc_stash):
            used = os.path.join(OUT, "doc_" + DOCNAME); shutil.rmtree(used, ignore_errors=True)
            for _ in range(20):
                try: shutil.move(DOC, used); break
                except OSError: time.sleep(0.5)
            shutil.move(doc_stash, DOC)
            print("saves and config", "identical" if tree_hash(DOC) == before else "DIFFER", flush=True)
        try: os.remove(os.path.join(LOCK, "owner")); os.rmdir(LOCK)
        except OSError: pass
        print("restored", flush=True)
if __name__ == "__main__": main()
