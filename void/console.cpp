// The game's own drop-down console (the id Tech console is still inside the Void engine), opened with F1, Shift+Enter,
// Insert or the key left of 1, and the mod's commands registered in the engine's command system.
#include "mod.h"
#include <cstdio>
#include <cstdarg>
#include <sstream>
namespace mod {
using namespace eng;
enum { kKeyGrave = 0x29, kKeyF1 = 0x3b, kKeyInsert = 0xd2, kKeyEnter = 0x1c, kKeyLShift = 0x2a, kKeyRShift = 0x36, kKeyPadEnter = 0x9c };
static void* Con() { void* c = reinterpret_cast<void*>(Sym("console")); return c && Rtti(c) == "idConsoleLocal" ? c : nullptr; }
static bool Ready() { void* c = Con(); return c && VCall<bool>(c, 6); }
bool ConsoleOpen() { return Ready() && VCall<bool>(Con(), 7); }
void ConsoleToggle() { if (!Ready()) return; SysEvent e = {1, kKeyGrave, 1, 0, nullptr}; uint64_t room[8] = {}; memcpy(room, &e, sizeof e); VCall<bool>(Con(), 5, room, false); }
// --- what the player sees ---
// The retail engine draws nothing for its console, so the text is shown by the game's own HUD: the information message
// of the HUD movie takes plain text. The element is found by its per-frame function (slot 2), which also is the place
// the game itself calls the movie from.
static SRWLOCK gLock = SRWLOCK_INIT; static std::vector<std::string> gLines; static std::string gWant, gNote; static double gNoteUntil;
static uintptr_t gOldHud; static volatile long gHudCalls;
static void AddLine(const char* s) {
    AcquireSRWLockExclusive(&gLock);
    for (const char* e; *s; s = *e ? e + 1 : e) { e = strchr(s, '\n'); if (!e) e = s + strlen(s); for (const char* p = s; p < e; p += 100) gLines.emplace_back(p, e - p > 100 ? 100 : e - p); }   // long lines wrap
    if (gLines.size() > 200) gLines.erase(gLines.begin(), gLines.end() - 200);
    ReleaseSRWLockExclusive(&gLock);
}
static void HudStep(void* self) {
    static void* last; static std::string has;
    if (self != last) { last = self; has.clear(); }
    if (!At<void*>(self, 0x30)) { has.clear(); return; }   // the movie is not loaded
    AcquireSRWLockShared(&gLock); std::string want = gWant; ReleaseSRWLockShared(&gLock);
    if (want == has) return;
    static std::string html; html.clear();   // the movie takes HTML text: "<name>" would vanish
    for (char ch : want) html += ch == '<' ? "&lt;" : ch == '>' ? "&gt;" : ch == '&' ? "&amp;" : std::string(1, ch);
    uint64_t req[9] = {}; bool doto = gGame == kDoto; int text = doto ? 8 : 0, flags = doto ? 0x38 : 0x28;
    At<const char*>(req, text) = html.c_str(); At<int>(req, text + 8) = static_cast<int>(html.size());
    At<uint8_t>(req, flags) = want.empty(); At<uint8_t>(req, flags + 1) = 1;   // hide; stays until hidden
    if (want.empty() && doto) reinterpret_cast<void (*)(void*)>(Sym("HudHide"))(self);
    else reinterpret_cast<void (*)(void*, void*)>(Sym("HudShow"))(self, req);
    has = want;
}
static uintptr_t MyHud(void* self, uintptr_t a, uintptr_t b, uintptr_t c) {
    uintptr_t r = reinterpret_cast<uintptr_t (*)(void*, uintptr_t, uintptr_t, uintptr_t)>(gOldHud)(self, a, b, c);
    InterlockedIncrement(&gHudCalls);
    __try { HudStep(self); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
void Hud(const std::string& text, float seconds) { gNote = text; gNoteUntil = Now() + seconds; Log("hud: %s", text.c_str()); }
static const char* Input() { void* c = Con(); if (!c) return ""; const char* s = At<const char*>(c, 0x608390 + 0x10); return Readable(s, 1) ? s : ""; }   // the console's edit field
static void ToConsole(const char* s) { AddLine(s); }
void Print(const char* fmt, ...) {
    char b[1024]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b - 2, fmt, a); va_end(a); b[sizeof b - 2] = 0;
    Log("con: %s", b); AddLine(b);
}
// Runs for every event the engine takes from its queue. The console key is the engine's own (grave); the other keys
// are turned into it, so the engine opens and closes its console by itself.
static bool KeyFilter(SysEvent* e) {
    static bool shift[2], enterAsToggle; int k = e->key;
    { static int seen; if (seen < 60 && !TestDir().empty()) { ++seen; Log("key event %x down %d", k, e->down); } }
    if (k == kKeyLShift) shift[0] = e->down != 0; if (k == kKeyRShift) shift[1] = e->down != 0;
    bool toggle = k == kKeyGrave || k == kKeyF1 || k == kKeyInsert;
    if (k == kKeyEnter || k == kKeyPadEnter) { if (e->down && (shift[0] || shift[1])) enterAsToggle = true; if (enterAsToggle) { toggle = true; if (!e->down) enterAsToggle = false; } }
    if (!toggle) return false;   // the engine echoes the typed line itself (its print reaches the console lines)
    if ((!gSet[kConsole].value || !Player()) && !ConsoleOpen()) { if (k == kKeyGrave) e->key = 0; return false; }   // switched off, or in the menus where there is no HUD to show it: the key does nothing
    e->key = kKeyGrave; return true;
}
struct CmdArgs { int argc; int pad; const char* argv[64]; };
static void RunCommand(CmdArgs* a) {
    std::vector<std::string> v; for (int i = 0; i < a->argc && i < 64; ++i) v.push_back(a->argv[i] ? a->argv[i] : "");
    if (v.empty()) return;
    for (char& c : v[0]) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    Cheat(v);
}
static void OnCommand(CmdArgs* a) {
    __try { RunCommand(a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("command failed %08x", GetExceptionCode()); }
}
struct CmdNode { CmdNode* next; const char* name; void* fn; void* completion; const char* description; };
static void Register(const char* name, const char* description) {
    void* cs = reinterpret_cast<void*>(Sym("cmdSystem"));
    for (CmdNode* n = At<CmdNode*>(cs, 8); n && Readable(n, sizeof *n); n = n->next) if (!_stricmp(n->name, name)) { n->fn = reinterpret_cast<void*>(OnCommand); n->description = description; return; }   // the retail command of that name does nothing
    VCall<void>(cs, 2, name, reinterpret_cast<void*>(OnCommand), description, static_cast<void*>(nullptr));
}
void Exec(const std::string& line) { eng::Exec(line.c_str()); }
// The keyboard does not come through the engine's event queue in the retail game: the console is handed every key
// directly (slot 5), open or not. That is where the other console keys become the engine's own.
static uintptr_t gOldConEvent;
static bool MyConEvent(void* self, SysEvent* e, bool force) {
    __try { if (e && e->type == 1) KeyFilter(e); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return reinterpret_cast<bool (*)(void*, SysEvent*, bool)>(gOldConEvent)(self, e, force);
}
// While its console is closed the engine does not turn keyboard input into events at all (a counter the console raises
// gates it), so the keys that open the console are read from the game's own DirectInput keyboard: after each poll its
// events of that poll are listed at +0xe10 (16 bytes each: key, ..., down at +0xc). The console opens in the next mod
// frame, after the engine has handed this poll's events out.
static uintptr_t gOldKbPoll; static volatile long gOpenWanted; static bool gKeyHeld[256];
static void ScanKeys(void* kb) {
    List& l = At<List>(kb, 0xe10); int n = l.Num(); if (n <= 0 || n > 512 || !Readable(l.data, n * 16)) return;
    bool closed = !ConsoleOpen();
    for (int i = 0; i < n; ++i) {
        const uint8_t* ev = static_cast<const uint8_t*>(l.data) + i * 16; int k = At<int>(const_cast<uint8_t*>(ev), 0) & 0xff; bool down = (ev[0xc] & 1) != 0, was = gKeyHeld[k]; gKeyHeld[k] = down;
        if (!down || was || !closed) continue;
        bool shift = gKeyHeld[kKeyLShift] || gKeyHeld[kKeyRShift];
        if (k == kKeyF1 || k == kKeyInsert || k == kKeyGrave || ((k == kKeyEnter || k == kKeyPadEnter) && shift)) InterlockedExchange(&gOpenWanted, 1);
    }
}
static uintptr_t MyKbPoll(void* self, uintptr_t a, uintptr_t b, uintptr_t c) {
    uintptr_t r = reinterpret_cast<uintptr_t (*)(void*, uintptr_t, uintptr_t, uintptr_t)>(gOldKbPoll)(self, a, b, c);
    __try { ScanKeys(self); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
void ConsoleInit() {   // keys reach the filter through the console's own event function (below), not twice
    if (uintptr_t* vt = Vtable("arkDirectInputKeyboard")) { gOldKbPoll = vt[5]; uintptr_t mine = reinterpret_cast<uintptr_t>(MyKbPoll); Patch(&vt[5], &mine, 8); }
    if (uintptr_t* vt = Vtable("idConsoleLocal")) { gOldConEvent = vt[5]; uintptr_t mine = reinterpret_cast<uintptr_t>(MyConEvent); Patch(&vt[5], &mine, 8); }
    for (const char* const* n = CheatNames(); *n; n += 2) Register(n[0], n[1]);
    if (!eng::TestDir().empty()) for (const char* const* n = TestNames(); *n; n += 2) Register(n[0], n[1]);
    if (uintptr_t* vt = Vtable("arkHUDElementInformationMessage")) { gOldHud = vt[2]; uintptr_t mine = reinterpret_cast<uintptr_t>(MyHud); Patch(&vt[2], &mine, 8); }
    Log("console commands registered");
}
void ConsoleTick() {
    if (InterlockedExchange(&gOpenWanted, 0) && !ConsoleOpen() && gSet[kConsole].value && Player()) { ConsoleToggle(); Log("console opened by key"); }
    static bool was; bool open = ConsoleOpen(); enum { kRows = 12 };
    if (open != was) { was = open; ConsolePrints(open ? ToConsole : nullptr); if (open) { static bool hello; if (!hello) { hello = true; Print("Sandbox console. Type help for the list of commands."); } } }
    std::string v;
    if (open) {
        AcquireSRWLockShared(&gLock); for (size_t i = gLines.size() > kRows ? gLines.size() - kRows : 0; i < gLines.size(); ++i) v += gLines[i] + "\n"; ReleaseSRWLockShared(&gLock);
        v += std::string("] ") + Input() + "_";
    } else if (Now() < gNoteUntil) v = gNote;
    AcquireSRWLockExclusive(&gLock); gWant.swap(v); ReleaseSRWLockExclusive(&gLock);
}
int HudCalls() { return gHudCalls; }
void ConsoleClear() { AcquireSRWLockExclusive(&gLock); gLines.clear(); ReleaseSRWLockExclusive(&gLock); }
}
