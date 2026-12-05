// Console commands in the style of the Call of Duty games.
#include "mod.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace mod {
static float gSpeed = 1, gScale = 1; static int gFly; static bool gFreeze; static Vec gFlyPos;
static const char* const kNames[] = {"god", "demigod", "noclip", "ufo", "notarget", "give", "take", "infmana", "infammo", "timescale", "g_speed", "jump_height", "g_gravity", "cg_fov", "kill", "killall", "ai_killall", "ai_freeze", "ai_list",
    "spawn", "setviewpos", "viewpos", "goto", "bring", "resurrect", "heal", "health", "mana", "map", "devmap", "fast_restart", "map_restart", "difficulty", "power", "playas", "sandbox", "sandbox_restart", "respawns", "distance", "status", "mapname", "pause", "quit", "disconnect", "help", "cmdlist", "clear", nullptr};
const char* const* CheatNames() { return kNames; }
static UObject* Cheats() {
    UObject* pc = Controller(); UObject* c = pc ? ue::Get<UObject*>(pc, "CheatManager") : nullptr;
    if (!c && pc) { c = NewObject(ue::Cls("DishonoredCheatManager"), pc); ue::Set(pc, "CheatManager", c); }
    return c;
}
static const char* OnOff(int v) { return v ? "ON" : "OFF"; }
static int Toggle(const std::vector<std::string>& a, int cur) { return a.size() > 1 ? (a[1] == "on" ? 1 : atoi(a[1].c_str())) : !cur; }
static float Num(const std::vector<std::string>& a, size_t i, float d) { return a.size() > i ? static_cast<float>(atof(a[i].c_str())) : d; }
struct AmmoInfo { int count, capacity; };
static TArray<AmmoInfo>* Ammo(UObject* pawn) { UObject* inv = ue::Get<UObject*>(pawn, "m_pInventory"); return inv ? ue::Field<TArray<AmmoInfo>>(inv, "m_AmmoInfo") : nullptr; }
void SetAmmo(UObject* pawn, int type, int count) { auto* t = Ammo(pawn); if (t && type < t->count) t->data[type].count = count < 0 ? t->data[type].capacity : count; }
static void Elixirs(UObject* pawn, int type, int n) { UObject* inv = ue::Get<UObject*>(pawn, "m_pInventory"); if (int* e = inv ? ue::Field<int>(inv, "m_ElixirCounts") : nullptr) e[type] = n; }
std::vector<std::string> PowerNames() {
    std::vector<std::string> v; UObject* pc = ue::Get<UObject*>(Player(), "m_pPowersComponent"); auto* t = pc ? ue::Field<TArray<uint8_t>>(pc, "m_Powers") : nullptr;
    for (int i = 0; t && i < t->count; ++i) v.push_back(ue::Str(*reinterpret_cast<FName*>(t->data + i * 0x1c))); return v;
}
void AddPower(const char* name, int level) {
    UObject* c = Cheats(); struct { FName n; int level; } p = {ue::MakeName(name), level};
    if (c && p.n.index) ue::Call(c, "AddPower", &p); else Print("No power called %s.", name);
}
void Powers(bool all) { if (UObject* c = Cheats()) ue::Call(c, all ? "MaxPowers" : "MinPowers"); }
// The engine's power names for the Your Powers rows (Corvo's, then Daud's).
static const char* const kPowerName[kMineCount] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    "Blink", "DarkVision", "BendTime", "Possession", "DevouringSwarm", "WindBlast", "Vitality", "ShadowKill", "Celerity", "BloodThirsty",
    "Transversal", "DaudDarkVision", "SummonAssassin", "Pull", "BendTime", "ArcaneBond", "Vitality", "ShadowKill", "Celerity", "BloodThirsty"};
