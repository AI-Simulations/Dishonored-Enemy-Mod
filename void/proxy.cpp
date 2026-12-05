// dinput8.dll stand-in: hands DirectInput8Create to the real library and starts the mod.
#include "mod.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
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
namespace eng {
Game gGame; uintptr_t gBase; static HMODULE gSelf; static std::string gLogPath, gTest; static CRITICAL_SECTION gLogLock;
static HWND gWnd; static WNDPROC gProc; static UINT gMsg;
void Log(const char* fmt, ...) {
    char b[2048]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); b[sizeof b - 1] = 0;
    EnterCriticalSection(&gLogLock);
    if (FILE* f = fopen(gLogPath.c_str(), "a")) { fprintf(f, "%8.2f %s\n", GetTickCount64() % 100000000 / 1000.0, b); fclose(f); }
    LeaveCriticalSection(&gLogLock);
}
std::string TestDir() { return gTest; }
// VirtualQuery is a system call, and the mod checks a pointer before most reads: one look through the entity table made
// tens of thousands of them and stalled the game for a large part of a second, again and again. A region found
// readable is therefore remembered until the game's next frame, and at most 50 ms (loading screens run no frames),
// per thread, by its 64 KB granules.
bool gFastRead = true;   // test runs: "perf slow" measures without the memory of readable regions
bool Readable(const void* p, size_t n) {
    struct Known { uintptr_t from, to; long frame; ULONGLONG tick; }; thread_local Known known[512];
    uintptr_t a = reinterpret_cast<uintptr_t>(p), z = a + n; long frame = gFrames; ULONGLONG tick = GetTickCount64(); if (z < a) return false;
    Known& k = known[(a >> 16) & 511]; if (gFastRead && k.frame == frame && tick - k.tick < 50 && a >= k.from && z <= k.to) return true;
    MEMORY_BASIC_INFORMATION m; const char* c = static_cast<const char*>(p); const char* e = c + n;
    while (c < e) {
        if (!VirtualQuery(c, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !(m.Protect & 0xff)) return false;
        uintptr_t from = reinterpret_cast<uintptr_t>(m.BaseAddress), to = from + m.RegionSize; if (a >= from && a < to) k = {from, to, frame, tick};
        c = reinterpret_cast<const char*>(to);
    }
    return true;
}
bool Identify() {
    gBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(gBase); auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(gBase + dos->e_lfanew);
    DWORD stamp = nt->FileHeader.TimeDateStamp, size = nt->OptionalHeader.SizeOfImage;
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); const wchar_t* n = wcsrchr(exe, L'\\'); n = n ? n + 1 : exe;
    if (!_wcsicmp(n, L"Dishonored2.exe") && stamp == 0x5c050611) gGame = kD2;
    else if (!_wcsicmp(n, L"Dishonored_DO.exe") && stamp == 0x5c0584aa) gGame = kDoto;
    Log("exe %ls stamp %08x image %x base %p game %d", n, stamp, size, reinterpret_cast<void*>(gBase), gGame);
    return gGame != kNone;
}
struct MainCall { uintptr_t (*fn)(void*); void* arg; uintptr_t result; };
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == gMsg && gMsg) { auto* c = reinterpret_cast<MainCall*>(l); c->result = c->fn(c->arg); return 1; }
    return CallWindowProcW(gProc, h, m, w, l);
}
static BOOL CALLBACK FindWnd(HWND h, LPARAM) {
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    wchar_t c[64] = L""; GetClassNameW(h, c, 64); RECT r; GetClientRect(h, &r); if (r.right < 300 || wcsstr(c, L"IME") || wcsstr(c, L"Console")) return TRUE;
    gWnd = h; return FALSE;
}
HWND Window() {
    if (!gWnd) { EnumWindows(FindWnd, 0); if (gWnd) { wchar_t c[64] = L""; GetClassNameW(gWnd, c, 64); gMsg = RegisterWindowMessageW(L"VoidModCall"); gProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(gWnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WndProc))); Log("window %p class %ls thread %u", gWnd, c, GetWindowThreadProcessId(gWnd, nullptr)); } }
    return gWnd;
}
uintptr_t OnMain(uintptr_t (*fn)(void*), void* arg) {
    HWND h = Window(); if (!h) return 0; MainCall c = {fn, arg, 0}; DWORD_PTR r = 0;
    if (!SendMessageTimeoutW(h, gMsg, 0, reinterpret_cast<LPARAM>(&c), SMTO_NORMAL, 20000, &r)) Log("main thread call timed out");
    return c.result;
}
}
using CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, void*);
extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE inst, DWORD ver, REFIID iid, LPVOID* out, void* outer) {
    static CreateFn real;
    if (!real) { wchar_t p[MAX_PATH]; GetSystemDirectoryW(p, MAX_PATH); wcscat_s(p, L"\\dinput8.dll"); HMODULE m = LoadLibraryW(p); real = m ? reinterpret_cast<CreateFn>(GetProcAddress(m, "DirectInput8Create")) : nullptr; }
    HRESULT hr = real ? real(inst, ver, iid, out, outer) : E_FAIL;
    if (hr >= 0 && out) probe::WrapInput(static_cast<void**>(out));   // does nothing outside test runs
    return hr;
}
static DWORD WINAPI Boot(void*) {
    __try { probe::Start(); } __except (EXCEPTION_EXECUTE_HANDLER) { eng::Log("boot failed %08x", GetExceptionCode()); }
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self); eng::gSelf = self; InitializeCriticalSection(&eng::gLogLock);
        char t[MAX_PATH] = "", p[MAX_PATH]; GetEnvironmentVariableA("VOIDMOD_TEST_DIR", t, sizeof t); eng::gTest = t;
        GetModuleFileNameA(self, p, MAX_PATH); std::string s = p; s = s.substr(0, s.find_last_of('\\'));
        eng::gLogPath = (t[0] ? std::string(t) : s) + "\\enemy_mode.log";
        char mode[32] = ""; if (t[0]) { ::FreeMouse(); GetEnvironmentVariableA("VOIDMOD_MODE", mode, sizeof mode); probe::Guard(); eng::Log("mode '%s'", mode); }   // test runs only
        if (!eng::Identify() || strstr(mode, "plain") || !eng::EngineInit()) return TRUE;   // unknown or changed exe: plain dinput8 forwarder
        if (!strstr(mode, "hooks")) mod::Init();
        CloseHandle(CreateThread(nullptr, 0, Boot, nullptr, 0, nullptr));
    }
    return TRUE;
}
