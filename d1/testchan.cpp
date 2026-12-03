// Test channel, only active when DISHMOD_TEST_DIR is set (tools/hidden_run.py): runs lines of cmd.txt on the game thread and takes pictures.
#include "ue.h"
#include "gfx.h"
#include "mod.h"
#include <d3d9.h>
#include <cstdio>
#include <sstream>
static std::string gDir, gShot;
static void** gSlot; using PresentFn = HRESULT(WINAPI*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*); static PresentFn oPresent;
static std::string Val(UObject* p, uint8_t* a, int depth) {
    std::string t = ue::Class(p); char b[256];
    if (t == "FloatProperty") { sprintf_s(b, "%g", *(float*)a); return b; }
    if (t == "IntProperty") { sprintf_s(b, "%d", *(int*)a); return b; }
    if (t == "ByteProperty") { sprintf_s(b, "%d", *a); return b; }
    if (t == "BoolProperty") return *(uint32_t*)a & p->at<uint32_t>(0x6c) ? "true" : "false";
    if (t == "NameProperty") return "'" + ue::Str(*(FName*)a) + "'";
    if (t == "StrProperty") return "\"" + ue::A(*(FString*)a) + "\"";
    if (t == "ArrayProperty") {
        auto& r = *(TArray<uint8_t>*)a; sprintf_s(b, "[%d]", r.count); std::string s = b; UObject* in = p->at<UObject*>(0x6c);
        if (in && depth < 3) { int e = in->at<int>(0x40); for (int i = 0; i < r.count && i < 24; ++i) s += " " + Val(in, r.data + i * e, depth + 1); }
        return s;
    }
    if (t == "StructProperty") {
        std::string s = "{"; UObject* st = p->at<UObject*>(0x6c);
        if (st && depth < 3) for (UObject* f = st->at<UObject*>(0x48); f; f = f->at<UObject*>(0x38)) s += ue::Name(f) + "=" + Val(f, a + f->at<int>(0x5c), depth + 1) + " ";
        return s + "}";
    }
    if (t == "ObjectProperty" || t == "ClassProperty" || t == "ComponentProperty") { UObject* o = *(UObject**)a; if (!o) return "None"; sprintf_s(b, "@%p ", o); return b + ue::Class(o) + " " + ue::Full(o); }
    return t;
}
static UObject* Obj(const std::string& s) {
    if (s[0] == '@') return (UObject*)strtoul(s.c_str() + 1, nullptr, 16);
    if (s == "pc") return ue::First(ue::Cls("DishonoredPlayerController"));
    if (s == "pawn") return mod::Player();
    if (s[0] == '*') return ue::First(ue::Cls(s.c_str() + 1));
    if (s.compare(0, 9, "Default__") == 0) return ue::Default(s.c_str() + 9);
    return ue::Find(s.c_str());
}
static std::string ValG(gfx::Value& v) {
    char b[64]; switch (v.kind()) { case 2: return v.b ? "true" : "false"; case 3: sprintf_s(b, "%g", v.num); return b; case 4: return v.str ? v.str : ""; case 5: { std::string s; for (const wchar_t* p = v.wstr; p && *p; ++p) s += static_cast<char>(*p); return s; } default: sprintf_s(b, "type%x", v.type); return b; }
}
static __declspec(noinline) uint32_t RawCall(uint32_t fn, uint32_t self, uint32_t* pa, int sz) {
    uint32_t rv, spv;
    __asm { mov spv, esp
            sub esp, sz
            mov edi, esp
            mov esi, pa
            mov ecx, sz
            rep movsb
            mov ecx, self
            mov eax, fn
            call eax
            mov rv, eax
            mov esp, spv }
    return rv;
}
static void Run(const std::string& line) {
    std::istringstream in(line); std::string c, a, b, rest; in >> c >> a >> b; std::getline(in, rest);
    Log("> %s", line.c_str());
    if (c == "objs") { int n = 0; for (UObject* o : ue::All(ue::Cls(a.c_str()))) { if (++n > (b.empty() ? 60 : atoi(b.c_str()))) break; Log("  @%p %s %s", o, ue::Class(o).c_str(), ue::Full(o).c_str()); } Log("  %d", n); }
    else if (c == "props") { UObject* o = Obj(a); if (!o) { Log("  no object"); return; }
        Log("  %s %s", ue::Class(o).c_str(), ue::Full(o).c_str());
        for (UObject* k = o->cls; k; k = k->at<UObject*>(0x44)) for (UObject* f = k->at<UObject*>(0x48); f; f = f->at<UObject*>(0x38)) {
            std::string cn = ue::Class(f); if (cn.size() < 8 || cn.compare(cn.size() - 8, 8, "Property")) continue;
            if (!b.empty() && ue::Name(f).find(b) == std::string::npos) continue;
            for (int i = 0; i < f->at<int>(0x3c) && i < 8; ++i) Log("    +%x %s = %.1800s", f->at<int>(0x5c), ue::Name(f).c_str(), Val(f, &o->at<uint8_t>(f->at<int>(0x5c) + i * f->at<int>(0x40)), 0).c_str());
        } }
    else if (c == "set") { UObject* o = Obj(a); UObject* p = o ? ue::Prop(o->cls, b.c_str()) : nullptr; if (!p) { Log("  no property"); return; }
        uint8_t* d = &o->at<uint8_t>(p->at<int>(0x5c)); std::string t = ue::Class(p), v = rest.empty() ? "" : rest.substr(1);
        if (t == "FloatProperty") *(float*)d = (float)atof(v.c_str()); else if (t == "IntProperty") *(int*)d = atoi(v.c_str()); else if (t == "ByteProperty") *d = (uint8_t)atoi(v.c_str());
        else if (t == "BoolProperty") ue::SetBool(o, b.c_str(), v == "1"); else if (t == "ObjectProperty") *(UObject**)d = Obj(v); Log("  %s", Val(p, d, 0).c_str()); }
    else if (c == "call") { UObject* o = Obj(a); UObject* f = o ? ue::Func(o->cls, b.c_str()) : nullptr; if (!f) { Log("  no function"); return; }
        uint8_t parms[512] = {}; std::vector<std::wstring> keep; keep.reserve(16); std::istringstream ai(rest); std::string v;
        for (UObject* p = f->at<UObject*>(0x48); p; p = p->at<UObject*>(0x38)) { uint32_t fl = p->at<uint32_t>(0x44); if (!(fl & 0x80) || fl & 0x400) continue;
            std::string t = ue::Class(p); uint8_t* d = parms + p->at<int>(0x5c);
            if (t == "StructProperty") { for (int i = 0; i < p->at<int>(0x40) / 4; ++i) if (ai >> v) { if (v.find('.') != std::string::npos) ((float*)d)[i] = (float)atof(v.c_str()); else ((int*)d)[i] = atoi(v.c_str()); } continue; }
            if (!(ai >> v)) break;
            if (t == "FloatProperty") *(float*)d = (float)atof(v.c_str()); else if (t == "IntProperty" || t == "BoolProperty") *(int*)d = atoi(v.c_str()); else if (t == "ByteProperty") *d = (uint8_t)atoi(v.c_str());
            else if (t == "NameProperty") *(FName*)d = ue::MakeName(v.c_str()); else if (t == "StrProperty") { keep.push_back(ue::W(v)); *(FString*)d = ue::Wide(keep.back().c_str()); }
            else *(UObject**)d = v == "0" ? nullptr : Obj(v); }
        ue::Process(o, f, parms);
        for (UObject* p = f->at<UObject*>(0x48); p; p = p->at<UObject*>(0x38)) if (p->at<uint32_t>(0x44) & 0x500) Log("  %s -> %.1500s", ue::Name(p).c_str(), Val(p, parms + p->at<int>(0x5c), 0).c_str()); }
    else if (c == "keydown" || c == "keyup") { int k = strtol(a.c_str(), nullptr, 0); UINT sc = MapVirtualKeyW(k, 0); PostMessageW(mod::Window(), c == "keydown" ? WM_KEYDOWN : WM_KEYUP, k, (c == "keydown" ? 1 : 0xC0000001) | sc << 16); }
    else if (c == "near") { float x = static_cast<float>(atof(a.c_str())), y = static_cast<float>(atof(b.c_str())), z, r; if (sscanf(rest.c_str(), "%f %f", &z, &r) == 2) { int n = 0; for (UObject* o : ue::All(ue::Cls("Actor"))) { if (o->flags[0] & 0x200) continue; Vec l = o->at<Vec>(0xc4); float d = sqrtf((l.x - x) * (l.x - x) + (l.y - y) * (l.y - y) + (l.z - z) * (l.z - z)); if (d < r && n++ < 60) Log("  %5.0f %s", d, ue::Full(o).c_str()); } } }
    else if (c == "key") { HWND w = mod::Window(); int k = strtol(a.c_str(), nullptr, 0); UINT sc = MapVirtualKeyW(k, 0); PostMessageW(w, WM_KEYDOWN, k, 1 | sc << 16); PostMessageW(w, WM_KEYUP, k, 0xC0000001 | sc << 16); }
    else if (c == "click") { HWND w = mod::Window(); int x = atoi(a.c_str()), y = atoi(b.c_str()); LPARAM p = MAKELPARAM(x, y); POINT pt = {x, y}; ClientToScreen(w, &pt); SetCursorPos(pt.x, pt.y); PostMessageW(w, WM_MOUSEMOVE, 0, p); Sleep(60); PostMessageW(w, WM_LBUTTONDOWN, MK_LBUTTON, p); PostMessageW(w, WM_LBUTTONUP, 0, p); }
    else if (c == "menu") mod::MenuTest(a, atoi(b.c_str()), static_cast<float>(atof(rest.c_str())));
    else if (c == "peek") { uint32_t p = strtoul(a.c_str() + (a[0] == '@'), nullptr, 16); for (int i = 0; i < 3 && p; ++i) { Log("  %08x -> %08x", p, *(uint32_t*)p); if (b.empty()) break; p = *(uint32_t*)p + strtoul(b.c_str(), nullptr, 16); } }
    else if (c == "text") { std::string t = line.substr(5); for (char ch : t) SendMessageW(mod::Window(), WM_CHAR, ch, 1); }
    else if (c == "gget") { UObject* m = Obj(a); gfx::Value v; bool ok = gfx::Get(m, b.c_str(), &v); Log("  %d %s", ok, ValG(v).c_str()); }
    else if (c == "gkey") { gfx::Value in; std::wstring k = ue::W(b); bool ok = gfx::Get(Obj(a), "_root.inputs", &in);  // the movie's own key handler: press and release (up down left right A B X Y Start ...)
        for (bool down : {true, false}) { gfx::Value args[2] = {gfx::Value(k.c_str()), gfx::Value(down)}; ok = in.Invoke("InputDelegate", args, 2) && ok; } Log("  gkey %s %d", b.c_str(), ok); }
    else if (c == "ginv") { std::string fn; std::istringstream r(rest); r >> fn; gfx::Value args[6]; int n = 0; std::string s; while (n < 6 && r >> s) { args[n].type = 3; args[n].num = atof(s.c_str()); ++n; } gfx::Value o; bool g = gfx::Get(Obj(a), b.c_str(), &o); Log("  get %d type %x invoke %d", g, o.type, o.Invoke(fn.c_str(), args, n)); }
    else if (c == "npc") { UObject* t = mod::LoadTweaks(b.c_str(), a.c_str()); UObject* me = mod::Player(); Vec l = me->at<Vec>(0xc4); float x = 300, y = 0, z = 50; sscanf(rest.c_str(), "%f %f %f", &x, &y, &z); l.x += x; l.y += y; l.z += z; UObject* p = mod::SpawnNpc(t, l, Rot()); Log("  tweaks %p pawn %p", t, p); }
    else if (c == "reload") { UnhookAll(); if (oPresent) { DWORD p; VirtualProtect(gSlot, 4, PAGE_READWRITE, &p); *gSlot = (void*)oPresent; VirtualProtect(gSlot, 4, p, &p); } mod::Detach(); SetEnvironmentVariableA("DISHMOD_RELOADED", "1"); HMODULE m = LoadLibraryA(a.c_str()); Log("  reloaded %p", m); gDir.clear(); }
    else if (c == "native") { // native addr this|- args: numbers, 1.5, L:text, V:x,y,z, @obj or object
        std::vector<std::wstring> ws; ws.reserve(8); std::vector<Vec> vs; vs.reserve(8); uint32_t ar[10] = {}; int n = 0; std::istringstream r(rest); std::string v;
        while (n < 10 && r >> v) { if (v.compare(0, 2, "L:") == 0) { ws.push_back(ue::W(v.substr(2))); ar[n] = (uint32_t)ws.back().c_str(); } else if (v.compare(0, 2, "V:") == 0) { Vec q; sscanf(v.c_str() + 2, "%f,%f,%f", &q.x, &q.y, &q.z); vs.push_back(q); ar[n] = (uint32_t)&vs.back(); }
            else if (isdigit((uint8_t)v[0]) || v[0] == '-') { if (v.find('.') != std::string::npos) *(float*)&ar[n] = (float)atof(v.c_str()); else ar[n] = strtoul(v.c_str(), nullptr, 0); } else ar[n] = (uint32_t)Obj(v); ++n; }
        uint32_t fn = strtoul(a.c_str(), nullptr, 16), self = b == "-" ? 0 : (uint32_t)Obj(b), rv; int sz = n * 4;
        rv = RawCall(fn, self, ar, sz);
        UObject* o = (UObject*)rv; Log("  ret %08x", rv); if (ue::Alive(o)) Log("  %s %s", ue::Class(o).c_str(), ue::Full(o).c_str()); }
    else if (c == "cc") { std::wstring w = ue::W(line.substr(3)); struct { FString c; int log; FString ret; } p = {ue::Wide(w.c_str()), 0, {}}; ue::Call(mod::Controller(), "ConsoleCommand", &p); Log("  %s", ue::A(p.ret).c_str()); }
    else if (c == "state") { UObject* pc = mod::Controller(); UObject* p = mod::Player(); FName s1 = {}, s2 = {}; if (pc) ue::Call(pc, "GetStateName", &s1); if (p) ue::Call(p, "GetStateName", &s2); Log("  wnd %p open %d ingame %d player %s pcstate %s pawnstate %s phys %d base %s", mod::Window(), mod::ConsoleOpen(), mod::InGame(), ue::Full(p).c_str(), ue::Str(s1).c_str(), ue::Str(s2).c_str(), p ? p->at<uint8_t>(0x104) : -1, p ? ue::Full(ue::Get<UObject*>(p, "Base")).c_str() : ""); }
    else if (c == "trace") mod::gTrace = atoi(a.c_str());
    else if (c == "con") mod::Exec(line.substr(4));
    else if (c == "sb") mod::SandboxTest(line.substr(3));
    else if (c == "shot") gShot = gDir + "\\" + a + ".bmp";
    else if (c == "host") {  // host <movie player class> <package> <SwfMovie path>: a second movie, started like the game's own
        UObject* swf = rest[0] == '@' ? Obj(rest) : mod::LoadTweaks(b.c_str(), rest.c_str()); UObject* m = mod::NewObject(ue::Cls(a.c_str()), mod::Controller()); struct { int paused, ret; } p = {0, 0};
        if (m && swf) { ue::Set(m, "MovieInfo", swf); ue::Call(m, "Start", &p); }
        gfx::Value v; Log("  host @%p swf %p start %d options %d", m, swf, p.ret, m && gfx::Get(m, "_root.optionsMenu_mc", &v)); }
    else if (c == "uipaths") { for (UObject* u : ue::All(ue::Cls("DisGlobalUIManager"))) { if (u->flags[0] & 0x200) continue;
        auto set = [](uint8_t* s) { Log("  filter %s pause %s %s", ue::A(*(FString*)s).c_str(), ue::A(*(FString*)(s + 0x78)).c_str(), ue::A(*(FString*)(s + 0x84)).c_str()); };
        set(reinterpret_cast<uint8_t*>(u) + 0x3c); TArray<uint8_t>& d = u->at<TArray<uint8_t>>(0xdc); for (int i = 0; i < d.count; ++i) set(d.data + i * 0xa0);
        Log("  mainmenu %s pause %s", ue::Full(u->at<UObject*>(0x2d8)).c_str(), ue::Full(u->at<UObject*>(0x2ec)).c_str()); } }
    else if (c == "pos") { UObject* p = mod::Player(); Vec& l = p->at<Vec>(0xc4); Rot& r = p->at<Rot>(0xd0); Log("  %g %g %g rot %d %d map %s", l.x, l.y, l.z, r.pitch, r.yaw, mod::Map().c_str()); }
    else Log("  unknown command");
}
static LONG WINAPI Veh(EXCEPTION_POINTERS* e) {
    DWORD code = e->ExceptionRecord->ExceptionCode; static int n; if ((code != 0xC0000005 && code != 0xC0000094 && code != 0xC000001D) || ++n > 6) return EXCEPTION_CONTINUE_SEARCH;
    std::string s; char b[16]; DWORD* sp = (DWORD*)e->ContextRecord->Esp; int k = 0;
    for (int i = 0; i < 1500 && k < 40; ++i) { if (IsBadReadPtr(sp + i, 4)) break; DWORD v = sp[i]; if (v > 0x401000 && v < 0xf93000 && (((uint8_t*)v)[-5] == 0xE8 || ((uint8_t*)v)[-2] == 0xFF || ((uint8_t*)v)[-3] == 0xFF || ((uint8_t*)v)[-6] == 0xFF)) { sprintf_s(b, " %x", v); s += b; ++k; } }
    Log("EXCEPTION %08x at %08x ecx %08x esi %08x addr %08x mod %p:%s", code, e->ContextRecord->Eip, e->ContextRecord->Ecx, e->ContextRecord->Esi, (DWORD)e->ExceptionRecord->ExceptionInformation[1], GetModuleHandleA(nullptr), s.c_str());
    return EXCEPTION_CONTINUE_SEARCH;
}
static void Safe2(const std::string* s) { __try { Run(*s); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("  CRASHED in command"); } }
static void Safe(const std::string& s) { Safe2(&s); }
namespace test {
bool On() { return !gDir.empty(); }
static void HookPresent();
void Tick() {
    if (gDir.empty()) return;
    static int n; if (!n) HookPresent(); if (++n % 5) return;
    std::string p = gDir + "\\cmd.txt", q = gDir + "\\cmd.run"; if (!MoveFileExA(p.c_str(), q.c_str(), MOVEFILE_REPLACE_EXISTING)) return;
    FILE* f = _fsopen(q.c_str(), "r", 0x40); if (!f) return; char l[2048]; std::vector<std::string> ls; while (fgets(l, sizeof l, f)) { std::string s = l; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); if (!s.empty()) ls.push_back(s); } fclose(f);
    for (auto& s : ls) Safe(s);
}
static void Shoot(IDirect3DDevice9* d) {
    if (gShot.empty()) return; std::string out; out.swap(gShot);
    IDirect3DSurface9 *bb = nullptr, *sys = nullptr; D3DSURFACE_DESC s;
    if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return; bb->GetDesc(&s);
    IDirect3DSurface9* res = nullptr; d->CreateRenderTarget(s.Width, s.Height, s.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &res, nullptr); d->StretchRect(bb, nullptr, res, nullptr, D3DTEXF_NONE);
    if (SUCCEEDED(d->CreateOffscreenPlainSurface(s.Width, s.Height, s.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) && SUCCEEDED(d->GetRenderTargetData(res, sys))) {
        D3DLOCKED_RECT r; if (SUCCEEDED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
            FILE* f = _fsopen(out.c_str(), "wb", 0x20); BITMAPFILEHEADER h = {}; BITMAPINFOHEADER i = {sizeof i, (LONG)s.Width, -(LONG)s.Height, 1, 32}; h.bfType = 0x4d42; h.bfOffBits = 54; h.bfSize = 54 + s.Width * s.Height * 4;
            if (f) { fwrite(&h, 14, 1, f); fwrite(&i, 40, 1, f); for (UINT y = 0; y < s.Height; ++y) fwrite((char*)r.pBits + y * r.Pitch, 4, s.Width, f); fclose(f); Log("shot %s", out.c_str()); } sys->UnlockRect(); } }
    if (sys) sys->Release(); if (res) res->Release(); bb->Release();
}

static HRESULT WINAPI MyPresent(IDirect3DDevice9* d, const RECT* a, const RECT* b, HWND w, const RGNDATA* r) { Shoot(d); return oPresent(d, a, b, w, r); }
static void* Slot(void* obj, int i, void* to) { void** vt = *(void***)obj; void* o = vt[i]; DWORD p; VirtualProtect(vt + i, 4, PAGE_READWRITE, &p); vt[i] = to; VirtualProtect(vt + i, 4, p, &p); return o; }
// DXVK devices share one vtable: patch Present through a throwaway device.
static void HookPresent() {
    HMODULE m = GetModuleHandleA("d3d9.dll"); auto create = m ? (IDirect3D9*(WINAPI*)(UINT))GetProcAddress(m, "Direct3DCreate9") : nullptr; if (!create) { Log("no d3d9"); return; }
    IDirect3D9* d = create(32); D3DPRESENT_PARAMETERS p = {}; p.Windowed = TRUE; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.BackBufferWidth = p.BackBufferHeight = 16; p.hDeviceWindow = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, nullptr, nullptr);
    IDirect3DDevice9* dev = nullptr; HRESULT h = d->CreateDevice(0, D3DDEVTYPE_HAL, p.hDeviceWindow, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &dev);
    Log("test device %08x", h); if (dev) { gSlot = *(void***)dev + 17; oPresent = (PresentFn)Slot(dev, 17, (void*)MyPresent); dev->Release(); } d->Release();
}
// Test runs only: the game on the hidden desktop must never clip or move the user's mouse.
static void FreeMouse() {
    HMODULE u = GetModuleHandleA("user32.dll"); if (!u) u = LoadLibraryA("user32.dll");
#ifdef _WIN64
    static const unsigned char clip[] = {0xB8, 1, 0, 0, 0, 0xC3}, pos[] = {0xB8, 1, 0, 0, 0, 0xC3};
#else
    static const unsigned char clip[] = {0xB8, 1, 0, 0, 0, 0xC2, 4, 0}, pos[] = {0xB8, 1, 0, 0, 0, 0xC2, 8, 0};
#endif
    struct { const char* fn; const unsigned char* b; size_t n; } p[] = {{"ClipCursor", clip, sizeof clip}, {"SetCursorPos", pos, sizeof pos}};
    for (auto& x : p) { void* f = (void*)GetProcAddress(u, x.fn); DWORD old; if (f && VirtualProtect(f, x.n, PAGE_EXECUTE_READWRITE, &old)) { memcpy(f, x.b, x.n); VirtualProtect(f, x.n, old, &old); } }
    ClipCursor(nullptr);
}
void Attach() { char b[260]; if (GetEnvironmentVariableA("DISHMOD_TEST_DIR", b, sizeof b)) { gDir = b; AddVectoredExceptionHandler(0, Veh); FreeMouse(); } }
}
