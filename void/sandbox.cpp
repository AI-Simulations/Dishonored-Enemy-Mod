// Play any mission as one of the enemies, against a computer-controlled protagonist.
#include "mod.h"
#include <cmath>
#include <cstdio>
#include <functional>
namespace mod {
using namespace eng;
struct Role { const char* name; std::vector<const char*> match; float health; int bullets, grenades; bool powers; };
// Same order as the "Play As" row. match: parts of the character's entity def name.
static const Role kRolesD2[] = {
    {"The protagonist", {}, 0, 0, 0, true},
    {"Grand Guard", {"guard_male", "lower_guard", "dunwall_guard"}, 70, 6, 0, false},
    {"Guard officer", {"elite"}, 110, 10, 2, false},
    {"Overseer", {"overseer"}, 110, 8, 2, false},
    {"Howler", {"howler"}, 80, 4, 1, false},
    {"Witch", {"witch_female", "singing_witch"}, 90, 0, 0, true},
    {"Clockwork soldier", {"clockwork"}, 300, 0, 0, false},
    {"Nearest enemy", {}, 0, 6, 1, false}};
static const Role kRolesDoto[] = {
    {"The protagonist", {}, 0, 0, 0, true},
    {"Grand Guard", {"guard", "elite"}, 70, 6, 0, false},
    {"Eyeless thug", {"eyeless", "thug", "hatter"}, 80, 4, 1, false},
    {"Overseer", {"overseer"}, 110, 8, 2, false},
    {"Oracular sister", {"sister", "oracular"}, 90, 6, 1, false},
    {"Cultist", {"cultist", "envisioned", "c_elder"}, 90, 0, 0, true},   // c_elder_01: the Envisioned
    {"Clockwork soldier", {"clockwork"}, 300, 0, 0, false},
    {"Nearest enemy", {}, 0, 6, 1, false}};
static const Role& RoleAt(int i) { return (gGame == kDoto ? kRolesDoto : kRolesD2)[i]; }
enum Phase { kIdle, kWaiting, kPlaying, kDead, kOver };
static struct State {
    Phase phase; void* player; int pro, lives, proLives, role, faction, proFaction, ownFaction, deaths, proDeaths; Vec3 start, deathPos, lastProPos;
    bool proReady, proStrikes; int strikes; double strikeAt, at, protectUntil, brainAt, blinkAt, retreatUntil, proSpawnAt, proLeaveUntil, alertUntil, goalSince; int blinks, retreats, takedowns, goalKey; bool sneak; Vec3 safe, hostAt; std::string deathBy; int host; double hostUntil; float keepPool; ProState keepPro; bool lowChaos, lowEnding, ownEnding, chaosSet; Vec3 hopTo; double hopAt; int darts, chaosBefore; double dartAt; volatile long kills, knockouts; std::string who, proName; volatile long lethal; void* volatile proHealth; float proPool, proMax, myScale;
} S;
const char* ProtagonistName() { if (gGame == kDoto) return "Billie"; void* p = Player(); return p && strstr(DefName(p), "corvo") ? "Corvo" : "Emily"; }
static int Pick(const int* v, Id id) { return v[gSet[id].value]; }
static int Respawns() { static const int v[] = {0, 1, 2, 3, 5, 10, 20, -1}; return Pick(v, kRespawns); }
static float Distance() { static const int v[] = {10, 20, 30, 45, 60, 90}; return static_cast<float>(Pick(v, kDistance)); }
static float Delay() { static const int v[] = {0, 3, 5, 10, 20}; return static_cast<float>(Pick(v, kDelay)); }
static void Msg(const std::string& s, float t = 4) { Hud(s, t); }
static int RoleOf(void* n) {
    std::string d = Lower(DefName(n));
    for (int r : {2, 3, 4, 5, 6, 1}) for (auto m : RoleAt(r).match) if (d.find(m) != std::string::npos) return r;
    return 0;   // none of the kinds (a story character, a civilian turned hostile): only "Nearest enemy" takes him
}
void* SandboxProtagonist() { return Resolve(S.pro); }
bool SandboxLowChaos() { return S.lowChaos; }
// "Protagonist Chaos" and "Ending Path", decided once per mission (Random: one draw for both when both are random).
static void DecideChaos() {
    bool coin = (GetTickCount64() >> 3) & 1; int c = gPower[kRowChaos].value, e = gPower[kRowEnding].value;
    S.lowChaos = c == 2 ? coin : c == 0; S.ownEnding = e != 0; S.lowEnding = e == 3 ? (c == 2 ? S.lowChaos : !coin) : e == 1; S.chaosSet = false; S.darts = 6; S.kills = S.knockouts = 0;
    Log("chaos: the protagonist plays %s chaos%s, the ending path is %s chaos%s", S.lowChaos ? "low" : "high", c == 2 ? " (random)" : "", !S.ownEnding ? "the campaign's own" : S.lowEnding ? "low" : "high", e == 3 ? " (random)" : "");
}
// The game's own chaos (arkCpntPlayerChaos of the player: level 0 low, 1 high, 2 very high, and its points): what the
// mission's world, the people's talk and the ending are chosen by.
static void ChaosTick(void* p) {
    static double next; if (Now() < next) return; next = Now() + 1; void* c = Component(p, "arkCpntPlayerChaos"); if (!c) return;
    int &level = At<int>(c, Off(arkCpntPlayerChaos_m_currentChaosLevel)), &points = At<int>(c, Off(arkCpntPlayerChaos_m_currentChaosPoints)), l0 = level, p0 = points;
    if (!S.ownEnding) { if (!S.chaosSet) { S.chaosSet = true; Log("chaos: the game has level %d with %d points, left alone (ending path as the campaign)", l0, p0); } return; }   // never written unless the user asks
    if (S.lowEnding) { level = 0; points = 0; } else { if (level < 1) level = 1; if (points < 100) points = 100; }
    if (!S.chaosSet) { S.chaosSet = true; S.chaosBefore = l0; Log("chaos: the game had level %d with %d points, now level %d with %d points (%s chaos ending path)", l0, p0, level, points, S.lowEnding ? "low" : "high"); }
}
// Low chaos: a soldier she would kill goes to sleep instead. The health filter (any thread) holds him at one point and
// hands him over; the frame puts him to sleep, or lets him die when the game gives no way to.
static SRWLOCK gSpareLock = SRWLOCK_INIT; static std::vector<int> gSpare, gDied;   // gDied: who died near her; the frame asks the game who did it
static void SpareTick() {
    std::vector<int> ids, died; AcquireSRWLockExclusive(&gSpareLock); ids.swap(gSpare); died.swap(gDied); ReleaseSRWLockExclusive(&gSpareLock);
    // A kill is hers when the game names her (or a double she called) as the attacker: arkCpntHealth.m_attackerResponsibleForIncapacitated.
    for (int id : died) if (void* e = Resolve(id)) { void* c = HealthOf(e); void* by = c ? Resolve(At<int>(c, Off(arkCpntHealth_m_attackerResponsibleForIncapacitated))) : nullptr;
        bool hers = (by && (by == SandboxProtagonist() || !strncmp(EntName(by), "sandbox_", 8))) || (by != Player() && StruckByMod(id)); if (hers) InterlockedIncrement(&S.kills);
        Log("death near the protagonist: %s, by %s%s", DefName(e), by ? EntName(by) : StruckByMod(id) ? "the mod's blow for her" : "nobody the game names", hers ? " (her kill)" : ""); }
    for (int id : ids) if (void* e = Resolve(id)) { if (Knock(e)) { InterlockedIncrement(&S.knockouts); Log("protagonist knocks out %s instead of killing him", DefName(e)); } else { bool low = S.lowChaos; S.lowChaos = false; Damage(e, 100000); S.lowChaos = low; } }
}
// Hounds, rats, fish and other animals are no body to play (their def names: ".../a_wolfhound_01.def", "rat", ...).
static bool Animal(void* n) {
    std::string d = Lower(DefName(n)); size_t s = d.find_last_of('/'); if (d.compare(s == std::string::npos ? 0 : s + 1, 2, "a_") == 0) return true;
    for (const char* a : {"hound", "rat_", "rats", "fish", "bloodfl", "swarm", "nest"}) if (d.find(a) != std::string::npos) return true;
    return false;
}
// The enemy kinds that live in this level, bit r for role r of the Play As row; 0 with no level loaded.
std::string SandboxOthers() {   // test: every kind of hostile character of the map: def, faction, the kind it counts as (0: none)
    std::string l; for (void* n : Npcs()) if (Hostile(n) && Health(n) > 0 && !Animal(n) && strncmp(EntName(n), "sandbox_", 8)) { std::string d = DefName(n), f = FactionName(FactionOf(n)); size_t a = d.find_last_of('/'); if (a != std::string::npos) d.erase(0, a + 1); a = f.find_last_of('/'); if (a != std::string::npos) f.erase(0, a + 1);
        d += "[" + f + "]" + std::to_string(RoleOf(n)); if (l.find(d) == std::string::npos) l += " " + d; }
    return l;
}
unsigned SandboxRoles() {
    unsigned m = 0; if (!Player()) return 0;
    for (void* n : Npcs()) if (Hostile(n) && Health(n) > 0 && Len(Origin(n)) > 0.01f && strncmp(EntName(n), "sandbox_", 8) && !Animal(n)) m |= 1u << RoleOf(n);
    return m;
}
// The body to take over next: a living enemy of the wanted kind, at least the chosen distance from "from" (where you
// died, as in Dishonored 1) and not right next to the protagonist either.
enum { kProClear = 15 };   // metres
static void* FindBody(Vec3 from, float distance, int role) {
    void *best = nullptr, *pro = SandboxProtagonist(); float score = 1e18f;
    for (void* n : Npcs()) {
        if (n == pro || !Hostile(n) || Len(Origin(n)) < 0.01f || !strncmp(EntName(n), "sandbox_", 8) || Animal(n)) continue;   // "sandbox_": a protagonist on its way out
        float d = Len(Origin(n) - from), dp = pro ? Len(Origin(n) - Origin(pro)) : 1e9f;   // one a spawner has not sent out yet stands where it will come out: good enough when nobody else is far enough
        float s = fabsf(d - distance * 1.3f) + (d < distance ? 100000.f : 0) + (dp < kProClear ? 50000.f : 0) + (Dormant(n) ? 30000.f : 0) + (role != 7 && RoleOf(n) != role ? 20000.f : 0);
        if (s < score) { score = s; best = n; }
    }
    return best;
}
// Health rows work on the damage: twice the health is half the damage.
static const float kBodyHealth = 100000;
float SandboxHealth(void* c, float cur, float h) {
    if (h >= cur) return h;
    ProDamaged(c, cur - h);   // Domino
    if (h <= 0 && S.pro && c != S.proHealth && S.phase == kPlaying && At<int>(c, Off(arkCpntHealthEvolved_m_currentHealthType)) != 1) {   // not one who goes to sleep   // somebody dies: hers when she stands next to him
        void *e = At<void*>(c, 0x10), *pro = SandboxProtagonist(), *me = Player();
        if (pro && e && e != me && Readable(e, Off(sizeof_idEntity)) && Len(Origin(e) - Origin(pro)) < 5) {
            if (S.lowChaos) { AcquireSRWLockExclusive(&gSpareLock); gSpare.push_back(IdOf(e)); ReleaseSRWLockExclusive(&gSpareLock); return cur > 1 ? 1 : cur; }
            AcquireSRWLockExclusive(&gSpareLock); gDied.push_back(IdOf(e)); ReleaseSRWLockExclusive(&gSpareLock);
        }
    }
    // The protagonist's own health pool. Her body's health is kept far above any hit (kBodyHealth), so that the whole hit
    // is seen here: with the body's own 40 points (Dishonored 2) or 1 (story characters) a grenade counted 40 or 25.
    if (c == S.proHealth) { S.proPool -= cur > 1.5f ? cur - h : 25; return S.proPool > 0 ? (std::max)(cur, kBodyHealth) : 0; }
    void* p = Player(); if (!p || S.phase == kIdle || S.phase == kWaiting || c != HealthOf(p)) return h;
    if (S.phase == kDead || Now() < S.protectUntil) return cur;
    if (S.myScale > 0 && S.myScale != 1) h = cur - (cur - h) / S.myScale;
    if (h < 1 && S.phase == kPlaying && S.lives != 0) { InterlockedExchange(&S.lethal, 1); return 1; }   // a death with respawns left
    return h;
}
// The inventory, item by item: name of the decl, how many, how many at most.
void EachItem(const std::function<void(const std::string&, int&, int)>& fn) {
    void* p = Player(); void* inv = p ? Component(p, "arkCpntInventory") : nullptr; if (!inv) return;
    List& l = At<List>(inv, Off(arkCpntInventory_m_items)); int n = l.Num(), size = Off(sizeof_arkInventoryItem); if (n <= 0 || n > 2000 || !Readable(l.data, n * size)) return;
    for (int i = 0; i < n; ++i) {
        char* it = static_cast<char*>(l.data) + i * size; void* d = At<void*>(it, Off(arkInventoryItem_m_decl)); if (!d || !Readable(d, 0x10)) continue;
        const char* s = At<const char*>(d, 8); if (!Readable(s, 1)) continue; fn(Lower(s), At<int>(it, Off(arkInventoryItem_m_quantity)), At<int>(it, Off(arkInventoryItem_m_maxQuantity)));
    }
}
static bool CallSet(uintptr_t f, void* inv, int i, int q) { __try { reinterpret_cast<int (*)(void*, int, int)>(f)(inv, i, q); return true; } __except (1) { return false; } }
// Gives or takes an item the inventory knows (a weapon, ammunition, a power or one of its upgrades) the game's own way.
// part: the item's name, "bullet" of ".../bullet.inventoryitem". Returns how many items it matched.
int SetItem(const std::string& part, int quantity) {
    void* p = Player(); void* inv = p ? Component(p, "arkCpntInventory") : nullptr; uintptr_t f = Sym("ItemSetQuantity"); if (!inv || !f) return 0;
    List& l = At<List>(inv, Off(arkCpntInventory_m_items)); int n = l.Num(), size = Off(sizeof_arkInventoryItem), hit = 0; if (n <= 0 || n > 2000 || !Readable(l.data, n * size)) return 0;
    for (int i = 0; i < n; ++i) {
        void* d = At<void*>(static_cast<char*>(l.data) + i * size, Off(arkInventoryItem_m_decl)); if (!d || !Readable(d, 0x10)) continue;
        const char* s = At<const char*>(d, 8); if (!Readable(s, 1)) continue; std::string stem = ItemStem(s); if (stem.empty()) { stem = s; size_t a = stem.find_last_of('/'); if (a != std::string::npos) stem.erase(0, a + 1); }   // the swords are named without ".inventoryitem"
        if (stem != part) continue;
        if (CallSet(f, inv, i, quantity)) ++hit; else Log("item %s could not be set", s);
    }
    return hit;
}
// "bullet" of ".../bullet.inventoryitem": upgrades and powers are items too, only real items have that ending
std::string ItemStem(const std::string& n) { size_t e = n.rfind(".inventoryitem"); if (e == std::string::npos) return ""; size_t s = n.find_last_of('/', e); return n.substr(s == std::string::npos ? 0 : s + 1, e - (s == std::string::npos ? 0 : s + 1)); }
bool IsAmmo(const std::string& stem) { return stem == "bullet" || stem == "bullet_explosive" || stem.compare(0, 5, "bolt_") == 0 || stem == "regular_grenade" || stem == "sticky_grenade" || stem == "springrazor" || stem == "stun_mine"; }
static void Loadout(int r) {
    const Role& k = RoleAt(r); void* p = Player(); float base = MaxHealth(p);
    int gear = gSet[kGear].value;   // 0 as the enemy, 1 as the campaign (nothing changed), 2 none, 3 all
    if (gear != 1) EachItem([&](const std::string& n, int& q, int most) {   // what that enemy carries: a pistol with a few bullets, maybe grenades
        std::string s = ItemStem(n); if (!IsAmmo(s)) return;
        q = gear == 2 ? 0 : gear == 3 ? (most > 0 ? most : q) : gear == 0 ? (s == "bullet" ? k.bullets : s == "regular_grenade" ? k.grenades : 0) : q;
    });
    static const float mul[] = {0, 1, 2, 3}; int hv = gSet[kHealth].value;
    S.myScale = hv ? mul[hv] : (k.health > 0 && base > 0 ? k.health / base : 1);
    if (base > 0) SetHealth(p, base);   // never to 0: an unknown maximum leaves the health as it is
}
static bool Become(void* body) {
    void* p = Player(); int raw = body ? RoleOf(body) : 1, role = raw ? raw : 1, chosen = gSet[kRole].value; bool other = chosen && chosen != 7 && chosen != raw;   // always the kind of the body that was found: none of the chosen kind may be left
    if (!body) return false;
    Vec3 at = Origin(body); float yaw = Yaw(body); int f = FactionOf(body); std::string d = DefName(body); size_t s = d.find_last_of('/'); S.who = s == std::string::npos ? d : d.substr(s + 1);
    Remove(body); Teleport(at, yaw, 0);
    S.role = role; S.faction = f; Loadout(role); S.protectUntil = Now() + 2.5;
    Log("became %s faction %d (%s) at %.1f %.1f %.1f: a %s who lived in the level%s", S.who.c_str(), f, FactionName(f), at.x, at.y, at.z, RoleAt(role).name, other ? ", none of the chosen kind is left" : "");
    static const char* const who[] = {"Emily", "Corvo", "Billie"};
    Msg(std::string("You are: ") + RoleAt(role).name + (other ? std::string(" (no ") + RoleAt(chosen).name + " is left)" : "") + (S.lives < 0 ? "" : "   Respawns left: " + std::to_string(S.lives)) + (S.deaths ? "" : std::string("\n") + who[PowerOwner()] + " plays " + (S.lowChaos ? "low" : "high") + " chaos"), S.deaths ? 4.f : 7.f);
    return true;
}
// The protagonist's dead bodies do not stay: each is taken out of the level a while after the death.
static std::vector<std::pair<int, double>> gBodies;
static void Bodies(bool now) { for (size_t i = 0; i < gBodies.size();) { if (now || Now() > gBodies[i].second) { if (void* b = Resolve(gBodies[i].first)) Remove(b); gBodies.erase(gBodies.begin() + i); } else ++i; } }
static std::string gProDef;   // console: sandbox_protagonist <entity def> picks another character
void SandboxProtagonistDef(const std::string& def) { gProDef = def; }
static std::vector<const char*> ProDefs() {
    if (!gProDef.empty()) return {gProDef.c_str()};
    if (gGame == kDoto) return {"models/characters/def/story/meagan_foster_2arms.def", "models/characters/def/story/meagan_foster.def"};   // Billie Lurk's body
    bool corvo = gSet[kProWho].value ? gSet[kProWho].value == 2 : !strcmp(ProtagonistName(), "Corvo");
    // The game's own fighting double of the player (the "deadly shadow" of the Doppelganger power): the protagonist's body
    // with a fighter's mind, sword and pistol. Its model and textures come with the player's, so it is whole in every
    // mission (story characters are white outside their own missions). kProDrop names the one part that needs the power.
    static const char *emily = "models/powers/doppelganger/deadlyshadow_entity.def", *corvoDef = "models/powers/doppelganger/deadlyshadow_entity_corvo.def";
    if (corvo) return {corvoDef, emily};
    return {emily, corvoDef};
}
// The double only fights whom the power's component points out. It gets the whole mind of a soldier of the mission
// instead (decision tree, senses, reasoners, weapons): everything but the parts that are its body, voice and health.
static const char* const kProTake = "*,AnimEvolved,Cloth,Speech,Retargeting,PhysicsSystem,MidnightProxy,EngineAudio,ReferenceFrame,LODDriver,HealthEvolved,Face,Lookat,Attributes,AICharacterDescription,Severable,DarkVisionProxy,Flammable,AreaLocator,Possession,Navigation,Snoring,Loot,NPCTalk,NPCInteraction,AIBarks,Assassination,Faction";
static const char* const kProDrop = "DeadlyShadow";   // arkCpntDeadlyShadow looks for the power's target sensor on its entity and crashes without it
// Sides. The player keeps the faction of the game's protagonist; what changes is how the others see that faction: as
// they see the enemy the player has become. The computer's protagonist joins a faction at war with that enemy (the one
// with the fewest people in the mission), and that faction is told to hunt the player's.
static int ProFaction() {
    int best = -1, fewest = 1 << 30, pf = ProtagonistFaction(); std::vector<int> count(FactionCount() + 1, 0);
    for (void* n : Npcs()) { int f = FactionOf(n); if (f >= 0 && f < static_cast<int>(count.size())) ++count[f]; }
    // A mind only attacks the player when its faction is a fighting people's faction that is the player's enemy by its
    // decl (a relation set later, or the faction of a story character, makes it circle and never strike): first such a
    // faction at war with your side by itself, then one with fighters in this mission, then any other.
    auto beasts = [](int i) { std::string n = Lower(FactionName(i)); for (const char* a : {"rat", "bloodfl", "bloodli", "fish", "swarm", "hound", "nest", "wolf", "clockwork"}) if (n.find(a) != std::string::npos) return true; return false; };
    auto fighters = [](int i) { std::string n = Lower(FactionName(i)); for (const char* a : {"howler", "hatter", "witch", "overseer", "eyeless", "guard", "cultist", "sister"}) if (n.find(a) != std::string::npos) return true; return false; };
    for (int pass = 0; pass < 4 && best < 0; ++pass)
        for (int i = 0, n = FactionCount(); i < n; ++i) {
            if (i == pf || i == S.faction || count[i] >= fewest) continue;
            bool foe = Relation(i, pf, true) == 2 && !beasts(i), war = Relation(i, S.faction, true) == 2 && Relation(S.faction, i, true) == 2;
            if ((pass == 0 && !(foe && war && fighters(i))) || (pass == 1 && !(foe && war && count[i] > 0)) || (pass == 2 && !(foe && (fighters(i) || count[i] > 0)))) continue;
            if (FactionDecl(i)) { fewest = count[i]; best = i; }
        }
    if (!TestDir().empty()) for (int i = 0, n = FactionCount(); i < n; ++i) if (Relation(i, pf, true) == 2 || count[i]) Log("faction %d %s: %d here, sees the player %d, your side %d/%d, pick %d", i, FactionName(i), count[i], Relation(i, pf, true), Relation(i, S.faction, true), Relation(S.faction, i, true), best);
    return best >= 0 ? best : pf;
}
static void Sides(void* p) {
    int pf = FactionOf(p); if (pf < 0 || S.faction < 0) return;   // No Target does not touch the table (eng::gFriendOfAll answers for the player)
    int war = Now() < S.proLeaveUntil || S.sneak ? 1 : 2;   // while the protagonist moves on after a kill, he leaves you alone; sneaking she does not show herself either
    for (int i = 0, n = FactionCount(); i < n; ++i) { if (i == pf) continue; SetRelation(i, pf, i == S.proFaction ? war : i == S.faction ? 0 : Relation(i, S.faction, true)); SetRelation(pf, i, i == S.proFaction ? 2 : i == S.faction ? 0 : Relation(S.faction, i, true)); }
    if (S.proFaction >= 0 && S.proFaction != pf) { SetRelation(S.proFaction, S.faction, S.sneak ? 1 : 2); SetRelation(S.faction, S.proFaction, S.sneak || ProUnseen() || ProDisguised() ? 1 : 2); }   // the protagonist and your side are at war in every mission; unseen or disguised, nobody goes for her
}
static void SidesBack(void* p) {
    int pf = p ? FactionOf(p) : -1; if (pf < 0) return;
    for (int i = 0, n = FactionCount(); i < n; ++i) if (i != pf) { SetRelation(i, pf, Relation(i, pf, true)); SetRelation(pf, i, Relation(pf, i, true)); }
    if (S.proFaction >= 0 && S.faction >= 0) { SetRelation(S.proFaction, S.faction, Relation(S.proFaction, S.faction, true)); SetRelation(S.faction, S.proFaction, Relation(S.faction, S.proFaction, true)); }
}
// The double of the Doppelganger power fights whom its own component (arkCpntDeadlyShadow) points out, and that
// component travels by the game's Far Reach or Blink. It is kept when the engine lets it live without the power
// (eng::DoubleWithoutPower), so the protagonist's travel power is the game's own; otherwise it is dropped.
static bool gKeepPower = false;   // off: with the component kept the game crashed right after the spawn (exe+0x57ea85 in its target search, and with that search answered, exe+0x456505 on a job thread). Test runs can switch it on: pro native 1
void SandboxKeepPower(bool on) { gKeepPower = on; }
static void* MakePro(Vec3 at) {
    void *n = nullptr, *donor = nullptr; float near_ = 1e18f;   // a sword fighter of the mission lends its mind: a human soldier before any other fighter
    for (void* g : Npcs()) if (!Animal(g) && strncmp(EntName(g), "sandbox_", 8) && Component(g, "arkCpntAICombatAttack") && Component(g, "arkCpntAIReasoner_Relationship")) {
        std::string dn = Lower(DefName(g)); bool human = dn.find("clockwork") == std::string::npos && dn.find("witch") == std::string::npos && dn.find("cultist") == std::string::npos && dn.find("envisioned") == std::string::npos;
        bool soldier = human && Hostile(g) && dn.find("class") == std::string::npos && dn.find("civilian") == std::string::npos && dn.find("worker") == std::string::npos && dn.find("servant") == std::string::npos && dn.find("/story/") == std::string::npos;
        float r = Len(Origin(g) - at) + (soldier ? 0 : human ? 5e5f : 1e6f); if (r < near_) { near_ = r; donor = g; } }
    void* side = donor ? FactionDecl(S.proFaction) : nullptr;   // its side is part of what it is made of: a faction changed later is not looked at by its mind
    const char* drop = gKeepPower && DoubleWithoutPower(true) ? "" : kProDrop;
    for (const char* d : ProDefs()) if ((n = SpawnNpc(d, at, 0, donor, donor ? kProTake : "", drop, side)) != nullptr) break;
    if (n && S.proFaction >= 0) SetFaction(n, S.proFaction);
    if (n) Log("protagonist body %s faction %d (%s), mind of %s, faction decl %s, power component %s", DefName(n), S.proFaction, FactionName(S.proFaction), donor ? DefName(donor) : "its own", side ? "yes" : "no", *drop ? "dropped" : "kept");
    return n;
}
void* SandboxDouble(Vec3 at) { return S.pro ? MakePro(at) : nullptr; }   // the Doppelganger power: one more of her, on her side
static bool SpawnPro(Vec3 at) {
    static const float hp[] = {1, 2, 3, 5, 10};
    S.proFaction = ProFaction(); if (void* p = Player()) Sides(p);   // the sides stand before its mind starts
    void* n = MakePro(at);
    if (!n) { Log("no protagonist"); return false; }
    S.pro = IdOf(n); S.proName = gGame == kDoto ? "Billie" : strstr(DefName(n), "corvo") ? "Corvo" : "Emily"; S.proMax = S.proPool = 100 * hp[gSet[kProHealth].value]; S.proHealth = HealthOf(n);
    S.proReady = false; S.proStrikes = !Component(n, "arkCpntAICombatAttack"); S.strikeAt = Now() + 3; S.proSpawnAt = Now(); S.brainAt = Now() + 1; S.blinkAt = Now() + 4; S.retreatUntil = 0; S.proLeaveUntil = 0; S.alertUntil = 0; S.sneak = false; S.goalKey = 0; S.hopAt = 0;
    ProReset(n, S.proName == "Corvo"); gPro.name = S.proName; return true;
}
// --- the protagonist's brain. The character fights and walks with the game's own AI; this adds what a human player
// does on top: travel by her power over ground somebody has stood on, sneak up from behind, go for the mission's
// objectives and the loot near her way, use her powers, and break off to drink an elixir when badly hurt. ---
static std::vector<Vec3> gTrail; static void* gTrailGame;
static void Remember(Vec3 v) { for (size_t i = gTrail.size(); i-- > 0 && gTrail.size() - i < 400;) if (Len(gTrail[i] - v) < 1.5f) return; if (gTrail.size() >= 6000) gTrail.erase(gTrail.begin(), gTrail.begin() + 1000); gTrail.push_back(v); }
static bool Step(Vec3 from, Vec3 goal, float reach, bool away, Vec3& out) {
    float best = away ? -1.f : Len(goal - from) - 1.5f; bool found = false;
    for (const Vec3& v : gTrail) { float r = Len(v - from); if (r < 2 || r > reach) continue; float d = Len(v - goal); if (away ? d > best : (d < best && d > 2.5f)) { best = d; out = v; found = true; } }
    return found;
}
bool ProGround(Vec3 near_, float within, Vec3& out) { float best = within; bool found = false; for (const Vec3& v : gTrail) { float r = Len(v - near_); if (r < best) { best = r; out = v; found = true; } } return found; }
static Vec3 Facing(void* e) { float y = (e == Player() ? ViewYaw() : Yaw(e)) / 57.29578f; return {cosf(y), sinf(y), 0}; }
// Does somebody see her? Without a line-of-sight test of the engine at hand: in front of a soldier within 10 m, or
// within arm's reach of one. Shadow Walk hides her from all, Semblance from the mission's people.
static void* SeenBy(void* pro) {
    if (ProUnseen()) return nullptr; Vec3 at = Origin(pro); void* p = Player(); std::vector<void*> all = Npcs(); all.push_back(p);
    for (void* n : all) { if (n == pro || !n || (n != p && (!Hostile(n) || ProDisguised() || !strncmp(EntName(n), "sandbox_", 8)))) continue;
        Vec3 to = at - Origin(n); float l = Len(to); if (l > 10 || fabsf(to.z) > 3) continue; Vec3 f = Facing(n); if (l < 2.2f || (to.x * f.x + to.y * f.y) / l > 0.6f) return n; }
    return nullptr;
}
static void Brain() {
    void *pro = SandboxProtagonist(), *p = Player(); if (!pro || !p || Now() < S.brainAt) return; S.brainAt = Now() + (ProBending() ? 0.15 : 0.5);
    if (gTrailGame != GameLocal()) { gTrailGame = GameLocal(); gTrail.clear(); }
    Remember(Origin(p)); for (void* n : Npcs()) if (n != pro && Health(n) > 0) Remember(Origin(n));   // not her own way: she may be falling
    if (S.proFaction >= 0 && FactionOf(pro) != S.proFaction) SetFaction(pro, S.proFaction);   // the character's own setup puts its faction back
    if (void* h = HealthOf(pro)) At<uint64_t>(h, Off(arkCpntHealth_m_ignoredDamageTypes)) = 0;   // story characters ignore nearly every kind of damage, also after their setup
    if (void* c = Component(pro, "arkCpntDeadlyShadow")) At<float>(c, Off(arkCpntDoppelganger_m_timer)) = 0;   // the power's double lasts a few seconds: hers never runs out
    static const float gap[] = {5, 4, 3}, flee[] = {0.5f, 0.3f, 0.12f}; int style = gSet[kProSkill].value;
    Vec3 at = Origin(pro); float hp = S.proPool, max = S.proMax, dYou = Len(Origin(p) - at);
    if (!S.proReady) { S.proReady = true; S.safe = at; SetHealth(pro, kBodyHealth); Log("protagonist ready: health %.0f, faction %d, own fighting mind %s, at %.1f %.1f %.1f", max, FactionOf(pro), Component(pro, "arkCpntAICombatAttack") ? "yes" : "no", at.x, at.y, at.z); }
    if (!TestDir().empty()) { static double next; static Vec3 was; if (Now() > next) { next = Now() + 2; Vec3 yo = Origin(p), vo = ViewOrigin(); Log("protagonist at %.1f %.1f %.1f, moved %.1f m in 2 s, %.1f m from you, pool %.0f, mana %.0f, %s, you %.0f hp at %.1f %.1f %.1f, view %.1f %.1f %.1f", at.x, at.y, at.z, Len(at - was), dYou, hp, gPro.mana, S.sneak ? "sneaking" : "in the open", Health(p), yo.x, yo.y, yo.z, vo.x, vo.y, vo.z); was = at; } }
    // A hop over ground nobody has stood on can end over a drop: falling (more than 2.5 m in half a second) six metres
    // under the last sure ground she is put back there, and that goal is given up (no way for her).
    // Her own hop is not a fall: landing on ground somebody has stood on, that is the new sure ground (a Blink from a roof
    // down to the street was undone every time, 17 times in one test).
    static float lastZ; static int lastPro; bool hopped = Now() - gPro.lastHopAt < 1.0; Vec3 known;
    if (hopped && ProGround(at, 3, known)) { S.safe = at; lastZ = at.z; }
    bool falling = lastPro == S.pro && !hopped && lastZ - at.z > 2.5f; lastZ = at.z; lastPro = S.pro;
    if (at.z < S.safe.z - 40 || (falling && at.z < S.safe.z - 6)) { TeleportEnt(pro, S.safe + Vec3{0, 0, 0.3f}, Yaw(pro)); lastZ = S.safe.z; S.hopAt = 0; S.brainAt = Now() + 1.5; if (S.goalKey) gPro.visited.push_back(S.goalKey); S.blinkAt = Now() + 3; Log("protagonist fell: back to %.1f %.1f %.1f", S.safe.x, S.safe.y, S.safe.z); return; }
    if (S.hopAt && Now() > S.hopAt + 1.5) { if (!falling && fabsf(at.z - S.hopTo.z) < 1.5f) Remember(at);
        else if (at.z < S.hopTo.z - 4) { TeleportEnt(pro, S.safe + Vec3{0, 0, 0.3f}, Yaw(pro)); lastZ = S.safe.z; S.brainAt = Now() + 1.5; S.blinkAt = Now() + 3; if (S.goalKey) gPro.visited.push_back(S.goalKey); Log("protagonist's hop ended %.1f m lower: back to %.1f %.1f %.1f", S.hopTo.z - at.z, S.safe.x, S.safe.y, S.safe.z); S.hopAt = 0; return; }   // the fall happened inside the hop's own second
        S.hopAt = 0; }   // she stands: that ground is sure now
    if (S.hopAt) return;   // nothing else until the hop into the unknown has ended
    Vec3 ground; if (!falling && ProGround(at, 1.5f, ground) && fabsf(ground.z - at.z) < 2) S.safe = ground;
    bool leaving = Now() < S.proLeaveUntil;   // after a kill he goes on with the mission away from where you came back, like a player moving on
    // Whom she is after. "You first": you, wherever you are. "Mission guards first": the mission, as a player does it:
    // the soldiers in her way, you as soon as you are near, and the objectives.
    void* prey = nullptr; float d = 1e9f; bool noYou = gSet[kNoTarget].value != 0, huntYou = gSet[kProHunt].value == 1 && !leaving && !noYou;   // No Target: she leaves you alone too, and plays her mission
    auto fair = [&](void* n) { return n != pro && Hostile(n) && !Dormant(n) && strncmp(EntName(n), "sandbox_", 8) && (style == 2 || Lower(DefName(n)).find("clockwork") == std::string::npos); };   // only the aggressive take on a Clockwork soldier
    if (huntYou) { prey = p; d = dYou; }
    else { for (void* n : Npcs()) if (fair(n) && (!leaving || Len(Origin(n) - Origin(p)) >= Distance())) { float r = Len(Origin(n) - at); if (r < d) { d = r; prey = n; } }
        if (!leaving && !noYou && dYou < (std::max)(25.f, d)) { prey = p; d = dYou; } }
    // Where she is going: to her prey when he is near (or is all she wants), else on with the mission.
    // An objective she found no way to is tried again later: the ground she may cross grows as the soldiers walk.
    static std::vector<std::pair<int, double>> again; for (size_t i = 0; i < again.size();) if (Now() > again[i].second) { auto& v = gPro.visited; v.erase(std::remove(v.begin(), v.end(), again[i].first), v.end()); again.erase(again.begin() + i); } else ++i;
    Goal goal = ProGoal(at, !huntYou || d > 20, S.goalKey); void* mark = goal.ent ? Resolve(goal.ent) : nullptr; bool markIsFoe = mark && Rtti(mark) == "arkNPC" && Health(mark) > 0 && fair(mark);
    bool onMission = goal.kind && (huntYou ? d > 20 && Len(goal.at - at) < 18 && goal.kind >= kGoalRune : d > 16 || !prey);   // hunting you she only steps aside for a rune, a bone charm or an elixir
    if (onMission && goal.key != S.goalKey) { S.goalKey = goal.key; S.goalSince = Now(); Log("protagonist goes for %s %s, %.0f m away", goal.kind == kGoalObjective ? "the objective" : goal.kind == kGoalSide ? "the side objective" : "the loot", goal.name.c_str(), Len(goal.at - at)); }
    if (onMission && markIsFoe) { prey = mark; d = Len(Origin(mark) - at); onMission = false; }   // the objective is a person: hers to deal with
    if (goal.kind && mark && Rtti(mark) == "arkNPC" && Health(mark) <= 0) { ProReached(pro, goal); return; }
    if (onMission && Len(goal.at - at) < 3.2f) { ProReached(pro, goal); S.blinkAt = Now() + 1.5; return; }
    if (onMission && Now() > S.goalSince + 45 && goal.kind <= kGoalSide && Len(goal.at - at) < 8) { ProReached(pro, goal); return; }   // a marked place off the walkable floor (a vault door, a lock): as near as she can get
    const double patience = goal.kind >= kGoalRune ? 25 : 45;   // loot is not worth the wait an objective is
    if (onMission && Now() > S.goalSince + patience) { gPro.visited.push_back(goal.key); if (goal.kind <= kGoalSide) again.push_back({goal.key, Now() + 90}); Log("protagonist gives up on %s: no way there", goal.name.c_str()); return; }
    if (!prey && !onMission) return;
    Vec3 dest = onMission ? goal.at : Origin(prey), to; if (onMission) d = Len(dest - at);
    // Stealth: unseen she stays out of the fight and comes from behind; seen, she fights for a while.
    if (void* by = SeenBy(pro)) { if (S.sneak) Log("protagonist is seen by %s", by == p ? "you" : "a guard"); S.alertUntil = Now() + (style == 0 ? 10 : 20); }
    bool alert = Now() < S.alertUntil, sneak = !ProBending() && (style == 0 ? !alert : style == 1 ? !alert && d > 12 : false);
    if (sneak != S.sneak) { S.sneak = sneak; Log("protagonist %s", sneak ? "sneaks: out of sight, from behind" : "fights in the open"); Sides(p); }
    if (Now() < S.retreatUntil) return;   // out of the fight
    if (hp < max * flee[style] && d < 12 && Now() > S.blinkAt && !onMission) {
        if (Step(at, dest, 14, true, to) && ProHop(pro, to, Yaw(pro), "away from the fight")) { ++S.retreats; S.retreatUntil = Now() + 4; S.blinkAt = Now() + 5; ProDrink(pro, S.proPool, S.proMax); Log("protagonist breaks off at %.0f of %.0f health, %.1f m", hp, max, Len(to - at)); }
        return;
    }
    // Possession, as it looks from outside: he is gone into a soldier near him, the soldier walks on, and after a few
    // seconds he steps out behind that soldier. The way past a fight for the stealthy.
    if (!onMission) { void* host = nullptr; float hd = 9; bool test = gPro.forced == kPossession + 1;
        if (test || (sneak && d > 6 && ProCan(kPossession))) for (void* n : Npcs()) if (fair(n) && !Animal(n) && Len(Origin(n) - at) < hd) { hd = Len(Origin(n) - at); host = n; }
        if (host && ProHas(kPossession) && ProSpend(pro, kPossession)) {
            gPro.forced = 0; S.host = IdOf(host); S.hostUntil = Now() + (PowerLevel(kPossession) >= 2 ? 9 : 5); S.hostAt = Origin(host); S.keepPool = S.proPool; S.keepPro = gPro;
            Log("protagonist possesses %s %.1f m away for %.0f s", DefName(host), hd, S.hostUntil - Now()); if (dYou < 35) Msg(S.proName + " possesses a soldier", 3);
            Remove(pro); S.pro = 0; S.proHealth = nullptr; return; } }
    if (!onMission) ProPowers(pro, prey, d, style, sneak, max > 0 ? hp / max : 1);
    static const float cut[] = {1.6f, 1.2f, 0.8f};
    // Low chaos: a sleep dart for a soldier a few steps away (for you only while she is unseen).
    if (S.lowChaos && !onMission && S.darts > 0 && d > 3 && d < 15 && Now() > S.dartAt && (prey != p || sneak)) {
        S.dartAt = Now() + 8;
        if (prey == p) { --S.darts; S.deathBy = "A sleep dart put you to sleep."; Log("protagonist sleep-darts you from %.0f m, %d darts left", d, S.darts); Damage(p, 100000); return; }
        if (Knock(prey)) { --S.darts; InterlockedIncrement(&S.knockouts); Log("protagonist sleep-darts a guard from %.0f m, %d darts left", d, S.darts); return; }
    }
    if (sneak && !onMission && d < 16) {
        // behind him, then one move: a choke for the stealthy, the blade for the others
        Vec3 f = Facing(prey), behind = dest - f * 1.4f, off = at - dest; bool isBehind = off.x * f.x + off.y * f.y < 0;
        if (d < 2.6f && isBehind && Now() > S.strikeAt) {
            S.strikeAt = Now() + 2; ++S.takedowns; bool choke = S.lowChaos; Log("protagonist %s %s from behind", choke ? "chokes" : "assassinates", prey == p ? "you" : "a guard");   // low chaos: nobody dies by her hand
            if (prey == p) { S.deathBy = choke ? "You were choked out." : "You were assassinated."; Damage(p, 100000); }
            else if (choke && Knock(prey)) InterlockedIncrement(&S.knockouts); else Damage(prey, 100000);   // the health filter counts the kill, or spares him
            return;
        }
        Vec3 floor_; if (Len(behind - at) > 1.5f && Now() > S.blinkAt && Len(behind - at) <= gPro.reach && !ProNearDevice(behind, 5) && NavPoint(pro, behind, floor_) && Len(floor_ - behind) < 1.2f && ProHop(pro, behind, atan2f(f.y, f.x) * 57.29578f, "behind her prey")) S.blinkAt = Now() + 2;
        return;
    }
    // A character without a fighter's mind strikes by the brain; so does everybody while time is bent (the game's own fighting stands still then).
    if ((S.proStrikes || ProBending()) && !onMission && d < 2.6f && Now() > S.strikeAt) { S.strikeAt = Now() + (ProBending() ? 0.6f : cut[style]); Damage(prey, prey == p ? 22.f : 60.f); ++S.strikes; Log("protagonist strikes %s", prey == p ? "you" : "a guard"); }
    // To loot and objectives she walks: the game's own navigation finds the way. Only when that gets her nowhere for six
    // seconds (no path: a ledge, a roof) does she hop, a short way, watched by the fall guard.
    // Standing in one place for half a minute with nobody to fight (a ledge or a room no path leads out of, seen as eight
    // minutes of nothing): on to the floor beside the nearest soldier, who stands on the level's connected navmesh.
    { static Vec3 stuckAt; static double stuckSince; static int stuckPro;
      if (stuckPro != S.pro || Len(at - stuckAt) > 1) { stuckAt = at; stuckSince = Now(); stuckPro = S.pro; }
      else if (Now() > stuckSince + (d < 6 ? 60 : 30)) {   /* beside her prey she may be fighting on the spot: twice the time (a hop "behind her prey" once left her five minutes behind a wall) */ stuckSince = Now(); void* near_ = nullptr; float nd = 1e9f;
          for (void* n : Npcs()) if (n != pro && !Animal(n) && !Dormant(n) && strncmp(EntName(n), "sandbox_", 8)) { float r = Len(Origin(n) - (onMission ? dest : at)); if (r < nd && Len(Origin(n) - at) > 4) { nd = r; near_ = n; } }
          Vec3 on; if (near_ && NavPoint(pro, Origin(near_) + Vec3{1.5f, 0, 0}, on)) { TeleportEnt(pro, on + Vec3{0, 0, 0.2f}, Yaw(pro)); S.safe = on; S.hopAt = 0; Log("protagonist stood still for half a minute: on to %.1f %.1f %.1f beside %s", on.x, on.y, on.z, DefName(near_)); return; } } }
    // Dishonored 2 stops a character's components away from the player (a stop count in bits 6 and up of the component's
    // flags at +0x1c, bit 5 "out of the update list"): her arkCpntNavigation accepts a request and never starts it. Walking
    // is then not waited for; she travels by her power until the player is near. (Clearing the bits by hand crashes: the
    // game takes the component out of its update list a second time, exe+0x565b03.)
    if (KeepDetailed(pro)) { static double said; if (Now() > said + 10) { said = Now(); Log("protagonist kept at full detail far from you"); } }
    void* navC = gGame == kDoto ? nullptr : Component(pro, "arkCpntNavigation"); bool stopped = navC && Readable(navC, 0x20) && (At<uint32_t>(navC, 0x1c) & 0x7ffffc0);
    static int walk = -1, walkPro; static double walkAt, moved; static Vec3 walkGoal, walkWas;
    if (walkPro != S.pro) { walk = -1; walkPro = S.pro; }
    if (!onMission) { if (walk >= 0) walk = WalkTo(pro, nullptr, walk); }
    else {
        if (Len(walkGoal - dest) > 1 || Now() > walkAt + (walk < 0 ? 3 : 8)) { bool first = Len(walkGoal - dest) > 1; walk = WalkTo(pro, &dest, walk); walkGoal = dest; walkAt = Now();   // -1: no navmesh at the goal, asked again every three seconds
            if (first) { walkWas = at; moved = Now(); Log("protagonist walks to %s, %.0f m: navigation request %d", goal.name.c_str(), d, walk); } }
        if (Len(at - walkWas) > 1.5f) { walkWas = at; moved = Now(); S.goalSince = (std::max)(S.goalSince, Now() - (patience - 15)); }   // getting on: no giving up yet
        if (walk >= 0 && !stopped && Now() < moved + 6) return;
        moved = Now() - 2;   // after a hop: four seconds of walking before the next one
    }
    if (d > (onMission ? 3.f : 7.f) && (Now() > S.blinkAt || ProBending())) {
        // over ground somebody has stood on; with no such ground in reach, straight on (a climb over the roofs and ledges)
        float reach = gPro.reach;
        // A step back to where the last hop came from is no way on (seen in D2 mission 1: 6 m to and fro in the start room, for minutes).
        static Vec3 hopFrom; static int hopFromPro; if (hopFromPro != S.pro) { hopFromPro = S.pro; hopFrom = Vec3{1e9f, 0, 0}; }
        bool stepped = Step(at, dest, reach, false, to); if (stepped && Len(to - hopFrom) < 2) stepped = false;
        if (!stepped) { if (!onMission && Now() < S.blinkAt + d / 6) return;   // no known way to a moving prey: the time a run over the roofs takes
            Vec3 dir = dest - at; float l = Len(dir); if (l < 0.1f) return; to = l <= reach ? dest - dir * ((onMission ? 1.f : 2.2f) / l) : at + dir * (reach * 0.9f / l);
            Vec3 sure; if (ProGround(to, 3.f, sure)) to = sure; else {   // no way on foot (a ledge, a roof, a balcony): a hop to navmesh nearer the goal, the farthest in reach; nowhere else (a blind hop to a guard ended 9 m under him)
                bool found = false; static const float lift[] = {0, -2, 2, -4, 4, -7, -10};
                // First the floor beside a soldier in reach who is not farther from the goal: soldiers stand on the level's connected
                // navmesh, from where she can walk (a navmesh point as such may be an island: a ledge, the room the player starts in).
                if (onMission) { float best = 1e9f; for (void* n : Npcs()) if (n != pro && !Dormant(n) && !Animal(n) && Health(n) > 0 && strncmp(EntName(n), "sandbox_", 8)) {
                    Vec3 o = Origin(n), on; float far_ = Len(o - at); if (far_ < 3 || far_ > reach * 1.5f || Len(o - dest) > l + 4 || far_ >= best) continue;
                    if (NavPoint(pro, o + Vec3{1.2f, 0, 0}, on) && Len(on - o) < 3) { best = far_; to = on; found = true; } } }
                for (float r = (std::min)(l - 1, reach); r >= 3 && !found; r -= 2) for (float dz : lift) { Vec3 c = at + dir * (r / l), on; c.z += dz;
                    if (NavPoint(pro, c, on) && Len(on - c) < 1.5f && Len(on - at) > 2.5f && Len(on - dest) < l - 1.5f) { to = on; found = true; break; } }
                if (!found && !onMission && ProGround(dest - dir * (2.2f / l), 6.f, sure)) { to = sure; found = true; }   // the ground her prey stands on
                if (!found) { static double said; if (Now() > said + 10) { said = Now(); Log("protagonist finds no ground to hop to, %.0f m from %s", l, onMission ? goal.name.c_str() : "her prey"); } return; }
                S.hopTo = to; S.hopAt = Now(); }
            to.z += 0.2f; }
        if (Len(to - at) < 1.5f) return;   // no hop on the spot (ten Blinks of 0.0 m were paid for in one test)
        if (ProNearDevice(to, 5) && style != 2) return;   // not through a wall of light or past a pylon that is not hers
        Vec3 look = dest - to; if (!ProHop(pro, to, atan2f(look.y, look.x) * 57.29578f, onMission ? "towards the objective" : prey == p ? "towards you" : "towards a guard")) return;
        hopFrom = at; ++S.blinks; S.blinkAt = Now() + gap[style];
    }
}
void SandboxBrainPause(double seconds) { S.brainAt = Now() + seconds; }
// Puts you where somebody has stood, a few metres from the protagonist, looking at her (console: watch).
bool SandboxWatch() {
    void* pro = SandboxProtagonist(); if (!pro) return false; Vec3 at = Origin(pro), best{}; float score = 1e9f;
    for (const Vec3& v : gTrail) { float r = Len(v - at), s = fabsf(r - 4.5f) + fabsf(v.z - at.z) * 3; if (r > 2.5f && r < 9 && s < score) { score = s; best = v; } }
    if (score > 1e8f) return false; Vec3 to = at - best; Teleport(best + Vec3{0, 0, 0.1f}, atan2f(to.y, to.x) * 57.29578f, 0); return true;
}
void SandboxRestart() {
    void* p = Player(); if (S.phase != kIdle) SidesBack(p);
    if (void* old = SandboxProtagonist()) Remove(old);
    ProEnd(); ProForget(); DoubleWithoutPower(false);
    Bodies(true);
    S.phase = kIdle; S.player = nullptr; S.pro = 0; S.proHealth = nullptr; S.lives = Respawns(); S.proLives = 0; S.deaths = S.proDeaths = 0; S.ownFaction = -1; S.faction = S.proFaction = -1; S.myScale = 1; S.lethal = 0; S.who.clear(); S.sneak = false; S.takedowns = 0; S.deathBy.clear(); S.host = 0;
}
std::string SandboxStatus() {
    char b[480]; static const char* ph[] = {"idle", "starting", "playing", "waiting to respawn", "over"}; void* p = SandboxProtagonist(); void* me = Player();
    bool ok = p && me && S.phase == kPlaying;
    sprintf_s(b, "Sandbox: %s, you: %s%s%s, respawns left %s, deaths %d; %s %s, killed %d times, %d power moves, %d retreats, %d takedowns, %s chaos: %ld knocked out, %ld killed", ph[S.phase], S.phase == kPlaying || S.phase == kDead ? RoleAt(S.role).name : gSet[kRole].names[gSet[kRole].value], S.who.empty() ? "" : " / ", S.who.c_str(),
        S.lives < 0 ? "unlimited" : std::to_string(S.lives).c_str(), S.deaths, S.proName.empty() ? "no protagonist yet" : S.proName.c_str(),
        ok ? (std::to_string(static_cast<int>(S.proPool)) + " hp, " + std::to_string(static_cast<int>(Len(Origin(p) - Origin(me)))) + " m away").c_str() : "", S.proDeaths, S.blinks, S.retreats, S.takedowns, S.lowChaos ? "low" : "high", S.knockouts, S.kills);
    return b;
}
static void Die() {
    void* p = Player(); ++S.deaths; S.deathPos = Origin(p); S.phase = kDead; S.at = Now() + Delay(); if (S.lives > 0) --S.lives;
    SetHealth(p, MaxHealth(p)); S.protectUntil = Now() + Delay() + 3;
    if (S.pro) S.proLeaveUntil = Now() + Delay() + 30;   // like a player after a kill, he moves on before he comes for you again
    Msg((S.deathBy.empty() ? "You were killed." : S.deathBy) + std::string(Delay() > 0 ? " Back soon..." : ""), Delay() + 0.5f); S.deathBy.clear();
    Log("player death %d, respawns left %d, protagonist moves on for %.0f s", S.deaths, S.lives, S.pro ? Delay() + 30 : 0.f);
}
// Powers row: an enemy without magic has no mana to spend.
static void ManaRule(void* p) {
    int v = gSet[kPowers].value; bool none = v == 2 || (v == 0 && !RoleAt(S.role).powers), all = v == 3 || (v == 0 && RoleAt(S.role).powers); if (!none && !all) return;
    void* m = Component(p, "arkCpntMana"); if (!m) return; float& mana = At<float>(m, Off(arkCpntMana_m_mana)); static float most; if (mana > most) most = mana;
    if (none) mana = 0; else if (most > 0 && !gSet[kMana].value) mana = most;
}
// The player has the game in hand: the in-game screen is on top (no cinematic, conversation, menu or loading screen)
// and no scripted sequence of the player's own runs (arkPlayerCinematicController idle).
static bool InHand(void* p) { std::string s = GameStates(); size_t a = s.find_last_of(' '); return (a == std::string::npos ? s : s.substr(a + 1)) == "InGame" && CinematicState(p) == 0; }
// A mission's opening: its cinematics are skipped the game's own way, as holding the skip key does, until the player
// has had the game in hand for two seconds (in every Play As, the protagonist too). Then the sandbox may start.
static struct { void* player; double since, handAt; bool open; int skips; } O;
bool gOpeningOff;   // test runs: the sandbox as before, without waiting for the player's control
static bool OpeningTick(void* p) {
    if (p != O.player) { O = {}; O.player = p; O.open = !gOpeningOff; O.since = Now(); }
    if (!O.open) return true;
    if (SkipCinematic()) { ++O.skips; Log("opening: cinematic skipped (%.1f s after the map)", Now() - O.since); }
    if (!InHand(p)) { O.handAt = 0; return false; }
    if (!O.handAt) O.handAt = Now();
    if (Now() < O.handAt + 2) return false;
    O.open = false; Vec3 at = Origin(p); Log("opening: the player has control %.1f s after the map (%d cinematics skipped) at %.1f %.1f %.1f", Now() - O.since, O.skips, at.x, at.y, at.z); return true;
}
void SandboxTick(float) {
    void* p = Player();
    if (p && !OpeningTick(p)) { if (S.phase == kWaiting || S.phase == kIdle) return; }
    if (!p) { if (S.phase != kIdle) { ProEnd(); ProForget(); DoubleWithoutPower(false); S.phase = kIdle; S.player = nullptr; S.pro = 0; S.proHealth = nullptr; S.ownFaction = -1; } return; }
    if (!gSet[kRole].value) { if (S.phase != kIdle) SandboxRestart(); return; }
    if (p != S.player) { if (S.player) SandboxRestart(); DecideChaos(); S.player = p; S.phase = kWaiting; S.at = Now() + 3; S.lives = Respawns(); S.ownFaction = -1; }
    { static int rule = -2; int now = Respawns(); if (now != rule) { if (rule != -2 && S.phase == kPlaying) { S.lives = now; Log("respawns changed in the mission: %d left", now); } rule = now; } }   // the row changed while playing counts from now ("None" still gave two more lives)
    switch (S.phase) {
    case kIdle: S.phase = kWaiting; S.at = Now() + 3; S.lives = Respawns(); break;
    case kWaiting: {
        if (Now() < S.at) break;
        S.at = Now() + 1;
        static const int lives[] = {1, 2, 3, 5, 10, -1}; S.proLives = lives[gSet[kProLives].value]; S.start = Origin(p);
        void* body = FindBody(S.start, Distance(), gSet[kRole].value);
        if (!body) {   // a map with no enemy at all (the Dreadful Wale, where Death of the Outsider's first mission starts): say so once, the takeover comes with the next map
            int n = 0, h = 0; float closest = 1e9f; for (void* e : Npcs()) { ++n; if (Hostile(e)) { ++h; closest = (std::min)(closest, Len(Origin(e) - S.start)); } }
            static void* told; if (!h && told != p) { told = p; Msg("Nobody to play here: you take over an enemy in the next map.", 8); }
            if (!TestDir().empty()) Log("waiting: nobody to play (%d characters, %d hostile, nearest hostile %.0f m)", n, h, closest); break; }   // safe places have nobody to play
        Vec3 at = S.start; if (!Become(body)) { S.at = Now() + 3; break; } S.phase = kPlaying;
        if (!SpawnPro(at)) Msg("The protagonist could not enter this mission.");
        break; }
    case kPlaying: {
        if (InterlockedExchange(&S.lethal, 0)) { Die(); break; }
        ChaosTick(p); SpareTick();
        { double t = Now(); Sides(p); Took(6, t); t = Now(); Bodies(false); Took(7, t); }
        ManaRule(p);
        { static double next; if (Now() > next) { next = Now() + 0.5; double t = Now(); ProTick(SandboxProtagonist(), S.proFaction); Took(9, t); } }
        { double t = Now(); Brain(); Took(8, t); }
        if (S.host) {   // inside a soldier: out again behind him when the time is up or he falls
            void* h = Resolve(S.host); bool alive = h && Health(h) > 0; if (alive) S.hostAt = Origin(h);
            if (alive && Now() < S.hostUntil) break;
            Vec3 f = alive ? Facing(h) : Vec3{};
            if (SpawnPro(S.hostAt - f * 1.2f + Vec3{0, 0, 0.1f})) { S.proPool = S.keepPool; std::string name = gPro.name; gPro = S.keepPro; gPro.name = name; S.host = 0; if (alive) Damage(h, 10); Log("protagonist leaves the soldier's body at %.1f %.1f %.1f", S.hostAt.x, S.hostAt.y, S.hostAt.z); }
            else S.hostUntil = Now() + 2;
            break;
        }
        if (S.pro) {
            void* pro = SandboxProtagonist();
            if (!pro || Health(pro) <= 0) {
                if (pro) gBodies.push_back({S.pro, Now() + 12});
                S.pro = 0; S.proHealth = nullptr; ++S.proDeaths; if (S.proLives > 0) --S.proLives;
                if (S.proLives == 0) { Msg(S.proName + " is dead. You have won.", 10); S.phase = kOver; }
                else { S.at = Now() + 8; Msg(S.proName + " is down, but will return."); }
                Log("protagonist death %d", S.proDeaths);
            }
        } else if (S.proLives && Now() > S.at) { if (!SpawnPro(S.start)) S.at = Now() + 10; }
        break; }
    case kDead: {
        if (Now() < S.at) break;
        void* pro = SandboxProtagonist(); Vec3 danger = pro ? Origin(pro) : S.deathPos; void* body = FindBody(S.deathPos, Distance(), gSet[kRole].value);
        if (!body) { Msg("Nobody is left to take over. " + S.proName + " has won.", 10); S.phase = kOver; S.lives = 0; break; }
        float fromDeath = Len(Origin(body) - S.deathPos), fromPro = Len(Origin(body) - danger);
        if (Become(body)) { S.phase = kPlaying; Log("respawned %.1f m from the death (wanted %.0f), %.1f m from the protagonist", fromDeath, Distance(), fromPro); } else S.at = Now() + 1;
        break; }
    case kOver: break;
    }
}
}
