// Settings and the frame function of the Dishonored 2 / Death of the Outsider sandbox mod.
#include "mod.h"
#include <cstdio>
namespace mod {
// Values that change nothing: the mod is off until the player picks a side.
Setting gSet[kCount] = {
    {"PlayAs", "Play As", {"The protagonist", "Grand Guard", "Guard officer", "Overseer", "Howler", "Witch", "Clockwork soldier", "Nearest enemy"}, 0},
    {"Respawns", "Your Respawns", {"None", "1", "2", "3", "5", "10", "20", "Unlimited"}, 3},
    {"RespawnDistance", "Respawn Distance", {"10 m", "20 m", "30 m", "45 m", "60 m", "90 m"}, 2},
    {"RespawnDelay", "Respawn Delay", {"None", "3 s", "5 s", "10 s", "20 s"}, 1},
    {"Weapons", "Your Weapons", {"As the enemy", "As the campaign", "None", "All", "Custom"}, 0},
    {"Powers", "Your Powers", {"As the enemy", "As the campaign", "None", "All", "Custom"}, 0},
    {"Health", "Your Health", {"As the enemy", "Normal", "Double", "Triple"}, 0},
    {"Protagonist", "Protagonist", {"Of the campaign", "Emily", "Corvo"}, 0},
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
// The computer protagonist's powers: a table of its own, one row per power of each character (the rows above are shared
// with the Dishonored 1 build, these are not). Index 0 is the preset row, then the powers in the order of enum Power.
// Dishonored 2's powers have two levels as in the game's own upgrade tree; Death of the Outsider's have none.
#define LV {"Off", "Level 1", "Level 2"}, 2
#define ON {"Off", "On"}, 1
Setting gPower[kRowCount] = {
    {"PowerPreset", "Protagonist Powers", {"All", "None", "Campaign default"}, 0},
    {"PowerFarReach", "Emily: Far Reach", LV}, {"PowerDomino", "Emily: Domino", LV}, {"PowerDoppelganger", "Emily: Doppelganger", LV}, {"PowerMesmerize", "Emily: Mesmerize", LV}, {"PowerShadowWalk", "Emily: Shadow Walk", LV},
    {"PowerBlink", "Corvo: Blink", LV}, {"PowerPossession", "Corvo: Possession", LV}, {"PowerBendTime", "Corvo: Bend Time", LV}, {"PowerWindblast", "Corvo: Windblast", LV}, {"PowerDevouringSwarm", "Corvo: Devouring Swarm", LV},
    {"PowerDisplace", "Billie: Displace", ON}, {"PowerForesight", "Billie: Foresight", ON}, {"PowerSemblance", "Billie: Semblance", ON},
    // how the protagonist plays the mission, and the game's own chaos (kRowChaos, kRowEnding)
    {"ProtagonistChaos", "Protagonist Chaos", {"Low", "High", "Random"}, 0},
    {"EndingPath", "Ending Path", {"As the campaign", "Low chaos", "High chaos", "Random"}, 0},   // As the campaign: the game's chaos is left alone
    // which of the sandbox rows the Options screen shows (kRowPage): the screen has room for 24 rows of ours
    {"OptionsPage", "Sandbox Options", {"Enemy mode", "Protagonist", "Cheats", "Your powers", "Your weapons"}, 0},
};
#undef LV
#undef ON
int PowerLevel(int power) { return power >= 0 && power < kPowerCount ? gPower[power + 1].value : 0; }
// Whose power rows are shown: Billie's in Death of the Outsider, else the protagonist picked in the "Protagonist" row.
int PowerOwner() { if (eng::gGame == eng::kDoto) return 2; int w = gSet[kProWho].value; return w ? w - 1 : !strcmp(ProtagonistName(), "Corvo"); }
// Play As on the screen: the protagonist, the enemy kinds that live in the loaded level (all of them while no level is
// loaded) and "Nearest enemy". The stored setting keeps the full list, as in the Dishonored 1 build.
static Setting gRoleShown = {"PlayAs", "Play As", {}, 0}; static std::vector<int> gRoleMap;
bool IsRoleRow(const Setting* s) { return s == &gRoleShown; }
// The enemy kinds of each mission map (bit r: role r of the Play As row), made by tools/void_roster.py from the living
// hostile characters of every map. The maps of each mission, in the order of the Missions screen.
static const struct { const char* map; unsigned d2, doto; } kRoster[] = {
#define R(map, d2, doto) {map, d2, doto},
#include "roster.inc"
#undef R
    {nullptr, 0, 0}};
static const char* const kMissionsD2[] = {"dunwall_escape_tower_p dunwall_escape_streets_p", "eotw_p", "institute_p", "madinv_streets_p madinventor_p", "curator_p", "dust_p", "dust_return_p", "palace_streets_p palace_p", "dunwall_return_streets_p dunwall_return_interior_p dunwall_return_tower_p"};
static const char* const kMissionsDoto[] = {"boxing_p", "rich_district_01_p appartment_p", "bank_p", "rich_district_02_p conservatory_p", "hollow_p deep_void_p"};
// "eotw_p" of ".../eotw_p_lowchaos.map"
std::string MapKey() {
    using namespace eng; void* g = GameLocal(); const char* m = g ? At<const char*>(g, Off(idGameLocal_m_mapFileName)) : nullptr; if (!m || !Readable(m, 1)) return "";
    std::string s = m; size_t a = s.find_last_of("/\\"); if (a != std::string::npos) s.erase(0, a + 1); a = s.find(".map"); if (a != std::string::npos) s.erase(a);
    for (const char* c : {"_lowchaos", "_highchaos"}) { a = s.find(c); if (a != std::string::npos) s.erase(a); } return s;
}
static unsigned RosterOf(const std::string& maps) {   // the kinds of several maps, names parted by spaces
    unsigned m = 0; size_t i = 0; while (i < maps.size()) { size_t e = maps.find(' ', i); if (e == std::string::npos) e = maps.size(); std::string k = maps.substr(i, e - i);
        for (auto& r : kRoster) if (r.map && k == r.map) m |= eng::gGame == eng::kDoto ? r.doto : r.d2; i = e + 1; } return m;
}
static std::string gPending, gLastMap;   // the maps of the mission the setup step is about to start; the map played last (kept in the ini file)
// mission: its number from 0; start: the map its save starts in, when that is one of the mission's (a replay of Death of
// the Outsider's fourth mission starts in its second map). The kinds offered are those of the first map played: a kind
// that only lives in a later map would be gone after the load.
void PendingMission(int mission, const char* start) {
    bool doto = eng::gGame == eng::kDoto; int n = doto ? 5 : 9; gPending = mission >= 0 && mission < n ? (doto ? kMissionsDoto : kMissionsD2)[mission] : "";
    size_t a = !*start ? std::string::npos : gPending.find(start); if (a != std::string::npos) gPending.erase(0, a);
    a = gPending.find(' '); if (a != std::string::npos) gPending.erase(a);
}
static bool InMission() { std::string k = MapKey(); return eng::Player() && !k.empty() && k.find("menu") == std::string::npos; }
// Which enemy kinds Play As offers: in a mission the kinds that live in it; before one, those of the mission about to
// start (the setup step) or of the map played last (the main menu), from the table. A mission without a table: only
// the protagonist and "Nearest enemy".
unsigned RoleMask() { if (InMission()) return SandboxRoles(); return RosterOf(!gPending.empty() ? gPending : gLastMap); }
static Setting* RoleRow() {
    unsigned live = RoleMask(); int cur = gSet[kRole].value; gRoleMap.clear(); gRoleShown.names.clear(); gRoleShown.value = 0;
    for (int r = 0; r < 8; ++r) if (r == 0 || r == 7 || (live >> r & 1) || r == cur) { if (r == cur) gRoleShown.value = static_cast<int>(gRoleMap.size()); gRoleMap.push_back(r); gRoleShown.names.push_back(gSet[kRole].names[r]); }
    return &gRoleShown;
}
// Playing the protagonist yourself: the page row has no enemy pages. Not saved.
static Setting gPageSolo = {"OptionsPageSolo", "Sandbox Options", {"Cheats", "Your powers", "Your weapons"}, 0};
bool IsPageRow(const Setting* s) { return s == &gPageSolo || s == &gPower[kRowPage]; }
// The rows of the Options screen, or with all: every row that applies (the setup step, which has room for all).
// Playing the protagonist yourself there is no enemy mode: only Play As and the cheats that work in a normal game.
// As an enemy the rows come in pages, picked by the row under Play As.
std::vector<Setting*> Rows(bool all) {
    std::vector<Setting*> r; auto add = [&](std::initializer_list<int> ids) { for (int i : ids) r.push_back(&gSet[i]); };
    r.push_back(RoleRow());
    for (int id : {kGear, kPowers}) gSet[id].names[0] = gSet[kRole].value ? "As the enemy" : "Unchanged";   // playing the protagonist there is no enemy to be equipped like
    auto custom = [&] { for (int kind : {0, 1}) if (gSet[kind ? kGear : kPowers].value == 4) for (Setting* s : LoadoutRows(kind)) r.push_back(s); };   // the setup step: the rows of a Custom preset
    auto mine = [&](int kind) { add({kind ? kGear : kPowers}); for (Setting* s : LoadoutRows(kind)) r.push_back(s); };   // the preset row, then one row per power or weapon
    if (!gSet[kRole].value) { if (all) { add({kPowers, kGear}); custom(); add({kGod, kMana, kAmmo, kNoTarget, kConsole}); return r; }
        r.push_back(&gPageSolo); if (gPageSolo.value == 0) add({kGod, kMana, kAmmo, kNoTarget, kConsole}); else mine(gPageSolo.value - 1); return r; }
    int page = all ? -1 : gPower[kRowPage].value; if (!all) r.push_back(&gPower[kRowPage]);
    if (page <= 0) add({kRespawns, kDistance, kDelay, kGear, kPowers, kHealth});
    if (page < 0 || page == 1) {
        add({kProWho, kProLives, kProHealth, kProSkill, kProHunt}); r.push_back(&gPower[kRowChaos]); r.push_back(&gPower[kRowEnding]); r.push_back(&gPower[0]);
        int who = PowerOwner(), first = who == 2 ? kDisplace : who == 1 ? kBlink : kFarReach, n = who == 2 ? 3 : 5; for (int i = 0; i < n; ++i) r.push_back(&gPower[first + i + 1]);
    }
    if (page < 0 || page == 2) add({kGod, kMana, kAmmo, kNoTarget, kConsole});
    if (page == 3 || page == 4) mine(page - 3);
    if (all) custom();
    return r;
}
// The preset row sets the power rows of every character. Campaign default: what the campaign's hero starts with
// (Far Reach or Blink from the Outsider at level 1; Billie has her three powers from the second mission on).
void RowChanged(Setting* s) {
    if (s == &gRoleShown) { if (s->value >= 0 && s->value < static_cast<int>(gRoleMap.size())) gSet[kRole].value = gRoleMap[s->value]; return; }
    if (s != &gPower[0]) return;
    for (int i = 0; i < kPowerCount; ++i) { int top = static_cast<int>(gPower[i + 1].names.size()) - 1; gPower[i + 1].value = s->value == 0 ? top : s->value == 1 ? 0 : i >= kDisplace || i == kFarReach || i == kBlink ? 1 : 0; }
}
// Death of the Outsider has other enemies: same row, other names.
static const char* const kDotoRoles[] = {"The protagonist", "Grand Guard", "Eyeless thug", "Overseer", "Oracular sister", "Cultist", "Clockwork soldier", "Nearest enemy"};
static std::string gIni;
static void KeepLastMap() { if (!InMission()) return; std::string k = MapKey(); if (k == gLastMap) return; gLastMap = k; WritePrivateProfileStringA("Sandbox", "LastMap", k.c_str(), gIni.c_str()); }
void LoadSettings() { char last[128] = ""; GetPrivateProfileStringA("Sandbox", "LastMap", "", last, sizeof last, gIni.c_str()); gLastMap = last; for (Setting* s : LoadoutRows(-1)) { int v = GetPrivateProfileIntA("Sandbox", s->key, s->value, gIni.c_str()); if (v >= 0 && v < static_cast<int>(s->names.size())) s->value = v; }
    for (auto& s : gPower) { int v = GetPrivateProfileIntA("Sandbox", s.key, s.value, gIni.c_str()); if (v >= 0 && v < static_cast<int>(s.names.size())) s.value = v; }
    for (auto& s : gSet) { int v = GetPrivateProfileIntA("Sandbox", s.key, s.value, gIni.c_str()); if (v >= 0 && v < static_cast<int>(s.names.size())) s.value = v; } }
// Each WritePrivateProfileString rewrites the whole file: all the rows took about 60 ms, one frame of the menu stood
// still at every change. The values are taken here and written on a pool thread; a newer snapshot makes an older one
// that has not been written yet drop out.
struct SaveJob { long gen; std::vector<std::pair<const char*, int>> rows; };
static SRWLOCK gSaveLock = SRWLOCK_INIT; static volatile long gSaveGen, gSaveDone;
void SaveSettings() {
    auto* job = new SaveJob{InterlockedIncrement(&gSaveGen), {}};
    for (Setting* s : LoadoutRows(-1)) job->rows.push_back({s->key, s->value}); for (auto& s : gSet) job->rows.push_back({s.key, s.value}); for (auto& s : gPower) job->rows.push_back({s.key, s.value});
    if (!QueueUserWorkItem([](void* p) -> DWORD { SaveJob* j = static_cast<SaveJob*>(p); AcquireSRWLockExclusive(&gSaveLock);
            if (j->gen > gSaveDone) { gSaveDone = j->gen; for (auto& r : j->rows) WritePrivateProfileStringA("Sandbox", r.first, std::to_string(r.second).c_str(), gIni.c_str()); }
            ReleaseSRWLockExclusive(&gSaveLock); delete j; return 0; }, job, WT_EXECUTEDEFAULT)) {
        for (auto& r : job->rows) WritePrivateProfileStringA("Sandbox", r.first, std::to_string(r.second).c_str(), gIni.c_str()); delete job; }
}
double Now() { static LARGE_INTEGER f, s; LARGE_INTEGER n; if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&s); } QueryPerformanceCounter(&n); return double(n.QuadPart - s.QuadPart) / f.QuadPart; }
// Frame time: the time between two frames of the game, and the time each part of the mod took in it (worst and mean).
static const char* const kPart[] = {"frame", "probe", "console+menu", "cheats", "spawns", "sandbox", "sides", "bodies", "brain", "pro"};
static double gPartSum[10], gPartMost[10]; static int gPartFrames;
void Took(int part, double from) { double t = Now() - from; gPartSum[part] += t; if (t > gPartMost[part]) gPartMost[part] = t; }
std::string PerfText() {
    std::string s = "perf " + std::to_string(gPartFrames) + " frames:"; char b[96];
    for (int i = 0; i < 10; ++i) { sprintf_s(b, " %s %.2f/%.1f ms", kPart[i], gPartFrames ? gPartSum[i] * 1000 / gPartFrames : 0, gPartMost[i] * 1000); s += b; gPartSum[i] = gPartMost[i] = 0; }
    gPartFrames = 0; return s;
}
static void Frame() {
    static bool init; static double last;
    if (!init) { init = true; LoadSettings(); ConsoleInit(); MenuInit(); }
    double now = Now(); float dt = static_cast<float>(now - last); if (last > 0 && now - last < 5) { ++gPartFrames; Took(0, last); } last = now; if (dt > 0.2f) dt = 0.2f;
    probe::Tick(); { static double next; if (now > next) { next = now + 2; KeepLastMap(); } } Took(1, now);
    double t = Now(); ConsoleTick(); MenuTick(); Took(2, t);
    t = Now(); CheatTick(dt); Took(3, t); t = Now(); SpawnTick(); Took(4, t); t = Now(); SandboxTick(dt); Took(5, t);
}
void Init() {
    char p[MAX_PATH]; GetModuleFileNameA(nullptr, p, MAX_PATH); std::string s = p; gIni = s.substr(0, s.find_last_of('\\')) + "\\enemy_mode.ini";
    if (eng::gGame == eng::kDoto) { for (int i = 0; i < 8; ++i) gSet[kRole].names[i] = kDotoRoles[i]; gSet[kProWho].names = {"Billie Lurk"}; }   // one protagonist there
    eng::gFrame = Frame;
}
}
