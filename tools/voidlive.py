"""Talks to a running hidden session: voidlive.py "cmd args" ["cmd args" ...]  (or import and use send()). Prints the answers."""
import os, sys, time, itertools
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "test", "void_out")
def alive(): return os.path.exists(os.path.join(OUT, "pid"))
def send(cmds, wait=30):
    if isinstance(cmds, str): cmds = [cmds]
    base = int(time.time() * 1000) % 100000000; ids = [str(base + i) for i in range(len(cmds))]
    p = os.path.join(OUT, "cmd.txt"); end = time.time() + wait
    while os.path.exists(p) or os.path.exists(p[:-3] + "run"):
        if time.time() > end or not alive(): return [["<busy or no game>"]] * len(cmds)
        time.sleep(0.02)
    open(p + ".tmp", "w").write("".join("%s %s\n" % (i, c) for i, c in zip(ids, cmds))); os.replace(p + ".tmp", p)
    res = {i: [] for i in ids}; done = set()
    while len(done) < len(ids):
        try: lines = open(os.path.join(OUT, "out.txt"), errors="replace").read().split("\n")
        except OSError: lines = []
        res = {i: [] for i in ids}; done = set()
        for l in lines:
            i, _, t = l.partition("|")
            if i in res:
                if t == ".": done.add(i)
                else: res[i].append(t)
        if len(done) < len(ids):
            if time.time() > end or not alive(): break
            time.sleep(0.03)
    return [res[i] for i in ids]
def one(cmd, wait=30): r = send([cmd], wait)[0]; return r[0] if r else ""
if __name__ == "__main__":
    for c, r in zip(sys.argv[1:], send(sys.argv[1:])): print(c, "->", *r[:60], sep="\n  " if len(r) > 1 else " ")
