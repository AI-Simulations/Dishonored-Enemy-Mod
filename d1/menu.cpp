// Sandbox page inside the game's own Options screen, also shown before a mission or a new game starts.
#include "mod.h"
#include "gfx.h"
#include <map>
namespace mod {
struct DisSetting { int id; FString name; int flags; };                                   // 0x14
struct DisSub { FString name; TArray<DisSetting> settings; int keyboard; };                // 0x1c
struct DisCategory { FString name; TArray<DisSub> subs; TArray<DisSetting> settings; };    // 0x24
static_assert(sizeof(DisSetting) == 0x14 && sizeof(DisSub) == 0x1c && sizeof(DisCategory) == 0x24, "layout");
static const int kFirstId = 5000, kStartId = 5100, kPowId = 5200, kMineId = 5300;
// Engine allocator 0x424a20: cdecl (pointer, old size, new size, alignment); a new size of 0 frees.
static void* Realloc(void* p, int old, int n) { return reinterpret_cast<void*(__cdecl*)(void*, int, int, int)>(0x424a20)(p, old, n, 8); }
static FString Str(const char* s) { std::wstring w = ue::W(s); FString f; f.count = f.max = static_cast<int>(w.size()) + 1; f.data = static_cast<wchar_t*>(Realloc(nullptr, 0, f.count * 2)); memcpy(f.data, w.c_str(), f.count * 2); return f; }
template <class T> static T* Grow(TArray<T>& a) { int old = a.data ? a.max * static_cast<int>(sizeof(T)) : 0; a.max = a.count + 1; a.data = static_cast<T*>(Realloc(a.data, old, a.max * static_cast<int>(sizeof(T)))); T* t = &a.data[a.count++]; memset(t, 0, sizeof(T)); return t; }

// What the player picked and that has to wait until the options page is confirmed.
static struct { UObject* movie = nullptr; std::string fn; int arg = 0; bool open = false, pass = false, start = false; double at = 0; } gPending;
static UObject* gHideMain; static double gHideMainAt, gTitleAt;  // the options page reopens the main menu bar when it closes

static void AddSub(DisCategory* c, const char* name, const std::vector<int>& ids) {
    DisSub* s = Grow(c->subs); s->name = Str(name);
    for (int id : ids) Grow(s->settings)->id = id;
}
// The character the human plays: 0 Corvo, 1 Daud (The Knife of Dunwall, The Brigmore Witches), -1 not known (Options from the main menu).
// The Knife of Dunwall and The Brigmore Witches have their own main menu levels (DLC06_/DLC07_), reached from the Missions screen's DLC tab.
static int Hero() {
    std::string m = Map(); if (m.find("DLC06") != std::string::npos || m.find("DLC07") != std::string::npos) return 1;
    return InGame() || gPending.movie ? 0 : -1;
}
// Only the rows that apply: the enemy pages when you play a soldier, the item rows under Custom, the powers of whoever is played.
static void BuildPage(DisCategory* c) {
    bool enemy = gSet[kRole].value != 0; int hero = Hero(), pro = gSet[kProWho].value ? gSet[kProWho].value - 1 : hero;
    std::vector<int> v = {kFirstId + kRole};
    if (enemy) for (int i : {kRespawns, kDistance, kDelay, kHealth}) v.push_back(kFirstId + i);
    AddSub(c, "Play As", v);
    for (int k : {kGear, kPowers}) {
        v = {kFirstId + k};
        if (gSet[k].value == kCustom) for (int i = k == kGear ? kWSword : kCPBlink; i <= (k == kGear ? kWChoke : kDPBlood); ++i) if (MineApplies(i, enemy, hero)) v.push_back(kMineId + i);
        AddSub(c, k == kGear ? "Your Weapons" : "Your Powers", v);
    }
    if (enemy) {
        v.clear(); for (int i = kProWho; i <= kProHunt; ++i) v.push_back(kFirstId + i);
        for (int i : {kChaos, kPath}) v.push_back(kPowId + i);
        AddSub(c, "Protagonist", v);
        v = {kPowId + kPowPreset}; for (int i = kCBlink; i <= kCWind; ++i) v.push_back(kPowId + i); if (pro != 1) AddSub(c, "Corvo's Powers", v);
        v = {kPowId + kPowPreset}; for (int i = kDBlink; i <= kDBend; ++i) v.push_back(kPowId + i); if (pro != 0) AddSub(c, "Daud's Powers", v);
    }
    v.clear(); for (int i = kGod; i <= kConsole; ++i) v.push_back(kFirstId + i);
    AddSub(c, "Cheats", v);
    if (gPending.open) for (int i = 0; i < c->subs.count; ++i) Grow(c->subs.data[i].settings)->id = kStartId;  // the start button on every page
}
static int gTestPage;  // test channel: the page shown first (a hidden window takes no menu input)
using FillFn = void(__thiscall*)(UObject*, TArray<DisCategory>*); static FillFn oFill;
static void __fastcall MyFill(UObject* movie, void*, TArray<DisCategory>* out) {
    if (gPending.open) out->count = 0;
    DisCategory* c = Grow(*out); c->name = Str(gPending.open ? "Mission Setup" : "Sandbox");
    BuildPage(c);
    if (gTestPage > 0 && gTestPage < c->subs.count) std::swap(c->subs.data[0], c->subs.data[gTestPage]);
    Log("sandbox options page added (%d categories, %d pages, hero %d)", out->count, c->subs.count, Hero());
    oFill(movie, out);  // turns the list into the Scaleform page
}
// A change that adds or removes rows or pages: the game's own single-category refresh (0xbe3840 builds it and calls RefreshCategory), then the sub-tabs again.
static struct { UObject* movie = nullptr; int id = 0, step = 0; double at = 0; } gRebuild;
static void Free(DisCategory& c) {
    for (int i = 0; i < c.subs.count; ++i) { Realloc(c.subs.data[i].name.data, c.subs.data[i].name.max * 2, 0); Realloc(c.subs.data[i].settings.data, c.subs.data[i].settings.max * static_cast<int>(sizeof(DisSetting)), 0); }
    Realloc(c.subs.data, c.subs.max * static_cast<int>(sizeof(DisSub)), 0); Realloc(c.name.data, c.name.max * 2, 0);
}
static void Rebuild() {
    UObject* m = gRebuild.movie; char p[160];
    if (gRebuild.step == 0) {
        gfx::Value sub; gfx::Get(m, "_root.optionsMenu_mc._optionsSubCategoryIdx", &sub);
        DisCategory c = {}; c.name = Str(gPending.open ? "Mission Setup" : "Sandbox"); BuildPage(&c);
        reinterpret_cast<void(__thiscall*)(UObject*, DisCategory*)>(0xbe3840)(m, &c); Free(c);
        bool ok = gfx::Invoke(m, "_root.optionsMenu_mc", "UpdateSubTabs") && gfx::Invoke(m, "_root.optionsMenu_mc", "InitSubTabs");
        gfx::Value i(sub.kind() == 3 ? sub.num : 0.0); ok = gfx::Invoke(m, "_root.optionsMenu_mc._subTabs_mc._tabs_mc", "SetTabFocus", &i, 1) && ok;
        gfx::Get(m, "_root.optionsMenu_mc", &sub); sub.Set("_optionsSubCategoryIdx", i); gfx::Invoke(m, "_root.optionsMenu_mc", "FillList");
        Log("sandbox page rebuilt %d (page %g)", ok, i.num); gRebuild.step = 1; gRebuild.at = Now() + 0.3; return;
    }
    for (int i = 0; i < 32; ++i) {  // back on the row that changed
        gfx::Value id; sprintf_s(p, "_root.optionsMenu_mc._options_mc._listContent.%d.Setting_Id", i);
        if (!gfx::Get(m, p, &id) || id.kind() != 3) break;
        if (static_cast<int>(id.num) != gRebuild.id) continue;
        gfx::Value sel, n(static_cast<double>(i)); if (gfx::Get(m, "_root.optionsMenu_mc._options_mc.sel", &sel)) sel.Invoke("RollOver", &n, 1);
        break;
    }
    gRebuild.movie = nullptr;
}
static void Row(UObject* movie, gfx::Value* out, int id, const char* label, const std::vector<const char*>& names, int value) {
    gfx::Object(movie, out); gfx::Value arr; gfx::Array(movie, &arr);
    std::wstring w = ue::W(label); out->Set("Setting_Id", gfx::Value(double(id))); out->Set("Setting_Name", gfx::Value(w.c_str()));
    for (auto n : names) { std::wstring s = ue::W(n); arr.Push(gfx::Value(s.c_str())); }
    out->Set("Mapping_Type", gfx::Value(3.0)); out->Set("Mapping_Names", arr); out->Set("Setting_Value", gfx::Value(double(value)));
}
// Enemy types of each mission before it loads, by the game's own mission number (DishonoredGameInfo.m_MissionsGame in
// DefaultGame.ini: -1 the Empress's tower, 0-8 the campaign, 11-14 The Knife of Dunwall, 16-20 The Brigmore Witches),
// from tools/mission_roster.py. roles: bit r = Play As value r.
struct Roster { int mission, roles; };
static const Roster kRoster[] = {
#include "roster.inc"
};
static int RoleMask() {
    if (InGame()) return LevelRoles();
    if (!gPending.movie) return 0x7e;  // Options from the main menu: no mission chosen yet
    // A DLC's own main menu lists its missions from DisDLC06MoviePlayerMainMenu.m_FirstMissionNumber (+0x310: 12 or 16).
    std::string m = Map(); bool dlc = m.find("DLC06") != std::string::npos || m.find("DLC07") != std::string::npos;
    int first = dlc ? gPending.movie->at<int>(0x310) : 0, a = first + gPending.arg, b = a;
    if (gPending.fn == "OnNewGameClicked") { a = first - 1; b = first; }  // New Game: the prologue (-1, 11) and the first mission
    int roles = 0; bool known = false;
    for (const Roster& r : kRoster) if (r.mission == a || r.mission == b) { roles |= r.roles; known = true; }
    return known ? roles : 0;  // a mission without a table: only "Nearest enemy"
}
// The values a row offers: Play As only the enemy types of the mission; normal play has no enemy to take a loadout from.
// Kept per row id from the moment the row is built, so a choice maps back even if the level changed meanwhile.
static std::map<int, std::vector<int>> gShown;
static std::vector<int> Shown(int i) {
    std::vector<int> v; int mask = i == kRole ? RoleMask() : 0;
    for (int k = 0; k < static_cast<int>(gSet[i].names.size()); ++k)
        if ((i == kRole && k > 0 && k < 7 && !(mask & 1 << k)) || ((i == kGear || i == kPowers) && gSet[kRole].value == 0 && k == kAsEnemy)) continue; else v.push_back(k);
    return v;
}
using BuildFn = void(__thiscall*)(UObject*, DisSetting*, gfx::Value*); static BuildFn oBuild;
static void __fastcall MyBuild(UObject* movie, void*, DisSetting* s, gfx::Value* out) {
    if (s->id == kStartId) {  // a link button like "Modify video settings": its click calls DisplayStorageDeviceSelection (MenuEvent)
        Row(movie, out, kStartId, gPending.fn == "OnNewGameClicked" ? "Start new game" : "Start mission", {}, 0); out->Set("DeviceSelectionMenu", gfx::Value(true)); }
    else if (s->id >= kPowId && s->id < kPowId + kPowCount) { Setting& v = gPow[s->id - kPowId]; Row(movie, out, s->id, v.label, v.names, v.value); }
    else if (s->id >= kMineId && s->id < kMineId + kMineCount) {
        int i = s->id - kMineId; Setting& v = gMine[i]; std::string l = v.label;
        if (i >= kCPBlink && Hero() < 0) l += i >= kDPBlink ? " (Daud)" : " (Corvo)";  // both characters' powers before the mission is known
        Row(movie, out, s->id, l.c_str(), v.names, v.value); }
    else if (s->id >= kFirstId && s->id < kFirstId + kCount) {
        Setting& v = gSet[s->id - kFirstId]; std::vector<int>& shown = gShown[s->id] = Shown(s->id - kFirstId); std::vector<const char*> names; int at = static_cast<int>(shown.size()) - 1;
        for (size_t k = 0; k < shown.size(); ++k) { names.push_back(v.names[shown[k]]); if (shown[k] == v.value) at = static_cast<int>(k); }
        if (s->id - kFirstId != kRole && at == static_cast<int>(shown.size()) - 1 && shown.back() != v.value) at = 0;  // presets: As the enemy reads As the campaign
        Row(movie, out, s->id, v.label, names, at); }
    else oBuild(movie, s, out);
}
// The Missions screen's DLC tab opens the Dunwall City Trials or a DLC's own main menu, where its New Game and Missions get the setup page.
static bool gDLCTab;
void MenuInit() {
    oFill = reinterpret_cast<FillFn>(Hook(0xbe3690, reinterpret_cast<void*>(MyFill), 5));
    oBuild = reinterpret_cast<BuildFn>(Hook(0xbdb450, reinterpret_cast<void*>(MyBuild), 5));
}
// The DLCs' own main menus (DisDLC06/07MoviePlayerMainMenu) have no Options screen. There the page opens in the game's
// pause-menu movie (pGlobalUIManager.pPauseMenu, idle on a menu level; given the base pause SWF, which holds the Options
// screen, if it has none), over the DLC menu, which is hidden with its inputs off until the page closes.
static UObject* gHost;
static UObject* Page() { return gHost ? gHost : gPending.movie; }
static bool DLCMenu(UObject* o) { return o && ue::IsA(o, ue::Cls("DisDLC06MoviePlayerMainMenu")); }
static void ShowMenu(UObject* m, bool on) {
    gfx::Value v(on), r; gfx::Invoke(m, "_root.inputs", "EnableInputs", &v, 1); if (gfx::Get(m, "_root", &r) && r.kind() >= 6) r.Set("_visible", v);
}
static UObject* OpenHost(UObject* dlc) {
    UObject* ui = nullptr; for (UObject* u : ue::All(ue::Cls("DisGlobalUIManager"))) if (!(u->flags[0] & 0x200)) ui = u;
    UObject* h = ui ? ui->at<UObject*>(0x2ec) : nullptr; if (!h) return nullptr;
    if (!h->at<UObject*>(0xc0)) {  // MovieInfo: referenced from there, the loaded SWF is kept
        LoadPackage("UI_PauseMenu_SF");
        for (UObject* s : ue::All(ue::Cls("SwfMovie"))) if (ue::Full(s) == "UI_PauseMenu.PauseMenu") h->at<UObject*>(0xc0) = s;
    }
    struct { int paused, ret; } p = {0, 0}; if (h->at<UObject*>(0xc0)) ue::Call(h, "Start", &p);
    Log("mission setup in %s (%s): %d", ue::Full(h).c_str(), ue::Full(h->at<UObject*>(0xc0)).c_str(), p.ret);
    if (!p.ret) return nullptr;
    ShowMenu(dlc, false); return h;
}
static void CloseHost() {
    UObject* h = gHost; gHost = nullptr; if (!h) return;
    if (ue::Alive(h)) { int unload = 0; ue::Call(h, "Close", &unload); }
    if (gPending.movie && ue::Alive(gPending.movie)) ShowMenu(gPending.movie, true);
}
static void Start() {
    if (!gPending.movie) return;
    if (gHost || DLCMenu(gPending.movie)) {  // a DLC menu: its own New Game / mission start, under screens it never left
        CloseHost(); auto p = gPending; gPending.pass = true; Log("start %s(%d)", p.fn.c_str(), p.arg); SandboxRestart();
        int arg[4] = {p.arg}; ue::Call(p.movie, p.fn.c_str(), arg); gPending.pass = false;
        if (p.fn == "OnNewGameClicked") { gPending.movie = nullptr; gPending.open = false; }  // the mission one stays armed: "No" on the autosave box
        return;
    }
    auto p = gPending; gPending.movie = nullptr; gPending.open = false; gPending.pass = true;
    Log("start %s(%d)", p.fn.c_str(), p.arg); SandboxRestart();
    if (p.fn == "OnNewGameClicked") {  // back to the game's own difficulty screen, which starts the game
        gfx::Invoke(p.movie, "_root.optionsMenu_mc", "Close");
        ue::Call(p.movie, "OnNewGameClicked");
        gfx::Value save(true); gfx::Invoke(p.movie, "_root.newGame_mc", "SetNewGame", &save, 1);
        gfx::Value to(L"NewGameScreen"); gfx::Invoke(p.movie, "_root.TransitionHandler", "TransitionTo", &to, 1);
        gHideMain = p.movie; gHideMainAt = Now() + 0.9;
    } else {  // the game's "overwrite autosaves" box; "No" comes back to this page, so it stays armed until the map loads
        int arg[4] = {p.arg}; ue::Call(p.movie, p.fn.c_str(), arg); gPending.movie = p.movie; gPending.fn = p.fn; gPending.arg = p.arg; gPending.open = true; }
    gPending.pass = false;
}
// The start screen ("PRESS ANY KEY" over the DISHONORED logo) stays drawn when the menus are reached without pressing a key
// (a main menu opened by a map change). Hidden with the page and not shown again on leaving: the page returns to the main
// menu bar, which has its own logo, and the game's StartScreen.Open sets _visible itself whenever it shows that screen.
static void HideStartScreen(UObject* m) { gfx::Value s; if (gfx::Get(m, "_root.startScreen_mc", &s) && s.kind() >= 6) s.Set("_visible", gfx::Value(false)); }
static void OpenPage() {
    UObject* m = gPending.movie; bool dlc = DLCMenu(m);
    if (dlc && !gHost) {  // the movie builds its clips on its first frames: the page a moment later
        if (!(gHost = OpenHost(m))) { Log("mission setup: no movie for the page"); Start(); return; }
        gPending.open = false; gPending.at = Now() + 0.5; return;
    }
    if (dlc) m = gHost;
    ue::Call(m, "OnOptionsClicked");
    gfx::Value opt; bool ok = gfx::Get(m, "_root.optionsMenu_mc", &opt);
    HideStartScreen(m);
    // Not CloseMissionsMenu: MissionsMenu.Close reopens the main menu bar, which then takes the A and B inputs from this page.
    if (!dlc && gPending.fn == "OnMissionSelected") { gfx::Invoke(m, "_root.missions_mc._slide_mc", "RemoveInputs"); gfx::Invoke(m, "_root.missions_mc", "Close"); }
    if (!dlc && gPending.fn == "OnNewGameClicked") gfx::Invoke(m, "_root.newGame_mc._menu_mc", "Close");  // the difficulty list and its screen; its delayed InitInputs would take A and B
    if (!dlc) gfx::Invoke(m, "_root.mainMenu_mc", "Close");  // before SetMenu: closing the bar disables _root.inputs
    else gfx::Invoke(m, "_root.pauseMenu_mc", "Close");    // the pause list (the pause SWF has no screen transitions); also before SetMenu
    gfx::Value texts; if (gfx::Get(m, "_root.texts", &texts)) texts.Set("t_Modify_StorageDevice", gfx::Value(L"START"));  // the start button's text (no storage device row on PC)
    ok = opt.Invoke("SetMenu") && ok;
    gfx::Value to(L"OptionsScreen"); ok = (gfx::Invoke(m, "_root.TransitionHandler", "TransitionTo", &to, 1) || dlc) && ok;
    Log("mission setup page %d", ok); gTitleAt = Now() + 0.4;
    if (!ok) Start();  // never block the mission because of a menu
}
// The start link's idle text is the empty value of SetLink(''): write START into it (the list is rebuilt on every sub-page).
static void StartLabel(UObject* m) {
    char p[160];
    for (int i = 0; i < 24; ++i) {
        gfx::Value id; sprintf_s(p, "_root.optionsMenu_mc._options_mc._listContent.%d.Setting_Id", i);
        if (!gfx::Get(m, p, &id) || id.kind() != 3) return;
        if (id.num != kStartId) continue;
        gfx::Value t; sprintf_s(p, "_root.optionsMenu_mc._options_mc.sel._elementContainer.widget%d._stepper_mc._txtValue_mc.txt", i);
        if (gfx::Get(m, p, &t) && t.kind() >= 6) t.Set("text", gfx::Value(L"START"));
        return;
    }
}
void MenuTick() {
    if (gRebuild.movie && Now() > gRebuild.at) Rebuild();
    bool menu = Map().find("MainMenu") != std::string::npos;  // the main menu movie goes away with its level (a mission or the Dunwall City Trials)
    if ((gPending.open && InGame()) || (gPending.movie && (!menu || !ue::Alive(gPending.movie)))) { gPending.movie = nullptr; gPending.open = false; gPending.at = 0; gHost = nullptr; }
    if (gRebuild.movie && !ue::Alive(gRebuild.movie)) gRebuild.movie = nullptr;
    static double labelAt; if (gPending.open && gPending.movie && Now() > labelAt) { labelAt = Now() + 0.25; StartLabel(Page()); }
    if (gTitleAt && Now() > gTitleAt) { gTitleAt = 0; if (gPending.open && gPending.movie) { gfx::Value t(L"MISSION SETUP"); gfx::Invoke(Page(), "_root.optionsMenu_mc._title_mc", "SetTitle", &t, 1); } }
    if (gHideMain && Now() > gHideMainAt) {  // closing the bar disables _root.inputs and drops A/B: give them back to the difficulty list
        gfx::Invoke(gHideMain, "_root.mainMenu_mc", "Close"); gfx::Invoke(gHideMain, "_root.newGame_mc._menu_mc", "InitInputs"); gHideMain = nullptr; }
    if (gPending.movie && gPending.at && Now() > gPending.at) {
        gPending.at = 0;
        if (gPending.start) { gPending.start = false; Start(); } else if (!gPending.open) { gPending.open = true; OpenPage(); }
    }
}
bool MenuEvent(UObject* o, const std::string& fn, void* parms) {
    int* p = static_cast<int*>(parms);
    if (fn == "OnSettingChange" && p && p[0] >= kFirstId) {
        int v = static_cast<int>(*reinterpret_cast<float*>(p + 1) + 0.5f);
        if (p[0] >= kPowId) { int k = p[0] - kPowId; if (k < kPowCount && v >= 0 && v < static_cast<int>(gPow[k].names.size())) { if (k == kPowPreset) PowerPreset(v); else gPow[k].value = v; SaveSettings(); Log("power %s = %s", gPow[k].key, gPow[k].names[v]); } return true; }
        if (p[0] >= kMineId) { int k = p[0] - kMineId; if (k < kMineCount && v >= 0 && v < static_cast<int>(gMine[k].names.size())) { gMine[k].value = v; SaveSettings(); Log("loadout %s = %s", gMine[k].key, gMine[k].names[v]); } return true; }
        int i = p[0] - kFirstId; auto sh = gShown.find(p[0]); if (sh != gShown.end() && v >= 0 && v < static_cast<int>(sh->second.size())) v = sh->second[v];
        if (i < kCount && v >= 0 && v < static_cast<int>(gSet[i].names.size())) {
            gSet[i].value = v; SaveSettings(); Log("%s = %s", gSet[i].key, gSet[i].names[v]);
            if (i == kRole || i == kProWho || i == kGear || i == kPowers) { gRebuild.movie = o; gRebuild.id = p[0]; gRebuild.step = 0; gRebuild.at = Now() + 0.05; }
        }
        return true;
    }
    if (fn == "OnDLCTabSelected" || fn == "OnCampaignTabSelected" || fn == "OnMissionsClicked") { gDLCTab = fn == "OnDLCTabSelected"; Log("%s", fn.c_str()); }
    if (fn == "DisplayStorageDeviceSelection" && gPending.open) { SaveSettings(); gPending.start = true; gPending.at = Now() + 0.05; Log("mission setup: start"); return true; }
    gfx::Value opt;  // a DLC's own main menu has no Options screen: the page opens in another movie (OpenHost)
    if ((fn == "OnMissionSelected" || fn == "OnNewGameClicked") && !gPending.pass && !(fn == "OnMissionSelected" && gDLCTab) && ((gfx::Get(o, "_root.optionsMenu_mc", &opt) && opt.kind() >= 6) || DLCMenu(o))) {
        gPending.movie = o; gPending.fn = fn; gPending.arg = p ? p[0] : 0; gPending.open = false; gPending.start = false; gPending.at = Now() + 0.1;
        Log("%s(%d): showing the setup page first", fn.c_str(), gPending.arg); return true;
    }
    if (fn == "OnLeaveOptions" && gPending.open && gHost) { Log("mission setup left"); CloseHost(); gPending.movie = nullptr; gPending.open = false; return true; }  // back to the DLC menu's own screen
    if (fn == "OnLeaveOptions" && gPending.open) { Log("mission setup left"); gPending.movie = nullptr; gPending.open = false; return false; }
    return false;
}
// Test channel: does what the menu buttons do (a hidden window gets no menu input).
void MenuTest(const std::string& what, int a, float b) {
    UObject* m = nullptr; for (UObject* o : ue::All(ue::Cls(what == "pauseoptions" ? "DisGFxMoviePlayerPauseMenu" : "DisGFxMoviePlayerMainMenu"))) if (!(o->flags[0] & 0x200)) m = o;
    if (!m) { Log("  no main menu"); return; }
    auto go = [&](const char* ext, const char* mc, const char* fn, const wchar_t* cam) {
        if (!MenuEvent(m, ext, nullptr)) ue::Call(m, ext);
        bool ok = gfx::Invoke(m, mc, fn); gfx::Invoke(m, "_root.mainMenu_mc", "Close"); gfx::Value to(cam); ok = gfx::Invoke(m, "_root.TransitionHandler", "TransitionTo", &to, 1) && ok; Log("  %s %d", ext, ok);
    };
    if (what == "pauseoptions") { if (!m->at<void*>(0x38)) { Log("  pause menu not open"); return; } ue::Call(m, "OnOptionsClicked"); gfx::Value v; Log("  optionsMenu_mc %d pauseMenu_mc %d TransitionHandler %d", gfx::Get(m, "_root.optionsMenu_mc", &v), gfx::Get(m, "_root.pauseMenu_mc", &v), gfx::Get(m, "_root.TransitionHandler", &v)); bool a1 = gfx::Invoke(m, "_root.optionsMenu_mc", "SetMenu"); gfx::Value to(L"OptionsScreen"); Log("  setmenu %d transition %d", a1, gfx::Invoke(m, "_root.TransitionHandler", "TransitionTo", &to, 1)); }
    else if (what == "options") go("OnOptionsClicked", "_root.optionsMenu_mc", "SetMenu", L"OptionsScreen");
    else if (what == "missions") go("OnMissionsClicked", "_root.missions_mc", "SetMissionsMenu", L"MissionsScreen");
    else if (what == "newgame") { if (!MenuEvent(m, "OnNewGameClicked", nullptr)) ue::Call(m, "OnNewGameClicked"); gfx::Value s(true); gfx::Invoke(m, "_root.newGame_mc", "SetNewGame", &s, 1); }
    else if (what == "pick") { int p[4] = {a}; const char* fn = "OnMissionSelected"; if (!MenuEvent(m, fn, p)) ue::Call(m, fn, p); Log("  %s(%d)", fn, a); }
    else if (what == "set") { struct { int id; float v; } p = {a, b}; UObject* t = m; if (!MenuEvent(t, "OnSettingChange", &p)) Log("  not ours"); }
    else if (what == "page") gTestPage = a;
    else if (what == "pass") gPending.pass = a != 0;  // the game's own New Game / mission start, without the setup page
    else if (what == "leave") { if (!MenuEvent(m, "OnLeaveOptions", nullptr)) ue::Call(m, "OnLeaveOptions"); }
}
}
