// The game's characters and factions, as far as the sandbox needs them.
#include "mod.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
namespace mod {
using namespace eng;
std::string Lower(std::string s) { for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }
int IdOf(void* e) { return e ? At<int>(e, Off(idEntity_m_spawnId)) : 0; }
// A spawn id holds the slot of the entity in the game's table in its high half, as the engine itself resolves it.
void* Resolve(int id) {
    void* g = GameLocal(); int slot = id >> 16; if (!g || !id || slot < 0 || slot >= 0x4800) return nullptr;
    void* e = (&At<void*>(g, Off(idGameLocal_m_managedObjectContainer)))[slot];
    return e && Readable(e, Off(sizeof_idEntity)) && At<int>(e, Off(idEntity_m_spawnId)) == id ? e : nullptr;
}
void* HealthOf(void* e) { return e ? Component(e, "arkCpntHealth", false) : nullptr; }
float Health(void* e) { void* h = HealthOf(e); return h ? At<float>(h, Off(arkCpntHealth_m_health)) : 0; }
float MaxHealth(void* e) { void* h = HealthOf(e); return h ? VCall<float>(h, gGame == kDoto ? 28 : 27) : 0; }   // Death of the Outsider has one more slot before it
void SetHealth(void* e, float v) { if (void* h = HealthOf(e)) At<float>(h, Off(arkCpntHealth_m_health)) = v; }
std::vector<void*> Npcs(bool alive) {
    static std::vector<int> ids; static double at; static void* game; std::vector<void*> r;
    if (Now() > at || game != GameLocal()) {   // the table is large: look through it twice a second
        at = Now() + 0.5; game = GameLocal(); ids.clear();
        for (void* e : Entities()) if (Rtti(e) == "arkNPC" && HealthOf(e)) ids.push_back(IdOf(e));
    }
    for (int id : ids) if (void* e = Resolve(id)) if (!alive || Health(e) > 0) r.push_back(e);
    return r;
}
// Death of the Outsider keeps the factions in its own manager (arkFactionManagerDLC): per faction a list of
// {current, initial} relations to every faction. Dishonored 2: per faction a record with two lists of relations.
static bool Dlc() { return gGame == kDoto; }
static void* Factions() { void* g = GameLocal(); return g ? &At<char>(g, Off(Dlc() ? idGameLocal_m_factionManagerDLC : idGameLocal_m_factionManager)) : nullptr; }
int FactionCount() { void* f = Factions(); return f ? At<List>(f, Off(Dlc() ? arkFactionManagerDLC_m_factionRelationshipTable : arkFactionManager_m_factionsRelationShip)).Num() : 0; }
const char* FactionName(int i) {
    void* f = Factions(); if (!f || i < 0) return ""; List& n = At<List>(f, Off(Dlc() ? arkFactionManagerDLC_m_declFactionList : arkFactionManager_m_declList));
    if (i >= n.Num() || !Readable(n.data, (i + 1) * 8)) return ""; const char* s = n.at<const char*>(i); return Readable(s, 1) ? s : "";
}
int FactionByName(const char* part) { for (int i = 0, n = FactionCount(); i < n; ++i) if (strstr(FactionName(i), part)) return i; return -1; }
static int* Cell(int i, int to, bool initial) {
    void* f = Factions(); int n = FactionCount(); if (!f || i < 0 || i >= n || to < 0 || to >= n) return nullptr;
    if (Dlc()) {
        List& rows = At<List>(f, Off(arkFactionManagerDLC_m_factionRelationshipTable)); if (!Readable(rows.data, n * 16)) return nullptr;
        List& r = static_cast<List*>(rows.data)[i]; return r.Num() >= n && Readable(r.data, n * 8) ? static_cast<int*>(r.data) + to * 2 + (initial ? 1 : 0) : nullptr;
    }
    char* e = static_cast<char*>(At<List>(f, Off(arkFactionManager_m_factionsRelationShip)).data) + i * Off(sizeof_arkFactionRelationShip_t);
    List& r = At<List>(e, Off(initial ? arkFactionRelationShip_t_m_initialRelationship : arkFactionRelationShip_t_m_relationship));
    return r.Num() >= n && Readable(r.data, n * 4) ? static_cast<int*>(r.data) + to : nullptr;
}
int Relation(int from, int to, bool initial) { int* c = Cell(from, to, initial); return c ? *c : -1; }
void SetRelation(int from, int to, int rel) { if (int* c = Cell(from, to, false)) *c = rel; }
int FactionOf(void* e) { void* c = e ? Component(e, "arkCpntFaction") : nullptr; return c ? At<int8_t>(c, Off(arkCpntFaction_m_factionIdx)) : -1; }
void SetFaction(void* e, int idx) {
    void* c = e ? Component(e, "arkCpntFaction") : nullptr; if (!c || idx < 0 || idx >= FactionCount()) return;
    At<int8_t>(c, Off(arkCpntFaction_m_factionIdx)) = static_cast<int8_t>(idx); At<const char*>(c, Off(arkCpntFaction_m_currentFactionName)) = FactionName(idx);
}
int ProtagonistFaction() { return FactionByName("faction_player"); }
bool Hostile(void* npc) { int f = FactionOf(npc), p = ProtagonistFaction(); return f >= 0 && p >= 0 && f != p && Relation(f, p, true) == 2; }
static void Run(const char* fmt, ...) { char b[512]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); GameScope s; eng::Exec(b); }
// The console's damage names no attacker: whom the mod struck (for the protagonist: her blade, Windblast, the rats) is kept
// here for a few seconds, so that a death can be counted as her kill. gNoCredit: a cheat of the player's (killall).
bool gNoCredit; static std::vector<std::pair<int, double>> gStruck;
bool StruckByMod(int id) { double now = Now(); for (auto& s : gStruck) if (s.first == id && now - s.second < 5) return true; return false; }
// The player gets no more than kills him, and nothing under God: the console's damage also pushes the body by its
// points, and 100000 of them (a knocked-out guard's, passed on by Domino) sent it out of the level. gRawDamage: a test.
bool gRawDamage;
Vec3 ViewOrigin() { void* c = Player() ? Component(Player(), "arkCpntPlayerCamera") : nullptr; return c ? At<Vec3>(c, Off(arkCpntPlayerCamera_m_yaw) + 8) : Vec3{0, 0, 0}; }   // m_aimOrigin
void Damage(void* e, float points) {
    if (!e || !*EntName(e)) return;
    if (e == Player() && !gRawDamage) { if (gSet[kGod].value == 1) return; float most = Health(e) * 4 + 20; if (most > 300) most = 300; /* the game scales damage down (130 points took 20 of 28 hp), so several times the health; the push grows with the points: 50 to 300 shoved the body 2 m along the floor, 1000 put it through the floor */ if (points > most) points = most; }
    if (!gNoCredit) { double now = Now(); gStruck.erase(std::remove_if(gStruck.begin(), gStruck.end(), [&](auto& s) { return now - s.second > 5; }), gStruck.end()); gStruck.push_back({IdOf(e), now}); }
    Run("damage %s %d", EntName(e), static_cast<int>(points));
}
// The game's own way for a character to walk to a place: a navigation request to its arkCpntNavigation, as the behaviour
// tree's GoTo task makes one. The navmesh routes it (doors, stairs, the long way round). to null: only the old request
// is taken back. Returns the request's handle, -1 for none.
// The navmesh under a place, by the character's own navigation (the check the game makes of a destination).
bool NavPoint(void* e, const Vec3& p, Vec3& out) {
    void* nav = e ? Component(e, "arkCpntNavigation") : nullptr; uintptr_t f = Sym("NavPoint"); if (!nav || !f) return false;
    __try { return reinterpret_cast<bool (*)(void*, const Vec3*, Vec3*)>(f)(nav, &p, &out); } __except (1) { return false; }
}
// Dishonored 2 gives a character far from the player a high level of detail number, and its components stop by it
// (navigation among them: no walking). m_requestedMaxLODLevel is the entity's own limit: 0 keeps it fully running.
int gKeepDetail = 1;
static bool SetLodRaw(uintptr_t f, void* e, int level) { __try { reinterpret_cast<void (*)(void*, int)>(f)(e, level); return true; } __except (1) { return false; } }
bool KeepDetailed(void* e) {
    uintptr_t f = Sym("SetLod"); if (!f || !e || !gKeepDetail) return false; int& actual = At<int>(e, Off(idEntity_m_actualLODLevel)); int& most = At<int>(e, Off(idEntity_m_actualLODLevel) + 8);
    if (most == 0 && actual == 0) return false;
    most = 0; GameScope s; return SetLodRaw(f, e, At<int>(e, Off(idEntity_m_actualLODLevel) + 4));
}
int gWalkPriority = 4, gWalkSpeed = 1;   // priority: patrol, patrol lock, normal, high, very high
int WalkTo(void* e, const Vec3* to, int old) {
    void* nav = e ? Component(e, "arkCpntNavigation") : nullptr; uintptr_t init = Sym("NavInit"), add = Sym("NavAdd"), rem = Sym("NavRemove"); if (!nav || !init || !add || !rem) return -1;
    int h = -1; Vec3 on;   // a destination off the navmesh (a thing on a table): the floor under it; none there either: no request (the game would only complain)
    if (to) { static const float o[][3] = {{0, 0, 0}, {0, 0, -1}, {0, 0, -2}, {1.5f, 0, -1}, {-1.5f, 0, -1}, {0, 1.5f, -1}, {0, -1.5f, -1}, {0, 0, -3}}; bool found = false;
        for (auto& k : o) if (NavPoint(e, *to + Vec3{k[0], k[1], k[2]}, on)) { found = true; break; }
        if (!found) to = nullptr; }
    __try {
        if (old >= 0) { int r[2] = {2, old}; reinterpret_cast<void (*)(void*, int*)>(rem)(nav, r); }
        if (!to) return -1;
        struct { int kind, priority; uint64_t zero; int flags, pad; uint8_t data[0x70]; } a = {0, gWalkPriority, 0, 0, 0, {}};
        reinterpret_cast<void* (*)(void*, const Vec3*, int, int, float)>(init)(a.data, &on, gWalkSpeed, gWalkSpeed, 1.0f);
        reinterpret_cast<int* (*)(void*, int*, void*)>(add)(nav, &h, &a);
    } __except (1) { return -1; }
    return h;
}
void Remove(void* e) { if (e && *EntName(e)) Run("killEntity %s", EntName(e)); }
// A choke or a sleep dart, as the game does it: its health component changes to the "asleep" health (m_currentHealthType 1),
// and what empties that leaves him asleep, not dead.
bool Knock(void* e) {
    void* c = e ? Component(e, "arkCpntHealthEvolved") : nullptr; uintptr_t f = Sym("SleepHealth"); if (!c || !f || !*EntName(e)) return false;
    __try { if (At<int>(c, Off(arkCpntHealthEvolved_m_currentHealthType)) != 1) reinterpret_cast<void (*)(void*)>(f)(c); } __except (1) { return false; }
    if (At<int>(c, Off(arkCpntHealthEvolved_m_currentHealthType)) != 1) return false;
    Damage(e, 100000); return true;
}
float ViewYaw() { return Player() ? Yaw(Player()) : 0; }   // the player's body turns with the view
float ViewPitch() { void* c = Player() ? Component(Player(), "arkCpntPlayerCamera") : nullptr; return c ? At<float>(c, Off(arkCpntPlayerCamera_m_pitch)) : 0; }
// The engine's own teleport, the one behind its "teleport" command: any entity, the player too.
void TeleportEnt(void* e, Vec3 at, float yaw) {
    if (!e) return; float r = yaw / 57.29578f, c = cosf(r), s = sinf(r), m[9] = {c, s, 0, -s, c, 0, 0, 0, 1}; GameScope scope;
    reinterpret_cast<void (*)(void*, const Vec3*, const float*, bool, int)>(Sym("Teleport"))(e, &at, m, false, 0);
}
void Teleport(Vec3 at, float yaw, float) { TeleportEnt(Player(), at, yaw); }
// Another one of a character of the mission: its own spawner makes it (face, clothes and all), then it is moved.
// The spawner's own activation does everything the level does for its characters (pre-spawn, looks, squad, wake-up).
// It is given the place through its activation message, and for another character its def for the length of the call.
static void* SpawnerOf(void* npc) { void* sp = npc ? Resolve(At<int>(npc, Off(idEntity_m_spawnerEntity))) : nullptr; return sp && Rtti(sp) == "arkSpawner" ? Component(sp, "arkCpntSpawner") : nullptr; }
static void* PreSpawnRaw(void* c) { __try { return reinterpret_cast<void* (*)(void*)>(Sym("SpawnerSpawn"))(c); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("spawner failed %08x", GetExceptionCode()); return nullptr; } }
static void WakeRaw(void* e) { __try { reinterpret_cast<void (*)(void*)>(Sym("Wake"))(e); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("wake failed %08x", GetExceptionCode()); } }
// A character comes in two steps, as the level's spawners do it: made dormant first (its model and animations are
// loaded meanwhile), woken up when they have arrived. Waking one up without its model crashes the game.
struct Pending { int id; Vec3 at; float yaw; double since; };
static std::vector<Pending> gPending;
static bool ModelReady(void* e) { void* m = At<void*>(e, Off(idEntity_renderModelInfo)); return m && Readable(m, 8) && VCall<bool>(m, 4, 2); }   // idEntity::renderModelInfo: its model, loaded as a skinned one
// Made by a spawner and never sent out. (Death of the Outsider also stops characters far from the player; those have been out.)
bool Dormant(void* e) { return e && ((&At<uint8_t>(e, Off(idEntity_flags)))[1] & 1) && !(At<uint8_t>(e, Off(idEntity_m_savegameFlags)) & 4); }
// A faction this map's table does not hold (a wolfhound in Aventa) leaves the character without an index there (the
// game gives it one a frame after the spawn or the waking); the game's relationship question about it reads outside
// the table (eng::MyRelationship catches that fault): one still without a side after a few seconds goes again.
struct Sided { int id; double since; };
static std::vector<Sided> gSided;
void SpawnTick() {
    for (size_t i = 0; i < gSided.size();) {
        void* e = Resolve(gSided[i].id); int f = e ? FactionOf(e) : -1; bool in = f >= 0 && f < FactionCount();
        if (e && in) Log("%s: faction %s after %.1f s", DefName(e), FactionName(f), Now() - gSided[i].since);
        else if (e && Now() > gSided[i].since + 3) { Log("%s: faction index %d of %d, removed", DefName(e), f, FactionCount()); Print("%s has no side in this mission and was taken out again.", DefName(e)); Remove(e); }
        else { ++i; continue; }
        gSided.erase(gSided.begin() + i);
    }
    for (size_t i = 0; i < gPending.size();) {
        Pending& p = gPending[i]; void* e = Resolve(p.id); bool done = !e;
        if (e && ModelReady(e)) { TeleportEnt(e, p.at, p.yaw); At<uint8_t>(e, Off(idEntity_m_savegameFlags)) |= 4; { GameScope scope; WakeRaw(e); } Log("woke %s %s after %.1f s", EntName(e), DefName(e), Now() - p.since); done = true;
            if (Component(e, "arkCpntFaction")) gSided.push_back({p.id, Now()}); }
        else if (e && Now() > p.since + 25) { Log("no model for %s %s: removed", EntName(e), DefName(e)); Remove(e); done = true; }
        if (done) gPending.erase(gPending.begin() + i); else ++i;
    }
}
static void* SpawnAt(void* c, void* def, Vec3 at, float yaw) {
    if (!c) return nullptr; void *sp = At<void*>(c, 0x10), *decl = At<void*>(c, 8); if (!sp || !decl || !Readable(decl, 0xd0)) return nullptr;
    char* msg = &At<char>(c, Off(arkCpntSpawner_m_activationParams)); char keepMsg[0x38]; memcpy(keepMsg, msg, sizeof keepMsg);
    float r = yaw / 57.29578f, co = cosf(r), si = sinf(r), m[9] = {co, si, 0, -si, co, 0, 0, 0, 1}; memcpy(msg, m, sizeof m); At<Vec3>(msg, Off(arkMsgActivate_m_spawnOrigin)) = at;
    msg[0x34] = static_cast<char>(msg[0x34] | 2);   // the place is given
    char* var = &At<char>(sp, Off(arkSpawner_m_npcVariation)); int vn = Off(arkNpcVariation_t_m_entityName) - Off(arkNpcVariation_t_m_headSkin); std::vector<char> keepVar(var, var + Off(arkNpcVariation_t_m_entityName));
    void *&type = At<void*>(sp, Off(arkSpawner_m_NPCType)), *keepType = type, *&ddef = At<void*>(decl, Off(arkDeclCpntSpawner_m_entityDef)), *keepDef = ddef;
    uint8_t &dead = At<uint8_t>(sp, Off(arkSpawner_m_useDeadEntityDef)), keepDead = dead;
    if (def) { type = nullptr; ddef = def; dead = 0; At<uint32_t>(var, 8) &= ~0x1fffffffu; memset(var + Off(arkNpcVariation_t_m_headSkin), 0, vn); }   // no head, materials, voice or faction of the level's character
    void* e; { GameScope scope; e = PreSpawnRaw(c); }
    memcpy(msg, keepMsg, sizeof keepMsg); memcpy(var, keepVar.data(), keepVar.size()); type = keepType; ddef = keepDef; dead = keepDead;
    if (e) gPending.push_back({IdOf(e), at, yaw, Now()});
    return e;
}
void* SpawnLike(void* like, Vec3 at, float yaw) { void* e = SpawnAt(SpawnerOf(like), nullptr, at, yaw); Log("spawn like %s -> %p", DefName(like), e); return e; }
// The component decls of an entity that is not registered yet: {id, decl} entries, 12 bytes each.
struct Decls { void* e; List& l; int n() const { return static_cast<int>(l.num); } void*& decl(int i) { return At<void*>(l.data, i * 12 + 4); } int& type(int i) { return At<int>(l.data, i * 12); }   // type: the entry's id
    explicit Decls(void* ent) : e(ent), l(At<List>(ent, Off(idEntity_m_componentDecls))) {} bool ok() const { return n() > 0 && n() < 400 && Readable(l.data, n() * 12); } };
