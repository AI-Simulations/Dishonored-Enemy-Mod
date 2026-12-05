// The computer's protagonist plays like a person: powers that cost mana, elixirs, the mission's objectives, loot,
// the devices of the level. sandbox.cpp decides whom she is after; this file is what she can do.
#include "mod.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <map>
namespace mod {
using namespace eng;
static const char* const kPowerNames[kPowerCount] = {"Far Reach", "Domino", "Doppelganger", "Mesmerize", "Shadow Walk", "Blink", "Possession", "Bend Time", "Windblast", "Devouring Swarm", "Displace", "Foresight", "Semblance"};
static const float kPowerCost[kPowerCount] = {20, 40, 40, 50, 40, 20, 50, 50, 25, 40, 20, 40, 40};
static const float kPowerEvery[kPowerCount] = {0, 30, 45, 40, 35, 0, 60, 40, 12, 40, 0, 30, 45};   // seconds between two uses
const char* PowerName(int p) { return p >= 0 && p < kPowerCount ? kPowerNames[p] : ""; }
ProState gPro;
static void Note(const char* fmt, ...) { char b[256]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); Log("protagonist %s", b); }
// Shown to the player when it happens near him: what a person next to her would see.
static void Tell(void* pro, const std::string& s) { void* p = Player(); if (p && pro && Len(Origin(p) - Origin(pro)) < 35) Hud(s, 3); }
bool ProKind(int kind) { bool doto = gGame == kDoto, corvo = !doto && gPro.corvo; return kind == 2 ? doto : kind == 1 ? corvo : !doto && !corvo; }
bool ProHas(int power) { return PowerLevel(power) > 0 && (power < 5 ? ProKind(0) : power < 10 ? ProKind(1) : ProKind(2)); }   // hers, and switched on in its row
static bool Two(int power) { return PowerLevel(power) >= 2; }   // the upgraded power
static float Reach() { return Two(gGame == kDoto ? kDisplace : gPro.corvo ? kBlink : kFarReach) || gGame == kDoto ? 16.f : 11.f; }   // metres of one Far Reach, Blink or Displace
void ProReset(void* pro, bool corvo) {
    ProState keep = gPro; gPro = ProState(); gPro.corvo = corvo; gPro.max = gPro.mana = 100; gPro.manaElixirs = 3; gPro.healthElixirs = 3; gPro.rewireTools = 2; gPro.reach = Reach();
    gPro.runes = keep.runes; gPro.charms = keep.charms; gPro.coins = keep.coins; gPro.objectives = keep.objectives; gPro.sideDone = keep.sideDone; gPro.casts = keep.casts; gPro.visited = keep.visited; gPro.taken = keep.taken;
    memcpy(gPro.used, keep.used, sizeof gPro.used); (void)pro;
}
void ProForget() { gPro = ProState(); }
// Mana as the game has it: a power takes its cost, a small cost comes back by itself, the rest needs a vial of
// Addermire's solution. Death of the Outsider gives all of it back.
bool ProSpend(void* pro, int power) {
    float cost = kPowerCost[power];
    if (gPro.mana < cost) {
        if (gPro.manaElixirs <= 0) return false;
        --gPro.manaElixirs; gPro.mana = gPro.max; Note("drinks Addermire's solution: mana %.0f, %d vials left", gPro.mana, gPro.manaElixirs); Tell(pro, gPro.name + " drinks a vial of Addermire's solution");
    }
    float before = gPro.mana; gPro.mana -= cost; gPro.regenAt = Now() + 2.5; gPro.regenTo = gGame == kDoto ? gPro.max : (std::min)(before, gPro.mana + 20);
    ++gPro.casts; ++gPro.used[power]; gPro.nextUse[power] = Now() + kPowerEvery[power];
    Note("casts %s: mana %.0f of %.0f", kPowerNames[power], gPro.mana, gPro.max); return true;
}
bool ProCan(int power) { return ProHas(power) && Now() >= gPro.nextUse[power] && Now() >= gPro.nextCast && (gPro.mana >= kPowerCost[power] || gPro.manaElixirs > 0); }
// A health elixir: half of her health back. False when she has none left.
bool ProDrink(void* pro, float& pool, float max) {
    if (gPro.healthElixirs <= 0 || pool >= max) return false;
    --gPro.healthElixirs; pool = (std::min)(max, pool + max * 0.5f); Note("drinks a health elixir: health %.0f of %.0f, %d left", pool, max, gPro.healthElixirs); Tell(pro, gPro.name + " drinks an elixir"); return true;
}
// --- the mission: what the HUD would point a player at. The game's marker manager (arkEntityMarkerManager of the
// in-game logic state) lists the objective markers with their target entity or place. ---
static void* InGame() {
    static void *game, *state; void* g = GameLocal(); if (!g) return nullptr;
    if (g == game && state && Rtti(state) == "arkGameLogicStateInGame") return state;
    game = g; state = nullptr; void** p = &At<void*>(g, Off(idGameLocal_m_gameLogic));
    for (int i = 0; i < 0x8b8 / 8 && !state; ++i) { if (Rtti(&p[i]) == "arkGameLogicStateInGame") state = &p[i]; else if (p[i] && !(reinterpret_cast<uintptr_t>(p[i]) & 7) && Rtti(p[i]) == "arkGameLogicStateInGame") state = p[i]; }
    return state;
}
// The mission's own list of what is to be done: idGameLocal.m_gameflowManager keeps a node per objective and per task; a
// task that is active (state 2: GAMEFLOW_NODESTATE_ACTIVE; 0 inactive, 1 pending, 3 complete) names the entities the game would mark for the player (m_targetsToMark). This is where
// the objective markers of the HUD come from, and it is filled as soon as the mission runs (the marker pool is not).
// One look through the level's entities per call of Gameflow, not one per target name.
static void* ByName(const char* name, std::map<std::string, void*>& names) { if (names.empty()) for (void* e : Entities()) names.emplace(EntName(e), e); auto i = names.find(name); return i == names.end() ? nullptr : i->second; }
static std::vector<Goal> Gameflow(bool print) {
    std::vector<Goal> r, next; std::map<std::string, void*> names; void* g = GameLocal(); int base = Off(idGameLocal_m_gameflowManager); if (!g || base < 0 || Off(arkGameflowManager_m_notifierNodes) < 0 || Off(arkGameflowNodeTask_m_targetsToMark) < 0) return r;
    List& l = At<List>(g, base + Off(arkGameflowManager_m_notifierNodes)); int n = l.Num(); if (n <= 0 || n > 2000 || !Readable(l.data, n * 8)) return r;
    for (int i = 0; i < n; ++i) {
        void* node = l.at<void*>(i); if (!node || !Readable(node, 0x68)) continue; bool task = Rtti(node) == "arkGameflowNodeTask"; int state = At<int>(node, Off(arkGameflowNodeBase_m_state));
        if (print && (state || task)) Print("%s %08x state %d shown %d%s", task ? "task" : "objective", At<unsigned>(node, Off(arkGameflowNodeBase_m_nodeName)), state, At<int>(node, Off(arkGameflowNodeNotifier_m_notificationState)), task && At<uint8_t>(node, Off(arkGameflowNodeTask_m_optional)) ? " optional" : "");
        if (!task) continue;
        List& t = At<List>(node, Off(arkGameflowNodeTask_m_targetsToMark)); int k = t.Num(); if (k <= 0 || k > 64 || !Readable(t.data, k * 0x30)) continue;
        for (int j = 0; j < k; ++j) {
            const char* name = At<const char*>(static_cast<char*>(t.data) + j * 0x30, 8); if (!name || !Readable(name, 1) || !*name || (state != 2 && state != 1 && !print)) continue; void* e = ByName(name, names);
            if (print) Print("   target %s%s", name, e ? "" : " (not in the level)");
            if (!e || (state != 2 && state != 1)) continue; Goal q; q.kind = At<uint8_t>(node, Off(arkGameflowNodeTask_m_optional)) ? kGoalSide : kGoalObjective; q.ent = q.key = IdOf(e); q.at = Origin(e); q.name = name; if (Len(q.at) > 0.01f) (state == 2 ? r : next).push_back(q);
        }
    }
    return r.empty() ? next : r;   // an active task without a marked place (the first of a mission): the places of the tasks that come next
}
std::vector<Goal> ProMarkers() {
    { static std::vector<Goal> flow; static double next; static void* game; if (Now() > next || game != GameLocal()) { next = Now() + 2; game = GameLocal(); flow = Gameflow(false); } if (!flow.empty()) return flow; }
    std::vector<Goal> r; void* s = InGame(); if (!s) return r;
    List& l = At<List>(s, Off(arkGameLogicStateInGame_m_entityMarkerManager) + Off(arkEntityMarkerManager_m_markers)); int n = l.Num(); if (n <= 0 || n > 512 || !Readable(l.data, n * 8)) return r;
    for (int i = 0; i < n; ++i) {
        void* m = l.at<void*>(i); if (!m || !Readable(m, 0x658) || Rtti(m) != "arkEntityMarkerObjective" || At<uint8_t>(m, Off(arkEntityMarker_m_isRemoved))) continue;
        Goal g; g.kind = At<uint8_t>(m, Off(arkEntityMarkerObjective_m_cachedOptional)) ? kGoalSide : kGoalObjective; g.key = At<int>(m, Off(arkEntityMarker_m_target));
        void* e = Resolve(At<int>(m, Off(arkEntityMarker_m_targetSpawnedId))); if (!e) e = Resolve(g.key);
        g.ent = e ? IdOf(e) : 0; g.at = e ? Origin(e) : At<Vec3>(m, Off(arkEntityMarker_m_attachedTargetPosition));
        if (Len(g.at) < 0.01f) g.at = At<Vec3>(m, Off(arkEntityMarker_m_markerOrigin));
        if (Len(g.at) < 0.01f) continue;
        g.name = e ? EntName(e) : "a place"; r.push_back(g);
    }
    if (!r.empty()) return r;
    // No marker on the screen (at a mission's start all of the pool are unused): the places the level's script keeps for
    // them, entities named "..._target_marker_...", a contract's being a side objective.
    static std::vector<Goal> places; static double at; static void* game;
    if (Now() > at || game != GameLocal()) {
        at = Now() + 4; game = GameLocal(); places.clear();
        for (void* e : Entities()) { std::string n = Lower(EntName(e)); if (n.find("marker") == std::string::npos || (n.find("target") == std::string::npos && n.find("objective") == std::string::npos)) continue;
            Goal g; g.at = Origin(e); if (Len(g.at) < 0.01f) continue; g.ent = g.key = IdOf(e); g.name = EntName(e);
            g.kind = n.find("contract") != std::string::npos || n.find("optional") != std::string::npos || n.find("side") != std::string::npos ? kGoalSide : kGoalObjective; places.push_back(g); }
    }
    return places;
}
// --- loot: runes, bone charms, elixirs and valuables lying in the level (entities with a pick-up component) ---
static int LootKind(const std::string& d) {
    if (d.find("rune") != std::string::npos) return kGoalRune;
    if (d.find("bonecharm") != std::string::npos || d.find("bone_charm") != std::string::npos) return kGoalCharm;
    if (d.find("elixir") != std::string::npos || d.find("potion") != std::string::npos || d.find("addermire") != std::string::npos || d.find("remedy") != std::string::npos) return kGoalElixir;
    return kGoalLoot;
}
std::vector<Goal> ProLoot() {
    static std::vector<Goal> list; static double at; static void* game;
    if (Now() > at || game != GameLocal()) {
        at = Now() + 4; game = GameLocal(); list.clear();
        for (void* e : Entities()) { if (Rtti(e) == "arkNPC" || Rtti(e) == "arkPlayer" || !Component(e, "arkCpntPickable", false)) continue;
            Goal g; g.at = Origin(e); if (Len(g.at) < 0.01f) continue; g.ent = g.key = IdOf(e); g.kind = LootKind(Lower(DefName(e))); g.name = DefName(e); size_t s = g.name.find_last_of('/'); if (s != std::string::npos) g.name.erase(0, s + 1); list.push_back(g); }
    }
    std::vector<Goal> r; for (auto& g : list) if (Resolve(g.ent)) r.push_back(g); return r;
}
static bool Visited(int key) { return std::find(gPro.visited.begin(), gPro.visited.end(), key) != gPro.visited.end(); }
// What she goes for next: the mission's objectives, then side objectives, and runes, bone charms and elixirs that lie
// near her way. kind 0: nothing is left.
Goal ProGoal(Vec3 from, bool sideToo, int keep) {
    Goal best; float score = 1e18f; auto howFar = [&](const Goal& g) { return Len(g.at - from) - (g.key == keep ? 1000.f : 0); };   // the goal she is on its way to stays hers until she is there or gives it up (with 40 m she left a side objective for an elixir 43 m away)
    for (auto& g : ProMarkers()) { if (Visited(g.key) || (g.kind == kGoalSide && !sideToo)) continue; float s = howFar(g) + (g.kind == kGoalSide ? 60.f : 0); if (s < score) { score = s; best = g; } }
    for (auto& g : ProLoot()) { if (Visited(g.key) || g.kind == kGoalLoot) continue; float d = Len(g.at - from), s = howFar(g) - 25 + (sideToo ? 0 : 1000.f); if (d < 20 && s < score) { score = s; best = g; } }   /* loot is a detour of 20 m at most: with 45 m a level full of bone charms kept her from the objective for a whole test */   // a rune 20 m away comes before an objective 50 m away
    return best;
}
// She is at the goal: an objective is looked at (its target, when it is a person, is hers to deal with), loot is taken.
void ProReached(void* pro, const Goal& g) {
    gPro.visited.push_back(g.key);
    if (g.kind == kGoalObjective || g.kind == kGoalSide) { ++(g.kind == kGoalSide ? gPro.sideDone : gPro.objectives); Note("reaches %s %s (%.0f %.0f %.0f)", g.kind == kGoalSide ? "the side objective" : "the objective", g.name.c_str(), g.at.x, g.at.y, g.at.z); Tell(pro, gPro.name + " reaches an objective"); return; }
    void* e = Resolve(g.ent); if (!e) return;
    Remove(e); ++gPro.taken;
    if (g.kind == kGoalRune) { ++gPro.runes; gPro.max += 10; Note("takes a rune (%d): mana pool %.0f", gPro.runes, gPro.max); }
    else if (g.kind == kGoalCharm) { ++gPro.charms; Note("takes a bone charm (%d)", gPro.charms); }
    else if (g.kind == kGoalElixir) { bool mana = Lower(g.name).find("mana") != std::string::npos || Lower(g.name).find("addermire") != std::string::npos; ++(mana ? gPro.manaElixirs : gPro.healthElixirs); Note("takes %s: %d health elixirs, %d vials", g.name.c_str(), gPro.healthElixirs, gPro.manaElixirs); }
    else { ++gPro.coins; Note("takes %s", g.name.c_str()); }
    Tell(pro, gPro.name + " takes " + (g.kind == kGoalRune ? "a rune" : g.kind == kGoalCharm ? "a bone charm" : g.kind == kGoalElixir ? "an elixir" : "loot"));
}
// --- the level's devices: walls of light, arc pylons and watchtowers strike by faction. With a rewire tool she turns
// one near her to her own side (the game's rewiring does the same); without, she keeps away from them. ---
struct Device { int id; Vec3 at; bool rewired; };
static std::vector<Device> gDevices;
static void Devices() {
    static double at; static void* game; if (Now() < at && game == GameLocal()) return; at = Now() + 5; game = GameLocal();
    std::vector<Device> now;
    for (void* e : Entities()) if (Component(e, "arkCpntWallOfLight") || Component(e, "arkCpntArcPylon") || Component(e, "arkCpntWatchTower", false)) { Device d{IdOf(e), Origin(e), false}; for (auto& o : gDevices) if (o.id == d.id) d.rewired = o.rewired; now.push_back(d); }
    gDevices.swap(now);
}
bool ProNearDevice(Vec3 at, float within) { for (auto& d : gDevices) if (!d.rewired && Len(d.at - at) < within) return true; return false; }
static void World(void* pro, int proFaction) {
    Devices(); Vec3 at = Origin(pro);
    for (auto& d : gDevices) { void* e = Resolve(d.id); if (!e || d.rewired || Len(d.at - at) > 9 || gPro.rewireTools <= 0 || proFaction < 0 || FactionOf(e) < 0) continue;
        SetFaction(e, proFaction); d.rewired = true; --gPro.rewireTools; ++gPro.rewired; Note("rewires %s: it now strikes her enemies, %d tools left", DefName(e), gPro.rewireTools); Tell(pro, gPro.name + " rewires a device"); }
    // doors on her way: the game's own "trigger" opens one as a hand on the handle does
    static double doorAt; if (Now() > doorAt) { doorAt = Now() + 1.5; for (void* e : Entities()) { if (Len(Origin(e) - at) > 2.5f || !*EntName(e) || !Component(e, "arkCpntOpenable")) continue; int id = IdOf(e); if (std::find(gPro.doors.begin(), gPro.doors.end(), id) != gPro.doors.end()) continue;
        gPro.doors.push_back(id); { GameScope s; std::string c = std::string("trigger ") + EntName(e); eng::Exec(c.c_str()); } ++gPro.opened; Note("opens the door %s", EntName(e)); } }
}
// --- the game's own fast move of the player's double: Far Reach for Emily's, Blink for Corvo's, with its animation,
// trail and sound (arkDoppelgangerStateFarReach / arkDoppelgangerStateBlink of arkCpntDoppelganger). ---
static bool NativeHopRaw(void* sm, void* prm, bool farReach) {
    __try { if (!reinterpret_cast<bool (*)(void*, void*)>(Sym(farReach ? "DoubleFarReach" : "DoubleBlink"))(sm, prm)) return false; reinterpret_cast<void (*)(void*)>(Sym("StateCommit"))(sm); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("fast move failed %08x", GetExceptionCode()); return false; }
}
// The travel states are members of the component and are entered in its state machine's list (+0x10 pointers, +0x18
// count) by the component's own start, vtable slot 3 (exe+0x57fa00 for arkCpntDoppelganger). On a body the mod spawned
// the list was empty, and the state call wrote the destination through a null state (exe+0x582ffe).
static int StatesRaw(void* c, void* sm, bool start) {
    __try { if (start) reinterpret_cast<void (*)(void*)>(At<uintptr_t*>(c, 0)[3])(c); return At<int>(sm, 0x18) & 0xffffff; }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("power start failed %08x", GetExceptionCode()); return -1; }
}
static bool TravelStates(void* c, void* sm) {
    static void* tried; int n = StatesRaw(c, sm, false); if (n > 0) return true; if (tried == c) return false; tried = c;
    GameScope s; int after = StatesRaw(c, sm, true); Log("power component %s started by the mod: %d travel states before, %d after", Rtti(c).c_str(), n, after); return after > 0;
}
static bool NativeHop(void* pro, Vec3 to, float yaw) {
    void* c = Sym("DoubleBlink") ? Component(pro, "arkCpntDeadlyShadow") : nullptr; if (!c) c = Sym("DoubleBlink") ? Component(pro, "arkCpntDoppelganger") : nullptr; if (!c) return false;
    void* decl = At<void*>(c, 8); if (!decl || !Readable(decl, 0xd8)) return false;
    struct { Vec3 at; float m[9]; } prm; float r = yaw / 57.29578f, co = cosf(r), si = sinf(r), m[9] = {co, si, 0, -si, co, 0, 0, 0, 1}; prm.at = to; memcpy(prm.m, m, sizeof m);
    if (!TravelStates(c, &At<char>(c, Off(arkCpntDoppelganger_m_stateMachine)))) return false;
    GameScope s; return NativeHopRaw(&At<char>(c, Off(arkCpntDoppelganger_m_stateMachine)), &prm, At<int>(decl, 0xd0) != 0);   // decl +0xd0: the double travels by Far Reach
}
// Billie's Displace as the game shows it: her marker (a still image of herself) appears where she will be, then she
// is there and the marker is gone.
static int gMarker; static double gMarkerAt; static Vec3 gMarkerTo; static float gMarkerYaw;
static void DisplaceTick(void* pro) {
    if (!gMarker || Now() < gMarkerAt) return; void* m = Resolve(gMarker); gMarker = 0;
    TeleportEnt(pro, gMarkerTo, gMarkerYaw); if (m) Remove(m);
}
// One travel power use: to a place up to its range away. False: no mana.
bool ProHop(void* pro, Vec3 to, float yaw, const char* why) {
    int power = gGame == kDoto ? kDisplace : gPro.corvo ? kBlink : kFarReach; if (gMarker) return false;
    if (!ProSpend(pro, power)) return false;
    Vec3 from = Origin(pro); gPro.lastHop = to; gPro.lastHopAt = Now(); gPro.nextCast = Now() + 0.4;
    if (gGame == kDoto) {
        void* m = gPro.markerDef.empty() ? nullptr : SpawnNpc(gPro.markerDef.c_str(), to, yaw);
        if (m) { gMarker = IdOf(m); gMarkerAt = Now() + 0.8; gMarkerTo = to; gMarkerYaw = yaw; ++gPro.native; } else TeleportEnt(pro, to, yaw);
    } else if (NativeHop(pro, to, yaw)) ++gPro.native; else TeleportEnt(pro, to, yaw);
    ++gPro.hops; Note("%s %.1f m %s (%s)", power == kDisplace ? "displaces" : power == kBlink ? "blinks" : "far-reaches", Len(to - from), why, gMarker || gPro.native == gPro.hops ? "the game's own" : "moved by the mod"); return true;
}
// --- Domino: what happens to one of the linked happens to all of them ---
struct Hurt { int id; float points; };
static SRWLOCK gDominoLock = SRWLOCK_INIT; static std::vector<std::pair<int, void*>> gLinked; static std::vector<Hurt> gHurt; static double gDominoUntil; static bool gDominoApplying, gDominoYou;   // the player is never in the list: he gets the others' hits by the mod's own damage
void ProDamaged(void* healthComponent, float points) {   // any thread: from the health filter
    if (gDominoApplying || gLinked.empty() || points <= 0) return;
    AcquireSRWLockExclusive(&gDominoLock); for (auto& l : gLinked) if (l.second == healthComponent) gHurt.push_back({l.first, points}); ReleaseSRWLockExclusive(&gDominoLock);
}
static void DominoTick() {
    if (gLinked.empty()) return;
    std::vector<Hurt> hurt; AcquireSRWLockExclusive(&gDominoLock); hurt.swap(gHurt); if (Now() > gDominoUntil) { gLinked.clear(); gDominoYou = false; } auto linked = gLinked; ReleaseSRWLockExclusive(&gDominoLock);
    if (linked.empty()) { Note("Domino ends"); return; }
    gDominoApplying = true; for (auto& h : hurt) for (auto& l : linked) if (l.first != h.id) if (void* e = Resolve(l.first)) if (Health(e) > 0) Damage(e, h.points);
    if (gDominoYou) if (void* p = Player()) for (auto& h : hurt) Damage(p, h.points);
    gDominoApplying = false; if (!hurt.empty()) Note("Domino passes %zu hits on to %zu linked", hurt.size(), linked.size() - 1);
}
struct Timed { int id; double until; };
struct Held { int id; Vec3 at; float yaw; double until; }; static std::vector<Held> gHeld;   // Mesmerize: who stands and stares
struct Bitten { int id; double until; }; static std::vector<Bitten> gBitten;                  // Devouring Swarm without the game's rats: its bites
static std::vector<Timed> gSummoned;   // doubles, swarms and other things a power made: gone when their time is up
static double gBendUntil, gUnseenUntil, gFriendUntil; static float gBendBack = 1;
bool ProUnseen() { return Now() < gUnseenUntil; }         // Shadow Walk: nobody notices her
bool ProDisguised() { return Now() < gFriendUntil; }      // Semblance: the mission's guards take her for one of theirs
bool ProBending() { return Now() < gBendUntil; }          // Bend Time or Foresight: the world all but stands still, she does not
int ProSummoned() { return static_cast<int>(gSummoned.size()); }
static std::vector<void*> Near(void* pro, float within, bool withPlayer) {
    std::vector<void*> r; Vec3 at = Origin(pro); void* p = Player();
    for (void* n : Npcs()) if (n != pro && Hostile(n) && strncmp(EntName(n), "sandbox_", 8) && Len(Origin(n) - at) < within) r.push_back(n);
    if (withPlayer && p && Len(Origin(p) - at) < within) r.push_back(p); return r;
}
// The powers a player would reach for in this moment. prey: whom she fights (may be null), d: how far he is.
void ProPowers(void* pro, void* prey, float d, int style, bool sneaking, float healthPart) {
    int force = gPro.forced - 1; gPro.forced = 0; if (force < 0 && Now() < gPro.nextCast) return; Vec3 at = Origin(pro); void* p = Player(); auto foes = Near(pro, 14, true); int n = static_cast<int>(foes.size());
    auto want = [&](int power, bool when) { return force == power ? ProHas(power) : force < 0 && ProCan(power) && when; };   // force: a test asks for that power
    auto cast = [&](int power, const char* what) { if (!ProSpend(pro, power)) return false; gPro.nextCast = Now() + 4; Tell(pro, gPro.name + " " + what); return true; };
    if (want(kDomino, n >= 2 && !sneaking) && cast(kDomino, "links you with Domino")) {
        AcquireSRWLockExclusive(&gDominoLock); gLinked.clear(); gDominoYou = false; std::sort(foes.begin(), foes.end(), [&](void* a, void* b) { return (a == p) > (b == p); });   // you first: the link is cast at you
        for (size_t i = 0; i < foes.size() && i < (Two(kDomino) ? 4u : 2u); ++i) { if (foes[i] == p) gDominoYou = true; else gLinked.push_back({IdOf(foes[i]), HealthOf(foes[i])}); } gDominoUntil = Now() + 20; ReleaseSRWLockExclusive(&gDominoLock);
        Note("Domino links %zu enemies for 20 s%s", gLinked.size() + gDominoYou, gDominoYou ? ", you among them" : ""); return; }
    if (want(kDoppelganger, prey && d < 12 && (n >= 2 || healthPart < 0.6f) && !sneaking) && cast(kDoppelganger, "calls her Doppelganger")) {
        float y = Yaw(pro) / 57.29578f; void* dbl = SandboxDouble(at + Vec3{-sinf(y) * 1.5f, cosf(y) * 1.5f, 0.1f});
        if (dbl) gSummoned.push_back({IdOf(dbl), Now() + (Two(kDoppelganger) ? 30 : 15)}); Note("Doppelganger: %s", dbl ? "a second double fights beside her" : "could not be made"); return; }
    if (want(kMesmerize, n >= 2 && d > 6 && style != 2) && cast(kMesmerize, "casts Mesmerize")) {
        Vec3 mid{}; for (void* f : foes) mid = mid + Origin(f); if (n) mid = mid * (1.f / n); void* e = gPro.mesmerizeDef.empty() ? nullptr : SpawnNpc(gPro.mesmerizeDef.c_str(), mid + Vec3{0, 0, 1.2f}, 0);
        double until = Now() + (Two(kMesmerize) ? 14 : 8); if (e) gSummoned.push_back({IdOf(e), until});
        size_t most = Two(kMesmerize) ? 4 : 2, held = 0;   // the soldiers stand where they are and stare at one point (you are not held)
        for (void* f : foes) if (f != p && held < most) { Vec3 o = Origin(f), look = mid - o; gHeld.push_back({IdOf(f), o, atan2f(look.y, look.x) * 57.29578f, until}); ++held; }
        Note("Mesmerize: %zu of %d enemies stand and stare for %d s%s", held, n, Two(kMesmerize) ? 14 : 8, e ? ", the void's apparition between them" : ""); return; }
    if (want(kShadowWalk, sneaking && prey && d < 25 && d > 5) && cast(kShadowWalk, "becomes a shadow")) { gUnseenUntil = Now() + (Two(kShadowWalk) ? 14 : 8); Note("Shadow Walk: unseen for %d s", Two(kShadowWalk) ? 14 : 8); return; }
    if (want(kBendTime, prey && d < 10 && (n >= 2 || healthPart < 0.5f)) && cast(kBendTime, "bends time")) { gBendBack = TimeScale(); SetTimeScale(Two(kBendTime) ? 0.1f : 0.3f); gBendUntil = Now() + 5; Note("Bend Time: the world at %s speed for 5 s", Two(kBendTime) ? "a tenth of its" : "a third of its"); return; }
    if (want(kWindblast, prey && d < 6 && !sneaking) && cast(kWindblast, "throws a Windblast")) {
        float y = Yaw(pro) / 57.29578f; Vec3 f{cosf(y), sinf(y), 0}; int hit = 0;
        if (!gPro.windDef.empty()) if (void* w = SpawnNpc(gPro.windDef.c_str(), at + f * 1.2f + Vec3{0, 0, 1.2f}, Yaw(pro))) gSummoned.push_back({IdOf(w), Now() + 3});   // the game's own blast
        for (void* e : Near(pro, 7, true)) { Vec3 to = Origin(e) - at; float l = Len(to); if (l < 0.1f || (to.x * f.x + to.y * f.y) / l < 0.5f) continue; ++hit; Vec3 back; if (ProGround(Origin(e) + to * (4 / l), 3, back)) TeleportEnt(e, back + Vec3{0, 0, 0.1f}, Yaw(e)); Damage(e, (e == p ? 15.f : 30.f) * (Two(kWindblast) ? 2 : 1)); }
        Note("Windblast throws %d back", hit); return; }
    if (want(kSwarm, prey && d > 4 && d < 20 && n >= 1 && !SandboxLowChaos()) && cast(kSwarm, "calls a Devouring Swarm")) {   // rats eat people: not on a low chaos run
        void* e = gPro.swarmDef.empty() || !prey ? nullptr : SpawnNpc(gPro.swarmDef.c_str(), Origin(prey) + Vec3{1, 0, 0.2f}, 0); double until = Now() + (Two(kSwarm) ? 12 : 7);
        if (e) gSummoned.push_back({IdOf(e), until}); else if (prey) gBitten.push_back({IdOf(prey), until});
        Note("Devouring Swarm: %s", e ? "rats at her prey" : prey ? "her prey is bitten for some seconds" : "nobody to set it on"); return; }
    if (want(kForesight, prey && d > 18) && cast(kForesight, "uses Foresight")) { gBendBack = TimeScale(); SetTimeScale(0.1f); gBendUntil = Now() + 2.5; gPro.reach = 30; gPro.reachUntil = Now() + 8; Note("Foresight: time stands still for 2.5 s, her next Displace reaches 30 m"); return; }
    if (want(kSemblance, sneaking && prey && d < 30 && d > 6) && cast(kSemblance, "takes a guard's face with Semblance")) { gFriendUntil = Now() + 20; Note("Semblance: the guards take her for one of theirs for 20 s"); return; }
}
void ProTick(void* pro, int proFaction) {
    if (gPro.mana < gPro.regenTo && Now() > gPro.regenAt) gPro.mana = (std::min)(gPro.regenTo, gPro.mana + 8);   // twice a second
    if (pro) { DisplaceTick(pro); World(pro, proFaction); }
    DominoTick();
    if (gBendUntil && Now() > gBendUntil) { gBendUntil = 0; SetTimeScale(gBendBack); Note("time runs again"); }
    if (Now() > gPro.reachUntil) gPro.reach = Reach();
    for (size_t i = 0; i < gHeld.size();) { void* e = Resolve(gHeld[i].id); if (!e || Now() > gHeld[i].until || Health(e) <= 0) gHeld.erase(gHeld.begin() + i); else { TeleportEnt(e, gHeld[i].at, gHeld[i].yaw); ++i; } }
    for (size_t i = 0; i < gBitten.size();) { void* e = Resolve(gBitten[i].id); if (!e || Now() > gBitten[i].until || Health(e) <= 0) gBitten.erase(gBitten.begin() + i); else { Damage(e, e == Player() ? 6.f : 15.f); ++i; } }
    for (size_t i = 0; i < gSummoned.size();) { void* e = Resolve(gSummoned[i].id); if (!e || Now() > gSummoned[i].until) { if (e) Remove(e); gSummoned.erase(gSummoned.begin() + i); } else ++i; }
}
void ProEnd() {   // the mission or the sandbox ends: nothing of hers stays
    for (auto& s : gSummoned) if (void* e = Resolve(s.id)) Remove(e); gSummoned.clear(); gHeld.clear(); gBitten.clear(); if (void* m = Resolve(gMarker)) Remove(m); gMarker = 0;
    if (gBendUntil) { gBendUntil = 0; SetTimeScale(gBendBack); } gUnseenUntil = gFriendUntil = 0; AcquireSRWLockExclusive(&gDominoLock); gLinked.clear(); gHurt.clear(); ReleaseSRWLockExclusive(&gDominoLock);
}
std::string ProStatus() {
    char b[400]; std::string used; for (int i = 0; i < kPowerCount; ++i) if (gPro.used[i]) used += std::string(used.empty() ? "" : ", ") + kPowerNames[i] + " x" + std::to_string(gPro.used[i]);
    sprintf_s(b, "mana %.0f of %.0f, %d vials, %d elixirs, %d rewire tools; objectives reached %d, side %d, runes %d, bone charms %d, loot %d, devices rewired %d, doors %d; powers: %s", gPro.mana, gPro.max, gPro.manaElixirs, gPro.healthElixirs, gPro.rewireTools, gPro.objectives, gPro.sideDone, gPro.runes, gPro.charms, gPro.coins, gPro.rewired, gPro.opened, used.empty() ? "none yet" : used.c_str());
    return b;
}
// Test runs: pro markers | loot | goal | hop <metres> | cast <power index> | mana <points>
void ProTest(const std::vector<std::string>& a) {
    void* pro = SandboxProtagonist(); std::string w = a.size() > 1 ? a[1] : "";
    if (w == "markers") { for (auto& g : ProMarkers()) Print("%s %s at %.1f %.1f %.1f%s", g.kind == kGoalSide ? "side" : "main", g.name.c_str(), g.at.x, g.at.y, g.at.z, Visited(g.key) ? " (done)" : ""); Print("in-game state %p", InGame()); }
    else if (w == "watchnav") { void* c = pro ? Component(pro, "arkCpntNavigation") : nullptr; bool off = a.size() > 2 && a[2] == "0"; if (c) probe::WatchWrite(off ? nullptr : &At<uint32_t>(c, 0x1c)); Print(c ? "watch %s, flags %08x" : "no navigation component", off ? "off" : "on", c ? At<uint32_t>(c, 0x1c) : 0); }
    else if (w == "hityou") { extern bool gRawDamage; float n = a.size() > 2 ? static_cast<float>(atof(a[2].c_str())) : 100000; gRawDamage = a.size() > 3 && a[3] == "raw"; if (void* p = Player()) Damage(p, n); Print("%s damage %.0f to you", gRawDamage ? "raw" : "capped", n); gRawDamage = false; }
    else if (w == "hurt") { if (pro) Damage(pro, a.size() > 2 ? static_cast<float>(atof(a[2].c_str())) : 60); Print(pro ? "hurt" : "no protagonist"); }   // as a blow of yours would: her pool, her elixirs, her lives
    else if (w == "walk" && a.size() > 3) { gWalkPriority = atoi(a[2].c_str()); gWalkSpeed = atoi(a[3].c_str()); Print("walk: priority %d, speed %d", gWalkPriority, gWalkSpeed); }
    else if (w == "tasks") { auto g = Gameflow(true); Print("%zu places of active tasks", g.size()); }
    else if (w == "loot") { int k[8] = {}; for (auto& g : ProLoot()) { ++k[g.kind]; if (g.kind != kGoalLoot || a.size() > 2) Print("%d %s at %.1f %.1f %.1f", g.kind, g.name.c_str(), g.at.x, g.at.y, g.at.z); } Print("runes %d, bone charms %d, elixirs %d, other %d; devices %zu", k[kGoalRune], k[kGoalCharm], k[kGoalElixir], k[kGoalLoot], gDevices.size()); }
    else if (w == "def" && a.size() > 3) { std::string& d = a[2] == "mes" ? gPro.mesmerizeDef : a[2] == "swarm" ? gPro.swarmDef : a[2] == "wind" ? gPro.windDef : gPro.markerDef; d = a[3] == "-" ? "" : a[3]; Print("%s def: %s", a[2].c_str(), d.c_str()); }
    else if (!pro) Print("no protagonist");
    else if (w == "nav" || w == "walkto") {   // nav: her navigation component's state; walkto: a request to walk to you, her brain held for 12 s
        void* nav = Component(pro, "arkCpntNavigation"); Vec3 at = Origin(pro), me = Origin(Player()); static int h = -1;
        if (w == "walkto") { SandboxBrainPause(12); h = WalkTo(pro, &me, h); Print("walk request %d to %.1f %.1f %.1f, %.1f m", h, me.x, me.y, me.z, Len(me - at)); }
        if (!nav) { Print("no navigation component"); return; }
        Vec3 last = At<Vec3>(nav, Off(arkCpntNavigation_m_lastValidPosition)), goal = At<Vec3>(nav, Off(arkCpntNavigation_m_inProgressNavigationData)); uint8_t* t = &At<uint8_t>(nav, Off(arkCpntNavigation_m_speedTable));
        Print("at %.1f %.1f %.1f; component flags %x; in progress %d to %.1f %.1f %.1f; requests %d; last valid %.1f %.1f %.1f; speed table %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x; wants velocity %.2f %.2f %.2f; locomotion request %d, animation request %d; character %d; speed index %d, %.2f m/s", at.x, at.y, at.z, At<int>(nav, 0x1c), At<int>(nav, Off(arkCpntNavigation_m_inProgressNavigationHandle)), goal.x, goal.y, goal.z,
            At<int>(nav, Off(arkCpntNavigation_m_navigationReqMgr) + 0x10) & 0xffffff, last.x, last.y, last.z, t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[8], t[9], t[10], t[11], t[12], t[13], t[14], t[15],
            At<Vec3>(nav, Off(arkCpntNavigation_m_desiredVelocityForSteering)).x, At<Vec3>(nav, Off(arkCpntNavigation_m_desiredVelocityForSteering)).y, At<Vec3>(nav, Off(arkCpntNavigation_m_desiredVelocityForSteering)).z,
            At<int>(nav, Off(arkCpntNavigation_m_locomotionReqHandle)), At<int>(nav, Off(arkCpntNavigation_m_locoAnimReqHandle)), At<void*>(nav, Off(arkCpntNavigation_m_character)) != nullptr,
            At<int>(nav, Off(arkCpntNavigation_m_inProgressNavigationData) + Off(arkNavigationRequestData_m_speedIdx)), At<float>(nav, Off(arkCpntNavigation_m_inProgressNavigationData) + Off(arkNavigationRequestData_m_speedMps))); }
    else if (w == "goal") { Goal g = ProGoal(Origin(pro), true, 0); Print("goal kind %d %s at %.1f %.1f %.1f, %.0f m", g.kind, g.name.c_str(), g.at.x, g.at.y, g.at.z, Len(g.at - Origin(pro))); }
    else if (w == "awake") { int n = 0; std::string s; for (void* c : Components(pro)) if (c && Readable(c, 0x20) && (At<uint32_t>(c, 0x1c) & 0x7ffffc0)) { ++n; if (s.size() < 300) { std::string r = Rtti(c); s += r.size() > 7 ? r.substr(7) : r; s += ' '; } } extern int gKeepDetail; if (a.size() > 2) gKeepDetail = atoi(a[2].c_str()); Print("keep detail %d; level of detail %d, optimal %d, most %d; %d components stopped by the game: %s", gKeepDetail, At<int>(pro, Off(idEntity_m_actualLODLevel)), At<int>(pro, Off(idEntity_m_actualLODLevel) + 4), At<int>(pro, Off(idEntity_m_actualLODLevel) + 8), n, s.c_str()); }
    else if (w == "hop") { float d = a.size() > 2 ? static_cast<float>(atof(a[2].c_str())) : 6, y = Yaw(pro) / 57.29578f; Print(ProHop(pro, Origin(pro) + Vec3{cosf(y) * d, sinf(y) * d, 0.1f}, Yaw(pro), "test") ? "hopped" : "no mana"); }
    else if (w == "cast") { int i = a.size() > 2 ? atoi(a[2].c_str()) : 0; if (i >= 0 && i < kPowerCount) { gPro.nextUse[i] = 0; gPro.nextCast = 0; gPro.forced = i + 1; Print("next: %s", kPowerNames[i]); } }
    else if (w == "mana") { if (a.size() > 2) gPro.mana = static_cast<float>(atof(a[2].c_str())); Print("%s", ProStatus().c_str()); }
    else Print("%s", ProStatus().c_str());
}
}