bool MineApplies(int i, bool, int hero) {
    if (i == kWRazor || i == kWSticky) return hero != 1;                // Corvo's gadgets: Daud has no slot for them
    if (i >= kWBolt && i <= kWChoke) return hero != 0;                  // Daud's
    if (i == kDPPull) return Map().find("DLC06") == std::string::npos;  // The Brigmore Witches' power, unknown in The Knife of Dunwall
    if (i >= kCPBlink && i < kDPBlink) return hero != 1;
    if (i >= kDPBlink) return hero != 0;
    return true;
}
static int PowerLevel(const char* name) {
    UObject* pc = ue::Get<UObject*>(Player(), "m_pPowersComponent"); auto* t = pc ? ue::Field<TArray<uint8_t>>(pc, "m_Powers") : nullptr;
    for (int i = 0; t && i < t->count; ++i) if (_stricmp(ue::Str(*reinterpret_cast<FName*>(t->data + i * 0x1c)).c_str(), name) == 0) return *reinterpret_cast<int*>(t->data + i * 0x1c + 0x18);
    auto* a = ue::Field<TArray<UObject*>>(Player(), "m_ActivePowers");  // passives live in the powers component, actives as components of the pawn
    for (int i = 0; a && i < a->count; ++i) if (a->data[i] && _stricmp(ue::Str(a->data[i]->at<FName>(0x6c)).c_str(), name) == 0) return a->data[i]->at<int>(0x88);
    return -1;  // not given
}
// Your Powers set to None, All or Custom, through the cheat manager's AddPower / RemovePower.
void GivePowers(int preset, bool daud) {
    UObject* c = Cheats(); if (!c) return;
    for (int i = daud ? kDPBlink : kCPBlink; i <= (daud ? kDPBlood : kCPBlood); ++i) {
        if (!MineApplies(i, false, daud)) continue;  // Pull outside The Brigmore Witches
        const char* n = kPowerName[i]; int want = preset == kAll ? 2 : preset == kNone ? 0 : gMine[i].value, have = PowerLevel(n);
        if (have == want || (have < 0 && !want)) continue;  // active powers join the list only once given
        struct { FName n; int level; } p = {ue::MakeName(n), want};
        if (want) ue::Call(c, "AddPower", &p); else ue::Call(c, "RemovePower", &p.n);
        Log("power %s %d -> %d (now %d)", n, have, want, PowerLevel(n));
    }
}
// Your Weapons set to None, All or Custom: the game's own add-item script action for each wanted item, its ammo full,
// and the unwanted ones taken out of their inventory slot (unless in hand: an empty slot is what a never-found item leaves).
struct Item { const char *corvo, *daud, *slot; std::vector<int> rows; };
static const Item kItems[] = {
    {"Twk_Inv_SwordCorvo", "DLC06_Inv_SwordAssassin_Daud", "DishonoredWepSword", {kWSword}},
    {"Twk_Inv_PistolCorvo", "Twk_Inv_PistolCorvo", "DishonoredWepPistol", {kWPistol, kWExplosive}},
    {"Twk_Inv_CrossbowCorvo", "DLC06_Inv_WristbowDaud", "DisWepCrossbow", {kWCrossbow, kWSleep, kWFire, kWBolt}},
    {"Twk_Inv_GrenadeCorvo", "DLC06_Inv_GrenadeDaud", "DisWepGrenade", {kWGrenade, kWSticky, kWChoke}},
    {"Twk_Inv_SpringRazorCorvo", nullptr, "DisGadget_SpringRazor", {kWRazor}},
    {nullptr, "DLC06_Inv_ArcMine", "DisDLC06Gadget_ArcMine", {kWArcMine}},
    {nullptr, "DLC06_Inv_StunMine", "DisDLC06Gadget_ArcMineStun", {kWStunMine}},
};
static double gLoadoutAt;
void LoadoutApplied() { gLoadoutAt = Now() + 0.5; }
static double gWeaponsRetry; static int gWeaponsPreset; static bool gWeaponsDaud;
static UObject* ItemTweak(const char* name) { for (UObject* o : ue::All(ue::Cls("DisTweaks_InventoryItem"))) if (ue::Name(o) == name) return o; return nullptr; }
void GiveWeapons(int preset, bool daud) {
    static const int kAmmo[] = {-1, 0, 2, 3, 4, 1, 6, 7, 5, 8, 9, 11, 10};  // eDisAmmoType of each weapon row
    UObject* p = Player(); UObject* inv = ue::Get<UObject*>(p, "m_pInventory"); auto* sl = inv ? ue::Field<TArray<uint8_t>>(inv, "m_Slots") : nullptr; if (!sl) return;
    auto want = [&](int row) { return preset == kAll || (preset == kCustom && gMine[row].value && MineApplies(row, false, daud)); };
    for (const Item& it : kItems) {
        const char* name = daud ? it.daud : it.corvo; if (!name) continue;
        bool on = false; for (int r : it.rows) on = on || want(r);
        int slot = -1; for (int i = 0; i < sl->count; ++i) { UObject* t = *reinterpret_cast<UObject**>(sl->data + i * 12 + 4); if (t && ue::Name(t) == it.slot) slot = i; }
        if (slot < 0) continue;  // this character has no place for it
        UObject*& have = *reinterpret_cast<UObject**>(sl->data + slot * 12);
        if (on && !have) {
            UObject* t = ItemTweak(name); UObject* act = t ? NewObject(ue::Cls("DisSeqAct_AddInventoryItem"), Controller()) : nullptr;  // never rooted, like Blind's
            if (act) { act->at<UObject*>(0xf8) = t; act->at<uint32_t>(0xfc) = 0; ue::Call(p, "OnAddInventoryItem", &act); }
            Log("weapon %s added %d", name, have != nullptr);
        } else if (!on && have) {
            bool inHand = false; for (int u = 0; u < 3; ++u) inHand = inHand || inv->at<int>(0x44 + u * 0x28) == slot;
            if (inHand && !gWeaponsRetry) {  // empty hands first, then once more
                struct { UObject* cls; uint8_t usage; } q = {ue::Cls("DishonoredItemEmpty"), 1}; ue::Call(Controller(), "Dis_EquipItemByType", &q);
                gWeaponsRetry = Now() + 1.5; gWeaponsPreset = preset; gWeaponsDaud = daud;
            }
            if (!inHand) have = nullptr; Log("weapon %s %s", name, inHand ? "in hand: hands emptied first" : "taken");
        }
    }
    for (int i = kWPistol; i <= kWChoke; ++i) if (kAmmo[i] >= 0) SetAmmo(p, kAmmo[i], want(i) ? -1 : 0);
}
static bool Blind(UObject* npc, bool v) {
    UObject* c = ue::Get<UObject*>(npc, "Controller"); if (!c || !ue::Func(c->cls, "OnAISetSenses")) return false;
    UObject* act = NewObject(ue::Cls("DisSeqAct_AISetSenses"), Controller()); if (!act) return false;  // never rooted: it would keep the level alive
    act->at<uint32_t>(0xf8) = v ? 7 : 0; ue::Call(c, "OnAISetSenses", &act); return true;
}
bool OnDamage(UObject*, int*, UObject*) { return gSet[kGod].value == 1; }
// The world's time speed. DishonoredGameInfo's time update (exe 0x9fd2e0, every tick) sets its dilations back to 1,
// applies Bend Time and stores WorldInfo.TimeDilation = m_fCurrentPlayerTimeDilation (fstp at 0x9fd784); GameInfo.GameSpeed
// is never read, so SetGameSpeed and writes to TimeDilation did nothing. That store is scaled by the console's timescale,
// so it holds until changed (across maps too) and Bend Time still works on top of it.
static float gWorldScale = 1; static void* oDilationStore;
static __declspec(naked) void ScaledDilation() { __asm { fmul dword ptr [gWorldScale] } __asm { jmp dword ptr [oDilationStore] } }
void HookTimeScale() {
    static const uint8_t kStore[] = {0xd9, 0x98, 0x84, 0x03, 0x00, 0x00};  // fstp dword ptr [eax+0x384]
    if (memcmp(reinterpret_cast<void*>(0x9fd784), kStore, sizeof kStore) == 0) oDilationStore = Hook(0x9fd784, reinterpret_cast<void*>(ScaledDilation), 6);
    else Log("timescale: the game's time update is not where expected; timescale is off");
}
static void SetWorld(float timescale) { gWorldScale = timescale; }
static void Fly(int mode) {  // 0 walk, 1 noclip, 2 ufo
    UObject* p = Player(); gFly = mode;
    gFlyPos = p->at<Vec>(0xc4);
    struct { int a, b, c; } col = {mode == 0, mode == 0, 0}; ue::Call(p, "SetCollision", &col); ue::SetBool(p, "bCollideWorld", mode == 0);
    uint8_t phys[4] = {static_cast<uint8_t>(mode ? 4 : 2)}; ue::Call(p, "SetPhysics", phys);
    ue::SetBool(Controller(), "bCheatFlying", mode != 0);
    Print(mode == 2 ? "ufo ON" : mode ? "noclip ON" : "noclip OFF");
}
static void Look(Vec* f, Vec* r) {
    UObject* pc = Controller(); Rot v = pc->at<Rot>(0xd0); float k = 3.14159265f / 32768; float p = v.pitch * k, y = v.yaw * k;
    *f = {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)}; *r = {-std::sin(y), std::cos(y), 0};
}
void CheatTick(float dt) {
    UObject* p = Player(); UObject* pc = Controller();
    static UObject* lastPawn; static float baseSpeed, baseJump;
    if (p != lastPawn) { lastPawn = p; gFly = 0; gSpeed = 1; baseSpeed = ue::Get<float>(p, "GroundSpeed"); baseJump = ue::Get<float>(p, "JumpZ"); gLoadoutAt = Now() + 3; }
    if (gWeaponsRetry && Now() > gWeaponsRetry) { GiveWeapons(gWeaponsPreset, gWeaponsDaud); gWeaponsRetry = 0; }
    if (gLoadoutAt && Now() > gLoadoutAt) {  // normal play: your own loadout at mission start and after each map load (As the campaign leaves the game's)
        gLoadoutAt = 0; std::string m = Map(); bool daud = m.find("DLC06") != std::string::npos || m.find("DLC07") != std::string::npos;
        if (gSet[kRole].value == 0 && gSet[kGear].value >= kNone) GiveWeapons(gSet[kGear].value, daud);
        if (gSet[kRole].value == 0 && gSet[kPowers].value >= kNone) GivePowers(gSet[kPowers].value, daud);
        Log("loadout at map start: role %d weapons %d powers %d daud %d", gSet[kRole].value, gSet[kGear].value, gSet[kPowers].value, daud);
    }
    if (gSet[kGod].value) { int& h = p->at<int>(0x344); int m = ue::Get<int>(p, "HealthMax"); if (gSet[kGod].value == 1 && h > 0 && h < m) h = m; }
    static int scripted = -1;
    int want = gSet[kGod].value == 2; if (int* m = ue::Field<int>(p, "m_MinimumScriptedHealth")) { if (want && *m < 1) { scripted = *m; *m = 1; } else if (!want && scripted >= 0) { *m = scripted; scripted = -1; } }
    if (gSet[kMana].value) p->at<int>(0xa60) = p->at<int>(0xa64);
    if (gSet[kAmmo].value) for (int i = 0; i < 12; ++i) SetAmmo(p, i, -1);
    static bool nt; static double ntNext;
    if (gSet[kNoTarget].value || nt) { if (Now() > ntNext || bool(gSet[kNoTarget].value) != nt) { nt = gSet[kNoTarget].value != 0; ntNext = Now() + 2; for (UObject* n : Npcs()) { Blind(n, nt); if (nt) Forget(n, p); } } }   // blind, deaf and numb, and those already after you lose you
    if (gSpeed != 1) ue::Set(p, "GroundSpeed", baseSpeed * gSpeed);
    if (gFreeze) for (UObject* n : Npcs()) ue::Set(n, "CustomTimeDilation", 0.0001f);
    if (gFly) {
        Vec f, r; Look(&f, &r); Vec d; float sp = (GetKeyState(VK_SHIFT) & 0x8000) ? 2400.f : 900.f;
        if (!ConsoleOpen()) {  // the game's own movement axes (any binding or a gamepad), plus Space/C for up and down
            UObject* in = ue::Get<UObject*>(pc, "PlayerInput"); auto ax = [&](const char* n) { float v = in ? ue::Get<float>(in, n) : 0; return v > 0.05f ? 1.f : v < -0.05f ? -1.f : 0.f; };
            auto down = [](int k) { return (GetKeyState(k) & 0x8000) != 0; };
            if (gFly == 2) f = {f.x, f.y, 0};
            float fw = ax("aForward"), st = ax("aStrafe"), up = ax("aUp");
            if (!fw) fw = down('W') ? 1.f : down('S') ? -1.f : 0.f; if (!st) st = down('D') ? 1.f : down('A') ? -1.f : 0.f;
            if (down(VK_SPACE)) up = 1; if (down(VK_CONTROL) || down('C')) up = -1;
            d = f * fw + r * st; d.z += up;
        }
        gFlyPos = gFlyPos + d * (sp * dt);
        Teleport(p, gFlyPos, gFly == 1); p->at<Vec>(0x1b4) = Vec(); gFlyPos = p->at<Vec>(0xc4);
    }
    (void)pc;
}
static bool Kill(UObject* npc) {
    struct { int dmg; UObject* by; Vec loc, mom; UObject* type; int hit[7]; UObject* causer; } p = {}; p.dmg = 100000; p.by = Controller(); p.loc = npc->at<Vec>(0xc4); p.type = ue::Cls("DmgType_Crushed"); if (!p.type) p.type = ue::Cls("DamageType");
    if (npc == Player()) {  // the native damage path, so sandbox respawns see it; like CoD, kill works even in god mode
        struct Hit { int v[7]; }; Hit hit = {}; int god = gSet[kGod].value; gSet[kGod].value = 0; p.by = nullptr; int* floor = ue::Field<int>(npc, "m_MinimumScriptedHealth"); int keep = floor ? *floor : 0; if (floor) *floor = 0;
        using Fn = void(__thiscall*)(UObject*, int*, UObject*, Vec, Vec*, UObject*, Hit, UObject*);
        reinterpret_cast<Fn>(0xab07c0)(npc, &p.dmg, p.by, p.loc, &p.mom, p.type, hit, nullptr); gSet[kGod].value = god; if (floor) *floor = keep; return true;
    }
    return ue::Call(npc, "TakeDamage", &p);
}
static UObject* Aim(float* dist = nullptr) {
    UObject* p = Player(); Vec f, r; Look(&f, &r); Vec e = p->at<Vec>(0xc4); UObject* best = nullptr; float bd = 0.9f;
    for (UObject* n : Npcs()) { Vec d = n->at<Vec>(0xc4) - e; float l = Len(d); if (l < 1 || l > 8000) continue; float c = (d.x * f.x + d.y * f.y + d.z * f.z) / l; if (c > bd) { bd = c; best = n; if (dist) *dist = l; } }
    return best;
}
static void Give(const std::string& w, int n) {
    UObject* p = Player(); UObject* c = Cheats(); bool all = w == "all"; bool known = all;
    auto is = [&](const char* s) { if (w == s) known = true; return all || w == s; };
    if (is("health")) p->at<int>(0x344) = ue::Get<int>(p, "HealthMax");
    if (is("mana")) p->at<int>(0xa60) = p->at<int>(0xa64);
    if (is("ammo")) { for (int i = 0; i < 12; ++i) SetAmmo(p, i, -1); }
    if (is("elixirs")) { Elixirs(p, 0, 10); Elixirs(p, 1, 10); }
    if (is("money")) { int v = n > 0 ? n : 5000; ue::Call(c, "GiveMoney", &v); }
    if (is("runes")) { int v = n > 0 ? n : 50; ue::Call(c, "GiveRunes", &v); }
    if (is("charms")) for (int i = 0; i < (n > 0 ? n : 5); ++i) ue::Call(c, "GiveBoneCharm");
    if (is("upgrades")) ue::Call(c, "MaxUpgrades");
    if (is("powers")) ue::Call(c, "MaxPowers");
    if (is("keys")) ue::Call(c, "GiveAllUsableRequiredItems");
    if (!known) { for (auto& k : PowerNames()) if (_stricmp(w.c_str(), k.c_str()) == 0) { AddPower(k.c_str(), n > 0 ? n : 2); known = true; } }
    if (known) Print("Given: %s", w.c_str()); else Print("give all | health | mana | ammo | elixirs | money | runes | charms | upgrades | powers | keys | <power name>");
}
bool Cheat(const std::vector<std::string>& a) {
    const std::string& c = a[0]; UObject* p = Player(); std::string w = a.size() > 1 ? a[1] : "";
    if (c == "help" || c == "cmdlist") {
        std::string l; for (const char* const* n = kNames; *n; ++n) { l += *n; l += "  "; if (l.size() > 90) { Print("%s", l.c_str()); l.clear(); } } if (!l.empty()) Print("%s", l.c_str());
        Print("Switches take 0 or 1. give all, spawn guard, playas overseer, timescale 0.5 ... Tab completes, Page Up scrolls."); return true;
    }
    if (c == "quit") { PostMessageW(Window(), WM_CLOSE, 0, 0); return true; }
    if (c == "playas") { if (w.empty()) { for (size_t i = 0; i < gSet[kRole].names.size(); ++i) Print("%s%d %s", static_cast<int>(i) == gSet[kRole].value ? "> " : "  ", static_cast<int>(i), gSet[kRole].names[i]); return true; }
        int v = -1; for (size_t i = 0; i < gSet[kRole].names.size(); ++i) { std::string n = gSet[kRole].names[i]; for (char& ch : n) ch = static_cast<char>(tolower(ch)); if (n.find(w) != std::string::npos) { v = static_cast<int>(i); break; } }
        if (isdigit(static_cast<uint8_t>(w[0]))) v = atoi(w.c_str());
        if (v < 0 || v >= static_cast<int>(gSet[kRole].names.size())) Print("Unknown side."); else { gSet[kRole].value = v; SaveSettings(); SandboxRestart(); Print("You play as: %s", gSet[kRole].names[v]); } return true; }
    if (c == "sandbox") { Print("%s", SandboxStatus().c_str()); return true; }
    if (c == "respawns" || c == "distance") { Setting& s = gSet[c == "respawns" ? kRespawns : kDistance]; if (w.empty()) { Print("%s: %s", s.label, s.names[s.value]); return true; } int best = 0; int v = atoi(w.c_str()); for (size_t i = 0; i < s.names.size(); ++i) if (abs(atoi(s.names[i]) - v) < abs(atoi(s.names[best]) - v)) best = static_cast<int>(i); if (w == "unlimited" && c == "respawns") best = 7; s.value = best; SaveSettings(); Print("%s: %s", s.label, s.names[best]); return true; }
    bool mine = false; for (const char* const* n = kNames; *n; ++n) if (c == *n) mine = true;
    if (!mine) return false;
    if (c == "map" || c == "devmap" || c == "disconnect") {
        std::string m = c == "disconnect" ? "Dishonored_MainMenu" : w; if (m.empty()) { Print("map <name>, for instance map L_Streets1_P"); return true; }
        std::wstring cmd = ue::W("open " + m); struct { FString s; int log; FString r; } q = {ue::Wide(cmd.c_str()), 0, {}}; ue::Call(Controller(), "ConsoleCommand", &q); return true;
    }
    if (!InGame() || !p) { Print("Start a mission first."); return true; }
    if (c == "god") { gSet[kGod].value = Toggle(a, gSet[kGod].value == 1) ? 1 : 0; Print("godmode %s", OnOff(gSet[kGod].value)); SaveSettings(); }
    else if (c == "demigod") { gSet[kGod].value = Toggle(a, gSet[kGod].value == 2) ? 2 : 0; Print("demigod mode %s", OnOff(gSet[kGod].value)); SaveSettings(); }
    else if (c == "notarget") { gSet[kNoTarget].value = Toggle(a, gSet[kNoTarget].value) != 0; Print("notarget %s", OnOff(gSet[kNoTarget].value)); SaveSettings(); }
    else if (c == "infmana") { gSet[kMana].value = Toggle(a, gSet[kMana].value) != 0; Print("infinite mana %s", OnOff(gSet[kMana].value)); SaveSettings(); }
    else if (c == "infammo") { gSet[kAmmo].value = Toggle(a, gSet[kAmmo].value) != 0; Print("infinite ammo %s", OnOff(gSet[kAmmo].value)); SaveSettings(); }
    else if (c == "noclip") Fly(Toggle(a, gFly == 1) ? 1 : 0);
    else if (c == "ufo") Fly(Toggle(a, gFly == 2) ? 2 : 0);
    else if (c == "give") Give(w, static_cast<int>(Num(a, 2, 0)));
    else if (c == "power") { if (w.empty()) { for (auto& k : PowerNames()) Print("  %s", k.c_str()); } else Give(w, static_cast<int>(Num(a, 2, 2))); }
    else if (c == "take") { if (w == "powers") Powers(false); else if (w == "ammo") for (int i = 0; i < 12; ++i) SetAmmo(p, i, 0); else { Powers(false); for (int i = 0; i < 12; ++i) SetAmmo(p, i, 0); p->at<int>(0xa60) = 0; w = "all"; } Print("Taken: %s", w.c_str()); }
    else if (c == "timescale") { gScale = Num(a, 1, 1); if (gScale < 0.05f) gScale = 0.05f; if (gScale > 10) gScale = 10; SetWorld(gScale); Print("timescale %g", gScale); }
    else if (c == "pause") { UObject* wi = ue::Get<UObject*>(Controller(), "WorldInfo"); bool on = wi && ue::Get<UObject*>(wi, "Pauser"); struct { int p; int d[3]; int r; } q = {!on, {}, 0}; ue::Call(Controller(), "SetPause", &q); Print("pause %s", OnOff(!on)); }
    else if (c == "g_speed") { gSpeed = Num(a, 1, 190) / 190; Print("g_speed %g", gSpeed * 190); if (gSpeed == 1) gSpeed = 1.0001f; }
    else if (c == "jump_height") { float v = Num(a, 1, 39); ue::Set(p, "JumpZ", 420.f * std::sqrt(v / 39)); Print("jump_height %g", v); }
    else if (c == "g_gravity") { float v = Num(a, 1, 800); ue::Set(ue::Get<UObject*>(Controller(), "WorldInfo"), "WorldGravityZ", -520.f * v / 800); Print("g_gravity %g", v); }
    else if (c == "cg_fov") { float v = Num(a, 1, 75); ue::Call(Controller(), "FOV", &v); ue::Set(Controller(), "DefaultFOV", v); ue::Set(Controller(), "DesiredFOV", v); Print("cg_fov %g", v); }
    else if (c == "heal" || c == "health") { int v = a.size() > 1 ? atoi(w.c_str()) : ue::Get<int>(p, "HealthMax"); p->at<int>(0x344) = v < 1 ? 1 : v; Print("health %d", p->at<int>(0x344)); }
    else if (c == "mana") { p->at<int>(0xa60) = a.size() > 1 ? atoi(w.c_str()) : p->at<int>(0xa64); Print("mana %d", p->at<int>(0xa60)); }
    else if (c == "resurrect") { UObject* act = nullptr; ue::Call(p, "OnPlayerResurrect", &act); Print("resurrected"); }
    else if (c == "kill") Kill(p);
    else if (c == "killall" || c == "ai_killall") { int n = 0; for (UObject* x : Npcs()) if ((w == "all" || Hostile(x)) && Kill(x)) ++n; Print("%d killed", n); }
    else if (c == "ai_freeze") { gFreeze = Toggle(a, gFreeze) != 0; if (!gFreeze) for (UObject* n : Npcs()) ue::Set(n, "CustomTimeDilation", 1.f); Print("ai_freeze %s", OnOff(gFreeze)); }
    else if (c == "ai_list") { int k = 0; for (UObject* n : Npcs()) if (++k <= 40) { Vec l = n->at<Vec>(0xc4); Print("%2d %s %d hp %.0f m%s", k, ue::Name(ue::Get<UObject*>(n, "m_pPawnTweaks")).c_str(), Health(n), Len(l - p->at<Vec>(0xc4)) / 50, Hostile(n) ? "" : " (civilian)"); } }
    else if (c == "viewpos") { Vec l = p->at<Vec>(0xc4); Rot r = Controller()->at<Rot>(0xd0); Print("(%.0f %.0f %.0f) : %.0f", l.x, l.y, l.z, r.yaw / 182.04f); }
    else if (c == "setviewpos") { if (a.size() < 4) Print("setviewpos x y z"); else { Vec l = {Num(a, 1, 0), Num(a, 2, 0), Num(a, 3, 0)}; bool ok = Teleport(p, l, true); gFlyPos = p->at<Vec>(0xc4); Print(ok ? "moved" : "no room there"); } }
    else if (c == "goto" || c == "bring") { UObject* t = (w == "corvo" || w == "daud" || w == "protagonist") ? SandboxProtagonist() : Aim(); if (!t) Print("Look at someone first."); else { UObject *m = c == "goto" ? p : t, *d = c == "goto" ? t : p; Vec l = d->at<Vec>(0xc4); Vec f, r; Look(&f, &r); Teleport(m, {l.x + (c == "goto" ? -120 : 120) * f.x, l.y + (c == "goto" ? -120 : 120) * f.y, l.z + 10}, true); gFlyPos = p->at<Vec>(0xc4); } }
    else if (c == "spawn") {
        if (w.empty()) { Print("spawn guard | officer | overseer | thug | assassin | daud | corvo | weeper | hound | <tweak name>"); return true; }
        struct { const char *k, *path, *pkg; } t[] = {{"daud", "Pwn_Daud_MTall_1.Pwn_Daud_MTall_1", "L_Flooded_FAssassins_Script"}, {"corvo", "DLC07_Pwn_Corvo.DLC07_Pwn_Corvo_HC_DLC7", "L_DLC07_BaseIntro_Script"}, {"assassin", "Pwn_Assassin_MTall_1.Pwn_Assassin_MTall_1", "L_Flooded_FAssassins_Script"}, {"hound", "Twk_Pawn_WolfHound.Pwn_WolfHound_0", "L_Flooded_FAssassins_Script"},
            {"overseer", "Pwn_Overseer_MTall_1.Pwn_Overseer_MTall_1", "L_Bridge_Part1c_Script"}, {"guard", "Pwn_CityGuard_MSmall_0.Pwn_CityGuard_MSmall_0", "L_Bridge_Part1a_Script"}, {"officer", "Pwn_EliteGuard_MTall_1.Pwn_EliteGuard_MTall_1", "L_Bridge_Part1a_Script"}, {"thug", "Pwn_Thug_MSmall_3.Pwn_Thug_MSmall_3", "L_Bridge_Part1b_Script"}, {"weeper", "Pwn_WeeperThug_MSmall_1.Pwn_WeeperThug_MSmall_1", "L_Flooded_FRefinery_Script"}};
        UObject* tw = nullptr; for (auto& x : t) if (w == x.k) tw = LoadTweaks(x.pkg, x.path);
        if (!tw) for (UObject* o : ue::All(ue::Cls("DisTweaks_NPCPawn"))) { std::string n = ue::Name(o); if (_stricmp(n.c_str(), w.c_str()) == 0) tw = o; }
        Vec f, r; Look(&f, &r); Vec l = p->at<Vec>(0xc4); l = l + Vec{f.x, f.y, 0} * 220; l.z += 30;
        UObject* n = SpawnNpc(tw, l, Rot()); Print(n ? "spawned %s" : "could not spawn %s", w.c_str());
    }
    else if (c == "fast_restart" || c == "map_restart") { ue::Call(Controller(), "RestartLevel"); SandboxRestart(); }
    else if (c == "difficulty") { if (a.size() > 1) { int v = atoi(w.c_str()); ue::Call(Cheats(), "SetDifficulty", &v); } Print("difficulty set"); }
    else if (c == "mapname") Print("%s", Map().c_str());
    else if (c == "status") { Print("map: %s  health %d/%d  mana %d/%d", Map().c_str(), p->at<int>(0x344), ue::Get<int>(p, "HealthMax"), p->at<int>(0xa60), p->at<int>(0xa64)); Print("%s", SandboxStatus().c_str()); }
    else if (c == "sandbox_restart") { SandboxRestart(); Print("sandbox restarted"); }
    return true;
}
}
