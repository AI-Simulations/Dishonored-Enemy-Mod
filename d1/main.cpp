#include "mod.h"
#include "gfx.h"
#include <map>
#include <intrin.h>
#include <cstdio>
namespace mod {
int gTrace; static HWND gWnd; static WNDPROC gProc; static DWORD gThread; static UObject *gViewport, *gEngine;
// Values that change nothing: the mod is off until the player picks a side.
Setting gSet[kCount] = {
    {"PlayAs", "Play As", {"The protagonist", "Watch guard", "Watch officer", "Overseer", "Thug", "Whaler assassin", "Witch", "Nearest enemy"}, 0},
    {"Respawns", "Your Respawns", {"None", "1", "2", "3", "5", "10", "20", "Unlimited"}, 3},
    {"RespawnDistance", "Respawn Distance", {"10 m", "20 m", "30 m", "45 m", "60 m", "90 m"}, 2},
    {"RespawnDelay", "Respawn Delay", {"None", "3 s", "5 s", "10 s", "20 s"}, 1},
    {"Weapons", "Your Weapons", {"As the enemy", "As the campaign", "None", "All", "Custom"}, 0},   // normal play hides "As the enemy" (it means the campaign there)
    {"Powers", "Your Powers", {"As the enemy", "As the campaign", "None", "All", "Custom"}, 0},
    {"Health", "Your Health", {"As the enemy", "Normal", "Double", "Triple"}, 0},
    {"Protagonist", "Protagonist", {"Of the campaign", "Corvo", "Daud"}, 0},
    {"ProtagonistLives", "Protagonist Lives", {"1", "2", "3", "5", "10", "Unlimited"}, 2},
    {"ProtagonistHealth", "Protagonist Health", {"Normal", "Double", "Triple", "Five times", "Ten times"}, 1},
    {"ProtagonistStyle", "Protagonist Style", {"Stealth", "Balanced", "Aggressive"}, 1},
    {"ProtagonistTarget", "Protagonist Hunts", {"Mission guards first", "You first"}, 0},
    {"God", "God Mode", {"Off", "On", "Demigod"}, 0},
    {"InfiniteMana", "Infinite Mana", {"Off", "On"}, 0},
    {"InfiniteAmmo", "Infinite Ammo", {"Off", "On"}, 0},
    {"NoTarget", "No Target", {"Off", "On"}, 0},
    {"Console", "Cheat Console (F1)", {"Off", "On"}, 1},
};
#define LEVELS {"Off", "Level 1", "Level 2"}
Setting gPow[kPowCount] = {
    {"Preset", "Powers Preset", {"All", "None", "Campaign default"}, 0},
    {"CorvoBlink", "Blink", LEVELS, 2}, {"CorvoDarkVision", "Dark Vision", LEVELS, 2}, {"CorvoBendTime", "Bend Time", LEVELS, 2},
    {"CorvoPossession", "Possession", LEVELS, 2}, {"CorvoDevouringSwarm", "Devouring Swarm", LEVELS, 2}, {"CorvoWindblast", "Windblast", LEVELS, 2},
    {"DaudBlink", "Blink", LEVELS, 2}, {"DaudVoidGaze", "Void Gaze", LEVELS, 2}, {"DaudSummonAssassin", "Summon Assassin", LEVELS, 2},
    {"DaudPull", "Pull", LEVELS, 2}, {"DaudBendTime", "Bend Time", LEVELS, 2},
    {"ProtagonistChaos", "Protagonist Chaos", {"Low", "High", "Random"}, 0},   // how he plays: knock-outs or kills
    {"EndingPath", "Ending Path", {"As the campaign", "Low chaos", "High chaos", "Random"}, 0},   // the game's own chaos score; left alone unless asked
};
#define ONOFF {"Off", "On"}
Setting gMine[kMineCount] = {
    {"Sword", "Sword", ONOFF, 1}, {"Pistol", "Pistol", ONOFF, 1}, {"Crossbow", "Crossbow", ONOFF, 1}, {"SleepDarts", "Sleep Darts", ONOFF, 1},
    {"IncendiaryBolts", "Incendiary Bolts", ONOFF, 1}, {"ExplosiveBullets", "Explosive Bullets", ONOFF, 1}, {"Grenades", "Grenades", ONOFF, 1},
    {"StickyGrenades", "Sticky Grenades", ONOFF, 1}, {"SpringRazors", "Spring Razors", ONOFF, 1}, {"ExplosiveBolts", "Explosive Bolts", ONOFF, 1},
    {"ArcMines", "Arc Mines", ONOFF, 1}, {"StunMines", "Stun Mines", ONOFF, 1}, {"ChokeDust", "Chokedust", ONOFF, 1},
    {"CorvoBlink", "Blink", LEVELS, 2}, {"CorvoDarkVision", "Dark Vision", LEVELS, 2}, {"CorvoBendTime", "Bend Time", LEVELS, 2}, {"CorvoPossession", "Possession", LEVELS, 2},
    {"CorvoDevouringSwarm", "Devouring Swarm", LEVELS, 2}, {"CorvoWindblast", "Windblast", LEVELS, 2}, {"CorvoVitality", "Vitality", LEVELS, 2},
    {"CorvoShadowKill", "Shadow Kill", LEVELS, 2}, {"CorvoAgility", "Agility", LEVELS, 2}, {"CorvoBloodThirsty", "Blood Thirsty", LEVELS, 2},
    {"DaudBlink", "Blink", LEVELS, 2}, {"DaudVoidGaze", "Void Gaze", LEVELS, 2}, {"DaudSummonAssassin", "Summon Assassin", LEVELS, 2}, {"DaudPull", "Pull", LEVELS, 2},
    {"DaudBendTime", "Bend Time", LEVELS, 2}, {"DaudArcaneBond", "Arcane Bond", LEVELS, 2}, {"DaudVitality", "Vitality", LEVELS, 2}, {"DaudShadowKill", "Shadow Kill", LEVELS, 2},
    {"DaudAgility", "Agility", LEVELS, 2}, {"DaudBloodThirsty", "Blood Thirsty", LEVELS, 2},
};
void PowerPreset(int preset) {  // the campaign's protagonists start with Blink and their vision (Daud also with his assassins)
    for (int i = 1; i <= kDBend; ++i) gPow[i].value = preset == 0 ? 2 : preset == 1 ? 0 : (i == kCBlink || i == kCDark || i == kDBlink || i == kDGaze || i == kDSummon) ? 1 : 0;
    gPow[kPowPreset].value = preset;
}
static const char* kIni = "NativeMods\\enemy_mode.ini";
static std::string IniPath() { char b[MAX_PATH]; GetFullPathNameA(kIni, MAX_PATH, b, nullptr); return b; }
void LoadSettings() { std::string p = IniPath(); for (auto& s : gSet) { int v = GetPrivateProfileIntA("Sandbox", s.key, s.value, p.c_str()); if (v >= 0 && v < static_cast<int>(s.names.size())) s.value = v; }
    for (auto& s : gPow) { int v = GetPrivateProfileIntA("Powers", s.key, s.value, p.c_str()); if (v >= 0 && v < static_cast<int>(s.names.size())) s.value = v; }
    for (auto& s : gMine) { int v = GetPrivateProfileIntA("Loadout", s.key, s.value, p.c_str()); if (v >= 0 && v < static_cast<int>(s.names.size())) s.value = v; } }
void SaveSettings() { std::string p = IniPath(); for (auto& s : gSet) WritePrivateProfileStringA("Sandbox", s.key, std::to_string(s.value).c_str(), p.c_str());
    for (auto& s : gPow) WritePrivateProfileStringA("Powers", s.key, std::to_string(s.value).c_str(), p.c_str());
    for (auto& s : gMine) WritePrivateProfileStringA("Loadout", s.key, std::to_string(s.value).c_str(), p.c_str()); }

HWND Window() { return gWnd; }
double Now() { static LARGE_INTEGER f, s; LARGE_INTEGER n; if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&s); } QueryPerformanceCounter(&n); return double(n.QuadPart - s.QuadPart) / f.QuadPart; }
UObject* Controller() {
    if (!gViewport) return nullptr;
    if (!gEngine) gEngine = ue::First(ue::Cls("DishonoredEngine"));
    auto* players = ue::Field<TArray<UObject*>>(gEngine, "GamePlayers"); if (!players || !players->count) return nullptr;
    return ue::Get<UObject*>(players->data[0], "Actor");
}
UObject* Player() { UObject* pc = Controller(); UObject* p = pc ? ue::Get<UObject*>(pc, "Pawn") : nullptr; return p; }
// The persistent map (DishonoredGameFull_P while playing) followed by the streamed mission levels that are shown.
std::string Map() {
    static std::string last; static double at; static UObject* pc0; UObject* pc = Controller();
    if (pc == pc0 && Now() < at) return last; pc0 = pc; at = Now() + 2;
    std::string s; for (UObject* o = pc; o; o = o->outer) s = ue::Name(o);
    UObject* w = pc ? ue::Get<UObject*>(pc, "WorldInfo") : nullptr; auto* sl = w ? ue::Field<TArray<UObject*>>(w, "StreamingLevels") : nullptr;
    std::string vis; for (int i = 0; sl && i < sl->count && vis.size() < 200; ++i) { UObject* l = sl->data[i]; if (l && l->at<UObject*>(0x40) && (l->at<uint32_t>(0x5c) & 1)) vis += " " + ue::Str(l->at<FName>(0x38)); }
    return last = s + vis;
}
bool InGame() {
    static UObject* pp; if (!pp) pp = ue::Cls("DishonoredPlayerPawn");
    UObject* p = Player(); if (!p || !ue::IsA(p, pp)) return false;
    return Map().find("MainMenu") == std::string::npos;  // Map() is cached; the first answer at launch came before the menu level loaded
}
// UWorld::FarMoveActor (0x6541a0), what Actor.SetLocation calls; noCheck skips the encroachment test that keeps refusing the player.
bool Teleport(UObject* a, Vec l, bool force) {
    using Far = int(__thiscall*)(void*, UObject*, Vec*, int, int, int, float);
    void* world = *reinterpret_cast<void**>(0x143d878); if (!world || !a) return false;
    float f = *reinterpret_cast<float*>(0xfb7604);
    if (reinterpret_cast<Far>(0x6541a0)(world, a, &l, 0, 0, 0, f)) return true;
    return force && reinterpret_cast<Far>(0x6541a0)(world, a, &l, 0, 1, 0, f);
}
UObject* NewObject(UObject* cls, UObject* outer) {
    return reinterpret_cast<UObject*(__cdecl*)(UObject*, UObject*, FName, uint32_t, uint32_t, UObject*, void*, UObject*, void*)>(0x494c80)(cls, outer, FName(), 0, 0, nullptr, *reinterpret_cast<void**>(0x13fe8e8), nullptr, nullptr);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (((m >= WM_KEYFIRST && m <= WM_KEYLAST) || (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST)) && ConsoleKey(m, w, l)) return 0;
    return CallWindowProcW(gProc, h, m, w, l);
}
void Detach() { if (gWnd && gProc) SetWindowLongW(gWnd, GWL_WNDPROC, reinterpret_cast<LONG>(gProc)); }
static BOOL CALLBACK FindWnd(HWND h, LPARAM) { DWORD p; GetWindowThreadProcessId(h, &p); char c[64]; GetClassNameA(h, c, 64); if (p == GetCurrentProcessId() && strstr(c, "Unreal")) { gWnd = h; return FALSE; } return TRUE; }

