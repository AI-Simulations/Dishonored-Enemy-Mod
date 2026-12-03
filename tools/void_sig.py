"""Finds the Death of the Outsider twin of a Dishonored 2 function: void_sig.py 0x5f20a0 [0x...]
The pattern is the function's first instructions with every rip-relative displacement and call/jump target masked.
Prints: d2 rva, doto rva (or the candidates), and the first bytes of both for the mod's address table."""
import sys, re, struct, numpy as np, pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64
import x64
md = Cs(CS_ARCH_X86, CS_MODE_64); md.detail = True
def pattern(img, rva, want=48, limit=400):
    pat = []; n = 0
    for ins in md.disasm(bytes(img[rva:rva + limit]), rva):
        b = list(ins.bytes); mask = [True] * len(b)
        if ins.disp_size == 4 and 'rip' in ins.op_str: mask[ins.disp_offset:ins.disp_offset + 4] = [False] * 4
        elif ins.mnemonic in ('call', 'jmp') and b[0] in (0xE8, 0xE9): mask[1:5] = [False] * 4
        elif ins.mnemonic.startswith('j') and b[0] == 0x0F and len(b) == 6: mask[2:6] = [False] * 4
        elif ins.disp_size == 4 and ins.disp_offset: mask[ins.disp_offset:ins.disp_offset + 4] = [False] * 4   # member offsets move between the games
        if ins.imm_size == 4 and ins.imm_offset: mask[ins.imm_offset:ins.imm_offset + 4] = [False] * 4
        pat += [(x if m else None) for x, m in zip(b, mask)]; n += len(b)
        if n >= want: break
    return pat
def search(img, lo, hi, pat):
    a = np.frombuffer(bytes(img[lo:hi]), np.uint8); ok = np.ones(len(a) - len(pat), bool)
    for i, p in enumerate(pat):
        if p is not None: ok &= a[i:i + len(ok)] == p
    return [int(x) + lo for x in np.flatnonzero(ok)]
_cache = {}
def images():
    if not _cache:
        for k in ('d2', 'do'):
            x64.load(k); _cache[k] = (x64.IMG, x64.TX)
    return _cache
def twin(rva, want=48):
    im = images(); d2, tx = im['d2']; do, tx2 = im['do']
    for w in (want, 96, 160, 260):
        pat = pattern(d2, rva, w); r = search(do, tx2[0], tx2[1], pat)
        if len(r) <= 1: return r, pat
    return r, pat
if __name__ == '__main__':
    for a in sys.argv[1:]:
        rva = int(a, 16); r, pat = twin(rva); im = images()
        print('%x -> %s   %s' % (rva, ' '.join('%x' % x for x in r[:6]) or 'NOT FOUND', bytes(im['d2'][0][rva:rva + 12]).hex()))
