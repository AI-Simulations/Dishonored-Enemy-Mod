// Test channel, only active when VOIDMOD_TEST_DIR is set (tools/hidden_run_void.py).
// Lines of cmd.txt: "<id> <command> <args>"; answers go to out.txt as "<id>|text" and end with "<id>|.".
#include "mod.h"
#include <cstdio>
#include <sstream>
#include <map>
#include <d3d11.h>
#include <dxgi.h>
#include <tlhelp32.h>
#include <xinput.h>
namespace probe {
using namespace eng;
static void Modes(char* out, size_t n) {
    uintptr_t rs = Sym("renderSystem"); int lw = 0, lh = 0; size_t at = 0; out[0] = 0; if (!rs) return;
    __try { for (int k = 0; k < 600 && at + 40 < n; ++k) { int w = 0, h = 0, hz = -1; reinterpret_cast<void (*)(void*, int, int*, int*, int*)>(At<void**>(reinterpret_cast<void*>(rs), 0)[0x298 / 8])(reinterpret_cast<void*>(rs), k, &w, &h, &hz); if (!w) break;
        if (w != lw || h != lh) { at += sprintf_s(out + at, n - at, " %d:%dx%d", k, w, h); lw = w; lh = h; } } } __except (1) { strcpy_s(out, n, " failed"); }
}
static std::string gDir; static FILE* gOut; static std::string gId;
static void Say(const char* fmt, ...) { char b[4096]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); b[sizeof b - 1] = 0; fprintf(gOut, "%s|%s\n", gId.c_str(), b); }
static uintptr_t Addr(const std::string& s) { if (s.empty()) return 0; if (s[0] == '+') return gBase + strtoull(s.c_str() + 1, nullptr, 16); return strtoull(s.c_str(), nullptr, 16); }
struct Call { uintptr_t fn, a[6], r; DWORD code; };
static uintptr_t DoCall(void* v) {
    Call* c = static_cast<Call*>(v);
    __try { c->r = reinterpret_cast<uintptr_t (*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t)>(c->fn)(c->a[0], c->a[1], c->a[2], c->a[3], c->a[4], c->a[5]); } __except (EXCEPTION_EXECUTE_HANDLER) { c->code = GetExceptionCode(); }
    return 0;
}
static void Find(const std::vector<uint8_t>& pat, uintptr_t lo, uintptr_t hi, int max, bool priv) {
    MEMORY_BASIC_INFORMATION m; uintptr_t p = lo; int n = 0;
    while (p < hi && VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof m)) {
        uintptr_t b = reinterpret_cast<uintptr_t>(m.BaseAddress), e = b + m.RegionSize;
        if (m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && (m.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY)) && (!priv || m.Type == MEM_PRIVATE)) {
            for (uintptr_t q = b > p ? b : p; q + pat.size() <= e && q < hi; q += 8) if (!memcmp(reinterpret_cast<void*>(q), pat.data(), pat.size())) { Say("%llx", q); if (++n >= max) return; }
        }
        p = e;
    }
}
static std::string gCap; static size_t gCapMax = 3500; static bool gCapOn; static FILE* gPrints; static long gPrintBytes; static CRITICAL_SECTION gPrintLock;
// Everything the engine prints goes to prints.log (the retail build throws it away); a command's output is also kept.
static void Cap(const char* s) {
    EnterCriticalSection(&gPrintLock);
    if (gCapOn && OnMainThread() && gCap.size() < gCapMax) gCap += s;
    if (gPrints && gPrintBytes < (6 << 20)) { gPrintBytes += static_cast<long>(strlen(s)); fputs(s, gPrints); if (gPrintBytes < 400000) fflush(gPrints); }
    LeaveCriticalSection(&gPrintLock);
}
// A command runs with the next command buffer: wait until its output has stopped growing.
static void WaitPrints(DWORD maxMs) {
    size_t last = 0; DWORD quiet = 0;
    for (DWORD t = 0; t < maxMs && quiet < 350; t += 50) { Sleep(50); size_t n = gCap.size(); if (n != last) { last = n; quiet = 0; } else if (n) quiet += 50; }
}
// --- pictures of the game's back buffer (found by its vtable, nothing is hooked) ---
static IDXGISwapChain* gChain;
static bool TryChain(void* p, HWND wnd) {
    __try { IDXGISwapChain* c = static_cast<IDXGISwapChain*>(p); DXGI_SWAP_CHAIN_DESC d; if (SUCCEEDED(c->GetDesc(&d)) && d.OutputWindow == wnd) { gChain = c; return true; } } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
static void FindChain() {
    HWND wnd = Window(); if (!wnd) return;
    WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"VoidModShot"; wc.hInstance = GetModuleHandleW(nullptr); RegisterClassW(&wc);
    HWND tmp = CreateWindowW(L"VoidModShot", L"", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    DXGI_SWAP_CHAIN_DESC d = {}; d.BufferCount = 1; d.BufferDesc.Width = d.BufferDesc.Height = 64; d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.OutputWindow = tmp; d.SampleDesc.Count = 1; d.Windowed = TRUE;
    IDXGISwapChain* sc = nullptr; ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr;
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d, &sc, &dev, nullptr, &ctx))) { Log("no probe swap chain"); if (tmp) DestroyWindow(tmp); return; }
    uintptr_t vt = *reinterpret_cast<uintptr_t*>(sc); sc->Release(); ctx->Release(); dev->Release(); DestroyWindow(tmp);
    MEMORY_BASIC_INFORMATION m; uintptr_t p = 0x10000; int seen = 0;
    while (!gChain && VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof m)) {
        uintptr_t b = reinterpret_cast<uintptr_t>(m.BaseAddress), e = b + m.RegionSize;
        if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE && m.Protect == PAGE_READWRITE)
            for (uintptr_t q = b; q + 8 <= e; q += 8) if (*reinterpret_cast<uintptr_t*>(q) == vt) { ++seen; if (TryChain(reinterpret_cast<void*>(q), wnd)) break; }
        p = e;
    }
    Log("swap chain %p (vtable %llx, %d candidates)", gChain, vt, seen);
}
static uintptr_t Shot(void* v) {
    const char* path = static_cast<const char*>(v); if (!gChain) return 1;
    ID3D11Texture2D *bb = nullptr, *st = nullptr; ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr; uintptr_t r = 2;
    if (FAILED(gChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&bb)))) return 2;
    bb->GetDevice(&dev); dev->GetImmediateContext(&ctx);
    ID3D10Multithread* mt = nullptr; if (SUCCEEDED(ctx->QueryInterface(__uuidof(ID3D10Multithread), reinterpret_cast<void**>(&mt)))) { mt->SetMultithreadProtected(TRUE); mt->Enter(); }
    D3D11_TEXTURE2D_DESC d; bb->GetDesc(&d); D3D11_TEXTURE2D_DESC s = d; s.Usage = D3D11_USAGE_STAGING; s.BindFlags = 0; s.CPUAccessFlags = D3D11_CPU_ACCESS_READ; s.MiscFlags = 0; s.SampleDesc.Count = 1;
    if (SUCCEEDED(dev->CreateTexture2D(&s, nullptr, &st))) {
        if (d.SampleDesc.Count > 1) ctx->ResolveSubresource(st, 0, bb, 0, d.Format); else ctx->CopyResource(st, bb);
        D3D11_MAPPED_SUBRESOURCE map;
        if (SUCCEEDED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &map))) {
            BITMAPFILEHEADER h = {}; BITMAPINFOHEADER i = {}; h.bfType = 0x4d42; h.bfOffBits = 54; h.bfSize = 54 + d.Width * d.Height * 3; i.biSize = 40; i.biWidth = d.Width; i.biHeight = -static_cast<LONG>(d.Height); i.biPlanes = 1; i.biBitCount = 24;
            bool bgr = d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, ten = d.Format == DXGI_FORMAT_R10G10B10A2_UNORM;
            if (FILE* f = fopen(path, "wb")) { fwrite(&h, 14, 1, f); fwrite(&i, 40, 1, f); std::vector<uint8_t> row((d.Width * 3 + 3) & ~3u);
                for (UINT y = 0; y < d.Height; ++y) { const uint8_t* src = static_cast<const uint8_t*>(map.pData) + y * map.RowPitch;
                    for (UINT x = 0; x < d.Width; ++x) { uint8_t R, G, B; if (ten) { uint32_t px = *reinterpret_cast<const uint32_t*>(src + x * 4); R = static_cast<uint8_t>((px & 1023) >> 2); G = static_cast<uint8_t>(((px >> 10) & 1023) >> 2); B = static_cast<uint8_t>(((px >> 20) & 1023) >> 2); } else { R = src[x * 4 + (bgr ? 2 : 0)]; G = src[x * 4 + 1]; B = src[x * 4 + (bgr ? 0 : 2)]; } row[x * 3] = B; row[x * 3 + 1] = G; row[x * 3 + 2] = R; }
                    fwrite(row.data(), 1, row.size(), f); }
                fclose(f); r = 0; }
            ctx->Unmap(st, 0);
        }
        st->Release();
    }
    if (mt) { mt->Leave(); mt->Release(); }
    ctx->Release(); dev->Release(); bb->Release(); return r + (static_cast<uintptr_t>(d.Format) << 8);
}
// --- test input: the game reads the pad through XInput and asks Windows which window is in front. On the hidden test
// desktop nothing is in front and nobody can press anything, so both imports of the exe are answered here.
static XINPUT_GAMEPAD gPad; static DWORD gPadUntil, gPadPacket; static DWORD (WINAPI* gRealXInput)(DWORD, XINPUT_STATE*);
static DWORD WINAPI FakeXInput(DWORD user, XINPUT_STATE* s) {
    if (user != 0 || !s) return ERROR_DEVICE_NOT_CONNECTED;
    if (gPadUntil && GetTickCount() > gPadUntil) { gPadUntil = 0; memset(&gPad, 0, sizeof gPad); ++gPadPacket; }
    s->dwPacketNumber = gPadPacket; s->Gamepad = gPad; return ERROR_SUCCESS;
}
static HWND WINAPI FakeForeground() { return Window(); }
// --- test input through DirectInput: the game reads its keyboard and mouse there, and this DLL stands in for dinput8 ---
struct DiEvent { DWORD ofs, data, at; };
static CRITICAL_SECTION gDiLock; static std::vector<DiEvent> gDiQ[2]; static uint8_t gDiKeys[256]; static uint8_t gDiBtn[8]; static volatile long gDiPolls[2];
static void** gDiOrig; static void* gDiCopy[16]; static void** gDevOrig; static void* gDevCopy[32]; static void* gDiDev[2];
static int DevIdx(void* self) { return self == gDiDev[0] ? 0 : self == gDiDev[1] ? 1 : -1; }
static HRESULT STDMETHODCALLTYPE DevOk7(void* self) { reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*)>(gDevOrig[7])(self); return 0; }
static HRESULT STDMETHODCALLTYPE DevOk25(void* self) { reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*)>(gDevOrig[25])(self); return 0; }
static HRESULT STDMETHODCALLTYPE DevCoop(void* self, HWND w, DWORD f) { reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*, HWND, DWORD)>(gDevOrig[13])(self, w, f); return 0; }
static HRESULT STDMETHODCALLTYPE DevState(void* self, DWORD cb, void* data) {
    HRESULT hr = reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*, DWORD, void*)>(gDevOrig[9])(self, cb, data); int d = DevIdx(self);
    if (hr < 0) { if (data) memset(data, 0, cb); hr = 0; }
    if (d == 0 && data && cb >= 256) for (int i = 0; i < 256; ++i) if (gDiKeys[i]) static_cast<uint8_t*>(data)[i] |= 0x80;
    if (d == 1 && data && cb >= 16) for (DWORD i = 0; i < 8 && 12 + i < cb; ++i) if (gDiBtn[i]) static_cast<uint8_t*>(data)[12 + i] |= 0x80;
    return hr;
}
static HRESULT STDMETHODCALLTYPE DevData(void* self, DWORD cb, void* rg, DWORD* inout, DWORD flags) {
    DWORD room = inout ? *inout : 0; int d = DevIdx(self); static DWORD seq = 1000;
    HRESULT hr = reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*, DWORD, void*, DWORD*, DWORD)>(gDevOrig[10])(self, cb, rg, inout, flags);
    if (hr < 0) { if (inout) *inout = 0; hr = 0; }
    if (d < 0 || !rg || !inout || (flags & 1) || cb < 16) return hr;
    InterlockedIncrement(&gDiPolls[d]); EnterCriticalSection(&gDiLock); auto& q = gDiQ[d]; DWORD now = GetTickCount();
    while (*inout < room && !q.empty() && static_cast<int>(now - q.front().at) >= 0) {
        DWORD* o = reinterpret_cast<DWORD*>(static_cast<char*>(rg) + *inout * cb); memset(o, 0, cb); o[0] = q.front().ofs; o[1] = q.front().data; o[2] = now; o[3] = ++seq; ++*inout;
        if (d == 0 && q.front().ofs < 256) gDiKeys[q.front().ofs] = (q.front().data & 0x80) != 0;
        if (d == 1 && q.front().ofs >= 12 && q.front().ofs < 20) gDiBtn[q.front().ofs - 12] = (q.front().data & 0x80) != 0;
        q.erase(q.begin());
    }
    LeaveCriticalSection(&gDiLock); return hr;
}
// On the hidden desktop DirectInput refuses to make devices: a stand-in with nothing behind it takes their place.
static HRESULT STDMETHODCALLTYPE FakeOk(void*) { return 0; }
static HRESULT STDMETHODCALLTYPE FakeState(void* self, DWORD cb, void* data) {
    int d = DevIdx(self); if (data) memset(data, 0, cb);
    if (d == 0 && data && cb >= 256) for (int i = 0; i < 256; ++i) if (gDiKeys[i]) static_cast<uint8_t*>(data)[i] = 0x80;
    if (d == 1 && data && cb >= 16) for (DWORD i = 0; i < 8 && 12 + i < cb; ++i) if (gDiBtn[i]) static_cast<uint8_t*>(data)[12 + i] = 0x80;
    return 0;
}
static HRESULT STDMETHODCALLTYPE FakeData(void* self, DWORD cb, void* rg, DWORD* inout, DWORD flags) {
    DWORD room = inout ? *inout : 0; int d = DevIdx(self); static DWORD seq = 5000; if (inout) *inout = 0;
    if (d < 0 || !rg || !inout || (flags & 1) || cb < 16) return 0;
    InterlockedIncrement(&gDiPolls[d]); EnterCriticalSection(&gDiLock); auto& q = gDiQ[d]; DWORD now = GetTickCount();
    while (*inout < room && !q.empty() && static_cast<int>(now - q.front().at) >= 0) {
        DWORD* o = reinterpret_cast<DWORD*>(static_cast<char*>(rg) + *inout * cb); memset(o, 0, cb); o[0] = q.front().ofs; o[1] = q.front().data; o[2] = now; o[3] = ++seq; ++*inout;
        if (d == 0 && q.front().ofs < 256) gDiKeys[q.front().ofs] = (q.front().data & 0x80) != 0;
        if (d == 1 && q.front().ofs >= 12 && q.front().ofs < 20) gDiBtn[q.front().ofs - 12] = (q.front().data & 0x80) != 0;
        q.erase(q.begin());
    }
    LeaveCriticalSection(&gDiLock); return 0;
}
static void* gFakeVt[32]; static void** gFakeDev[2] = {gFakeVt, gFakeVt};
static HRESULT STDMETHODCALLTYPE DiCreateDevice(void* self, const GUID& g, void** out, void* outer) {
    HRESULT hr = reinterpret_cast<HRESULT (STDMETHODCALLTYPE*)(void*, const GUID&, void**, void*)>(gDiOrig[3])(self, g, out, outer);
    if (hr < 0 && out) {
        static const GUID mouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}}, keyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
        int d = !memcmp(&g, &keyboard, sizeof g) ? 0 : !memcmp(&g, &mouse, sizeof g) ? 1 : -1;
        if (d >= 0) {
            if (!gFakeVt[0]) { for (auto& f : gFakeVt) f = FakeOk; gFakeVt[9] = FakeState; gFakeVt[10] = FakeData; }
            Log("test input: DirectInput gave no %s (%08x), stand-in used", d ? "mouse" : "keyboard", hr); *out = &gFakeDev[d]; gDiDev[d] = *out; return 0;
        }
    }
    static const GUID mouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}}, keyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
    int d = !memcmp(&g, &keyboard, sizeof g) ? 0 : !memcmp(&g, &mouse, sizeof g) ? 1 : -1;
    if (hr >= 0 && out && *out && d >= 0) {
        void*** obj = static_cast<void***>(*out);
        if (!gDevOrig) { gDevOrig = *obj; memcpy(gDevCopy, gDevOrig, sizeof gDevCopy); gDevCopy[7] = DevOk7; gDevCopy[9] = DevState; gDevCopy[10] = DevData; gDevCopy[13] = DevCoop; gDevCopy[25] = DevOk25; }
        if (*obj == gDevOrig) { *obj = gDevCopy; gDiDev[d] = *out; }
        Log("test input: DirectInput %s %p", d ? "mouse" : "keyboard", *out);
    }
    return hr;
}
// The devices the game made before this wrapper saw its DirectInput object: taken from the game's keyboard and mouse objects.
static void AdoptDevices() {
    static const uintptr_t at[2][2] = {{0x340e5b0, 0x340e758}, {0x34f91f0, 0x34f9e28}};   // [game][keyboard, mouse]: the device pointers
    if (!gDiLock.DebugInfo) InitializeCriticalSection(&gDiLock);
    for (int d = 0; d < 2; ++d) {
        if (gDiDev[d]) continue; void* dev = *reinterpret_cast<void**>(gBase + at[eng::gGame == eng::kDoto][d]); if (!dev || !eng::Readable(dev, 8)) continue;
        void*** obj = static_cast<void***>(dev);
        if (!gDevOrig) { gDevOrig = *obj; memcpy(gDevCopy, gDevOrig, sizeof gDevCopy); gDevCopy[7] = DevOk7; gDevCopy[9] = DevState; gDevCopy[10] = DevData; gDevCopy[13] = DevCoop; gDevCopy[25] = DevOk25; }
        if (*obj == gDevOrig) { *obj = gDevCopy; gDiDev[d] = dev; Log("test input: adopted DirectInput %s %p", d ? "mouse" : "keyboard", dev); }
    }
}
void WrapInput(void** di) {   // called for the IDirectInput8 the game creates, test runs only
    if (gDir.empty()) gDir = TestDir();
    if (gDir.empty() || !di || !*di) return;
    void*** obj = static_cast<void***>(*di); Log("test input: DirectInput %p", *di);
    if (!gDiOrig) { InitializeCriticalSection(&gDiLock); gDiOrig = *obj; memcpy(gDiCopy, gDiOrig, sizeof(void*) * 11); gDiCopy[3] = DiCreateDevice; }
    if (*obj == gDiOrig) *obj = gDiCopy;
}
static void DiPush(int dev, DWORD ofs, DWORD data, DWORD delay) { EnterCriticalSection(&gDiLock); gDiQ[dev].push_back({ofs, data, GetTickCount() + delay}); LeaveCriticalSection(&gDiLock); }
// Where every thread of the game is: instruction and the return addresses on its stack that lie in the exe.
static void Threads(DWORD only) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 te = {sizeof te}; DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me || (only && te.th32ThreadID != only)) continue;
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID); if (!h) continue;
        if (SuspendThread(h) != DWORD(-1)) {
            CONTEXT c = {}; c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER; std::string l;
            if (GetThreadContext(h, &c)) {
                char b[64]; sprintf_s(b, "%u rip %llx%s:", te.th32ThreadID, c.Rip >= gBase && c.Rip < gBase + 0x4600000 ? c.Rip - gBase : c.Rip, c.Rip >= gBase && c.Rip < gBase + 0x4600000 ? "(exe)" : ""); l = b;
                for (int i = 0, f = 0; i < 600 && f < 16 && Readable(reinterpret_cast<void*>(c.Rsp + i * 8), 8); ++i) { uintptr_t v = *reinterpret_cast<uintptr_t*>(c.Rsp + i * 8); if (v > gBase + 0x1000 && v < gBase + 0x1c44000) { sprintf_s(b, " %llx", v - gBase); l += b; ++f; } }
            }
            ResumeThread(h); if (only || l.find(" ") != std::string::npos) Say("%s", l.c_str());
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
}
static void Run2(const std::string& line) {
    std::istringstream in(line); std::string c; in >> gId >> c; std::vector<std::string> a; std::string w; while (in >> w) a.push_back(w);
    auto arg = [&](size_t i) { return i < a.size() ? a[i] : std::string(); };
    {
        if (c == "r") { uintptr_t p = Addr(arg(0)); size_t n = strtoul(arg(1).c_str(), nullptr, 0); if (!Readable(reinterpret_cast<void*>(p), n)) Say("unreadable"); else { std::string h; for (size_t i = 0; i < n; ++i) { char b[4]; sprintf_s(b, "%02x", At<uint8_t>(reinterpret_cast<void*>(p), i)); h += b; if (h.size() >= 4000) { Say("%s", h.c_str()); h.clear(); } } Say("%s", h.c_str()); } }
        else if (c == "s") { uintptr_t p = Addr(arg(0)); if (!Readable(reinterpret_cast<void*>(p), 1)) Say("unreadable"); else { char b[512]; size_t i = 0; for (; i < 500 && Readable(reinterpret_cast<void*>(p + i), 1) && At<char>(reinterpret_cast<void*>(p), i); ++i) b[i] = At<char>(reinterpret_cast<void*>(p), i); b[i] = 0; Say("%s", b); } }
        else if (c == "w") { uintptr_t p = Addr(arg(0)); std::string h = arg(1); DWORD old; size_t n = h.size() / 2; if (!Readable(reinterpret_cast<void*>(p), n)) Say("unreadable"); else { VirtualProtect(reinterpret_cast<void*>(p), n, PAGE_EXECUTE_READWRITE, &old); for (size_t i = 0; i < n; ++i) At<uint8_t>(reinterpret_cast<void*>(p), i) = static_cast<uint8_t>(strtoul(h.substr(i * 2, 2).c_str(), nullptr, 16)); VirtualProtect(reinterpret_cast<void*>(p), n, old, &old); Say("ok"); } }
        else if (c == "call" || c == "callt") { Call k = {}; k.fn = Addr(arg(0)); for (size_t i = 0; i < 6; ++i) k.a[i] = Addr(arg(i + 1)); if (c == "call") OnMain(DoCall, &k); else DoCall(&k); if (k.code) Say("exception %08x", k.code); else Say("%llx", k.r); }
        else if (c == "alloc") { size_t n = strtoul(arg(0).c_str(), nullptr, 0); void* p = VirtualAlloc(nullptr, n ? n : 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); Say("%llx", reinterpret_cast<uintptr_t>(p)); }
        else if (c == "str") { std::string t = line.substr(line.find(" str ") + 5); char* p = static_cast<char*>(VirtualAlloc(nullptr, t.size() + 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); memcpy(p, t.c_str(), t.size() + 1); Say("%llx", reinterpret_cast<uintptr_t>(p)); }
        else if (c == "dump") { uintptr_t p = Addr(arg(0)); size_t n = strtoull(arg(1).c_str(), nullptr, 16), done = 0; FILE* f = fopen((gDir + "\\" + arg(2)).c_str(), "wb"); std::vector<char> zero(4096);
            for (size_t o = 0; f && o < n; o += 4096) { size_t k = n - o < 4096 ? n - o : 4096; if (Readable(reinterpret_cast<void*>(p + o), k)) { fwrite(reinterpret_cast<void*>(p + o), 1, k, f); done += k; } else fwrite(zero.data(), 1, k, f); } if (f) fclose(f); Say("%llx bytes", static_cast<unsigned long long>(done)); }
        else if (c == "find") { std::vector<uint8_t> pat; std::string h = arg(0); for (size_t i = 0; i + 1 < h.size(); i += 2) pat.push_back(static_cast<uint8_t>(strtoul(h.substr(i, 2).c_str(), nullptr, 16))); Find(pat, a.size() > 1 ? Addr(arg(1)) : 0x10000, a.size() > 2 ? Addr(arg(2)) : 0x7fffffffffffull, a.size() > 3 ? atoi(arg(3).c_str()) : 40, a.size() > 4); }
        else if (c == "vt") { uintptr_t* v = Vtable(arg(0).c_str()); if (!v) Say("none"); else { std::string l; for (int i = 0; i < 40 && v[i] > gBase && v[i] < gBase + 0x1d70000; ++i) { char b[24]; sprintf_s(b, "%d:%llx ", i, v[i] - gBase); l += b; } Say("exe+%llx %s", reinterpret_cast<uintptr_t>(v) - gBase, l.c_str()); } }
        else if (c == "rtti") Say("%s", Rtti(reinterpret_cast<void*>(Addr(arg(0)))).c_str());
        else if (c == "qa") { uintptr_t p = Addr(arg(0)); size_t n = strtoul(arg(1).c_str(), nullptr, 0); if (!n) n = 16;
            for (size_t i = 0; i < n; ++i) { void* at = reinterpret_cast<void*>(p + i * 8); if (!Readable(at, 8)) { Say("+%03zx unreadable", i * 8); break; } uintptr_t v = At<uintptr_t>(at, 0); std::string note;
                if (v >= gBase && v < gBase + 0x4600000) { char b[32]; sprintf_s(b, " exe+%llx", v - gBase); note = b; }
                if (v > 0x10000 && v < 0x7fffffffffffull && Readable(reinterpret_cast<void*>(v), 16)) { std::string r = Rtti(reinterpret_cast<void*>(v)); if (!r.empty()) note += " -> " + r; else { const char* s = reinterpret_cast<const char*>(v); size_t k = 0; while (k < 48 && Readable(s + k, 1) && s[k] >= 32 && s[k] < 127) ++k; if (k >= 3 && Readable(s + k, 1) && (s[k] == 0 || k == 48)) note += " "" + std::string(s, k) + """; } }
                Say("+%03zx %016llx %g %g%s", i * 8, v, At<float>(at, 0), At<float>(at, 4), note.c_str()); } }
        else if (c == "exec") { std::string t = line.substr(line.find(" exec ") + 6); gCap.clear(); gCapOn = true; OnMain([](void* v) -> uintptr_t { __try { Exec(static_cast<const char*>(v)); } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; } return 0; }, const_cast<char*>(t.c_str())); WaitPrints(arg(0) == "quit" ? 0 : 1500); gCapOn = false; Say("%s", gCap.empty() ? "(no output)" : gCap.c_str()); }
        else if (c == "frames") Say("%ld hud %d", gFrames, mod::HudCalls());
        else if (c == "buf") { static std::string t; t = line.substr(line.find(" buf ") + 5) + "\n"; OnMain([](void* v) -> uintptr_t { VCall<void>(reinterpret_cast<void*>(Sym("cmdSystem")), 9, static_cast<const char*>(v)); return 0; }, const_cast<char*>(t.c_str())); Say("queued"); }   // runs with the next frame's command buffer
        else if (c == "hud") { mod::Hud(line.substr(line.find(" hud ") + 5), 8); Say("ok"); }
        else if (c == "threads") Threads(strtoul(arg(0).c_str(), nullptr, 0));
        else if (c == "pad") {   // pad <buttons hex> [ms] [lx ly rx ry lt rt]: holds the pad state for ms (default 120)
            XINPUT_GAMEPAD g = {}; g.wButtons = static_cast<WORD>(strtoul(arg(0).c_str(), nullptr, 16)); DWORD ms = a.size() > 1 ? strtoul(arg(1).c_str(), nullptr, 0) : 120;
            g.sThumbLX = static_cast<SHORT>(atoi(arg(2).c_str())); g.sThumbLY = static_cast<SHORT>(atoi(arg(3).c_str())); g.sThumbRX = static_cast<SHORT>(atoi(arg(4).c_str())); g.sThumbRY = static_cast<SHORT>(atoi(arg(5).c_str()));
            g.bLeftTrigger = static_cast<BYTE>(atoi(arg(6).c_str())); g.bRightTrigger = static_cast<BYTE>(atoi(arg(7).c_str()));
            SendMessageW(Window(), WM_NCACTIVATE, TRUE, 0);   // the game reads the pad only while it thinks its window is active, which on the hidden desktop it never is
            gPad = g; ++gPadPacket; gPadUntil = GetTickCount() + ms; Sleep(ms + 60); Say("ok"); }
        else if (c == "ekey") {  int k = static_cast<int>(strtoul(arg(0).c_str(), nullptr, 16)); if (arg(1) != "up") InjectKey(k, true); if (arg(1) != "down") InjectKey(k, false); Say("ok"); }
        else if (c == "key") {   // key <scan code hex> [down|up] [hold ms]: through DirectInput, as the game reads it
            DWORD k = strtoul(arg(0).c_str(), nullptr, 16) & 0xff; AdoptDevices(); if (!gDiDev[0]) Say("no DirectInput keyboard"); else { if (arg(1) != "up") DiPush(0, k, 0x80, 0); if (arg(1) != "down") DiPush(0, k, 0, arg(1) == "up" ? 0 : (a.size() > 2 ? strtoul(arg(2).c_str(), nullptr, 0) : 90)); Say("ok polls %ld", gDiPolls[0]); } }
        else if (c == "mouse") { AdoptDevices();   // mouse <dx> <dy> | mouse b<n> [hold ms]
            if (!gDiDev[1]) Say("no DirectInput mouse"); else if (arg(0)[0] == 'b') { DWORD b = 12 + atoi(arg(0).c_str() + 1); DiPush(1, b, 0x80, 0); DiPush(1, b, 0, a.size() > 1 ? strtoul(arg(1).c_str(), nullptr, 0) : 90); Say("ok"); }
            else { if (atoi(arg(0).c_str())) DiPush(1, 0, static_cast<DWORD>(atoi(arg(0).c_str())), 0); if (atoi(arg(1).c_str())) DiPush(1, 4, static_cast<DWORD>(atoi(arg(1).c_str())), 0); Say("ok polls %ld", gDiPolls[1]); } }
        else if (c == "con") { std::string t = line.substr(line.find(" con ") + 5); OnMain([](void* v) -> uintptr_t { __try { eng::Exec(static_cast<const char*>(v)); } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; } return 0; }, const_cast<char*>(t.c_str())); Say("ok"); }
        else if (c == "ents") { void* pl = Player(); Say("gameLocal %p player %p", GameLocal(), pl); int n = 0, shown = 0; std::map<std::string, int> kinds;
            for (void* e : Entities()) { ++n; std::string cls = Rtti(e), def = DefName(e), nm = EntName(e); ++kinds[cls];
                if (!arg(0).empty() && shown < 120 && (arg(0) == "*" || cls.find(arg(0)) != std::string::npos || def.find(arg(0)) != std::string::npos || nm.find(arg(0)) != std::string::npos)) { ++shown; Vec3 o = Origin(e); Say("%p %s | %s | %s | %zu cpnt | at %.1f %.1f %.1f", e, cls.c_str(), nm.c_str(), def.c_str(), Components(e).size(), o.x, o.y, o.z); } }
            std::string k; for (auto& x : kinds) { k += x.first + ":" + std::to_string(x.second) + " "; if (k.size() > 3000) break; } Say("%d entities: %s", n, k.c_str()); }
        else if (c == "ent") { void* e = reinterpret_cast<void*>(Addr(arg(0))); if (!Readable(e, 0x360)) Say("unreadable"); else { Say("%s | %s | %s", Rtti(e).c_str(), EntName(e), DefName(e)); for (void* k : Components(e)) Say("  %p %s", k, Rtti(k).c_str()); } }
        else if (c == "execf") { std::string t = line.substr(line.find(arg(0)) + arg(0).size() + 1); gCap.clear(); gCapMax = 32 << 20; gCapOn = true; OnMain([](void* v) -> uintptr_t { __try { Exec(static_cast<const char*>(v)); } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; } return 0; }, const_cast<char*>(t.c_str())); WaitPrints(6000); gCapOn = false; gCapMax = 3500;
            if (FILE* f = fopen((gDir + "\\" + arg(0)).c_str(), "wb")) { fwrite(gCap.data(), 1, gCap.size(), f); fclose(f); } Say("%zu bytes", gCap.size()); gCap.clear(); }
        else if (c == "shot") { if (!gChain) FindChain(); std::string p = gDir + "\\" + arg(0) + ".bmp"; uintptr_t r = OnMain(Shot, const_cast<char*>(p.c_str())); Say("%s %llx", (r & 0xff) ? "failed" : "ok", r); }
        else if (c == "base") Say("%llx game %d wnd %p", gBase, gGame, Window());
        else if (c == "cursor") {   // cursor <x> <y>: where the game finds the mouse, in its window's client pixels (GetCursorPos answers it from now on)
            static POINT at; static bool hooked; at.x = atoi(arg(0).c_str()); at.y = atoi(arg(1).c_str());
            struct F { static BOOL WINAPI Get(LPPOINT p) { if (!p) return FALSE; POINT q = at; ClientToScreen(Window(), &q); *p = q; return TRUE; } };
            if (!hooked) { uint8_t* f = reinterpret_cast<uint8_t*>(GetProcAddress(GetModuleHandleA("user32.dll"), "GetCursorPos")); uintptr_t to = reinterpret_cast<uintptr_t>(&F::Get); DWORD old;
                if (f && VirtualProtect(f, 12, PAGE_EXECUTE_READWRITE, &old)) { f[0] = 0x48; f[1] = 0xb8; memcpy(f + 2, &to, 8); f[10] = 0xff; f[11] = 0xe0; VirtualProtect(f, 12, old, &old); hooked = true; } }
            Say("%s %ld %ld", hooked ? "ok" : "failed", at.x, at.y); }
        else if (c == "msg") { PostMessageW(Window(), strtoul(arg(0).c_str(), nullptr, 0), Addr(arg(1)), Addr(arg(2))); Say("ok"); }
        else if (c == "modes") { char l[900]; Modes(l, sizeof l); Say("modes%s", l); }   // the first r_mode index of every size in the display's mode list (Death of the Outsider)
        else if (c == "size") {   // size <w> <h>: the client area of the game's window (Death of the Outsider ignores the window size of its config file)
            HWND h = Window(); RECT r = {0, 0, atoi(arg(0).c_str()), atoi(arg(1).c_str())}; AdjustWindowRectEx(&r, static_cast<DWORD>(GetWindowLongPtrW(h, GWL_STYLE)), FALSE, static_cast<DWORD>(GetWindowLongPtrW(h, GWL_EXSTYLE)));
            BOOL ok = SetWindowPos(h, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE); GetClientRect(h, &r); Say("%d %ldx%ld", ok, r.right, r.bottom); }
        else if (c == "wnd") { RECT r = {}; HWND h = Window(); GetClientRect(h, &r); Say("%p %ldx%ld fg %p focus %p thread %u me %u", h, r.right, r.bottom, GetForegroundWindow(), GetFocus(), GetWindowThreadProcessId(h, nullptr), GetCurrentThreadId()); }
        else Say("unknown %s", c.c_str());
    }
}
static void Run(const std::string& line) {
    __try { Run2(line); } __except (EXCEPTION_EXECUTE_HANDLER) { Say("exception %08x", GetExceptionCode()); }
    Say("."); fflush(gOut);
}
static DWORD WINAPI Thread(void*) {
    std::string p = gDir + "\\cmd.txt", q = gDir + "\\cmd.run";
    for (;;) {
        Sleep(30);
        if (!MoveFileExA(p.c_str(), q.c_str(), MOVEFILE_REPLACE_EXISTING)) continue;
        FILE* f = fopen(q.c_str(), "r"); if (!f) continue; char b[8192]; std::vector<std::string> lines;
        while (fgets(b, sizeof b, f)) { std::string s = b; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); if (!s.empty()) lines.push_back(s); }
        fclose(f); DeleteFileA(q.c_str());
        for (auto& l : lines) Run(l);
    }
}
// A test's write watch: a hardware breakpoint (four bytes, on write) on every thread there is now; each hit logs who wrote.
static void* volatile gWatched; static volatile long gWatchHits;
static DWORD WINAPI WatchThread(void* addr) {
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId(); HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 t = {sizeof t}; int n = 0;
    if (snap != INVALID_HANDLE_VALUE) { for (BOOL ok = Thread32First(snap, &t); ok; ok = Thread32Next(snap, &t)) if (t.th32OwnerProcessID == pid && t.th32ThreadID != me) {
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, t.th32ThreadID); if (!h) continue;
        if (SuspendThread(h) != static_cast<DWORD>(-1)) { CONTEXT c = {}; c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &c)) { c.Dr0 = reinterpret_cast<DWORD64>(addr); c.Dr6 = 0; c.Dr7 = addr ? (c.Dr7 & ~0xf0003ull) | 1 | (1ull << 16) | (3ull << 18) : c.Dr7 & ~0xf0003ull; if (SetThreadContext(h, &c)) ++n; }
            ResumeThread(h); }
        CloseHandle(h); } CloseHandle(snap); }
    Log("write watch on %p: %d threads", addr, n); return 0;
}
void WatchWrite(void* addr) { gWatched = addr; gWatchHits = 0; if (HANDLE h = CreateThread(nullptr, 0, WatchThread, addr, 0, nullptr)) CloseHandle(h); }
static LONG CALLBACK Veh(EXCEPTION_POINTERS* e) {
    static volatile long n; DWORD c = e->ExceptionRecord->ExceptionCode;
    if (c == EXCEPTION_SINGLE_STEP && (e->ContextRecord->Dr6 & 1) && gWatched) {
        e->ContextRecord->Dr6 = 0;
        if (InterlockedIncrement(&gWatchHits) <= 24 && Readable(gWatched, 4)) { uintptr_t ip = e->ContextRecord->Rip, sp = e->ContextRecord->Rsp; char b[600]; int k = sprintf_s(b, "watched write: now %08x, after exe+%llx, thread %u, stack:", *static_cast<uint32_t*>(gWatched), ip - gBase, GetCurrentThreadId());
            for (int i = 0, f = 0; i < 300 && f < 12 && Readable(reinterpret_cast<void*>(sp + i * 8), 8); ++i) { uintptr_t v = *reinterpret_cast<uintptr_t*>(sp + i * 8); if (v > gBase + 0x1000 && v < gBase + 0x1c44000) { k += sprintf_s(b + k, sizeof b - k, " %llx", v - gBase); ++f; } }
            Log("%s", b); }
        return EXCEPTION_CONTINUE_EXECUTION; }
    if ((c == EXCEPTION_ACCESS_VIOLATION || c == EXCEPTION_ILLEGAL_INSTRUCTION || c == EXCEPTION_STACK_OVERFLOW || c == EXCEPTION_INT_DIVIDE_BY_ZERO) && InterlockedIncrement(&n) <= 6) {
        uintptr_t ip = e->ContextRecord->Rip, sp = e->ContextRecord->Rsp; char b[900]; int k = sprintf_s(b, "exception %08x at %llx (exe+%llx) access %llx thread %u stack:", c, ip, ip - gBase, e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0, GetCurrentThreadId());
        for (int i = 0, f = 0; i < 400 && f < 14 && Readable(reinterpret_cast<void*>(sp + i * 8), 8); ++i) { uintptr_t v = *reinterpret_cast<uintptr_t*>(sp + i * 8); if (v > gBase + 0x1000 && v < gBase + 0x1c44000) { k += sprintf_s(b + k, sizeof b - k, " %llx", v - gBase); ++f; } }
        { HMODULE m = nullptr; char name[MAX_PATH] = "no module"; if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(ip), &m) && m) GetModuleFileNameA(m, name, sizeof name);
          k += sprintf_s(b + k, sizeof b - k, " in %s+%llx", name, m ? ip - reinterpret_cast<uintptr_t>(m) : 0); }
        Log("%s", b);
        char d[400] = ""; GetEnvironmentVariableA("VOIDMOD_DUMP", d, sizeof d);     // "rva:bytes,rva:bytes": globals to show at a crash
        for (char* t = d; *t;) { uintptr_t rva = strtoull(t, &t, 16); size_t len = *t == ':' ? strtoul(t + 1, &t, 10) : 8; if (*t == ',') ++t; else if (*t) break;
            std::string h; for (size_t i = 0; i < len && i < 64 && Readable(reinterpret_cast<void*>(gBase + rva + i), 1); ++i) { char x[4]; sprintf_s(x, "%02x", *reinterpret_cast<uint8_t*>(gBase + rva + i)); h += x; }
            Log("  +%llx: %s", rva, h.c_str()); }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