using TakeDamageFn = void(__thiscall*)(UObject*, int*, UObject*, Vec, Vec*, UObject*, struct HitInfo, UObject*);
struct HitInfo { int v[7]; };
static TakeDamageFn oPlayerDamage, oNpcDamage;
static void __fastcall MyPlayerDamage(UObject* p, void*, int* dmg, UObject* by, Vec loc, Vec* mom, UObject* type, HitInfo hit, UObject* causer) {
    if (p == Player()) { if (OnDamage(p, dmg, by)) { *dmg = 0; return; } SandboxDamage(p, dmg, by); }
    oPlayerDamage(p, dmg, by, loc, mom, type, hit, causer);
}
static void __fastcall MyNpcDamage(UObject* p, void*, int* dmg, UObject* by, Vec loc, Vec* mom, UObject* type, HitInfo hit, UObject* causer) {
    SandboxDamage(p, dmg, by);
    oNpcDamage(p, dmg, by, loc, mom, type, hit, causer);
}
using DyingFn = void(__thiscall*)(UObject*, UObject*, UObject*, Vec);
static DyingFn oDying;
static void __fastcall MyDying(UObject* p, void*, UObject* killer, UObject* type, Vec loc) {
    if (p == Player() && SandboxDeath(p)) return;
    oDying(p, killer, type, loc);
}

