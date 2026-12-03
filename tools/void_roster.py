"""The enemy kinds of every mission map, for the Play As row before a mission is loaded.
  void_roster.py d2|do [map ...]   loads the maps (all of the game's by default, a few per run: one hidden run is 13 minutes)
                                   in a hidden session and asks the mod's test command "roster"; results go to tools/void_roster_<game>.txt
  void_roster.py --inc             writes void/roster.inc from both result files
The session is tools/hidden_run_void.py (hidden desktop, GAME_LOCK, the user's files put back)."""
import os, re, subprocess, sys, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, os.path.join(ROOT, "tools"))
import voidlive
MAPS = {"d2": ["campaign/dunwall/escape/tower/dunwall_escape_tower_p", "campaign/dunwall/escape/streets/dunwall_escape_streets_p", "campaign/edge_of_the_world/eotw_p_lowchaos",
               "campaign/institute/institute_p_lowchaos", "campaign/madinventor/streets/madinv_streets_p_lowchaos", "campaign/madinventor/house/madinventor_p",
               "campaign/curator/curator_p_lowchaos", "campaign/dust/dust_p_lowchaos", "campaign/dust/dust_return_p", "campaign/palace/streets/palace_streets_p_lowchaos",
               "campaign/palace/palace_p_lowchaos", "campaign/dunwall/return/streets/dunwall_return_streets_p", "campaign/dunwall/return/interior/dunwall_return_interior_p",
               "campaign/dunwall/return/tower/dunwall_return_tower_p"],
        "do": ["dlc01/boxing/boxing_p", "dlc01/rich_district/rich_district_01/rich_district_01_p", "dlc01/appartment/appartment_p", "dlc01/bank/bank_p",
               "dlc01/rich_district/rich_district_02/rich_district_02_p", "dlc01/conservatory/conservatory_p", "dlc01/hollow/hollow_p", "dlc01/deep_void/deep_void_p"]}
def txt(game): return os.path.join(ROOT, "tools", "void_roster_%s.txt" % game)
def read(game):
    try: return dict(l.split() for l in open(txt(game)) if l.strip())
    except OSError: return {}
def key(m): return re.sub(r"_(low|high)chaos$", "", m.rsplit("/", 1)[-1])
def inc():
    a, b = read("d2"), read("do"); lines = ["// R(map, kinds in Dishonored 2, kinds in Death of the Outsider): written by tools/void_roster.py --inc"]
    lines += ['R("%s", %s, %s)' % (k, a.get(k, 0), b.get(k, 0)) for k in sorted(set(a) | set(b))]
    open(os.path.join(ROOT, "void", "roster.inc"), "w").write("\n".join(lines) + "\n"); print(len(lines) - 1, "maps")
def run(game, maps, dll, limit=780):
    ini = os.path.join(ROOT, "build", "roster.ini"); open(ini, "w").write("[Sandbox]\nPlayAs=0\nGod=1\nNoTarget=1\nConsole=1\n")
    out = voidlive.OUT; log = os.path.join(out, "enemy_mode.log"); start = time.time()
    p = subprocess.Popen([sys.executable, "-u", "-B", os.path.join(ROOT, "tools", "hidden_run_void.py"), game, str(limit), "--dll", dll, "--ini", ini])
    def logged(s):
        try: return s in open(log, errors="replace").read()
        except OSError: return False
    try:
        while not (voidlive.alive() and logged("options section hooked")):
            if p.poll() is not None: return
            time.sleep(3)
        started = time.time(); time.sleep(20); voidlive.one("key 1c"); time.sleep(2); got = read(game)
        for m in maps:
            if time.time() - started > limit - 150: print("out of time before", m); break
            voidlive.one("buf map " + m); end = time.time() + 150; seen = None
            while time.time() < end and p.poll() is None:
                time.sleep(5); voidlive.one("con roster"); time.sleep(0.5)
                r = re.findall(r"roster (\S+) (\d+) hostile (\d+) player 1 other(.*)", open(log, errors="replace").read())
                r = [x for x in r if x[0] == key(m)]
                # the characters wake up a little after the map: the same answer twice
                if r and seen == r[-1] and int(r[-1][2]): got[key(m)] = r[-1][1]; print(key(m), r[-1][1], "hostile", r[-1][2], "other:", r[-1][3]); break
                seen = r[-1] if r else None; voidlive.one("key 1c")
            else:
                if seen: got[key(m)] = seen[1]; print(key(m), seen[1], "nobody hostile")
                else: print("no answer for", m)
            open(txt(game), "w").write("".join("%s %s\n" % kv for kv in sorted(got.items())))
    finally:
        open(os.path.join(out, "stop"), "w").write("1"); p.wait()
if __name__ == "__main__":
    if sys.argv[1] == "--inc": inc()
    else:
        game = sys.argv[1]; dll = os.path.join(ROOT, "build", "d2_dinput8.dll")
        if "--dll" in sys.argv: i = sys.argv.index("--dll"); dll = sys.argv[i + 1]; del sys.argv[i:i + 2]
        run(game, sys.argv[2:] or [m for m in MAPS[game] if key(m) not in read(game)], dll)
