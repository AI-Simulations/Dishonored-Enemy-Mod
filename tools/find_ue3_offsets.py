import struct
import sys
from pathlib import Path

DEFAULT_EXE = Path(r"E:\Dishonored - Complete Collection\Dishonored\Binaries\Win32\Dishonored.exe")


def load_pe(path: Path):
    data = path.read_bytes()
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    mach, nsec, ts, _, _, opt_sz, _ = struct.unpack_from("<HHIIIHH", data, pe_off + 4)
    img_base = struct.unpack_from("<I", data, pe_off + 24 + 28)[0]
    secs = []
    sec_off = pe_off + 24 + opt_sz
    for i in range(nsec):
        name, vsz, va, rsz, rptr = struct.unpack_from("<8sIIII", data, sec_off + i * 40)
        secs.append((name.split(b"\x00", 1)[0].decode("latin1"), va, vsz, rptr, rsz))
    return data, img_base, ts, secs


def va2off(va, img_base, secs):
    rva = va - img_base
    for _, sva, vsz, rptr, rsz in secs:
        if sva <= rva < sva + max(vsz, rsz):
            return rptr + (rva - sva)
    return None


def off2va(off, img_base, secs):
    for _, sva, vsz, rptr, rsz in secs:
        if rptr <= off < rptr + rsz:
            return img_base + sva + (off - rptr)
    return None


def find_pattern(data: bytes, pattern: bytes, mask: bytes):
    hits = []
    plen = len(pattern)
    first = pattern[0]
    start = 0
    while True:
        idx = data.find(bytes([first]), start)
        if idx < 0 or idx + plen > len(data):
            break
        ok = True
        for i in range(1, plen):
            if mask[i] == 1 and data[idx + i] != pattern[i]:
                ok = False
                break
        if ok:
            hits.append(idx)
        start = idx + 1
    return hits


def main() -> int:
    exe = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_EXE
    data, img_base, ts, secs = load_pe(exe)
    print(f"EXE: {exe.name} base={hex(img_base)} ts={hex(ts)} size={len(data)}")

    # 1. Inspect FName::StaticInit around ByteProperty reference (0x43b16f)
    # Standard UE3 GNames pattern: A1 ?? ?? ?? ?? 8B 04 ?? 8B 40 0C  or  8B 0D ?? ?? ?? ?? 83 3C ?? 00
    gnames_pat = bytes([0x8B, 0x0D, 0, 0, 0, 0, 0x83, 0x3C])
    gnames_mask = bytes([1, 1, 0, 0, 0, 0, 1, 1])
    gn_hits = find_pattern(data, gnames_pat, gnames_mask)
    gn_candidates = {}
    for off in gn_hits:
        va = off2va(off, img_base, secs)
        if va and 0x401000 <= va < 0xF93000:
            addr = struct.unpack_from("<I", data, off + 2)[0]
            if 0x125D000 <= addr < 0x1478000:
                gn_candidates[addr] = gn_candidates.get(addr, 0) + 1
    print("Top GNames/GObjects TArray data-ptr candidates (8B 0D [addr] 83 3C):")
    for addr, cnt in sorted(gn_candidates.items(), key=lambda kv: -kv[1])[:8]:
        print(f"  {hex(addr)} (rva {hex(addr - img_base)}): {cnt} refs")

    # 2. Check UObject::GObjObjects pattern: A1 [addr] 8B 04 ?? or 8B 15 [addr] 8B 04 ??
    gobj_pat = bytes([0xA1, 0, 0, 0, 0, 0x8B, 0x04])
    gobj_mask = bytes([1, 0, 0, 0, 0, 1, 1])
    go_candidates = {}
    for off in find_pattern(data, gobj_pat, gobj_mask):
        va = off2va(off, img_base, secs)
        if va and 0x401000 <= va < 0xF93000:
            addr = struct.unpack_from("<I", data, off + 1)[0]
            if 0x125D000 <= addr < 0x1478000:
                go_candidates[addr] = go_candidates.get(addr, 0) + 1
    print("Top A1 [addr] 8B 04 candidates:")
    for addr, cnt in sorted(go_candidates.items(), key=lambda kv: -kv[1])[:8]:
        print(f"  {hex(addr)} (rva {hex(addr - img_base)}): {cnt} refs")

    # 3. Inspect UObject::ProcessEvent signature:
    # Standard UE3 x86 ProcessEvent prologue: 55 8B EC 6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 83 EC ?? 53 56 57 A1 ?? ?? ?? ?? 33 C5 50 8D 45 F4 64 A3 00 00 00 00 8B F1
    # Also check ProcessEvent via UObject vtable or function checking FunctionFlags (0x400 / FUNC_Native)
    pe_pat = bytes([0x74, 0x00, 0x83, 0xC0, 0x07])  # placeholder; search for F7 46 ?? 00 04 00 00 (FUNC_Native = 0x400)
    fn_pat = bytes([0xF7, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00])
    # Search for test [reg+off], 0x400 (0x00000400) near Accessed None (0x45e475)
    an_off = va2off(0x45E475, img_base, secs)
    if an_off:
        chunk = data[an_off - 0x400 : an_off + 0x400]
        print(f"Accessed None at VA 0x45e475 (file off {hex(an_off)}); nearby 0x400 tests:", chunk.count(b"\x00\x04\x00\x00"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