static bool Has(const std::string& csv, const std::string& cls) { if (cls.empty()) return false; size_t s = 0; while (s <= csv.size()) { size_t e = csv.find(',', s); if (e == std::string::npos) e = csv.size(); if (e > s && cls.find(csv.substr(s, e - s)) != std::string::npos) return true; s = e + 1; } return false; }
// Takes the donor's decls of the classes in "take" (replacing the entity's own of that type, or added; "*,A,B" takes all
// but A and B), drops the entity's decls of the classes in "drop".
void Graft(void* e, void* donor, const std::string& take, const std::string& drop, void* extra) {
    Decls d(e); if (!d.ok()) return; int dropped = 0, taken = 0, added = 0; bool all = !take.empty() && take[0] == '*';   // "*,A,B": every decl of the donor but those of the classes A and B
    for (int i = 0; i < d.n(); ++i) if (void* k = d.decl(i)) if (Has(drop, Rtti(k))) { d.decl(i) = nullptr; ++dropped; }
    if (donor) { Decls s(donor); if (s.ok()) for (int j = 0; j < s.n(); ++j) {
        void* k = s.decl(j); if (!k || !(all ? !Has(take, Rtti(k)) : Has(take, Rtti(k)))) continue; int at = -1, same = 0;
        std::string cls = Rtti(k);
        for (int x = 0; x < j; ++x) if (s.decl(x) && Rtti(s.decl(x)) == cls) ++same;                 // the n-th decl of that class
        for (int i = 0, seen = 0; i < d.n() && at < 0; ++i) if (d.decl(i) && Rtti(d.decl(i)) == cls && seen++ == same) at = i;
        if (at >= 0) { d.decl(at) = k; ++taken; continue; }
        if (d.l.num == d.l.cap) reinterpret_cast<void (*)(void*, int)>(Sym("DeclGrow"))(&d.l, d.n() + 8);
        if (d.l.num < d.l.cap) { int i = d.n(), id = 1; for (int x = 0; x < i; ++x) if (d.type(x) >= id) id = d.type(x) + 1; d.type(i) = id; d.decl(i) = k; ++d.l.num; ++added; }   // an entry has an id of its own
    } }
    if (extra) {   // one more decl, in place of the entity's own of that class
        std::string cls = Rtti(extra); int at = -1; for (int i = 0; i < d.n() && at < 0; ++i) if (d.decl(i) && Rtti(d.decl(i)) == cls) at = i;
        if (at < 0 && d.l.num == d.l.cap) reinterpret_cast<void (*)(void*, int)>(Sym("DeclGrow"))(&d.l, d.n() + 8);
        if (at < 0 && d.l.num < d.l.cap) { at = d.n(); int id = 1; for (int x = 0; x < at; ++x) if (d.type(x) >= id) id = d.type(x) + 1; d.type(at) = id; ++d.l.num; }
        if (at >= 0) d.decl(at) = extra;
    }
    Log("graft: %d dropped, %d replaced, %d added, %d decls", dropped, taken, added, d.n());
    if (!TestDir().empty()) { std::string s; for (int i = 0; i < d.n(); ++i) { std::string c = Rtti(d.decl(i)); s += c.size() > 11 ? c.substr(11) : "-"; s += ' '; } Log("decls of %s: %s", DefName(e), s.c_str()); }
}
// The decl of a faction: the faction manager keeps it (Dishonored 2), or a character of the mission has it.
void* FactionDecl(int idx) {
    void* f = Factions(); if (!f || idx < 0 || idx >= FactionCount()) return nullptr;
    if (!Dlc()) { char* rec = static_cast<char*>(At<List>(f, Off(arkFactionManager_m_factionsRelationShip)).data) + idx * Off(sizeof_arkFactionRelationShip_t); void* d = At<void*>(rec, Off(arkFactionRelationShip_t_m_declFaction)); if (Rtti(d) == "arkDeclCpntFaction") return d; }
    // Death of the Outsider keeps the names only: the decl is looked up in the list its kind of decl lives in. A decl
    // points at that list; where, is read off an entity def, whose list is known. The game loads a faction's decl
    // when the lookup asks for it.
    static void* kind; void* defs = reinterpret_cast<void*>(Sym("entityDefs")); const char* name = FactionName(idx); if (!*name) return nullptr;
    if (!kind) for (void* e : Entities()) if (void* c = Component(e, "arkCpntFaction")) {
        void *some = At<void*>(c, 8), *def = At<void*>(e, Off(idEntity_entityDef)); if (Rtti(some) != "arkDeclCpntFaction" || !def || !Readable(def, 0x68)) continue;
        for (int k = 0x10; k < 0x68 && !kind; k += 8) if (At<void*>(def, k) == defs) { void* t = At<void*>(some, k); if (t != defs && Readable(t, 0x40)) kind = t; }
        if (kind) break;
    }
    if (!kind) return nullptr;
    void* d = reinterpret_cast<void* (*)(void*, const char*, int, int)>(Sym("FindDecl"))(kind, name, 1, 0); if (Rtti(d) != "arkDeclCpntFaction") return nullptr;
    const char* dn = At<const char*>(d, 8); return Readable(dn, 1) && !strcmp(dn, name) ? d : nullptr;
}
static void *gDonor, *gExtra; static std::string gTake, gDrop;
static void GraftEdit(void* e) { Graft(e, gDonor, gTake, gDrop, gExtra); }
void* SpawnNpc(const char* def, Vec3 at, float yaw, void* donor, const char* take, const char* drop, void* extra) {
    static int n; char name[96]; void* d = EntityDef(def); if (!d) { Log("no entity def %s", def); return nullptr; }
    for (bool used = true; used;) { sprintf_s(name, "sandbox_%d", ++n); used = false; for (void* x : Entities()) if (!strcmp(EntName(x), name)) { used = true; break; } }   // a name of its own: commands by name must not hit an older body
    gDonor = donor; gTake = take; gDrop = drop; gExtra = extra;
    void* e = Spawn(d, at, yaw, name, gTake.empty() && gDrop.empty() && !extra ? nullptr : GraftEdit); Log("spawn %s -> %p %s", def, e, name);
    if (e && Component(e, "arkCpntFaction")) gSided.push_back({IdOf(e), Now()}); return e;
}
}
