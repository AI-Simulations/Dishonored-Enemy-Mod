"""Builds the mods. python build.py [--deploy]
Dishonored 1: build.bat -> build/enemy_mode.dll (goes to Binaries/Win32/NativeMods, loaded by the game's own dinput8 loader).
Dishonored 2 and Death of the Outsider: void/build.bat -> build/d2_dinput8.dll, build/doto_dinput8.dll (go next to the exe as dinput8.dll)."""
import argparse, os, shutil, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parent; B = ROOT / "build"
D1 = Path(r"E:\Dishonored - Complete Collection\Dishonored\Binaries\Win32\NativeMods")
D2 = Path(r"E:\Dishonored - Complete Collection\Dishonored 2")
DO = Path(r"E:\Dishonored - Complete Collection\Dishonored - Death of the Outsider")

def bat(path):
    env = dict(os.environ); env.pop("OUTDLL", None)
    return subprocess.run(["cmd", "/c", str(path)], cwd=str(path.parent), env=env).returncode == 0

def main():
    ap = argparse.ArgumentParser(description=__doc__); ap.add_argument("--deploy", action="store_true"); a = ap.parse_args()
    if not bat(ROOT / "build.bat"): return 1
    void = ROOT / "void" / "build.bat"
    if void.exists() and not bat(void): return 1
    if a.deploy:
        if any(p.exists() for p in (ROOT / "test" / "out" / "pid",)): sys.exit("a test run is using the game folder")
        shutil.copy2(B / "enemy_mode.dll", D1 / "enemy_mode.dll"); print("Dishonored:", D1)
        for dll, d in (("d2_dinput8.dll", D2), ("doto_dinput8.dll", DO)):
            if (B / dll).exists() and d.exists(): shutil.copy2(B / dll, d / "dinput8.dll"); print(d.name + ":", d)
    return 0

if __name__ == "__main__": raise SystemExit(main())