static ProcessEventFn oProcess; static int nPostRender, nApplyLoadout; static std::map<std::string, int> gSeen;
static void Frame(UObject* canvas) {
    static bool init; static double last;
    if (!gWnd) { EnumThreadWindows(gThread, FindWnd, 0); if (gWnd) gProc = reinterpret_cast<WNDPROC>(SetWindowLongW(gWnd, GWL_WNDPROC, reinterpret_cast<LONG>(WndProc))); }
    if (!init) { init = true; LoadSettings(); MenuInit();
        oPlayerDamage = reinterpret_cast<TakeDamageFn>(Hook(0xab07c0, reinterpret_cast<void*>(MyPlayerDamage), 6));
        oNpcDamage = reinterpret_cast<TakeDamageFn>(Hook(0xb83390, reinterpret_cast<void*>(MyNpcDamage), 6));
        oDying = reinterpret_cast<DyingFn>(Hook(0xab57d0, reinterpret_cast<void*>(MyDying), 8)); HookTimeScale(); }
    double now = Now(); float dt = static_cast<float>(now - last); last = now; if (dt > 0.2f) dt = 0.2f;
    test::Tick();
    MenuTick();
    if (InGame()) { CheatTick(dt); SandboxTick(dt); }
    ConsoleGfx();
}
static void SafeFrame(UObject* canvas) {
    static int bad;
    __try { Frame(canvas); } __except (EXCEPTION_EXECUTE_HANDLER) { if (++bad < 20) Log("frame failed %08x", GetExceptionCode()); }
}
static void __fastcall MyProcess(UObject* o, void*, UObject* f, void* p, void* r) {
    if (!gThread && f && f->name.index == nPostRender) { gThread = GetCurrentThreadId(); Log("game thread %u", gThread); }
    if (gThread && GetCurrentThreadId() == gThread) {
        if (f->name.index == nApplyLoadout) { oProcess(o, f, p, r); LoadoutApplied(); return; }  // a mission script's DisSeqAct_ApplyPlayerLoadout
        if (gTrace == 1 && ++gSeen[ue::Class(o) + "." + ue::Name(f)] < 3) Log("pe %s.%s", ue::Full(o).c_str(), ue::Name(f).c_str());
        static std::map<UObject*, int> kind;  // 0 no menu, 1 menu movie, 2 viewport
        auto k = kind.find(o->cls);
        if (k == kind.end()) { std::string c = ue::Class(o); k = kind.emplace(o->cls, c.find("DisGFxMoviePlayer") == 0 ? 1 : c.find("ViewportClient") != std::string::npos ? 2 : 0).first; }
        if (k->second == 1) {
            NoteMovie(o);
            std::string fn = ue::Name(f);
            if (gTrace == 2 && ++gSeen[fn] < 40) Log("pe %s.%s", ue::Full(o).c_str(), fn.c_str());
            if (MenuEvent(o, fn, p)) return;
        } else if (k->second == 2 && f->name.index == nPostRender) { gViewport = o; oProcess(o, f, p, r); SafeFrame(*static_cast<UObject**>(p)); return; }
    }
    oProcess(o, f, p, r);
}
static DWORD WINAPI Boot(void*) {
    for (int i = 0; i < 6000 && !ue::Init(); ++i) Sleep(20);
    if (!GetEnvironmentVariableA("DISHMOD_RELOADED", nullptr, 0)) Sleep(1000);
    nPostRender = ue::FindName("PostRender"); nApplyLoadout = ue::FindName("OnApplyPlayerLoadout"); Log("names ok, PostRender %d", nPostRender);
    gProcessEvent = reinterpret_cast<ProcessEventFn>(0x46fd30);
    gProcessEvent = oProcess = reinterpret_cast<ProcessEventFn>(Hook(0x46fd30, reinterpret_cast<void*>(MyProcess), 5));
    return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, void*) {
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h); auto* m = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(m + reinterpret_cast<IMAGE_DOS_HEADER*>(m)->e_lfanew);
        if (nt->FileHeader.TimeDateStamp != 0x5212f0d7 || m != reinterpret_cast<uint8_t*>(0x400000)) { Log("another Dishonored.exe: mod off"); return TRUE; }
        Log("attached"); test::Attach(); CloseHandle(CreateThread(nullptr, 0, mod::Boot, nullptr, 0, nullptr));
    }
    return TRUE;
}
