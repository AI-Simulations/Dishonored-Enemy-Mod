// Console commands of the sandbox: cheats in the style of the Call of Duty console.
#include "mod.h"
#include <cstdio>
#include <cmath>
namespace mod {
using namespace eng;
// name, description: registered in the engine's command system (Tab completes them)
static const char* const kNames[] = {
    "help", "lists the sandbox commands",
    "god", "god [0|1]: no damage at all",
    "demigod", "demigod [0|1]: damage shows but never kills",
    "noclip", "noclip [0|1]: fly through walls (move keys, jump and crouch for up and down)",
    "ufo", "ufo [0|1]: fly level",
    "notarget", "notarget [0|1]: nobody attacks you",
    "infmana", "infmana [0|1]: powers cost nothing",
    "infammo", "infammo [0|1]: ammunition never runs out",
    "give", "give all | health | mana | ammo | money [amount]",
    "heal", "full health and mana",
    "health", "health <points>",
    "mana", "mana <points>",
    "kill", "kills you",
    "killall", "kills every enemy of the protagonist",
    "ai_killall", "kills every enemy of the protagonist",
    "ai_list", "lists the characters of the mission",
    "spawn", "spawn <entity def or part of a character name> [metres ahead]",
    "inv", "lists what you carry",
    "viewpos", "prints where you are",
    "goto", "goto <x y z | protagonist | part of a character name>",
    "bring", "bring [part of a character name]: the protagonist (or that character) in front of you",
    "timescale", "timescale <factor>: speed of the game, 1 is normal",
    "fast_restart", "starts the mission again",
    "map_restart", "starts the mission again",
    "devmap", "devmap <map>: loads a map (map works too)",
    "mapname", "prints the name of the map",
    "cmdlist", "lists every sandbox command with its use",
    "clear", "clears the console",
    "playas", "playas <0-7 | name>: the side you play",
    "respawns", "respawns <0-7>: None, 1, 2, 3, 5, 10, 20, Unlimited",
    "distance", "distance <0-5>: 10, 20, 30, 45, 60, 90 m",
    "sandbox", "prints the state of the play-as-the-enemy game",
    "status", "prints the state of the play-as-the-enemy game",
    "sandbox_restart", "starts the play-as-the-enemy game again",
    "sandbox_protagonist", "sandbox_protagonist <entity def>: another character as the protagonist",
    "factions", "lists the factions and how they see the protagonist",
    nullptr, nullptr,
    "watch", "test run: puts you a few metres from the protagonist, looking at her",
    "pro", "test run: pro markers | loot | goal | hop [m] | cast <power> | mana [points] | native 0|1",
    "decls", "test run: decls <who> [full]", "graft", "test run: graft <donor> <take> <drop> [faction]: the parts the next spawn <def> gets", "myfaction", "test run: myfaction <index>", "item", "test run: item <name> <quantity>", "optgameplay", "test run: optgameplay [0-3]: shows an option list of the main menu", "mainshow", "test run: the main menu from its first screen", "homeshow", "test run: the main menu's Home list", "linkfn", "test run: linkfn <movie function>: what the start button calls; the held start is dropped", "strid", "test run: strid <text key>", "memstr", "test run: memstr <text> [bytes around]", "setuppage", "test run: setuppage <button 0|1> <title 0-2> <no page 0|1>", "sect", "test run: the campaign screen's state", "optmode", "test run: optmode <0-15>", "roster", "test run: the enemy kinds that live in this map", "seen", "test run: seen [metres]: your health and how the characters near you see you (game, answered)", "gstate", "test run: the game's screen states and the player's cinematic state", "perf", "test run: frame time of the game and of the mod's parts since the last perf (mean/worst)",
    nullptr, nullptr};
const char* const* CheatNames() { return kNames; }
const char* const* TestNames() { const char* const* n = kNames; while (*n) n += 2; return n + 2; }   // only registered in a test run
static int gGraftDonor, gGraftFaction = -1; static std::string gGraftTake, gGraftDrop;   // test: spawn <def> with another character's component decls
static int gFly; static Vec3 gFlyPos;
static int Toggle(const std::vector<std::string>& a, int cur) { return a.size() > 1 ? (a[1] == "on" ? 1 : atoi(a[1].c_str()) != 0) : !cur; }
static const char* OnOff(int b) { return b ? "ON" : "OFF"; }
static void* Cp(const char* cls, bool exact = true) { void* p = Player(); return p ? Component(p, cls, exact) : nullptr; }
static float MaxMana() {
    void* m = Cp("arkCpntMana"); if (!m) return 0; int off = Off(arkCpntMana_m_maxAttributeIndex); static float seen; float cur = At<float>(m, Off(arkCpntMana_m_mana));
    if (off >= 0) { void* at = At<void*>(m, Off(arkCpntMana_m_attributes)); int i = At<int>(m, off); if (at && Readable(at, 0x60) && i >= 0) { List& l = At<List>(at, Off(arkCpntAttributes_m_attributes)); if (i < l.Num() && Readable(l.data, (i + 1) * 0x28)) { float v = At<float>(l.data, i * 0x28 + 8); if (v >= 1 && v < 100000) return v; } } }
    if (cur > seen) seen = cur; return seen > 0 ? seen : 100;
}
// What a health change becomes: god and demigod for the player, then the sandbox's rules. Runs on any thread.
static void* volatile gPlayerHealth;
static float HealthFilter(void* c, float h) {
    float cur = At<float>(c, Off(arkCpntHealth_m_health));
    if (c == gPlayerHealth && h < cur) {
        if (gSet[kGod].value == 1) return cur;
        if (gSet[kGod].value == 2 && h < 1) return cur < 1 ? cur : 1;
    }
    return SandboxHealth(c, cur, h);
}
static void Fill(bool potions) {   // every kind of ammunition to its most; potions and the rewire tools too for "give all"
    EachItem([&](const std::string& n, int& q, int m) { std::string s = ItemStem(n); if (m > 0 && q < m && (IsAmmo(s) || (potions && (s == "health_potion" || s == "mana_potion" || s == "rewire_tool_item")))) q = m; });
}
static void Give(const std::string& w, int n) {
    void* p = Player(); bool all = w == "all", known = all; auto is = [&](const char* s) { if (w == s) known = true; return all || w == s; };
    if (is("health")) SetHealth(p, MaxHealth(p));
    if (is("mana")) if (void* m = Cp("arkCpntMana")) At<float>(m, Off(arkCpntMana_m_mana)) = MaxMana();
    if (is("ammo")) Fill(all);
    if (is("money")) if (void* inv = Cp("arkCpntInventory")) At<int>(inv, Off(arkCpntInventory_m_coins)) += n > 0 ? n : 5000;
    if (known) Print("Given: %s", w.c_str()); else Print("give all | health | mana | ammo | money [amount]");
}
// "spawn <def path>": only whole characters and objects are made. Defs that are parts of a power or a script
// need what that power sets up around them: models/powers/mimic/mimic.def crashed Death of the Outsider at exe+0xa85f2c.
// Allowed: characters, and props, weapons and pick-ups; of the powers only the doubles the mod itself uses.
bool SpawnAllowed(const std::string& def) {
    std::string d = Lower(def); if (d.size() < 5 || d.compare(d.size() - 4, 4, ".def") || d.find("..") != std::string::npos) return false;
    for (const char* ok : {"models/powers/doppelganger/deadlyshadow_entity", "models/powers/swapper/swapper_clone"}) if (d.compare(0, strlen(ok), ok) == 0) return true;
    for (const char* bad : {"models/powers/", "/powers/", "mimic", "player", "fake_", "camera", "cinematic", "/fx/", "trigger", "volume", "spawner", "manager", "script"}) if (d.find(bad) != std::string::npos) return false;
    for (const char* ok : {"models/characters/", "models/props/", "models/weapons/", "models/pickups/", "models/gameplay/"}) if (d.compare(0, strlen(ok), ok) == 0) return true;
    return false;
}
static void* Match(const std::string& part) { for (void* e : Npcs()) if (Lower(DefName(e)).find(part) != std::string::npos) return e; return nullptr; }
// "protagonist", the protagonist's name, or part of a character's entity def
static void* Who(const std::string& w) { void* pro = SandboxProtagonist(); if (pro && Health(pro) > 0 && (w == "protagonist" || w == "pro" || w == Lower(ProtagonistName()) || Lower(DefName(pro)).find(w) != std::string::npos)) return pro; return Match(w); }
static void Append(const std::string& text) { std::string t = text + "\n"; VCall<void>(reinterpret_cast<void*>(Sym("cmdSystem")), 9, t.c_str()); }   // runs with the next frame's commands: a map change has to go this way
bool Cheat(const std::vector<std::string>& a) {
    const std::string& c = a[0]; std::string w = a.size() > 1 ? Lower(a[1]) : "";
    if (TestDir().empty()) for (const char* const* n = TestNames(); *n; n += 2) if (c == *n) return false;   // watch, pro, item, optmode, roster...: only in a test run, whichever way the line came in
    if (c == "help") { std::string l; for (const char* const* n = kNames; *n; n += 2) { l += *n; l += "  "; if (l.size() > 84) { Print("%s", l.c_str()); l.clear(); } } if (!l.empty()) Print("%s", l.c_str()); Print("Switches take 0 or 1: god 1, give all, playas overseer, spawn guard."); return true; }
    if (c == "sandbox" || c == "status") { Print("%s", SandboxStatus().c_str()); if (SandboxProtagonist()) Print("%s", ProStatus().c_str()); return true; }
    if (c == "pro") { if (w == "native") { SandboxKeepPower(a.size() > 2 && a[2] != "0"); Print("power component %s", a.size() > 2 && a[2] != "0" ? "kept" : "dropped"); } else ProTest(a); return true; }
    if (c == "sandbox_protagonist") { SandboxProtagonistDef(a.size() > 1 ? a[1] : ""); Print("Protagonist: %s", a.size() > 1 ? a[1].c_str() : "of the game"); return true; }
    if (c == "playas") {
        int v = -1; if (!w.empty() && isdigit(static_cast<unsigned char>(w[0]))) v = atoi(w.c_str()); else for (size_t i = 0; i < gSet[kRole].names.size(); ++i) if (!w.empty() && Lower(gSet[kRole].names[i]).find(w) != std::string::npos) v = static_cast<int>(i);
        if (v < 0 || v >= static_cast<int>(gSet[kRole].names.size())) { std::string l; for (size_t i = 0; i < gSet[kRole].names.size(); ++i) l += std::to_string(i) + " " + gSet[kRole].names[i] + "  "; Print("%s", l.c_str()); return true; }
        gSet[kRole].value = v; SaveSettings(); SandboxRestart(); Print("Play as: %s", gSet[kRole].names[v]); return true;
    }
    if (c == "respawns" || c == "distance") { Id id = c == "respawns" ? kRespawns : kDistance; int v = atoi(w.c_str()); if (!w.empty() && v >= 0 && v < static_cast<int>(gSet[id].names.size())) { gSet[id].value = v; SaveSettings(); } Print("%s: %s", gSet[id].label, gSet[id].names[gSet[id].value]); return true; }
    if (c == "cmdlist") { for (const char* const* n = kNames; *n; n += 2) Print("%-20s %s", n[0], n[1]); return true; }
    if (c == "clear") { ConsoleClear(); return true; }
    if (c == "seen") { void* p = Player(); if (!p) return true; float r = w.empty() ? 25 : static_cast<float>(atof(w.c_str())); Print("seen health %.0f notarget %d", Health(p), gSet[kNoTarget].value);
        for (void* e : Npcs()) { float d = Len(Origin(e) - Origin(p)); if (d <= r) { int att = -1; if (void* k = Component(e, "arkCpntAIKnowledge")) { List& l = At<List>(k, Off(arkCpntAIKnowledge_m_blackboard) + Off(arkBlackboard_Knowledge_m_attentionTargets)); for (int i = 0, n = l.Num(); i < n && n < 64; ++i) { char* q = static_cast<char*>(l.data) + i * Off(sizeof_arkRecordKd_AttentionTarget); if (At<int>(q, 0xc) == IdOf(p)) att = At<int>(q, Off(arkRecordKd_AttentionTarget_m_perceivedRelationship)); } }
            Vec3 o = Origin(e); Print("seen %s %.1fm hp %.0f faction %s game %d answer %d attention %d at %.1f %.1f %.1f", DefName(e), d, Health(e), FactionName(FactionOf(e)), Relationship(e, p, true), Relationship(e, p, false), att, o.x, o.y, o.z); } }
        return true; }
    if (c == "roster") { int k[8] = {}; for (void* e : Npcs()) if (Hostile(e)) ++k[0]; Print("roster %s %u hostile %d player %d other%s", MapKey().c_str(), SandboxRoles(), k[0], Player() ? 1 : 0, SandboxOthers().c_str()); return true; }
    if (c == "gstate") { void* p = Player(); void* pc = p ? Component(p, "arkCpntPlayerController") : nullptr; Print("gstate [%s] cinematic %d locked %d at %s", GameStates().c_str(), CinematicState(p), pc ? At<uint8_t>(pc, Off(arkCpntPlayerController_m_cinematicController) + Off(arkPlayerCinematicController_m_controlsLocked)) : -1, p ? (std::to_string(Origin(p).x) + " " + std::to_string(Origin(p).y) + " " + std::to_string(Origin(p).z)).c_str() : "-"); return true; }
    if (c == "perf") { extern bool gOpeningOff; if (w == "slow" || w == "fast") gFastRead = w == "fast"; if (w == "opening") gOpeningOff = a.size() > 2 && a[2] == "off"; Print("%s%s%s", PerfText().c_str(), gFastRead ? "" : " (slow reads)", gOpeningOff ? " (opening off)" : ""); return true; }
    if (c == "mainshow") { extern bool MenuShowMain(); Print(MenuShowMain() ? "main menu shown" : "no main menu"); return true; }
    if (c == "memstr") { if (a.size() > 1) probe::FindText(a[1].c_str(), a.size() > 2 ? atoi(a[2].c_str()) : 0); Print("searching"); return true; }
    if (c == "strid") { extern std::string MenuStrTest(const char*); Print("%s", a.size() > 1 ? MenuStrTest(a[1].c_str()).c_str() : "strid <key>"); return true; }
    if (c == "linkfn") { extern char gLinkFn[48]; extern void MenuPageReset(); if (a.size() > 1) strncpy_s(gLinkFn, a[1].c_str(), _TRUNCATE); MenuPageReset(); Print("button calls %s", gLinkFn); return true; }
    if (c == "sect") { extern std::string MenuSectTest(); Print("%s", MenuSectTest().c_str()); return true; }
    if (c == "setuppage") { extern int gStartLink, gTitleMode; extern bool gNoPage; if (a.size() > 1) gStartLink = atoi(a[1].c_str()); if (a.size() > 2) gTitleMode = atoi(a[2].c_str()); if (a.size() > 3) gNoPage = a[3] != "0"; Print("start button %d, title %d, page %s", gStartLink, gTitleMode, gNoPage ? "off" : "on"); return true; }
    if (c == "homeshow") { extern bool MenuHomeTest(); Print(MenuHomeTest() ? "home shown" : "no main menu"); return true; }
    if (c == "optgameplay") { extern bool MenuOpenGameplay(int); Print(MenuOpenGameplay(a.size() > 1 ? atoi(a[1].c_str()) : 3) ? "shown" : "no main menu options"); return true; }
    if (c == "optmode") { extern int gRebuildMode; if (a.size() > 1) gRebuildMode = atoi(a[1].c_str()); Print("optmode %d", gRebuildMode); return true; }
    if (c == "fast_restart" || c == "map_restart") { Append("restartmap"); return true; }
    if (c == "devmap") { if (a.size() > 1) Append("map " + a[1]); else Print("devmap <map>"); return true; }
    if (c == "mapname") { void* g = GameLocal(); const char* m = g ? At<const char*>(g, Off(idGameLocal_m_mapFileName)) : nullptr; Print("%s", m && Readable(m, 1) ? m : "no map"); return true; }
    if (c == "timescale") { if (a.size() > 1 && !SetTimeScale(static_cast<float>(atof(a[1].c_str())))) Print("timescale takes 0.05 to 10"); Print("timescale %g", TimeScale()); return true; }
    void* p = Player(); if (!p) { Print("Start a mission first."); return true; }
    if (c == "god") { gSet[kGod].value = Toggle(a, gSet[kGod].value == 1) ? 1 : 0; Print("godmode %s", OnOff(gSet[kGod].value)); SaveSettings(); }
    else if (c == "demigod") { gSet[kGod].value = Toggle(a, gSet[kGod].value == 2) ? 2 : 0; Print("demigod mode %s", OnOff(gSet[kGod].value)); SaveSettings(); }
    else if (c == "notarget") { gSet[kNoTarget].value = Toggle(a, gSet[kNoTarget].value); Print("notarget %s", OnOff(gSet[kNoTarget].value)); SaveSettings(); }
    else if (c == "infmana") { gSet[kMana].value = Toggle(a, gSet[kMana].value); Print("infinite mana %s", OnOff(gSet[kMana].value)); SaveSettings(); }
    else if (c == "infammo") { gSet[kAmmo].value = Toggle(a, gSet[kAmmo].value); Print("infinite ammo %s", OnOff(gSet[kAmmo].value)); SaveSettings(); }
    else if (c == "noclip" || c == "ufo") { int m = c == "ufo" ? 2 : 1; gFly = Toggle(a, gFly == m) ? m : 0; gFlyPos = Origin(p); Print("%s %s", c.c_str(), OnOff(gFly)); }
    else if (c == "give") Give(w, a.size() > 2 ? atoi(a[2].c_str()) : 0);
    else if (c == "heal") { Give("health", 0); Give("mana", 0); }
    else if (c == "health") { if (!w.empty()) SetHealth(p, static_cast<float>(atof(w.c_str()))); Print("health %.0f of %.0f", Health(p), MaxHealth(p)); }
    else if (c == "mana") { void* m = Cp("arkCpntMana"); if (m && !w.empty()) At<float>(m, Off(arkCpntMana_m_mana)) = static_cast<float>(atof(w.c_str())); Print("mana %.0f of %.0f", m ? At<float>(m, Off(arkCpntMana_m_mana)) : 0.f, MaxMana()); }
    else if (c == "kill") { int g = gSet[kGod].value; gSet[kGod].value = 0; gNoCredit = true; Damage(p, 100000); gNoCredit = false; gSet[kGod].value = g; }
    else if (c == "killall" || c == "ai_killall") { int n = 0; gNoCredit = true; for (void* e : Npcs()) if (e != SandboxProtagonist() && Hostile(e)) { Damage(e, 100000); ++n; } gNoCredit = false; Print("%d killed", n); }
    else if (c == "ai_list") {
        std::vector<std::pair<std::string, int>> kinds; Vec3 me = Origin(p);
        for (void* e : Npcs()) { std::string d = DefName(e); size_t s = d.find_last_of('/'); if (s != std::string::npos) d = d.substr(s + 1); d += std::string(" [") + FactionName(FactionOf(e)) + "]"; bool f = false; for (auto& k : kinds) if (k.first == d) { ++k.second; f = true; } if (!f) kinds.push_back({d, 1}); }
        for (auto& k : kinds) { std::string d = k.first; size_t s = d.find("factions/"); if (s != std::string::npos) d.erase(s, 9); Print("%3d %s", k.second, d.c_str()); } (void)me;
    }
    else if (c == "factions") { int pf = ProtagonistFaction(); for (int i = 0, n = FactionCount(); i < n; ++i) Print("%2d %s sees protagonist %d%s", i, FactionName(i), Relation(i, pf), i == FactionOf(p) ? "  <- you" : ""); }
    else if (c == "spawn") {
        if (w.empty()) { Print("spawn <entity def or part of a character name> [metres ahead]"); return true; }
        float d = a.size() > 2 ? static_cast<float>(atof(a[2].c_str())) : 3, y = ViewYaw() / 57.29578f; Vec3 at = Origin(p) + Vec3{cosf(y) * d, sinf(y) * d, 0.1f};
        std::string def = a[1]; void* e = nullptr;
        if (def.find('/') == std::string::npos) { void* like = Match(w); if (!like) { Print("Nobody like %s in this mission.", w.c_str()); return true; } def = DefName(like); e = SpawnLike(like, at, ViewYaw() + 180); }
        else if (!SpawnAllowed(def)) { Print("%s cannot be spawned: it needs its own level or power and would crash the game.", def.c_str()); return true; }
        else e = SpawnNpc(def.c_str(), at, ViewYaw() + 180, Resolve(gGraftDonor), gGraftTake.c_str(), gGraftDrop.c_str(), FactionDecl(gGraftFaction)); Print(e ? "Spawned %s" : "Could not spawn %s", def.c_str());
    }
    else if (c == "item" && a.size() > 2) Print("%d items set", SetItem(Lower(a[1]), atoi(a[2].c_str())));
    else if (c == "inv") EachItem([](const std::string& n, int& q, int m) { size_t s = n.find_last_of('/'); Print("%3d of %3d  %s", q, m, n.substr(s == std::string::npos ? 0 : s + 1).c_str()); });
    else if (c == "viewpos") { Vec3 o = Origin(p); Print("%.2f %.2f %.2f yaw %.1f pitch %.1f", o.x, o.y, o.z, ViewYaw(), ViewPitch()); }
    else if (c == "goto") {
        if (a.size() > 3) Teleport({static_cast<float>(atof(a[1].c_str())), static_cast<float>(atof(a[2].c_str())), static_cast<float>(atof(a[3].c_str()))}, ViewYaw(), ViewPitch());
        else if (void* e = w.empty() ? nullptr : Who(w)) { float y = Yaw(e) / 57.29578f; Teleport(Origin(e) - Vec3{cosf(y) * 2.5f, sinf(y) * 2.5f, 0}, Yaw(e), 0); Print("Went to %s", DefName(e)); }
        else Print("goto <x y z | protagonist | part of a character name>");
    }
    else if (c == "bring") {
        void* e = w.empty() ? SandboxProtagonist() : Who(w); float y = ViewYaw() / 57.29578f;
        if (!e) Print(w.empty() ? "No protagonist in this mission yet." : "Nobody like that in this mission.");
        else { TeleportEnt(e, Origin(p) + Vec3{cosf(y) * 3, sinf(y) * 3, 0.1f}, ViewYaw() + 180); Print("Brought %s", DefName(e)); }
    }
    else if (c == "myfaction") { if (!w.empty()) SetFaction(p, atoi(w.c_str())); Print("faction %d %s", FactionOf(p), FactionName(FactionOf(p))); }
    else if (c == "graft") { gGraftDonor = IdOf(Who(w)); gGraftTake = a.size() > 2 ? a[2] : ""; gGraftDrop = a.size() > 3 ? a[3] : ""; gGraftFaction = a.size() > 4 ? atoi(a[4].c_str()) : -1; Print("graft from %s take %s drop %s faction decl %p", Resolve(gGraftDonor) ? DefName(Resolve(gGraftDonor)) : "nobody", gGraftTake.c_str(), gGraftDrop.c_str(), FactionDecl(gGraftFaction)); }
    else if (c == "decls") { void* e = Who(w); if (!e) Print("nobody"); else { List& l = At<List>(e, Off(idEntity_m_componentDecls)); int n = static_cast<int>(l.num); Vec3 o = Origin(e); Print("%s %s: %d decls, %zu components, lod %d, flags %08x, dormant %d, health %.0f, at %.1f %.1f %.1f", EntName(e), DefName(e), n, Components(e).size(), At<int>(e, Off(idEntity_m_actualLODLevel)), At<uint32_t>(e, Off(idEntity_flags)), Dormant(e), Health(e), o.x, o.y, o.z);
        for (int i = 0; a.size() > 2 && i < n && i < 120 && Readable(l.data, (i + 1) * 12); ++i) { void* d = At<void*>(l.data, i * 12 + 4); const char* nm = d && Readable(d, 0x10) ? At<const char*>(d, 8) : nullptr; Print(" %2d %s %s", i, Rtti(d).c_str(), nm && Readable(nm, 1) ? nm : ""); } } }
    else if (c == "watch") Print(SandboxWatch() ? "Watching the protagonist." : "No protagonist to watch, or no known ground near her.");
    else if (c == "sandbox_restart") { SandboxRestart(); Print("Sandbox restarted."); }
    else return false;
    return true;
}
void CheatTick(float dt) {
    void* p = Player(); static void* last; if (p != last) { last = p; gFly = 0; }
    gPlayerHealth = p ? HealthOf(p) : nullptr; gHealthFilter = HealthFilter;
    LoadoutTick();
    gFriendOfAll = p && gSet[kNoTarget].value ? p : nullptr;   // notarget: the engine's relationship answer (eng::MyRelationship); off, the game's own again
    if (!p) return;
    // A character keeps how it saw each of its attention targets (the game refreshes that only when a relationship changes
    // its own way), so one already fighting you would go on: its record of you is told the new answer, and on switch-off the game's.
    static bool ntWas; static double ntNext;
    if (gSet[kNoTarget].value || ntWas) if (Now() > ntNext || ntWas != (gSet[kNoTarget].value != 0)) {
        ntWas = gSet[kNoTarget].value != 0; ntNext = Now() + 0.5; int me = IdOf(p);
        for (void* e : Npcs()) if (void* k = Component(e, "arkCpntAIKnowledge")) {
            List& l = At<List>(k, Off(arkCpntAIKnowledge_m_blackboard) + Off(arkBlackboard_Knowledge_m_attentionTargets)); int n = l.Num(), sz = Off(sizeof_arkRecordKd_AttentionTarget);
            if (n <= 0 || n > 64 || !Readable(l.data, n * sz)) continue;
            for (int i = 0; i < n; ++i) { char* r = static_cast<char*>(l.data) + i * sz; if (At<int>(r, 0xc) != me) continue;   // +0xc: the target's spawn id (arkAIPerception, both games)
                int rel = Relationship(e, p, !ntWas); if (rel < 0) continue; At<int>(r, Off(arkRecordKd_AttentionTarget_m_perceivedRelationship)) = rel; At<int>(r, Off(arkRecordKd_AttentionTarget_m_cachedRelationship)) = rel; }
        }
    }
    if (gSet[kMana].value) if (void* m = Cp("arkCpntMana")) { float mx = MaxMana(); if (At<float>(m, Off(arkCpntMana_m_mana)) < mx) At<float>(m, Off(arkCpntMana_m_mana)) = mx; }
    if (void* inv = Cp("arkCpntInventory")) {   // the game's own counter of reasons not to use up ammunition
        static bool mine; static void* held; int& lock = At<int>(inv, Off(arkCpntInventory_m_cannotLoseAmmo)); if (inv != held) { held = inv; mine = false; }
        if (gSet[kAmmo].value && !mine) { ++lock; mine = true; } else if (!gSet[kAmmo].value && mine) { if (lock > 0) --lock; mine = false; }
    }
    if (gFly) {
        void* pc = Cp("arkCpntPlayerController"); Vec3 in = pc ? At<Vec3>(pc, Off(arkCpntPlayerController_m_inputMoveCmd)) : Vec3{};
        float yaw = ViewYaw() / 57.29578f, pitch = gFly == 2 ? 0 : ViewPitch() / 57.29578f, sp = (GetKeyState(VK_SHIFT) & 0x8000) ? 18.f : 7.f;
        Vec3 fw = {cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), -sinf(pitch)}, rt = {sinf(yaw), -cosf(yaw), 0};
        float up = 0; if (ConsoleOpen()) in = {}; else { if (GetKeyState(VK_SPACE) & 0x8000) up = 1; if (GetKeyState(VK_CONTROL) & 0x8000) up = -1; }
        gFlyPos = gFlyPos + (fw * in.x + rt * in.y) * (sp * dt); gFlyPos.z += up * sp * dt;
        Teleport(gFlyPos, ViewYaw(), ViewPitch());
    }
}
}