void Tick() {}
void Guard() {
    gDir = TestDir(); if (gDir.empty()) return;
    InitializeCriticalSection(&gPrintLock); AddVectoredExceptionHandler(1, Veh);
    gPrints = fopen((gDir + "\\prints.log").c_str(), "a"); CapturePrints(Cap);
    bool a = PatchImport("XINPUT9_1_0.dll", "XInputGetState", FakeXInput, reinterpret_cast<void**>(&gRealXInput)), b = PatchImport("USER32.dll", "GetForegroundWindow", FakeForeground, nullptr);
    Log("test input: pad %d, foreground %d", a, b);
}
void Start() {
    if (gDir.empty()) return;
    gOut = fopen((gDir + "\\out.txt").c_str(), "w"); if (!gOut) return;
    Log("test channel %s", gDir.c_str()); CloseHandle(CreateThread(nullptr, 0, Thread, nullptr, 0, nullptr));
}
}
// Test run: where a text stands in the process's memory and what stands around it (the names inside a loaded movie).
namespace probe {
static char gNeedle[64]; static int gSpan = 500;
static bool Region(const uint8_t* p, size_t n, size_t len, int& hits) {
    __try { for (size_t i = 0; i + len <= n && hits < 10; ++i) { if (p[i] != static_cast<uint8_t>(gNeedle[0]) || memcmp(p + i, gNeedle, len)) continue;
            if (p + i == reinterpret_cast<const uint8_t*>(gNeedle)) continue; ++hits;
            size_t a = i > static_cast<size_t>(gSpan) ? i - gSpan : 0, b = (std::min)(n, i + len + gSpan); char line[181]; int k = 0;
            Log("text at %p:", p + i);
            for (size_t j = a; j < b; ++j) { uint8_t c = p[j]; bool ok = c >= 32 && c < 127; if (!ok && k && line[k - 1] == '|') continue; line[k++] = ok ? static_cast<char>(c) : '|'; if (k == 180) { line[k] = 0; Log("  %s", line); k = 0; } }
            line[k] = 0; if (k) Log("  %s", line); i += len; } }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return hits < 10;
}
static DWORD WINAPI FindThread(void*) {
    size_t len = strlen(gNeedle); int hits = 0; MEMORY_BASIC_INFORMATION m; uint8_t* at = nullptr;
    while (VirtualQuery(at, &m, sizeof m)) { at = static_cast<uint8_t*>(m.BaseAddress) + m.RegionSize;
        if (m.State == MEM_COMMIT && m.Type == MEM_PRIVATE && (m.Protect & (PAGE_READWRITE | PAGE_READONLY)) && !(m.Protect & PAGE_GUARD)) if (!Region(static_cast<uint8_t*>(m.BaseAddress), m.RegionSize, len, hits)) break; }
    Log("text search done: %d", hits); return 0;
}
void FindText(const char* text, int span) { if (!text || strlen(text) < 3) return; strncpy_s(gNeedle, text, _TRUNCATE); gSpan = span > 0 ? span : 500; CloseHandle(CreateThread(nullptr, 0, FindThread, nullptr, 0, nullptr)); }
}
