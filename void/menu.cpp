// Sandbox rows inside the game's own Options > Gameplay screen. Only virtual-table slots of the Gameplay section are
// replaced: the game asks "is this setting shown" (slot 13) once per setting while it counts, adds and polls the rows,
// and that is where the extra rows are added to the same Flash list with the game's own functions.
#include "mod.h"
#include <intrin.h>
#include <algorithm>
namespace mod {
using namespace eng;
struct Str { const char* data; int len; int flags; char buf[24]; };                      // idStr
struct Row { uint8_t setting[0x120]; std::vector<Str> names; };                         // arkMenuOptionSetting + its value names
enum { kMaxRows = 28 };   // the shared settings and the power rows of one protagonist
static Row gRows[kMaxRows]; static std::vector<Setting*> gShown;   // gShown: the rows on the screen, as they were when it was filled
static int N() { return static_cast<int>(gShown.size()); }
static uintptr_t gOld7, gOld13, gOld14; static void* gSection;
// The setup page: the Gameplay list with only the sandbox rows and a first row that starts the held mission.
static bool gPage; static Setting gStartRow = {"Start", "Start", {"Press Right to start", "Starting"}, 0};
// The start row is a link row (widget type 5), the menu's own button: Enter, the pad's accept and a click press it.
// A link row calls a function of the movie by name (m_as3callback, linkObject +0x2e8; Gameplay's own link:
// _C_ShowCustomDifficulty, set by the section's vtable slot 18 from AddSetting). A name the game registered as a
// callback is not called (tried). So the button calls the movie's own _C_BackFromOptionSection: the list closes
// without the game's Back handler having run, and that is what "pressed" is read from (a row past the end then
// reads another value). Its two captions are text ids (+0x2b8 when selected, +0x2d0 when not).
int gStartLink = 1, gTitleMode = 1; bool gNoPage;   // test run (console: setuppage): 0 the two-value row; 0 the game's title; no page at all
// Nothing tells the game that the button was pressed (the list's rows read the same after it), but the movie posts
// its sound events through the game: "accept" for Enter on any row, and "list shown or closed" right after it only
// when the button closed the list. (A changed Play As shows the list again too, after the sound of a changed row; and
// the box that led to the page posts its own accept as the page comes up, so the first second is not listened to.)
static unsigned gCaptionId; static volatile long gLinkHit; static double gPageAt, gAcceptAt, gListAt, gRebuildAt;
static const int kSoundAccept = -287457199, kSoundList = 1045562404;
static void (*gSound)(void*, int);
static void MySound(void* file, int id) {
    if (gPage && gStartLink) { double now = Now(); if (!TestDir().empty()) Log("page sound %d", id);
        if (now - gPageAt < 1.0) gAcceptAt = 0; else if (id == kSoundAccept) gAcceptAt = now; else { if (id == kSoundList && now - gAcceptAt < 0.4) InterlockedExchange(&gLinkHit, 1); else if (id == kSoundList) gListAt = now; gAcceptAt = 0; } }
    gSound(file, id);
}
char gLinkFn[48] = "_C_BackFromOptionSection";   // test run (console: linkfn)
// Test run: which callbacks the movie calls. Every handler the game binds to a name gets a stub that notes its number.
static int (*gBind)(void*, const char*, void*, void*, void*); static char gBound[400][40]; static int gBoundN; static volatile long long gCalled;
static int MyBind(void* a, const char* name, void* handler, void* ctx, void* file) {
    static uint8_t* pool; if (!pool) pool = static_cast<uint8_t*>(VirtualAlloc(nullptr, 400 * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (pool && gBoundN < 400 && handler && name) { uint8_t* s = pool + gBoundN * 32; strncpy_s(gBound[gBoundN], name, _TRUNCATE); long long n = gBoundN + 1; void* to = const_cast<long long*>(&gCalled);
        s[0] = 0x48; s[1] = 0xb8; memcpy(s + 2, &n, 8); s[10] = 0x48; s[11] = 0xa3; memcpy(s + 12, &to, 8); s[20] = 0x48; s[21] = 0xb8; memcpy(s + 22, &handler, 8); s[30] = 0xff; s[31] = 0xe0;   // mov rax, n; mov [gCalled], rax; mov rax, handler; jmp rax
        ++gBoundN; handler = s; }
    return gBind(a, name, handler, ctx, file);
}
static bool IsLink(const Setting* s) { return s == &gStartRow && gStartLink && gSound; }   // no button where its press could not be heard: the two-value row of before
static void PageStart(); static bool gPageDue, gHomeDue; static bool OpenPage(); static bool MenuShowHome();
static bool Title(uint8_t* decl, unsigned& id); static uint8_t* gPageDecl; static unsigned gPageTitle;   // the page's title, put on the list again by Rebuild
static bool gFresh; static void* gFileVt; static bool gHidden[64]; static int gCounted; static std::vector<int> gIds;   // gIds: the setting ids the sandbox rows take
static void *gFile, *gArg3; static int gNative, gNativeShown, gFillCalls, gRowsShown, gFirstRow = -1;
enum { kSettingLabel = 0x38, kSettingCategory = 0x8c, kSettingWidget = 0x90, kWidgetValue = 8, kWidgetNames = 0x70, kRowsIter = 0x2a8, kRowsIndex = 0x2c8, kIds = 50 };   // kIds: the section keeps one Flash object per setting id; the sandbox rows take the ids after the game's own
template <class... A> static uintptr_t Call(const char* sym, A... a) { return reinterpret_cast<uintptr_t (*)(A...)>(Sym(sym))(a...); }
static void Prepare(int i, int category) {
    Row& r = gRows[i]; Setting& s = *gShown[i]; memset(r.setting, 0, sizeof r.setting);
    At<const char*>(r.setting, kSettingLabel) = s.label; At<int>(r.setting, kSettingLabel + 8) = static_cast<int>(strlen(s.label));
    At<int>(r.setting, kSettingCategory) = category; At<int>(r.setting, 0x114) = 1;
    uint8_t* w = r.setting + kSettingWidget; At<int>(w, 0) = IsLink(&s) ? 5 : 0; At<int>(w, kWidgetValue) = s.value;
    r.names.clear(); for (const char* n : s.names) { Str t = {n, static_cast<int>(strlen(n)), 0, {}}; r.names.push_back(t); }
    List& l = At<List>(w, kWidgetNames); l.data = r.names.data(); l.num = static_cast<uint32_t>(r.names.size()); l.cap = l.num;
}
static void AddRow(void* self, uint8_t* rows, int row, int id, void* setting) {
    Call("AddSetting", self, gFile, rows, static_cast<uintptr_t>(row), static_cast<uintptr_t>(id), setting, uintptr_t(0), uintptr_t(0), uintptr_t(0));
    Call("RowIndex", rows + kRowsIter, static_cast<uintptr_t>(At<int>(rows, kRowsIndex) + 1)); Call("RowNext", rows);
}
static bool MakeLink(void* self, void* file, int id) {
    __try { uint8_t* obj = At<uint8_t**>(self, 0x90)[id]; if (!obj || !Sym("ObjSetInt") || !Sym("ObjSetStr")) return false; (void)file;
        Call("ObjSetStr", At<void*>(obj, 0x2e8 + 8), static_cast<const char*>(gLinkFn), obj + 0x2e8);
        unsigned text = gCaptionId; if (text) for (int o : {0x2b8, 0x2d0}) Call("ObjSetInt", At<void*>(obj, o + 8), &text, obj + o);
        return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool Fill(void* self, void* setting, bool shown, uint8_t* rows) {
    // The sandbox rows go at the end of the first tab (Gameplay): before the first row of the next tab. From there on the
    // game's own rows are added here too, so that every row keeps its place.
    static int row; static bool inserted; int id = gFillCalls;
    if (gFillCalls == 0) {   // one Flash object is kept per setting id (50 of them): the ids of the game's settings this platform does not show, then the ids after the game's own
        gIds.clear(); for (int i = 0; i < gNative && i < gCounted; ++i) if (gHidden[i]) gIds.push_back(i); for (int i = gNative; i < kIds; ++i) gIds.push_back(i);
        if (N() > static_cast<int>(gIds.size()) || N() > kMaxRows) { Log("sandbox rows: room for %zu of %d", gIds.size(), N()); gShown.resize((std::min)(gIds.size(), static_cast<size_t>(kMaxRows))); } }
    if (gFillCalls == 0) { row = 0; inserted = false; Call("MakeRows", rows, static_cast<uint8_t*>(gArg3) + 0x300, static_cast<uintptr_t>(gNativeShown + N())); }
    bool last = ++gFillCalls == gNative;
    auto insert = [&] { gFirstRow = row; inserted = true; for (int i = 0; i < N(); ++i) { Prepare(i, 0); AddRow(self, rows, row++, gIds[i], gRows[i].setting); if (IsLink(gShown[i])) { bool ok = MakeLink(self, gFile, gIds[i]); if (!ok || !TestDir().empty()) Log("start button %s", ok ? "made" : "could not be made"); } } };
    if (!inserted && shown && At<int>(setting, kSettingCategory) != 0) insert();
    if (!inserted) { if (shown) ++row; if (!last) return shown; if (shown) AddRow(self, rows, row - 1, id, setting); insert(); gRowsShown = row; return false; }
    if (shown) AddRow(self, rows, row++, id, setting);
    if (last) gRowsShown = row;
    return false;
}
// The game's state (no map, starting, running, shutting down) when the rows were put on the screen. A map that is
// loaded or left changes it before the screen's movie is taken down, and nothing of that screen is read any more.
static int GameState() { void* g = GameLocal(); return g ? At<int>(g, Off(idGameLocal_m_gamestate)) : -1; }
static int gStill;   // ticks at which the game's frame counter stood still since the rows were filled
static int gFillState = -2; static bool gArmed, gRebuild;   // gRebuild: Play As or the page was changed, another set of rows is due
// The game's own way to show a section again: what its menu does when the section is left (slot 11, as Esc does) and
// chosen again (exe+0x612ac0: slot 8 takes the rows down, slot 4 builds them for the list kept at +0x70; then slot 6
// sends them to the screen, _C_ShowOptionSection). Without the leaving step the list on the screen loses the keyboard.
// That closes and opens the whole screen (its animations, the title, the selection back on the first row). Now only
// slots 8 and 4 are called, which put the new rows into the movie's data, and the screen on show takes them the way
// its own tab buttons change the list (InPlace); the full way is kept for a movie where that cannot be done.
// A Down key for the options movie, handed over the way the game hands it the keyboard's (exe+0x4b5f3): an Iggy key
// event (10 pressed, 9 released; key code 40) dispatched to the player of the section's movie file.
static void MovieKey2(void* s, bool down) {
    void* file = At<void*>(s, 0x70); void* player = file && Readable(file, 0x1610) ? At<void*>(file, 0x1608) : nullptr; uintptr_t make = Sym("IggyKeyEvent"), send = Sym("IggyDispatch"); if (!player || !make || !send) return;
    char ev[64] = {}, result[64] = {}; reinterpret_cast<void (*)(void*, int, int, int)>(make)(ev, down ? 10 : 9, 40, 0); reinterpret_cast<int (*)(void*, void*, void*)>(send)(player, ev, result);
}
static void MovieKey(void* s, bool down) { __try { MovieKey2(s, down); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
// The options screen's ActionScript (AbsOptionSectionScreen, read from the movie in memory) changes its list the way
// its tab buttons do: optionsList.data = currentSection.settingsSorted[tab]. Its getter settingsTabs maps the section's
// rows into tabs again (settingsSorted keeps the old mapping until then), and the list makes its rows anew where they
// are: no screen is left or entered, the title and the tabs stay. The list is disabled by that and its selection put
// on the first row, so it is enabled again with the selection on the changed row. The sandbox rows are on tab 0. Iggy's value paths: +0 player, +8 parent, +0x10
// name, +0x18 value ref, +0x20 index, +0x24 kind (2 the root).
struct IggyPath { void* f; IggyPath* parent; uintptr_t name; void* ref; int index, kind; };
struct IggyValue { int type; uintptr_t raw; double num; uintptr_t pad; };   // IggyDataValue: type 4 a number; raw: what a call returned. Getters and calls answer 0 when done, setters true
template <class R, class... A> static R Iggy(const char* sym, A... a) { return reinterpret_cast<R (*)(A...)>(Sym(sym))(a...); }
// The options screen: the first display object under the root that has an optionsList (the main menu has it as a
// child of the root, the pause menu deeper). Answers a value ref of it, freed by the caller.
static void* FindScreen(void* f, IggyPath* parent, uintptr_t at, int depth) {
    int n = 0, k = 0; if (Iggy<int>("IggyGetS32", parent, uintptr_t(0), "numChildren", &n) != 0) return nullptr;
    for (int i = n - 1; i >= 0; --i) {
        IggyValue arg = {4, 0, static_cast<double>(i), 0}, res = {};
        if (Iggy<int>("IggyCall", f, &res, parent, at, 1, &arg) != 0 || !res.raw) continue;
        void* ref = Iggy<void*>("IggyRefOfValue", f, res.raw, 0); if (!ref) continue;
        IggyPath child, list; Iggy<void>("IggyPathOfRef", &child, f, ref); Iggy<int>("IggyNameRef", &list, &child, "optionsList");
        if (Iggy<int>("IggyGetS32", &list, uintptr_t(0), "numChildren", &k) == 0) return ref;
        void* deeper = depth > 0 ? FindScreen(f, &child, at, depth - 1) : nullptr; Iggy<void>("IggyRefFree", f, ref); if (deeper) return deeper;
    }
    return nullptr;
}
int gRebuildMode = 15;   // test run: which of the calls are made (console: optmode); 8: in place
// The rows are shown again 0.4 s after the change: the value widget of the changed row slides to its new value, and a
// widget given out again by the list's pool in the middle of that slide stayed frozen half way on another row.
static double gRebuildDue;
// Puts every row of the list at rest. The pool gives the old rows out again in other places, the one that was selected
// still on its highlight; Up after Up jumps to the still frame.
static int RestRows(void* f, IggyPath* parent, uintptr_t at, int depth) {
    int n = 0, c = 0; if (Iggy<int>("IggyGetS32", parent, uintptr_t(0), "numChildren", &n) != 0) return 0;
    for (int i = 0; i < n; ++i) {
        IggyValue arg = {4, 0, static_cast<double>(i), 0}, res = {};
        if (Iggy<int>("IggyCall", f, &res, parent, at, 1, &arg) != 0 || !res.raw) continue;
        void* ref = Iggy<void*>("IggyRefOfValue", f, res.raw, 0); if (!ref) continue;
        IggyPath child, up; Iggy<void>("IggyPathOfRef", &child, f, ref); Iggy<int>("IggyNameRef", &up, &child, "state_UP");
        if (void* u = Iggy<void*>("IggyRefOfPath", &up, 0)) { Iggy<int>("IggySetRef", &child, uintptr_t(0), "state", u); Iggy<int>("IggySetRef", &child, uintptr_t(0), "state", u); Iggy<void>("IggyRefFree", f, u); ++c; }
        else if (depth > 0) c += RestRows(f, &child, at, depth - 1);
        Iggy<void>("IggyRefFree", f, ref);
    }
    return c;
}
static int InPlace2(void* f, int select) {
    IggyPath root = {f, nullptr, 0, nullptr, -1, 2}, data, section, sorted, tab0, tabs, screen, list, sel;
    void* ref = FindScreen(f, &root, Iggy<uintptr_t>("IggyName", f, "getChildAt", 10), 3); if (!ref) return -4;
    Iggy<int>("IggyNameRef", &data, &root, "optionsData"); Iggy<int>("IggyNameRef", &section, &data, "currentSection");
    Iggy<int>("IggyNameRef", &sorted, &section, "settingsSorted"); Iggy<void>("IggyArrayRef", &tab0, &sorted, 0);
    Iggy<int>("IggyNameRef", &tabs, &section, "settingsTabs"); if (void* t = Iggy<void*>("IggyRefOfPath", &tabs, 0)) Iggy<void>("IggyRefFree", f, t);   // read: maps the rows again
    Iggy<void>("IggyPathOfRef", &screen, f, ref); Iggy<int>("IggyNameRef", &list, &screen, "optionsList");
    Iggy<int>("IggyNameRef", &sel, &list, "selection");
    double t0 = Now(); void* rows = Iggy<void*>("IggyRefOfPath", &tab0, 0); int r = -3;
    if (rows) { r = Iggy<int>("IggySetRef", &list, uintptr_t(0), "data", rows) ? 0 : -3; Iggy<void>("IggyRefFree", f, rows); }
    // The data reset the selection (none, the first row to come, disabled); enabling the list selects initSelectedIndex
    // at once, where setting selectedIndex on the disabled list showed the first row for a frame.
    double t1 = Now(); { IggyPath cont; Iggy<int>("IggyNameRef", &cont, &list, "container"); RestRows(f, &cont, Iggy<uintptr_t>("IggyName", f, "getChildAt", 10), 2); }
    Iggy<int>("IggySetS32", &sel, uintptr_t(0), "initSelectedIndex", select);
    Iggy<int>("IggySetBool", &list, uintptr_t(0), "enabled", 1);
    // The movie shows frame changes (the rows' states) only at its next tick, after this frame is drawn: the old states
    // showed for a frame (the first row lit). The movie is ticked through the state animations before the frame is drawn.
    double t2 = Now(); for (int i = 0; i < 15; ++i) Iggy<void>("IggyTick", f);
    if (!TestDir().empty()) Log("in place: data %.1f ms, rest and select %.1f ms, 15 ticks %.1f ms", (t1 - t0) * 1000, (t2 - t1) * 1000, (Now() - t2) * 1000);
    Iggy<void>("IggyRefFree", f, ref); return r;
}
static int InPlace(void* s, int select) {
    void* file = At<void*>(s, 0x70); void* f = file && Readable(file, 0x1610) ? At<void*>(file, 0x1608) : nullptr; if (!f || !Sym("IggyCall")) return -5;
    __try { return InPlace2(f, select); } __except (EXCEPTION_EXECUTE_HANDLER) { return -6; }
}
static Setting* gChanged; static int gMoveDown; static double gMoveAt;   // after the rows are shown again the selection is on the first row: it is walked back to the row that was changed, by Down keys given to the menu's movie
static void Rebuild(void* s) {
    void* file = At<void*>(s, 0x70); uintptr_t* vt = At<uintptr_t*>(s, 0); if (!file || !Readable(file, 8) || At<void*>(file, 0) != gFileVt) return;
    gRebuildAt = Now(); double tr = gRebuildAt; unsigned title = gPageTitle; bool titled = gPage && gPageDecl && title && gTitleMode && Title(gPageDecl, title);
    GameScope scope; int inPlace = -7;
    if (gRebuildMode & 8) {
        double t = Now(); reinterpret_cast<void (*)(void*)>(vt[8])(s); reinterpret_cast<void (*)(void*, void*)>(vt[4])(s, file);
        if (!TestDir().empty()) Log("in place: slots 8 and 4 %.1f ms", (Now() - t) * 1000);
        int row = -1; for (int i = 0; i < N(); ++i) if (gShown[i] == gChanged) row = gFirstRow + i;
        inPlace = InPlace(s, row < 0 ? 0 : row);
    }
    if (inPlace != 0) { if (gRebuildMode & 4) reinterpret_cast<void (*)(void*, int)>(vt[11])(s, 0); if (gRebuildMode & 1) reinterpret_cast<void (*)(void*)>(vt[8])(s); reinterpret_cast<void (*)(void*, void*)>(vt[4])(s, file); if (gRebuildMode & 2) reinterpret_cast<void (*)(void*)>(vt[6])(s); }
    if (titled) Title(gPageDecl, title);
    gMoveDown = 0; if (inPlace != 0) for (int i = 0; i < N(); ++i) if (gShown[i] == gChanged) gMoveDown = gFirstRow + i;
    gMoveAt = Now() + 0.25; if (!TestDir().empty()) Log("rebuild %.1f ms", (Now() - tr) * 1000); if (!TestDir().empty()) Log("rows shown again%s (%d): %d sandbox rows from row %d, %d shown, selection %d down", inPlace == 0 ? " in place" : "", inPlace, N(), gFirstRow, gRowsShown, gMoveDown);
}   // gArmed: the rows were on the screen at the last tick too
static uintptr_t gPollRet; static bool gPolling, gPollDirty; static int gPollK;
static bool MyVisible(void* self, void* setting) {
    bool shown = reinterpret_cast<bool (*)(void*, void*)>(gOld13)(self, setting); if (gPage) shown = false;   // the setup page has none of the game's own rows
    void** ret = static_cast<void**>(_AddressOfReturnAddress());
    // The game's own "was a row changed" check counts the rows without the sandbox rows: from the first sandbox row on
    // it compared each of its settings with the wrong row of the list, found a difference and asked "Apply settings?"
    // every time. Here each setting is compared with the row it really has, and the game's own comparison is skipped.
    if (gPolling && *ret == reinterpret_cast<void*>(gPollRet)) { if (!shown) return false; int k = gPollK++;
        if (Call("PollRow", self, At<void*>(self, 0x70), static_cast<uintptr_t>(k < gFirstRow ? k : k + N()), static_cast<uint8_t*>(setting) + kSettingWidget) & 0xff) gPollDirty = true;
        return false; }
    if (self != gSection || !gFile) return shown;
    if (*ret == reinterpret_cast<void*>(Sym("CountRet"))) { if (gCounted < 64) gHidden[gCounted++] = !shown; if (shown) ++gNativeShown; return shown; }
    if (*ret != reinterpret_cast<void*>(Sym("FillRet"))) return shown;
    uint8_t* rows = reinterpret_cast<uint8_t*>(ret) + 8 + 0x60;      // the row builder is a local of the calling function
    __try { return Fill(self, setting, shown, rows); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("options rows failed %08x", GetExceptionCode()); gFirstRow = -1; return shown; }
}
static void MyFill(void* self, void* file, void* a3, void* a4) {
    gShown = Rows(); gCounted = 0; if (gPage) { gStartRow.value = 0; gShown.insert(gShown.begin(), &gStartRow); }
    gSection = self; gFile = file; gArg3 = a3; gNativeShown = gFillCalls = 0; gFirstRow = -1; gStill = 0; gFillState = GameState();   // gStill: a list filled again starts its count anew (the setup page opened a second time kept the count of the first and was taken for a closed pause menu)
    reinterpret_cast<void (*)(void*, void*, void*, void*)>(gOld14)(self, file, a3, a4);
    if (gPage && !TestDir().empty()) Log("page filled: section %p, list %p, first row %d, %d fill calls", self, file, gFirstRow, gFillCalls);
    gFile = nullptr; gFresh = true; gFileVt = Readable(file, 8) ? At<void*>(file, 0) : nullptr;
}
// The game's row check only says "the list shows another value than this one": the value itself is found by asking
// with each one. A row past the end shows what a list that is gone answers (m), so a closed screen changes nothing.
static int Shown(void* self, void* file, int row, uint8_t* w, int n) {
    int keep = At<int>(w, kWidgetValue), found = -1;
    for (int v = 0; v < n && found < 0; ++v) { At<int>(w, kWidgetValue) = v; if (!(Call("PollRow", self, file, static_cast<uintptr_t>(row), w) & 0xff)) found = v; }
    At<int>(w, kWidgetValue) = keep; return found;
}
// The Options screen the rows were added to: gone after a map load (its section object too).
static bool gGameRow, gOurRow;   // since the last question of the Options screen: a game setting was changed, a sandbox row was changed
static bool SectionAlive(void* s) { return s && GameState() == gFillState && Readable(s, 0x98) && Rtti(s) == "arkMenuSectionOptionGameplay"; }
static bool PollMine(void* self) {
    if (!SectionAlive(self)) { if (gPage && !TestDir().empty()) Log("page poll: section gone (state %d, filled in %d)", static_cast<int>(GameState()), static_cast<int>(gFillState)); gFirstRow = -1; gSection = nullptr; return false; }
    bool changed = false; void* file = At<void*>(self, 0x70); if (!file || !Readable(file, 8) || At<void*>(file, 0) != gFileVt) { if (gPage && !TestDir().empty()) { static double at; if (Now() > at) { at = Now() + 1.5; Log("page poll: list %p gone", file); } } return false; }   // the list is gone
    int shown[kMaxRows], m = Shown(self, file, gRowsShown, gRows[IsLink(gShown[0]) && N() > 1 ? 1 : 0].setting + kSettingWidget, 8); bool open = false;   // m: what a row past the last one reads
   
    for (int i = 0; i < N(); ++i) { shown[i] = IsLink(gShown[i]) ? m : Shown(self, file, gFirstRow + i, gRows[i].setting + kSettingWidget, static_cast<int>(gShown[i]->names.size())); if (shown[i] != m) open = true; }   // a button has no value
    if (gPage && !TestDir().empty()) { static double at; if (Now() > at) { at = Now() + 1.5; Log("page poll: first row %d, rows shown %d, past the end %d, rows %d %d %d, open %d, button reads %d", gFirstRow, gRowsShown, m, shown[0], N() > 1 ? shown[1] : -9, N() > 2 ? shown[2] : -9, open, IsLink(gShown[0]) ? Shown(self, file, gFirstRow, gRows[0].setting + kSettingWidget, 3) : -9); } }
    if (!open) return false;
    static int seen[kMaxRows]; static void* seenFile; if (seenFile != file || gFresh) { seenFile = file; gFresh = false; for (int i = 0; i < N(); ++i) seen[i] = shown[i]; }
    for (int i = 0; i < N(); ++i) {
        int v = shown[i]; if (v < 0 || v == seen[i]) continue;   // only what was changed on the screen
        seen[i] = v; Setting& s = *gShown[i]; if (v == s.value) continue;
        if (&s == &gStartRow) { s.value = v; PageStart(); return false; }
        s.value = v; At<int>(gRows[i].setting + kSettingWidget, kWidgetValue) = v; changed = true; Log("setting %s = %s", s.key, s.names[v]); RowChanged(&s); if (IsRoleRow(&s) || IsPageRow(&s)) { gRebuild = true; gChanged = &s; gRebuildDue = Now() + 0.4; }
    }
    if (changed) { double t = Now(); gOurRow = true; SaveSettings(); double t1 = Now(); if (!gSet[kRole].value) SandboxRestart(); if (!TestDir().empty()) Log("change: save %.1f ms, restart %.1f ms", (t1 - t) * 1000, (Now() - t1) * 1000); }
    return changed;
}
static void GameRow() { if (gGameRow) return; gGameRow = true; if (!TestDir().empty()) Log("apply question: a game setting was changed"); }
static bool MyPoll(void* self, void* a2, void* a3, void* a4) {
    void* file = At<void*>(self, 0x70); gPolling = self == gSection && gFirstRow >= 0 && gPollRet && file && Readable(file, 8) && At<void*>(file, 0) == gFileVt; gPollK = 0; gPollDirty = false;
    bool r = reinterpret_cast<bool (*)(void*, void*, void*, void*)>(gOld7)(self, a2, a3, a4);
    if (gPolling) { gPolling = false; r = gPollDirty; }
    if (r) GameRow();
    if (self == gSection && gFirstRow >= 0) { __try { PollMine(self); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("options poll failed %08x", GetExceptionCode()); gFirstRow = -1; } }
    return r;
}
// --- the setup step: after a difficulty is picked for a new game or a mission, the game's own message box asks which
// side to play. Yes goes on, No shows the next choice. ---
static void (*gStart)(void*, int); static void* gStartSelf; static int gStartDiff, gStep = -1, gBox = -1; static volatile long gAnswer = -1;
enum { kYes = 1 };
static void BoxGone(void*, int) {}
static void BoxAnswer(void*, int handle, int choice) { if (handle == gBox) InterlockedExchange(&gAnswer, choice); Log("setup box %d answer %d", handle, choice); }
static void* gBoxVt[] = {BoxGone, BoxAnswer}; static void** gBoxCallback = gBoxVt;
static int OpenBox(const std::string& text) {
    void* g = GameLocal(); if (!g) return -1; void* mgr = &At<char>(g, gGame == kDoto ? 0x323aa0 : 0x30f260);
    if (Rtti(mgr) != "arkMessageBoxManagerLocal") return -1;
    static uint8_t info[0x2e8]; static std::string keep; keep = text; memset(info, 0, sizeof info);   // arkMessageBoxInfo
    At<const char*>(info, 8) = keep.c_str(); At<int>(info, 0x10) = static_cast<int>(keep.size()); At<int>(info, 0x30) = 2;   // own text; Yes and No
    At<uintptr_t>(info, 0x38) = Sym("AS3ObjectVt"); At<void*>(info, 0x50) = info + 0x60; At<uint32_t>(info, 0x58) = 0x05000000; At<uint32_t>(info, 0x5c) = 0x1040;
    GameScope scope; return reinterpret_cast<int (*)(void*, void*, int, void*, void*)>(Sym("MsgOpen"))(mgr, info, 0, &gBoxCallback, nullptr);
}
// Leaving the Options screen the game asks "Apply settings?" when a row was changed, also when it was only a sandbox
// row, which is saved the moment it is changed. That question is answered for the player: closed, and its callback
// told "yes", one tick after the game opened it.
static int (*gMsgOpen)(void*, void*, int, void*, void*); static void *gAutoCb, *gAutoMgr; static int gAutoBox = -1;
int gAutoChoice = 1;
static void Labels(const char* yes, const char* no);
static int MyMsgOpen(void* mgr, void* info, int priority, void* cb, void* update) {
    if (cb != &gBoxCallback) Labels(nullptr, nullptr);   // a box of the game's: its own Yes and No
    int h = gMsgOpen(mgr, info, priority, cb, update);
    if (cb != &gBoxCallback && cb && Readable(cb, 8)) { std::string who = Rtti(cb); bool options = who.find("SectionOptions") != std::string::npos;
        if (!TestDir().empty()) Log("box %d of %s, text %08x, buttons %d; sandbox row changed %d, game setting %d", h, who.c_str(), At<unsigned>(info, 4), At<int>(info, 0x30), gOurRow, gGameRow);
        if (options) { if (gOurRow && !gGameRow && h >= 0) { gAutoCb = cb; gAutoMgr = mgr; gAutoBox = h; } gOurRow = gGameRow = false; } }
    return h;
}
static void AutoAnswer2(void* mgr, void* cb, int h) { GameScope scope; reinterpret_cast<void (*)(void*, int)>(At<uintptr_t*>(mgr, 0)[4])(mgr, h); reinterpret_cast<void (*)(void*, int, int)>(At<uintptr_t*>(cb, 0)[1])(cb, h, gAutoChoice); }
static void AutoAnswer() {
    void *cb = gAutoCb, *mgr = gAutoMgr; int h = gAutoBox; gAutoBox = -1;
    __try { AutoAnswer2(mgr, cb, h); Log("apply question answered: only sandbox rows were changed"); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("apply question: answering failed %08x", GetExceptionCode()); }
}
// Step 0 sums the settings up (Yes starts, No goes through them); step k shows setting k - 1 (Yes keeps it and goes on,
// No shows its next value). After the last setting the summary comes back.
static const char* Val(int i) { return gSet[i].names[gSet[i].value]; }
static std::string StepText() {
    char b[600];
    auto rows = Rows(true); int n = static_cast<int>(rows.size());   // the shared settings, then the powers of the protagonist that was picked
    if (gStep == 0 && !gSet[kRole].value) sprintf_s(b, "ENEMY SANDBOX SETUP   Play As: %s\nPowers: %s     Weapons: %s", Val(kRole), Val(kPowers), Val(kGear));   // no enemy mode: its respawns and lives mean nothing
    else if (gStep == 0) sprintf_s(b, "ENEMY SANDBOX SETUP\nPlay As: %s     Respawns: %s     Lives: %s", gSet[kRole].value == 7 || (RoleMask() >> gSet[kRole].value & 1) ? Val(kRole) : "Nearest enemy", Val(kRespawns), Val(kProLives));   // a kind this mission has none of: the game takes the nearest enemy   // three lines: a fourth runs out of the box
    else { if (gStep < 1 || gStep > n) return ""; Setting& s = *rows[gStep - 1]; sprintf_s(b, "ENEMY SANDBOX SETUP   %d / %d\n%s:   %s", gStep, n, s.label, s.names[s.value]); }
    return b;
}
static int TryBox(const std::string* text) { __try { return OpenBox(*text); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
// The box's two buttons are the game's Yes and No, texts of its language file looked up when the box is shown. While a
// setup box is open those two texts are ours ("Start" and "Settings", "Next" and "Change"); they are put back with the last box.
static const char* gLabelWas[2]; static bool gLabelled;
static const char** LabelText(const char* key) {
    uintptr_t find = Sym("StrFind"), table = Sym("StrTable"); if (!find || !table) return nullptr; int i = -1;
    __try { i = reinterpret_cast<int (*)(void*, const char*)>(find)(nullptr, key); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    char* t = *reinterpret_cast<char**>(table); if (i < 0 || !t || !Readable(t + i * 0x58, 0x58)) return nullptr;
    const char** p = reinterpret_cast<const char**>(t + i * 0x58 + 0x30); return Readable(*p, 1) ? p : nullptr;
}
std::string MenuStrTest(const char* key) {
    const char** p = LabelText(key); if (!p) return "not found"; const uint8_t* e = reinterpret_cast<const uint8_t*>(p) - 0x30; std::string s = *p; s += " |";
    char b[8]; for (int i = 0; i < 0x58; ++i) { sprintf_s(b, " %02x", e[i]); s += b; } return s;
}
static void Labels(const char* yes, const char* no) {   // null: the game's own again
    const char **y = LabelText("ui_common_yes"), **n = LabelText("ui_common_no"); if (!y || !n) return;
    if (!yes) { if (gLabelled) { *y = gLabelWas[0]; *n = gLabelWas[1]; gLabelled = false; } return; }
    if (!gLabelled) { gLabelWas[0] = *y; gLabelWas[1] = *n; gLabelled = true; }
    *y = yes; *n = no;
}
static bool ShowStep() { std::string t = StepText(); Labels(gStep == 0 ? "Start" : "Next", gStep == 0 ? "Settings" : "Change"); gBox = TryBox(&t); if (gBox < 0) Labels(nullptr, nullptr); Log("setup step %d box %d", gStep, gBox); return gBox >= 0; }
static void Start(void* s) { GameScope scope; gStart(s, gStartDiff); }
// Replaying a mission has no difficulty step: after its own "replay?" question the menu asks for the mission's first
// save to be loaded. That request is held back until the setup step is done.
static void (*gLoad)(void*, int, const char*); static int gHeldSlot; static bool gHeldGo;
static void Load(int slot) { GameScope scope; gLoad(nullptr, slot, nullptr); }
static bool ShowStep();
static void Go() {
    gStep = -1; gBox = -1; PendingMission(-1);
    if (gHeldGo) { gHeldGo = false; __try { Load(gHeldSlot); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("replay failed"); } return; }
    void* s = gStartSelf; gStartSelf = nullptr; if (!s) return; __try { Start(s); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("start failed"); }
}
// What a save holds, from its game.details: the mission's number ("chapter", from 1) and the map it starts in.
static int SaveInfo(int slot, std::string& map) {
    char p[MAX_PATH], line[300]; const char* home = getenv("USERPROFILE"); if (!home) return 0; int chapter = 0;
    sprintf_s(p, "%s\\Saved Games\\Arkane Studios\\%s\\base\\savegame\\SLOT%02d\\game.details", home, gGame == kDoto ? "Dishonored_DO" : "Dishonored2", slot);
    FILE* f = nullptr; if (fopen_s(&f, p, "r") || !f) return 0;
    while (fgets(line, sizeof line, f)) { std::string l = line; while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (!l.compare(0, 8, "chapter=")) chapter = atoi(l.c_str() + 8); else if (!l.compare(0, 8, "mapName=")) { size_t s = l.find_last_of('/'); map = l.substr(s == std::string::npos ? 8 : s + 1); } }
    fclose(f); return chapter;
}
static void MyLoad(void* a, int slot, const char* name) {
    uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress()) - reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
    bool again = gStep >= 0 && gPage;   // the page's button put the movie back on this screen and was not seen: this start is that start
    if (from != (gGame == kDoto ? 0x64f9d4u : 0x5eaa54u) || (gStep >= 0 && !again) || name) { gLoad(a, slot, name); return; }   // only the Missions screen's replay
    { std::string map; int chapter = SaveInfo(slot, map); PendingMission(chapter > 0 ? chapter - 1 : (slot - 21) % 30, map.c_str()); Log("setup: save of mission %d, starts in %s", chapter, map.c_str()); }   // without the file: slot 21 is the first mission of campaign slot 1, 51 of slot 2
    if (again) { gHeldSlot = slot; Log("setup: replay of slot %d asked again, it starts", slot); PageStart(); return; }
    gHeldGo = true; gHeldSlot = slot; gStep = 0; InterlockedExchange(&gAnswer, -1); Log("setup: replay of slot %d", slot);   // the slot is the save a mission starts from: 21 for the first mission, 22 for the second...
    gPageDue = true;   // the page is opened at the next tick, outside the movie's own callback
}
static void MyStart(void* self, int difficulty) {
    if (gStep >= 0) { if (gPage) { gStartSelf = self; gStartDiff = difficulty; Log("setup: difficulty picked again, it starts"); PageStart(); } return; }   // already asking; with the page thought open: its button was pressed and not seen
    if (gHeldSlot < 0 || !gHeldGo) PendingMission(0);   // a new game starts with the first mission
    gStartSelf = self; gStartDiff = difficulty; gStep = 0; InterlockedExchange(&gAnswer, -1); Log("setup: difficulty %d picked", difficulty);
    gPageDue = true;
}
static void PollTick() {   // the game only reads the rows back when one of its own was touched: the sandbox rows are read here
    // In a mission the screen is part of the pause menu, whose movie is taken down a few seconds after play goes on:
    // the game's frame counter stands still while it is open, so the first frame it counts closes the rows.
    static void* lastPlayer; static int lastFrame; void* p = Player(); void* g = GameLocal(); int frame = g ? At<int>(g, Off(idGameLocal_m_gameTimeManager)) : 0;
    int& still = gStill; if (gFirstRow < 0) still = 0; else if (frame == lastFrame) ++still;   // the main menu has a player too and its counter runs: only a counter that stood still was a pause menu
    if (p != lastPlayer || GameState() != gFillState || (p && gFirstRow >= 0 && !gFile && frame != lastFrame && gArmed && still >= 3)) { lastPlayer = p; gFirstRow = -1; }
    gArmed = gFirstRow >= 0; lastFrame = frame;   // a map was loaded or left: the screen the rows were on is gone, nothing of it is read
    if (gRebuild && Now() >= gRebuildDue && gSection && gFirstRow >= 0 && !gFile && SectionAlive(gSection)) { gRebuild = false; void* s = gSection; __try { Rebuild(s); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("options rebuild failed %08x", GetExceptionCode()); gFirstRow = -1; } return; }
    if (gMoveDown > 0 && gFirstRow >= 0 && gSection && Now() > gMoveAt) { static bool held; bool down = !held; if (held) --gMoveDown; held = down; gMoveAt = Now() + 0.07; MovieKey(gSection, down); return; }   // all set before the key: the movie answers a key by asking the rows again, which comes back here
    if (gFirstRow < 0) gMoveDown = 0;
    static double next; if (!gSection || gFirstRow < 0 || gFile || gMoveDown > 0 || Now() < next) return; next = Now() + 0.2;
    __try { PollMine(gSection); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("options poll failed %08x", GetExceptionCode()); gFirstRow = -1; }
}
void MenuTick() {
    PollTick(); if (gAutoBox >= 0) AutoAnswer();
    if (gHomeDue) { gHomeDue = false; Log(MenuShowHome() ? "setup page: back at the main menu" : "setup page: the main menu could not be shown"); }
    if (long long c = InterlockedExchange64(&gCalled, 0)) Log("movie calls %s", gBound[c - 1]);
    if (InterlockedExchange(&gLinkHit, 0) && gPage) PageStart();
    // A click or the pad's accept on the button closes the list without the accept sound: a list that closed while the page
    // stands and Back (MyOptBack) did not run is a press too. Our own Rebuild shows the list again with the same sound.
    if (gListAt && Now() - gListAt > 0.3) { double at = gListAt; gListAt = 0; if (gPage && !gRebuild && (at - gRebuildAt > 1.0 || gRebuildAt - at > 0.5)) { Log("setup page: the list was closed by the button"); PageStart(); } else if (!TestDir().empty()) Log("page: list sound of a rebuild or of Back"); }
    if (gPageDue) { gPageDue = false; if (!OpenPage() && !ShowStep()) Go(); return; }   // the page; without it (another build of the game) the question box
    if (gStep < 0) { Labels(nullptr, nullptr); return; } long a = InterlockedExchange(&gAnswer, -1); if (a < 0) return;
    if (gStep == 0) { if (a == kYes) { Go(); return; } gStep = 1; }
    else { auto rows = Rows(true); int n = static_cast<int>(rows.size()); if (gStep > n) gStep = n;
        if (a == kYes) gStep = gStep == n ? 0 : gStep + 1;
        else { Setting& s = *rows[gStep - 1]; s.value = (s.value + 1) % static_cast<int>(s.names.size()); RowChanged(&s); SaveSettings(); } }
    if (!ShowStep()) Go();
}
// The main menu's Options part and its movie, taken when the movie's callbacks are registered: with them the Gameplay
// list can be shown from anywhere in the main menu, as the movie's own "OnOptionSectionSelected" does.
static void (*gOptReg)(void*, void*); static void* gOptParent; static void* gOptFile;
static void MyOptReg(void* self, void* file) { gOptParent = self; gOptFile = file; Log("main menu options %p, movie %p", self, file); gOptReg(self, file); }
bool MenuOpenGameplay(int which) {
    uintptr_t f = Sym("OptPick"); if (!f || !gOptParent) return false;
    struct V { char pad[0x10]; double d; } v = {{}, static_cast<double>(which)}; struct A { V* p; int n; } a = {&v, 1};
    __try { reinterpret_cast<void (*)(void*, void*, A*)>(f)(gOptParent, gOptFile, &a); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("gameplay options failed %08x", GetExceptionCode()); return false; }
    return true;
}
// Before the game has a thread of its own: the main menu's movie registers its callbacks while the game starts.
static void (*gMainShow)(void*); static void* gMainState; static bool gOptBackOk;
static void MyMainShow(void* self) { gMainState = self; gMainShow(self); }
static void HomeRaw(uintptr_t f, void* home) { GameScope scope; reinterpret_cast<void (*)(void*, bool)>(f)(home, false); }
static bool MenuShowHome() {
    uintptr_t f = Sym("HomeShow"); void* home = gMainState && Readable(gMainState, 0xa0) ? At<void*>(gMainState, 0x98) : nullptr; if (!f || !home) return false;
    __try { HomeRaw(f, home); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("home failed %08x", GetExceptionCode()); return false; }
    return true;
}
bool MenuHomeTest() { return MenuShowHome(); }
// The setup page. START: the row's value was changed, the held start goes on (as the question box's "Start" did).
// Back: the held start is dropped and the main menu's Home list is shown (the movie has no screen to go back to: the
// list was put up from outside its own navigation, and was left dead on the screen in a test without this).
static void InputsRaw(uintptr_t f, void* credits) { GameScope scope; reinterpret_cast<void (*)(void*)>(f)(credits); }
static void* MainSection(const char* cls) {
    if (gMainState) for (int o = 0x90; o < 0x120; o += 8) { void* p = Readable(gMainState, o + 8) ? At<void*>(gMainState, o) : nullptr; if (p && Readable(p, 0x40) && Rtti(p) == cls) return p; }
    return nullptr;
}
static void* Credits() { return MainSection("arkMainMenuSectionCredits"); }
std::string MenuSectTest() { void* c = MainSection("arkMainMenuSectionCampaign"); if (!c || !Readable(c, 0x21a0)) return "no campaign section"; char b[200]; sprintf_s(b, "campaign %p: +2180 %d %d %d %d, +2190 %d %d %d %d", c, At<int>(c, 0x2180), At<int>(c, 0x2184), At<int>(c, 0x2188), At<int>(c, 0x218c), At<int>(c, 0x2190), At<int>(c, 0x2194), At<int>(c, 0x2198), At<int>(c, 0x219c)); return b; }
static bool EnableInputs() {
    uintptr_t f = Sym("EnableInputs"); void* credits = Credits(); if (!f || !credits) return false;
    __try { InputsRaw(f, credits); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("inputs failed %08x", GetExceptionCode()); return false; }
    return true;
}
// The list's title is the section's name: a text id at decl +0x60 and a string at +0x68 (arkMenuSectionOption::Show).
// (The string at +0x68 is not the title: with another text there the list never came up and the menu was dead.)
static bool Title(uint8_t* decl, unsigned& id) { __try { std::swap(At<unsigned>(decl, 0x60), id); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
static void Labels(const char* yes, const char* no); static const char** LabelText(const char* key);
static bool OpenPage() {
    if (gNoPage || !gOptParent || !gMainState || !Sym("OptPick") || !Sym("HomeShow") || !gOptBackOk) return false;
    gStartRow.label = gStartSelf ? "Start new game" : "Start";
    void* sec = Readable(gOptParent, 0x50) ? At<void*>(gOptParent, 0x30 + 3 * 8) : nullptr; uint8_t* decl = sec && Readable(sec, 0x80) && Rtti(sec) == "arkMenuSectionOptionGameplay" ? At<uint8_t*>(sec, 0x78) : nullptr;
    // Texts are ids of the game's string table: two of its entries (Yes and No, not on the screen with the page) lend theirs.
    const char **yes = LabelText("ui_common_yes"), **no = LabelText("ui_common_no"); unsigned id = no ? At<unsigned>(no, -0x30) : 0; gCaptionId = yes ? At<unsigned>(yes, -0x30) : 0;
    Labels("Start", "Mission Setup");
    bool titled = id && decl && Readable(decl, 0x70) && gTitleMode; gPageDecl = titled ? decl : nullptr; gPageTitle = id; if (titled) titled = Title(decl, id);
    gPage = true; gPageAt = Now(); gAcceptAt = gListAt = 0; InterlockedExchange(&gLinkHit, 0); bool ok = MenuOpenGameplay(3); if (titled) Title(decl, id);
    if (!TestDir().empty()) Log("page title %s, button text id %08x", titled ? "set" : "not set", gCaptionId);
    if (!ok) { gPage = false; Labels(nullptr, nullptr); return false; }
    if (!TestDir().empty()) Log("page state: section %p, first row %d, list vt %p, armed %d", gSection, gFirstRow, gFileVt, gArmed);
    Log("setup page shown, keys %s", EnableInputs() ? "given back to the movie" : "not given back"); return true;
}
static void PageStart() { gPage = false; Labels(nullptr, nullptr); Log("setup page: start"); InterlockedExchange(&gAnswer, kYes); }
static void (*gOptBack)(void*, void*, void*);
static void MyOptBack(void* self, void* file, void* args) {
    bool page = gPage; gPage = false; if (page) Labels(nullptr, nullptr); gOptBack(self, file, args);
    if (page) { Log("setup page: back, the start is dropped"); gHeldGo = false; gStartSelf = nullptr; gStep = -1; gBox = -1; PendingMission(-1); gHomeDue = true;
        // The Campaign screen notes the mission it asked to load and asks for no other while that stands (seen: after a Back the next replay was confirmed and nothing happened); -1 is what it holds before.
        if (void* c = MainSection("arkMainMenuSectionCampaign")) { int o = gGame == kDoto ? 0x1b7c : 0x2190; if (Readable(c, o + 4)) At<int>(c, o) = -1; } }
}
bool MenuShowMain() { if (!gMainShow || !gMainState) return false; __try { gMainShow(gMainState); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("main menu show failed %08x", GetExceptionCode()); return false; } return true; }
void MenuPageReset() { gPage = false; gStep = -1; gBox = -1; gHeldGo = false; gStartSelf = nullptr; Labels(nullptr, nullptr); PendingMission(-1); if (void* c = MainSection("arkMainMenuSectionCampaign")) { int o = gGame == kDoto ? 0x1b7c : 0x2190; if (Readable(c, o + 4)) At<int>(c, o) = -1; } }
void MenuEarly() { if (uintptr_t r = Sym("MovieSound")) if (void* t = Detour(r, MySound, 15)) gSound = reinterpret_cast<void (*)(void*, int)>(t);
    if (!TestDir().empty()) if (uintptr_t r = Sym("IggyBind")) if (void* t = Detour(r, MyBind, 19)) gBind = reinterpret_cast<int (*)(void*, const char*, void*, void*, void*)>(t);
    if (uintptr_t r = Sym("OptBack")) if (void* t = Detour(r, MyOptBack, 18)) { gOptBack = reinterpret_cast<void (*)(void*, void*, void*)>(t); gOptBackOk = true; }
    if (uintptr_t r = Sym("MainMenuShow")) if (void* t = Detour(r, MyMainShow, 15)) gMainShow = reinterpret_cast<void (*)(void*)>(t);
    if (uintptr_t r = Sym("OptReg")) if (void* t = Detour(r, MyOptReg, 15)) gOptReg = reinterpret_cast<void (*)(void*, void*)>(t); }
void MenuInit() {
    if (void* t = Detour(Sym("StartGame"), MyStart, gGame == kDoto ? 17 : 15)) gStart = reinterpret_cast<void (*)(void*, int)>(t);
    if (void* t = Detour(Sym("LoadGame"), MyLoad, 15)) gLoad = reinterpret_cast<void (*)(void*, int, const char*)>(t);
    if (void* t = Detour(Sym("MsgOpen"), MyMsgOpen, 16)) gMsgOpen = reinterpret_cast<int (*)(void*, void*, int, void*, void*)>(t);
    uintptr_t* vt = Vtable("arkMenuSectionOptionGameplay"); if (!vt) { Log("no options section"); return; }
    // number of the game's own gameplay settings: "cmp edi, n" right before the loop of slot 14 closes
    const uint8_t* f = reinterpret_cast<const uint8_t*>(vt[14]);
    for (int i = 0; i < 0x400 && !gNative; ++i) if (f[i] == 0x83 && f[i + 1] == 0xff && f[i + 3] == 0x0f && f[i + 4] == 0x8c) gNative = f[i + 2];
    if (gNative < 10 || gNative + kCount > kIds) { Log("options section looks different"); return; }
    gOld7 = vt[7]; gOld13 = vt[13]; gOld14 = vt[14];
    { const uint8_t* q = reinterpret_cast<const uint8_t*>(vt[7]); for (int i = 0; i < 0x140 && !gPollRet; ++i) if (q[i] == 0xff && q[i + 1] == 0x50 && q[i + 2] == 0x68) gPollRet = reinterpret_cast<uintptr_t>(q + i + 3); }   // where slot 7 comes back from "is this setting shown"
    uintptr_t a = reinterpret_cast<uintptr_t>(MyPoll), b = reinterpret_cast<uintptr_t>(MyVisible), c = reinterpret_cast<uintptr_t>(MyFill);
    Patch(&vt[7], &a, 8); Patch(&vt[13], &b, 8); Patch(&vt[14], &c, 8);
    Log("options section hooked, %d game settings", gNative);
}
}
