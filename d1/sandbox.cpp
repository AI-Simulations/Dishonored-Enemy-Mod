// Play any mission as one of the enemies, against a computer-controlled Corvo or Daud.
#include "mod.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
namespace mod {
struct Role { const char* name; int health, bullets, grenades, bolts; std::vector<std::pair<const char*, int>> powers; std::vector<const char*> match; const char* faction; };
static const Role kRoles[] = {  // same order as the "Play As" row
    {"The protagonist", 0, 0, 0, 0, {}, {}, ""},
    {"Watch guard", 70, 6, 0, 0, {}, {"cityguard", "lowerguard", "guard"}, "DisFaction_Defaults.Faction_Guard_Default"},
    {"Watch officer", 110, 10, 2, 0, {}, {"eliteguard", "elite"}, "DisFaction_Defaults.Faction_Guard_Default"},
    {"Overseer", 110, 8, 3, 0, {}, {"overseer"}, "DisFaction_Defaults.Faction_Overseer_Default"},
    {"Thug", 60, 0, 1, 0, {}, {"thug", "hatter", "eel", "butcher"}, "DisFaction_Defaults.Faction_Thug_Default"},
    {"Whaler assassin", 90, 0, 1, 12, {{"Blink", 2}, {"Celerity", 1}}, {"assassin", "assn"}, "DisFaction_Defaults.Faction_Assassin_Default"},
    {"Witch", 90, 0, 0, 0, {{"Blink", 2}, {"WindBlast", 1}, {"DevouringSwarm", 1}}, {"witch"}, "DLC07_Factions.DLC07_Fctn_Witch"},
    {"Nearest enemy", 0, 0, 0, 0, {}, {}, ""},
};
enum Phase { kIdle, kWaiting, kPlaying, kDead, kOver };
static struct { Phase phase; UObject *pawn, *pro, *faction; int lives, proLives, role, proDeaths, deaths; Vec start, proStart; double at, protectUntil, brainAt, blinkAt, msgUntil; std::string msg, proName, map; int hp; Vec deathPos, lastProPos; double stuckAt; std::string who; int proHp, proHits; bool proHitByYou; Vec proSafe; double proSafeAt, proLeaveUntil; double proSpawnAt, friendsAt; } S;
static bool DaudCampaign(); static bool Lethal();
static int Pick(const int* v, Id id) { return v[gSet[id].value]; }
static int Respawns() { static const int v[] = {0, 1, 2, 3, 5, 10, 20, -1}; return Pick(v, kRespawns); }
static float Distance() { static const int v[] = {10, 20, 30, 45, 60, 90}; return Pick(v, kDistance) * 50.f; }
static float Delay() { static const int v[] = {0, 3, 5, 10, 20}; return static_cast<float>(Pick(v, kDelay)); }
static void Msg(const std::string& s, float t = 4) { S.msg = s; S.msgUntil = Now() + t; Log("msg: %s", s.c_str()); }
static std::string Tweak(UObject* n) { std::string s = ue::Name(ue::Get<UObject*>(n, "m_pPawnTweaks")); for (char& c : s) c = static_cast<char>(tolower(c)); return s; }
static int RoleMatch(UObject* n) { std::string t = Tweak(n); for (int r : {2, 3, 5, 6, 4, 1}) for (auto m : kRoles[r].match) if (t.find(m) != std::string::npos) return r; return 0; }
static int RoleOf(UObject* n) { int r = RoleMatch(n); return r ? r : 1; }
int SpawnerRoles() {  // the enemy types the loaded level's spawners can still bring in (scripted arrivals), same bits
    int m = 0; for (UObject* s : ue::All(ue::Cls("DishonoredSpawner"))) if (!(s->flags[0] & 0x200) && ue::Full(s).find(".TheWorld.") != std::string::npos) if (int r = RoleMatch(s)) m |= 1 << r;
    return m;
}
int LevelRoles() {  // the enemy types living in the loaded level, one bit per Play As value
    int m = 0; for (UObject* n : Npcs()) if (n != S.pro && Hostile(n) && !ue::Bool(n, "bHidden")) if (int r = RoleMatch(n)) m |= 1 << r;
    return m;
}
static bool Place(UObject* p, Vec l) {
    Vec before = p->at<Vec>(0xc4);
    struct { UObject* b; Vec floor; UObject* skel; FName bone; } nb = {}; ue::Call(p, "SetBase", &nb);  // step off any boat first
    for (int force = 0; force < 2; ++force) for (float up : {20.f, 60.f, 5.f}) if (Teleport(p, {l.x, l.y, l.z + up}, force != 0) && Len(p->at<Vec>(0xc4) - before) > 1) { p->at<Vec>(0x1b4) = Vec(); return true; }
    return false;
}
static bool Free(UObject* p) { UObject* b = ue::Get<UObject*>(p, "Base"); return !b || Len(b->at<Vec>(0x1b4)) < 5; }  // not carried by a moving boat or lift
static void Face(Vec to) { UObject* pc = Controller(); Vec d = to - Player()->at<Vec>(0xc4); Rot r; r.yaw = static_cast<int>(std::atan2(d.y, d.x) * 32768 / 3.14159265f); r.pitch = static_cast<int>(std::atan2(d.z - 40, std::sqrt(d.x * d.x + d.y * d.y)) * 32768 / 3.14159265f); pc->at<Rot>(0xd0) = r; struct { Rot r; int ok; } q = {r, 0}; ue::Call(pc, "SetRotation", &q); }

// The body to take over next: a living enemy of the wanted kind, far enough from the danger.
static UObject* FindBody(Vec danger, float distance, int role) {
    UObject *best = nullptr; float score = 1e18f;
    for (UObject* n : Npcs()) {
        if (n == S.pro || !Hostile(n) || ue::Bool(n, "bHidden")) continue;
        float d = Len(n->at<Vec>(0xc4) - danger);
        float s = std::fabs(d - distance * 1.3f) + (d < distance ? 100000.f : 0) + (role != 7 && RoleMatch(n) != role ? 1e9f : 0) + (Fighting(n) ? 1500.f : 0);
        if (s < score) { score = s; best = n; }
    }
    return best;
}
static void Loadout(int r) {
    const Role& k = kRoles[r]; UObject* p = Player();
    int gear = gSet[kGear].value, pw = gSet[kPowers].value;  // As the campaign keeps what you had
    if (gear == kAsEnemy) {
        for (int i = 0; i < 12; ++i) SetAmmo(p, i, 0);
        SetAmmo(p, 0, k.bullets); SetAmmo(p, 2, k.bolts); SetAmmo(p, 6, k.grenades);
    } else if (gear >= kNone) GiveWeapons(gear, DaudCampaign());
    if (pw == kAsEnemy) { Powers(false); for (auto& x : k.powers) { auto names = PowerNames(); for (auto& n : names) if (_stricmp(n.c_str(), x.first) == 0) AddPower(n.c_str(), x.second); } }
    else if (pw >= kNone) GivePowers(pw, DaudCampaign());
    static const float mul[] = {0, 1, 2, 3}; int base = ue::Get<int>(p, "HealthMax"), h = gSet[kHealth].value ? static_cast<int>(base * mul[gSet[kHealth].value]) : k.health ? k.health : base;
    p->at<int>(0x344) = h; S.hp = h;
}
static UObject* Faction(UObject* body) {
    UObject* f = body ? ue::Get<UObject*>(body, "m_pCurFactionTweak") : nullptr;
    return f ? f : ue::Find("DisFaction_Defaults.Faction_Guard_Default");
}
static bool Become(UObject* body, Vec danger) {
    UObject* p = Player(); int want = gSet[kRole].value, role = body ? RoleOf(body) : (want == 7 || want == 0 ? 1 : want);  // the body decides: a level without Watch guards gives you what it has
    if (body) {
        Vec l = body->at<Vec>(0xc4); Rot r = body->at<Rot>(0xd0);
        struct { int a, b, c; } off = {0, 0, 0}, on = {1, 1, 0}; ue::Call(body, "SetCollision", &off);
        if (!Place(p, l)) { ue::Call(body, "SetCollision", &on); Log("could not take over %s", ue::Full(body).c_str()); return false; }
        S.who = Tweak(body); S.faction = Faction(body); Log("took over the living %s (%s, %.0f m from the danger)", ue::Full(body).c_str(), S.who.c_str(), Len(l - danger) / 50); int gone = 0; ue::Call(body, "Destroy", &gone);
        Controller()->at<Rot>(0xd0) = Rot{0, r.yaw, 0};
    } else S.faction = Faction(nullptr);
    S.role = role;
    if (S.faction) ue::Set(p, "m_pCurFactionTweak", S.faction);
    Loadout(role); S.protectUntil = Now() + 2.5; S.friendsAt = 0;
    Msg(std::string("You are: ") + kRoles[role].name + (want != 7 && want != role ? std::string(" (no ") + kRoles[want].name + " here)" : "") + (S.lives < 0 ? "" : "   Respawns left: " + std::to_string(S.lives))
        + "   " + ((gSet[kProWho].value ? gSet[kProWho].value == 2 : DaudCampaign()) ? "Daud" : "Corvo") + (Lethal() ? " plays high chaos" : " plays low chaos"));
    return true;
}
static bool DaudCampaign() { std::string m = Map(); return m.find("DLC06") != std::string::npos || m.find("DLC07") != std::string::npos; }
// Characters stand where the AI can walk: Corvo or Daud enters next to someone near the mission start, away from you.
static Vec Entry(Vec origin) {
    Vec you = Player()->at<Vec>(0xc4); UObject* best = nullptr; float bs = 1e18f;
    for (UObject* n : Npcs()) {  // soldiers stand where the AI can walk; the boatman's dock and civilians' corners may not
        if (n == S.pro) continue; Vec l = n->at<Vec>(0xc4); float dy = Len(l - you); if (dy < 900) continue;
        float s = Len(l - origin) + (dy < 1500 ? 3000.f : 0) + (Hostile(n) ? 0 : 1e6f); if (s < bs) { bs = s; best = n; }
    }
    if (!best) return origin;
    Vec l = best->at<Vec>(0xc4), d = origin - l; float k = Len(d); return k > 1 ? l + d * (90 / k) : Vec{l.x + 90, l.y, l.z};
}
// Arc pylons and walls of light kill an AI character in a second, so he has rewired them, as the real one would:
// his faction joins each tower's friends, next to the ones the tower already spares.
static UObject* gRewireOnly;  // one tower, or all of them
static void Rewire(UObject* faction) {
    static UObject* cls; if (!cls) cls = ue::Cls("DisDefenceTower"); if (!cls || !faction) return;
    auto grow = [](TArray<UObject*>& a, UObject* v) {
        for (int i = 0; i < a.count; ++i) if (a.data[i] == v) return;
        int old = a.data ? a.max * 4 : 0; a.max = a.count + 1;
        a.data = static_cast<UObject**>(reinterpret_cast<void*(__cdecl*)(void*, int, int, int)>(0x424a20)(a.data, old, a.max * 4, 8)); a.data[a.count++] = v;
    };
    int n = 0;
    static UObject* wcls; if (!wcls) wcls = ue::Cls("DisWallOfLight");
    if (wcls) for (UObject* t : ue::All(wcls)) {  // walls of light keep the same lists elsewhere
        if ((t->flags[0] & 0x200) || (gRewireOnly && t != gRewireOnly)) continue;
        auto& own = t->at<TArray<UObject*>>(0x29c);
        if (!own.count) if (UObject* tw = t->at<UObject*>(0x298)) { auto& def = tw->at<TArray<UObject*>>(0xa8); for (int i = 0; i < def.count; ++i) grow(own, def.data[i]); }
        grow(own, faction); ++n;
    }
    for (UObject* t : ue::All(cls)) {
        if ((t->flags[0] & 0x200) || (gRewireOnly && t != gRewireOnly)) continue;
        auto& own = t->at<TArray<UObject*>>(0x288);
        if (!own.count) if (UObject* tw = t->at<UObject*>(0x284)) {  // an empty override means "the tweaks decide": copy them first
            auto& def = tw->at<TArray<UObject*>>(0xb4); for (int i = 0; i < def.count; ++i) grow(own, def.data[i]);
            if (UObject* g = tw->at<UObject*>(0xb0)) grow(own, g);
        }
        grow(own, faction); ++n;
    }
    if (n) Log("rewired %d defence towers", n);
}
// --- The protagonist as a player: mana, powers, stealth, loot and objectives ---
// This mission's picks (Random is rolled once): how he plays and which way the game's chaos goes. 0 low, 1 high.
static int gChaos = -1, gPath = -1;  // gPath 2: the campaign's own chaos score is left alone
static void PickChaos() {
    if (gChaos >= 0) return; static bool seeded; if (!seeded) { seeded = true; srand(GetTickCount()); }
    int c = gPow[kChaos].value, e = gPow[kPath].value, roll = rand() & 1;
    gChaos = c < 2 ? c : (e == 1 || e == 2) ? e - 1 : roll;  // a random side follows the one that is set
    gPath = e == 0 ? 2 : e == 3 ? gChaos : e - 1;
    Log("protagonist plays %s chaos, ending path %s", gChaos ? "high" : "low", gPath == 2 ? "as the campaign (chaos score untouched)" : gPath ? "high chaos" : "low chaos");
}
static bool Lethal() { PickChaos(); return gChaos == 1; }
// The game calls chaos "darkness": DisDarknessManager (player +0xa94) m_DarknessScore +0x38; level i from DisTweaks_PlayerPawn.m_DarknessLevels
// (0 12 48 72 96 114 138 162 168 200 390), high chaos when the level reaches DishonoredGameInfo.m_MissionChaosThreshold[mission] (1..7).
static void AddDarkness(int v) { UObject* ch = Controller() ? ue::Get<UObject*>(Controller(), "CheatManager") : nullptr; if (ch && v) ue::Call(ch, "AddDarkness", &v); }
static void ChaosTick() {
    static double at; if (Now() < at) return; at = Now() + 1; PickChaos();
    if (gPath == 2) return;  // never touches a save the player did not ask to change
    UObject* dm = Player()->at<UObject*>(0xa94); if (!dm) return; int v = dm->at<int>(0x38), want = gPath ? (std::max)(v, 200) : (std::min)(v, 11); if (want == v) return;
    AddDarkness(want - v); if (dm->at<int>(0x38) != v) Log("ending path %s chaos: the game's chaos score %d -> %d", gPath ? "high" : "low", v, dm->at<int>(0x38));
}
static UObject* gSwarm; static double gSwarmUntil; static bool gBlows;  // his rat swarm while it eats; test channel: log his blows
static struct Brain {
    float mana, seen; int manaMax, hpMax, elixH, elixM, runes, charms, loot, darts, rel, sleeps, kills; bool alert, daud, onPerch;
    double alertUntil, elixAt, bendUntil, dvUntil, powerAt, dartAt, tdAt, koAt, listAt, goalAt, relAt, possessUntil, summonUntil, frameAt, swarmAt, graceUntil, pullAt;
    UObject *helper, *td, *host, *summon, *goal, *dartVictim; int goalKind, hits; Vec goalAt0;
    std::vector<UObject*> done, errands, towers, safe, spare; std::string map;
} B;
static const float kPi = 3.14159265f;
static Vec Eye(UObject* a) { Vec l = a->at<Vec>(0xc4); l.z += 60; return l; }
static bool Sees(UObject* viewer, Vec dir, UObject* target, float range, float cosHalf) {
    Vec d = target->at<Vec>(0xc4) - viewer->at<Vec>(0xc4); float l = Len(d); if (l > range) return false;
    if (l > 120 && (d.x * dir.x + d.y * dir.y) / l < cosHalf) return false;
    return Clear(Eye(viewer), Eye(target));
}
static Vec LookDir() { float y = Controller()->at<Rot>(0xd0).yaw * kPi / 32768; return {std::cos(y), std::sin(y), 0}; }
static bool Aware(UObject* t) { return t == Player() ? Sees(t, LookDir(), S.pro, 3000, 0.6f) : (Fighting(t) || Sees(t, Facing(t), S.pro, 1500, 0.35f)); }
static UObject* Tw(const char* cls) { UObject* c = ue::Cls(cls); return c ? ue::First(c) : nullptr; }
static void Say(const char* what) {
    Log("%s %s (mana %.0f, hp %d)", S.proName.c_str(), what, B.mana, S.proHp);
    if (Len(S.pro->at<Vec>(0xc4) - Player()->at<Vec>(0xc4)) < 1800 && S.phase == kPlaying) Msg(S.proName + " " + what, 2.5f);
}
static int Pw(int corvo, int daud) { int i = B.daud ? daud : corvo; return i < 0 ? 0 : gPow[i].value; }  // level of a power: 0 off
static float BlinkRange() { return Pw(kCBlink, kDBlink) == 2 ? 1500.f : 1050.f; }
static bool Spend(int cost) { if (B.mana < cost) return false; B.mana -= cost; return true; }
static void Relate(uint8_t d) {  // 0: unnoticed, nobody fights him; 2: open combat
    if (B.rel == d && Now() < B.relAt) return; B.rel = d; B.relAt = Now() + 3;
    for (UObject* n : Npcs()) if (n != S.pro && n != B.summon && Hostile(n)) Disposition(S.pro, n, d);
    Disposition(S.pro, Player(), d);
}
// Blink: the player's power sounds and ground burst at both ends (and the whalers' smoke where their spell is loaded), 20 mana.
static bool ProBlink(Vec to, const char* why) {
    UObject* p = S.pro; int level = Pw(kCBlink, kDBlink); if (!level || B.mana < 20) return false; Vec from = p->at<Vec>(0xc4);
    { Vec d = to - from; if (std::sqrt(d.x * d.x + d.y * d.y) > (level == 2 ? 1600.f : 1100.f) + 50) return false; }
    UObject* tw = Tw("DisTweaks_Blink"); uint8_t* lv = tw ? ue::Field<uint8_t>(tw, "m_Levels") : nullptr;
    if (lv) Sound(p, *reinterpret_cast<UObject**>(lv + 0x40));
    if (!BlinkTo(p, to)) return false;
    B.mana -= 20;
    if (tw) { UObject* ps = ue::Get<UObject*>(tw, "m_pGroundPS"); Fx(ps, from, 0.8f); Fx(ps, p->at<Vec>(0xc4), 0.8f); }
    if (lv) Sound(p, *reinterpret_cast<UObject**>(lv + 0x44));
    S.lastProPos = p->at<Vec>(0xc4); S.stuckAt = Now(); Log("%s blinks %.0f m: %s (mana %.0f)", S.proName.c_str(), Len(p->at<Vec>(0xc4) - from) / 50, why, B.mana); return true;
}
// A spot to stand on near "around": the floor under a point, with head room.
static bool Floor(Vec at, float up, float down, Vec* out) {
    Vec h, n; if (!Trace({at.x, at.y, at.z + up}, {at.x, at.y, at.z - down}, &h, &n) || n.z < 0.7f) return false;
    if (!Clear({h.x, h.y, h.z + 15}, {h.x, h.y, h.z + 170})) return false; *out = {h.x, h.y, h.z + 55}; return true;
}
static bool Watched(Vec spot, UObject* except) {
    for (UObject* n : Npcs()) { if (n == S.pro || n == except || !Hostile(n)) continue; Vec d = spot - n->at<Vec>(0xc4); float l = Len(d); if (l > 1500) continue; Vec f = Facing(n); if (l < 150 || ((d.x * f.x + d.y * f.y) / l > 0.35f && Clear(Eye(n), spot))) return true; }
    return false;
}
// Rooftops and ledges: a place above the target's street, in blink range and in line of sight, that no soldier is looking at.
static bool Perch(Vec me, Vec tgt, UObject* target, Vec* out) {
    float best = -1e9f; Vec eye = {me.x, me.y, me.z + 60};
    for (int i = 0; i < 16; ++i) for (float r : {450.f, 800.f}) {
        float a = i * kPi / 8; Vec q = {tgt.x + std::cos(a) * r, tgt.y + std::sin(a) * r, tgt.z}, s;
        if (!Floor(q, 900, 100, &s) || s.z < tgt.z + 180) continue;
        float d = Len(s - me); if (d > BlinkRange() || d < 200 || std::fabs(s.z - me.z) > 800 || !Clear(eye, {s.x, s.y, s.z + 30})) continue;
        if (Watched(s, nullptr)) continue;
        float sc = (s.z - tgt.z) * 0.5f - Len(s - tgt); if (sc > best) { best = sc; *out = s; }
    }
    (void)target; return best > -1e8f;
}
static void WindBlast() {
    UObject* p = S.pro; Vec me = p->at<Vec>(0xc4), f = Facing(p); UObject* tw = Tw("DisTweaks_WindBlast"); uint8_t* lv = tw ? ue::Field<uint8_t>(tw, "m_Levels") : nullptr;
    int level = Pw(kCWind, -1); if (lv && level == 2) lv += 0x40; if (lv) { Sound(p, *reinterpret_cast<UObject**>(lv + 0x18)); Fx(*reinterpret_cast<UObject**>(lv + 0x1c), me + f * 80); }
    int n = 0; std::vector<UObject*> v = Npcs(); v.push_back(Player());
    for (UObject* t : v) { if (t == p || t == B.summon || (t != Player() && !Hostile(t))) continue; Vec d = t->at<Vec>(0xc4) - me; float l = Len(d); if (l > 900 || l < 1 || (d.x * f.x + d.y * f.y) / l < 0.3f || !Clear(Eye(p), Eye(t))) continue;
        Vec mom = d * ((level == 2 ? 2700 : 1800) / l); mom.z += level == 2 ? 1600.f : 1000.f; Damage(t, level == 2 ? 30 : 20, p, "DisDamageType_WindBlast", mom); ++n; }
    Say("casts Windblast"); Log("windblast hit %d", n);
}
static void BendTime(bool on) {
    UObject* tw = Tw("DisTweaks_BendTime"); uint8_t* lv = tw ? ue::Field<uint8_t>(tw, "m_Levels") : nullptr;
    if (lv) Sound(S.pro, *reinterpret_cast<UObject**>(lv + (on ? 0xc : 0x10)));
    if (on) { B.bendUntil = Now() + (Pw(kCBend, kDBend) == 2 ? 8 : 12); Say("bends time"); } else { B.bendUntil = 0; for (UObject* n : Npcs()) ue::Set(n, "CustomTimeDilation", 1.f); ue::Set(Player(), "CustomTimeDilation", 1.f); Log("bend time ends"); }
}
static void DarkVision() {
    UObject* tw = Tw("DisTweaks_DarkVision"); uint8_t* lv = tw ? ue::Field<uint8_t>(tw, "m_Levels") : nullptr;
    if (lv) Sound(S.pro, *reinterpret_cast<UObject**>(lv + 0x10)); B.dvUntil = Now() + 30; Say(B.daud ? "uses Void Gaze" : "uses Dark Vision");
}
static void Hide(UObject* p, bool hide) { struct { int h; } q = {hide}; ue::Call(p, "SetHidden", &q); struct { int a, b, c; } col = {!hide, !hide, 0}; ue::Call(p, "SetCollision", &col); }
static void Possess(UObject* host, UObject* target) {
    UObject* tw = Tw("DisTweaks_Possess"); uint8_t* lv = tw ? ue::Field<uint8_t>(tw, "m_Levels") : nullptr;
    if (lv) Sound(S.pro, *reinterpret_cast<UObject**>(lv + 4)); if (tw) Fx(ue::Get<UObject*>(tw, "m_pHandCastParticle"), Eye(host));
    B.host = host; B.possessUntil = Now() + (Pw(kCPossess, -1) == 2 ? 20 : 12); Hide(S.pro, true); GoTo(host, target, false); Say("possesses a soldier");
}
static void Unpossess() {
    UObject* p = S.pro; UObject* h = B.host; B.host = nullptr; B.possessUntil = 0; bool ok = false; for (UObject* n : Npcs()) if (n == h) ok = true;
    if (ok) { Vec l = h->at<Vec>(0xc4) - Facing(h) * 90; Teleport(p, {l.x, l.y, l.z + 10}, true); }
    Hide(p, false); UObject* tw = Tw("DisTweaks_Possess"); uint8_t* lv = tw ? ue::Field<uint8_t>(tw, "m_Levels") : nullptr; if (lv) Sound(p, *reinterpret_cast<UObject**>(lv + 8));
    S.lastProPos = p->at<Vec>(0xc4); S.stuckAt = Now(); Log("%s leaves his host", S.proName.c_str());
}
// Devouring Swarm: the game's own rat swarm, set down at his enemy's feet.
static bool Live(UObject* o) { return ue::Alive(o) && !(o->flags[0] & 0x200) && !ue::Bool(o, "bHidden") && !ue::Bool(o, "bDeleteMe"); }
// Devouring Swarm: the game's own rat swarm (it appears a moment after the call), set down at his enemy's feet.
static std::vector<UObject*> gSwarms; static UObject* gSwarmFor; static double gSwarmAt, gSwarmEnd;
static void SwarmLand() {
    if (!gSwarmAt || Now() < gSwarmAt) return; gSwarmAt = Now() + 0.5; UObject* fresh = nullptr;
    for (UObject* s : ue::All(ue::Cls("DisRatSwarm"))) if (!(s->flags[0] & 0x200) && std::find(gSwarms.begin(), gSwarms.end(), s) == gSwarms.end()) fresh = s;
    if (!fresh && Now() < gSwarmEnd) return; gSwarmAt = 0;
    bool moved = fresh && gSwarmFor && ue::Alive(gSwarmFor) && Teleport(fresh, gSwarmFor->at<Vec>(0xc4), true);
    gSwarm = fresh; gSwarmUntil = Now() + 40; Log("swarm %s, at his enemy %d", fresh ? ue::Name(fresh).c_str() : "none", moved);
}
static void Swarm(UObject* at) {
    gSwarms = ue::All(ue::Cls("DisRatSwarm")); gSwarmFor = at; gSwarmAt = Now() + 0.5; gSwarmEnd = Now() + 12;
    UObject* ch = ue::Get<UObject*>(Controller(), "CheatManager"); if (ch) ue::Call(ch, "SpawnRandomRatSwarm");
    if (UObject* tw = Tw("DisTweaks_DevouringSwarm")) Fx(ue::Get<UObject*>(tw, "m_pHandFX"), Eye(S.pro) + Facing(S.pro) * 40, 1.5f);
    B.swarmAt = Now() + 45; Say("calls a Devouring Swarm");
}
static void Summon(UObject* target) {
    UObject* t = LoadTweaks("L_Flooded_FAssassins_Script", "Pwn_Assassin_MTall_1.Pwn_Assassin_MTall_1"); Vec l = target->at<Vec>(0xc4) - Facing(target) * 150, s; if (!Floor(l, 150, 300, &s)) s = S.pro->at<Vec>(0xc4) + Facing(S.pro) * 120;
    UObject* n = t ? SpawnNpc(t, s, Rot()) : nullptr; if (!n) return;
    ue::Set(n, "m_pCurFactionTweak", ue::Get<UObject*>(S.pro, "m_pCurFactionTweak")); Befriend(n, S.pro); Attack(n, target);
    if (UObject* tw = Tw("DisTweaks_Blink")) Fx(ue::Get<UObject*>(tw, "m_pGroundPS"), s, 0.8f);
    B.summon = n; B.summonUntil = Now() + (Pw(-1, kDSummon) == 2 ? 60 : 35); Say("summons an assassin");
}
static void Pull(UObject* t) {
    UObject* p = S.pro; Vec to = p->at<Vec>(0xc4) + Facing(p) * 130; to.z += 15; if (UObject* tw = Tw("DisTweaks_Blink")) Fx(ue::Get<UObject*>(tw, "m_pGroundPS"), t->at<Vec>(0xc4), 0.8f);
    if (Teleport(t, to, false)) t->at<Vec>(0x1b4) = Vec(); Say("uses Pull");
}
static bool SpawnPro(Vec at) {
    at = Entry(at);
    static const int hp[] = {1, 2, 3, 5, 10}; bool daud = gSet[kProWho].value ? gSet[kProWho].value == 2 : DaudCampaign();
    UObject* t = daud ? LoadTweaks("L_Flooded_FAssassins_Script", "Pwn_Daud_MTall_1.Pwn_Daud_MTall_1") : LoadTweaks("L_DLC07_BaseIntro_Script", "DLC07_Pwn_Corvo.DLC07_Pwn_Corvo_HC_DLC7");
    if (!t) t = LoadTweaks("L_Flooded_FAssassins_Script", "Pwn_Daud_MTall_1.Pwn_Daud_MTall_1");
    if (!t) t = LoadTweaks("L_DLC07_BaseIntro_Script", "DLC07_Pwn_Corvo.DLC07_Pwn_Corvo_HC_DLC7");
    if (gSet[kProSkill].value < 2) {  // a careful player comes in where nobody is looking
        bool found = false; Vec you = Player()->at<Vec>(0xc4);
        for (float r : {900.f, 1300.f, 1800.f}) for (int i = 0; i < 12 && !found; ++i) { Vec s; float a = i * 0.5236f; if (Floor({at.x + std::cos(a) * r, at.y + std::sin(a) * r, at.z}, 300, 500, &s) && Len(s - you) > 900 && !Watched(s, nullptr)) { at = s; found = true; } }
    }
    UObject* n = t ? SpawnNpc(t, at, Rot()) : nullptr; if (!n) { Log("no protagonist (tweaks %p)", t); return false; }
    S.pro = n; S.proName = ue::Name(t).find("Daud") != std::string::npos ? "Daud" : "Corvo";
    if (UObject* f = ue::Find("DisFaction_Defaults.Faction_Corvo_Default")) ue::Set(n, "m_pCurFactionTweak", f);  // towers: he switches them off himself (ProBrain), Rewire is the fallback
    // The engine keeps his health at his type's value (the DLC07 Corvo has 10), so the mod keeps his real pool and passes on only the last hit.
    int h = (std::max)(Health(n), 100) * hp[gSet[kProHealth].value]; S.proHp = h; S.proSpawnAt = Now(); Attack(n, Player()); S.brainAt = Now() + 1; S.blinkAt = Now() + 6; S.lastProPos = at; S.stuckAt = Now(); S.proSafe = at; S.proSafeAt = 0; S.proLeaveUntil = 0;
    B = Brain(); B.mana = 100; B.manaMax = 100; B.hpMax = h; B.elixH = B.elixM = 3; B.darts = 10; B.rel = -1; B.hits = S.proHits; B.daud = S.proName == "Daud";
    Log("protagonist %s health %d", ue::Full(n).c_str(), h); return true;
}
UObject* SandboxProtagonist() { return S.pro; }
void SandboxRestart() { gChaos = gPath = -1; gSwarm = nullptr; S.phase = kIdle; S.pawn = nullptr; S.pro = nullptr; S.lives = Respawns(); S.proLives = 0; S.deaths = S.proDeaths = 0; S.proLeaveUntil = 0; S.msg.clear(); }
std::string SandboxStatus() {
    char b[256]; static const char* ph[] = {"idle", "starting", "playing", "waiting to respawn", "over"};
    UObject* p = S.pro; bool ok = p && S.phase == kPlaying;
    sprintf_s(b, "Sandbox: %s, you: %s%s%s, respawns left %s, deaths %d; %s %s, killed %d times", ph[S.phase], S.phase == kPlaying || S.phase == kDead ? kRoles[S.role].name : gSet[kRole].names[gSet[kRole].value], S.who.empty() ? "" : " / ", S.who.c_str(), S.lives < 0 ? "unlimited" : std::to_string(S.lives).c_str(), S.deaths,
        S.proName.empty() ? "no protagonist yet" : S.proName.c_str(), ok ? (std::to_string(S.proHp) + " hp, " + std::to_string(static_cast<int>(Len(p->at<Vec>(0xc4) - Player()->at<Vec>(0xc4)) / 50)) + " m away" + (Fighting(p) ? ", fighting" : "")).c_str() : "", S.proDeaths);
    return b;
}
static void Die();
static bool Marked(UObject* o) { return ue::Alive(o) && !(o->flags[0] & 0x200) && !ue::Bool(o, "bDeleteMe"); }  // objective targets are often hidden TargetPoints
static bool Done(UObject* o) { return std::find(B.done.begin(), B.done.end(), o) != B.done.end(); }
static std::vector<std::pair<UObject*, std::string>> gMarks;  // objective markers of the mission
// Loot, objective markers and security devices of the level; looked up every few seconds, never per frame.
static void Refresh() {
    if (Now() < B.listAt && B.map == Map()) return; B.listAt = Now() + 5; if (B.map != Map()) { B.map = Map(); B.done.clear(); }
    B.errands.clear(); B.towers.clear(); gMarks.clear();
    for (const char* c : {"DisWhaleBoneCharm", "DisElixirHealth", "DisElixirMana"}) for (UObject* o : ue::All(ue::Cls(c))) if (Live(o)) B.errands.push_back(o);
    // runes: what the Heart points at (player pawn m_HeartTargets +0x122c) and is not a bone charm
    { auto& ht = Player()->at<TArray<UObject*>>(0x122c); for (int i = 0; i < ht.count; ++i) { UObject* o = ht.data[i]; if (o && Live(o) && std::find(B.errands.begin(), B.errands.end(), o) == B.errands.end()) B.errands.push_back(o); } }
    // the objectives the mission has given (state 0 active) and their active tasks (1); a map opened on its own has none yet,
    // then the actors its Kismet will mark for those tasks (DisSeqAct_UpdateTaskTarget, the type "DishonoredObjective" works with)
    UObject* pc = Controller(); UObject* comp = pc ? pc->at<UObject*>(0x6f8) : nullptr;
    if (comp) { auto& objs = comp->at<TArray<UObject*>>(0x54);
        for (int o = 0; o < objs.count; ++o) { UObject* ob = objs.data[o]; if (!ob || ob->at<uint8_t>(0x45) != 0) continue; auto& tasks = ob->at<TArray<UObject*>>(0x58);
            for (int i = 0; i < tasks.count; ++i) { UObject* t = tasks.data[i]; if (!t || t->at<uint8_t>(0x5d) != 1) continue; auto& tg = t->at<TArray<uint8_t>>(0x68);
                for (int k = 0; k < tg.count; ++k) { UObject* a = *reinterpret_cast<UObject**>(tg.data + k * 0x24); bool dup = !a || !Marked(a) || Done(a); for (auto& m : gMarks) if (m.first == a) dup = true; if (!dup) gMarks.push_back({a, ue::A(ob->at<FString>(0x38))}); } } } }
    if (gMarks.empty()) for (UObject* k : ue::All(ue::Cls("DisSeqAct_UpdateTaskTarget"))) {
        UObject* a = (k->flags[0] & 0x200) ? nullptr : k->at<UObject*>(0x100); if (!a || !Marked(a) || ue::Full(a).find("PersistentLevel") == std::string::npos) continue;
        bool dup = false; for (auto& m : gMarks) if (m.first == a) dup = true; if (!dup) gMarks.push_back({a, ue::A(k->at<FString>(0x104))}); }
    for (const char* c : {"DisDefenceTower", "DisWallOfLight"}) for (UObject* o : ue::All(ue::Cls(c))) if (Live(o) && ue::Full(o).find("PersistentLevel") != std::string::npos) B.towers.push_back(o);  // not the prefabs
    static size_t logged; if (logged != B.errands.size() + gMarks.size() * 100 + B.towers.size() * 10000) { logged = B.errands.size() + gMarks.size() * 100 + B.towers.size() * 10000; Log("level: %d pickups, %d objective markers, %d security devices", static_cast<int>(B.errands.size()), static_cast<int>(gMarks.size()), static_cast<int>(B.towers.size())); }
}
static void KnockOut(const char* how) {
    if (gSet[kGod].value || Now() < S.protectUntil || S.phase != kPlaying) return; Log("%s %s", S.proName.c_str(), how); Msg(S.proName + " " + how + ".", 4);
    if (S.lives != 0) Die(); else Damage(Player(), 100000, S.pro, "DisDamageType_Choke", Vec());
}
// Arc pylons and walls of light: he pulls the whale oil tank out of the socket, as a player would; a device without one gets rewired.
static void SwitchOff(UObject* t) {
    bool wall = ue::Class(t) == "DisWallOfLight"; UObject* rec = t->at<UObject*>(0x294); UObject* bat = rec ? rec->at<UObject*>(0x290) : nullptr;
    if (bat && ue::Alive(bat)) { Vec l = S.pro->at<Vec>(0xc4) + Facing(S.pro) * 70; rec->at<uint32_t>(0x28c) &= ~1u; rec->at<UObject*>(0x290) = nullptr; rec->at<UObject*>(0x288) = nullptr; rec->at<UObject*>(0x294) = bat; bat->at<UObject*>(0x42c) = nullptr; Vec fl; Teleport(bat, Floor(l, 60, 300, &fl) ? Vec{fl.x, fl.y, fl.z + 25} : l, true);
        struct { int h; } hide = {1}; struct { int a, b, c; } col = {0, 0, 0};
        if (wall) { ue::Call(t, "SetHidden", &hide); ue::Call(t, "SetCollision", &col); auto& beams = t->at<TArray<UObject*>>(0x2b0); for (int i = 0; i < beams.count; ++i) if (beams.data[i]) ue::Call(beams.data[i], "SetHidden", &hide); }  // what the game does to a wall without power
        else t->at<uint8_t>(0x264) = 3;  // deactivated
        Say(wall ? "pulls the tank of a wall of light" : "pulls the tank of an arc pylon"); }
    else { gRewireOnly = t; Rewire(ue::Get<UObject*>(S.pro, "m_pCurFactionTweak")); gRewireOnly = nullptr; Say(wall ? "rewires a wall of light" : "rewires an arc pylon"); }
    Log("device %s receptacle %s tank %s", ue::Name(t).c_str(), rec ? ue::Name(rec).c_str() : "none", bat ? ue::Name(bat).c_str() : "none");
}
static void Take(UObject* o) {
    std::string c = ue::Class(o); const char* what = "loot";
    if (c.find("BoneCharm") != std::string::npos) { ++B.charms; B.hpMax += 20; S.proHp += 20; what = "a bone charm"; }
    else if (c == "DisElixirHealth") { ++B.elixH; what = "a health elixir"; }
    else if (c == "DisElixirMana") { ++B.elixM; what = "a mana elixir"; }
    else { ++B.runes; B.manaMax += 10; what = "a rune"; }
    int gone = 0; ue::Call(o, "Destroy", &gone); if (ue::Alive(o) && !ue::Bool(o, "bDeleteMe")) { struct { int h; } q = {1}; ue::Call(o, "SetHidden", &q); }
    ++B.loot; Say((std::string("takes ") + what).c_str());
}
static void ProFrame() {
    UObject* p = S.pro; double now = Now(); float dt = B.frameAt ? static_cast<float>(now - B.frameAt) : 0; B.frameAt = now; if (dt > 0.2f) dt = 0.2f;
    B.mana = (std::min)(static_cast<float>(B.manaMax), B.mana + dt * 1.5f); Fx(nullptr, Vec()); SwarmLand();  // also ends the timed effects
    std::vector<UObject*> all = Npcs(); auto has = [&](UObject* o) { return std::find(all.begin(), all.end(), o) != all.end(); };
    if (B.bendUntil) { if (now > B.bendUntil) BendTime(false); else { for (UObject* n : all) if (n != p && n != B.summon) ue::Set(n, "CustomTimeDilation", Pw(kCBend, kDBend) == 2 ? 0.02f : 0.15f); ue::Set(Player(), "CustomTimeDilation", Pw(kCBend, kDBend) == 2 ? 0.3f : 0.5f); } }
    if (B.host) { bool ok = has(B.host); if (ok) { Teleport(p, B.host->at<Vec>(0xc4), true); p->at<Vec>(0x1b4) = Vec(); }
        if (!ok || now > B.possessUntil || (B.goal && ue::Alive(B.goal) && Len(B.host->at<Vec>(0xc4) - B.goal->at<Vec>(0xc4)) < 400)) Unpossess(); }
    if (B.summon && (now > B.summonUntil || !has(B.summon))) { if (has(B.summon)) { if (UObject* tw = Tw("DisTweaks_Blink")) Fx(ue::Get<UObject*>(tw, "m_pGroundPS"), B.summon->at<Vec>(0xc4), 0.8f); int gone = 0; ue::Call(B.summon, "Destroy", &gone); } B.summon = nullptr; }
    if (!B.spare.empty()) { std::vector<UObject*> sp; sp.swap(B.spare); for (UObject* v : sp) if (has(v) && Health(v) > 0) { Damage(v, 1, p, "DisDamageType_InstantSleep", Vec()); ++B.sleeps; Log("%s knocks %s out instead of killing (kills %d, non-lethal %d)", S.proName.c_str(), Tweak(v).c_str(), B.kills, B.sleeps); } }
    if (B.dartVictim && now > B.koAt) { UObject* v = B.dartVictim; B.dartVictim = nullptr;
        if (v == Player()) KnockOut(Lethal() ? "shot you with a crossbow bolt" : "put you to sleep with a dart");
        else if (has(v) && Lethal()) { Damage(v, 100000, p, "DisDamageType_Assassination", Vec()); Say("kills a soldier with a crossbow bolt"); }
        else if (has(v)) { Damage(v, 1, p, "DisDamageType_InstantSleep", Vec()); ++B.sleeps; Say("puts a soldier to sleep with a dart"); Log("tally: kills %d, non-lethal %d", B.kills, B.sleeps); } }
}
// Corvo or Daud plays the mission like a player: unseen until he strikes (by style), over the rooftops with Blink, with his powers and elixirs,
// after the level's loot and objectives as well as its soldiers and you.
static bool gBrainOff, gGhost;  // test channel: brain paused; the human neither sees him nor is hunted
static void ProBrain() {
    if (gBrainOff) return;
    UObject* p = S.pro; UObject* you = Player(); double now = Now(); int style = gSet[kProSkill].value;
    ProFrame(); if (B.host || now < S.brainAt) return;
    S.brainAt = now + 0.45 + 0.3 * rand() / RAND_MAX; Refresh();
    Vec me = p->at<Vec>(0xc4); bool fighting = Fighting(p); float dYou = Len(you->at<Vec>(0xc4) - me);
    bool leaving = S.proLeaveUntil > now || gGhost; if (S.proLeaveUntil && !leaving && !gGhost) S.proLeaveUntil = 0;
    std::vector<UObject*> foesAll; for (UObject* n : Npcs()) if (n != p && n != B.summon && Hostile(n)) foesAll.push_back(n);
    // who notices him
    bool seenNow = false; UObject* spotter = nullptr; int close = 0;
    for (UObject* n : foesAll) { float d = Len(n->at<Vec>(0xc4) - me); if (d < 700) ++close; if (now > B.graceUntil && Sees(n, Facing(n), p, 1200, 0.45f)) { float k = 1 - d / 1200; B.seen += 0.06f + 0.5f * k * k; seenNow = true; spotter = n; } }
    if (!leaving && Sees(you, LookDir(), p, 2500, 0.7f)) { B.seen += 0.3f; seenNow = true; } if (dYou < 700 && !leaving) ++close;
    if (!seenNow) B.seen = (std::max)(0.f, B.seen - 0.1f); if (B.seen > 1) B.seen = 1;
    if (S.proHits != B.hits) { B.hits = S.proHits; B.seen = 1; }
    if (style == 2) B.alert = true;
    else if (B.seen >= 1) { B.seen = 1; if (!B.alert) { Log("%s is spotted%s", S.proName.c_str(), spotter ? (" by " + Tweak(spotter)).c_str() : ""); if (spotter) Notice(spotter, p); } B.alert = true; B.alertUntil = now + (style == 0 ? 10 : 20); B.onPerch = false; B.td = nullptr; }
    else if (B.alert && now > B.alertUntil && !seenNow && (!fighting || style == 0)) { B.alert = false; Log("%s is out of sight again", S.proName.c_str()); }
    { uint8_t d = B.alert ? 2 : 0; int key = d + (leaving ? 8 : 0); if (B.rel != key || now > B.relAt) { B.relAt = now + 3; bool calm = d == 0 && (B.rel & 7) == 2;  // out of sight again: the soldiers lose him
        B.rel = key; for (UObject* n : foesAll) { Disposition(p, n, d); if (calm) { Forget(n, p); Forget(p, n); } } Disposition(p, you, leaving ? 1 : d); } }
    if (S.proHp * 10 < B.hpMax * 4 && B.elixH > 0 && now > B.elixAt) { --B.elixH; S.proHp = (std::min)(B.hpMax, S.proHp + B.hpMax / 2); B.elixAt = now + 8; Say("drinks a health elixir"); }
    else if (B.mana < 20 && B.elixM > 0 && now > B.elixAt + 12) { --B.elixM; B.mana = (std::min)(static_cast<float>(B.manaMax), B.mana + 60); B.elixAt = now + 8; Say("drinks a mana elixir"); }
    // security devices in reach that he has not dealt with would kill him: rewired as before
    for (UObject* t : B.towers) {
        if (!ue::Alive(t) || std::find(B.safe.begin(), B.safe.end(), t) != B.safe.end()) continue;
        float range = 700; if (ue::Class(t) == "DisDefenceTower") if (UObject* tw = t->at<UObject*>(0x284)) range = (std::max)(range, tw->at<float>(0xd0) + 400);
        if (Len(t->at<Vec>(0xc4) - me) > range) continue;
        gRewireOnly = t; Rewire(ue::Get<UObject*>(p, "m_pCurFactionTweak")); gRewireOnly = nullptr; B.safe.push_back(t); Log("%s tampers with a security device in his way (%s)", S.proName.c_str(), ue::Name(t).c_str());
    }
    // what he goes for: soldiers and you by "Protagonist Hunts", the level's loot and objectives on the way
    UObject* target = nullptr; float best = 1e18f; int kind = 0; bool hunt = gSet[kProHunt].value != 0;
    auto consider = [&](UObject* o, int k, float w) { if (Done(o) || !ue::Alive(o)) return; if (leaving && !gGhost && Len(o->at<Vec>(0xc4) - you->at<Vec>(0xc4)) < Distance()) return; float d = Len(o->at<Vec>(0xc4) - me) * w; if (d < best) { best = d; target = o; kind = k; } };
    for (UObject* n : foesAll) consider(n, 0, hunt ? 3.f : 1.f);
    for (UObject* e : B.errands) if (Live(e) && Len(e->at<Vec>(0xc4) - me) < 3000) consider(e, 1, style == 2 ? 1.5f : 0.7f);
    for (auto& m : gMarks) if (Marked(m.first)) consider(m.first, 2, style == 2 ? 0.3f : 0.2f);  // the mission comes first: only what is on his way beats it
    for (UObject* t : B.towers) if (Len(t->at<Vec>(0xc4) - me) < 2500) consider(t, 3, 0.6f);
    if (!leaving) { float d = dYou * (dYou < 900 ? 0.3f : hunt ? 0.5f : 1.4f); if (d < best) { best = d; target = you; kind = 0; } }
    if (B.goal && B.goal != target && now < B.goalAt && ue::Alive(B.goal) && !Done(B.goal) && !(target == you && dYou < 900) && !(B.alert && B.goalKind != 0)) { bool ok = B.goal == you; for (UObject* n : foesAll) if (n == B.goal) ok = true; if (B.goalKind != 0) ok = Live(B.goal); if (ok) { target = B.goal; kind = B.goalKind; } }
    if (!target) return;
    static float goalBest; static UObject* foeTry; static double foeSince; static int foeHp;  // a soldier he cannot get at is dropped, whatever else he looks at meanwhile
    if (kind == 0 && target != you) { if (target != foeTry || Health(target) < foeHp || Len(target->at<Vec>(0xc4) - me) < 250) { foeTry = target; foeSince = now; foeHp = Health(target); }
        else if (now - foeSince > 40) { B.done.push_back(target); Log("%s gives up on %s", S.proName.c_str(), Tweak(target).c_str()); B.goal = nullptr; foeTry = nullptr; if (style != 2) B.alert = false; return; } }
    if (target != B.goal) { B.goal = target; B.goalKind = kind; B.goalAt = now + 30; B.onPerch = false; B.td = nullptr; goalBest = 1e18f; Log("%s goes for %s", S.proName.c_str(), kind == 2 ? "an objective" : ue::Name(target).c_str()); }
    else if (kind != 0 && Len(target->at<Vec>(0xc4) - me) < goalBest - 200) { goalBest = Len(target->at<Vec>(0xc4) - me); B.goalAt = now + 30; }  // still getting closer
    else if (kind != 0 && now > B.goalAt) { B.done.push_back(target); Log("%s gives up on %s", S.proName.c_str(), ue::Name(target).c_str()); B.goal = nullptr; return; }
    UObject* dest = target;  // a security device is switched off at its whale oil tank
    if (kind == 3) { UObject* rec = target->at<UObject*>(0x294); if (rec && ue::Alive(rec)) dest = rec; }
    Vec tl = dest->at<Vec>(0xc4); float dist = Len(tl - me);
    if (Len(me - S.lastProPos) > 80 || (fighting && B.alert)) { S.lastProPos = me; S.stuckAt = now; }
    if (now - S.stuckAt > 25) { Vec to = Entry(tl); Teleport(p, to, false); S.stuckAt = now; S.lastProPos = to; B.onPerch = false; Log("protagonist stuck: re-enters near his target"); return; }
    // errands: loot, objective markers, security devices
    if (kind != 0) {
        if (dist < (kind == 3 ? 270 : 190)) {
            if (kind == 1) Take(target); else if (kind == 3) SwitchOff(target);
            else { std::string d; for (auto& m : gMarks) if (m.first == target) d = m.second; ++B.loot; Say(("reaches an objective: " + d).c_str()); }
            B.done.push_back(target); B.goal = nullptr; return;
        }
        if (now - S.stuckAt > 5 && now > S.blinkAt) {  // no way on foot (a ledge, a roof, a room off the patrol routes): Blink, as far as he sees
            Vec s, d = tl - me; float step = (std::min)(dist, BlinkRange() - 100); bool ok = false;
            for (float k : {1.f, 0.7f, 0.45f}) { Vec q = me + d * (step * k / dist); if (Floor(q, 250, 400, &s) && Clear(Eye(p), {s.x, s.y, s.z + 30}) && Len(s - me) > 150) { ok = true; break; } }
            if (ok && ProBlink(s, "towards what he is after")) { S.blinkAt = now + 3; return; }
            if (now - S.stuckAt > 14 && kind != 2) { B.done.push_back(target); B.goal = nullptr; S.stuckAt = now; Log("%s cannot reach %s", S.proName.c_str(), ue::Name(target).c_str()); return; }
        }
        if (!B.alert || !fighting) {
            Vec s; if (!B.helper || !ue::Alive(B.helper)) B.helper = SpawnActor("DisDLC06_TeleportDest", tl);
            bool fl = Floor(tl, 80, 300, &s) || Floor(tl, 300, 900, &s) || Floor(me + (tl - me) * ((std::min)(dist, 900.f) / dist), 300, 600, &s);
            if (B.helper && fl) { Teleport(B.helper, s, true); GoTo(p, B.helper, B.alert || dist > 2000); } else GoTo(p, dest, B.alert || dist > 2000);
            return;
        }
    }
    // open combat
    if (B.alert) {
        UObject* foe = kind == 0 ? target : nullptr; if (!foe) { float bd = 1e18f; for (UObject* n : foesAll) { float d = Len(n->at<Vec>(0xc4) - me); if (d < bd) { bd = d; foe = n; } } if (!leaving && (!foe || dYou < bd)) foe = you; if (!foe) return; }
        Vec fl = foe->at<Vec>(0xc4); float fd = Len(fl - me); bool los = Clear(Eye(p), Eye(foe)); bool hurt = S.proHp * 3 < B.hpMax;
        if (style < 2 && now > S.blinkAt && B.mana >= 20 && (hurt || (style == 0 && close >= 2))) {  // breaks away to where nobody looks
            Vec bestS; float bs = 0; for (int i = 0; i < 12; ++i) { float a = i * kPi / 6; Vec s; if (!Floor({me.x + std::cos(a) * 950, me.y + std::sin(a) * 950, me.z}, 500, 400, &s) || !Clear(Eye(p), {s.x, s.y, s.z + 30}) || Watched(s, nullptr)) continue; float d = Len(s - fl) + (s.z - me.z); if (d > bs) { bs = d; bestS = s; } }
            if (bs > 0 && ProBlink(bestS, "away from the fight")) { S.blinkAt = now + 6; B.seen = 0; B.graceUntil = now + 3; if (style == 0) { B.alert = false; B.rel = 0; for (UObject* n : foesAll) Disposition(p, n, 0); Log("%s breaks away and hides", S.proName.c_str()); } for (UObject* n : foesAll) { Forget(n, p); Forget(p, n); } return; }  // gone in a blink: they have to find him again
        }
        if (now > B.powerAt && fighting && (style != 0 || S.proHp * 10 < B.hpMax * 6 || B.mana >= 80)) {
            if (!B.daud) {
                if (close >= 3 && !B.bendUntil && Pw(kCBend, -1) && Spend(60)) { BendTime(true); B.powerAt = now + 10; }
                else if (close >= 2 && Pw(kCWind, -1) && Spend(50)) { WindBlast(); B.powerAt = now + 12; }
                else if (foe == you && dYou < 1500 && now > B.swarmAt && Lethal() && Pw(kCSwarm, -1) && Spend(40)) { Swarm(foe); B.powerAt = now + 10; }
            } else {
                if (!B.summon && fd < 2000 && Lethal() && Pw(-1, kDSummon) && Spend(50)) { Summon(foe); B.powerAt = now + 10; }
                else if (close >= 3 && !B.bendUntil && Pw(-1, kDBend) && Spend(60)) { BendTime(true); B.powerAt = now + 10; }
                else if (fd > 400 && fd < (Pw(-1, kDPull) == 2 ? 2000 : 1400) && los && now > B.pullAt && Pw(-1, kDPull) && Spend(30)) { Pull(foe); B.powerAt = now + 10; B.pullAt = now + 25; }
            }
        }
        if (style == 0 && !seenNow && !fighting) { S.stuckAt = now; return; }  // hides until they stop looking
        if (fd > 600 && fd < BlinkRange() && los && now > S.blinkAt && B.mana >= 20) { Vec s, b = fl - (foe == you ? LookDir() : Facing(foe)) * 110; if (Floor(b, 100, 200, &s) && ProBlink(s, "into the fight")) { S.blinkAt = now + 5; Notice(p, foe); return; } }
        if (!fighting || fd > 500) GoTo(p, foe, true);
        if (fd < 2500) Notice(p, foe);
        if (style == 2 && los && fd > 600 && fd < 2500 && rand() % 4 == 0) if (UObject* ctl = ue::Get<UObject*>(p, "Controller")) { UObject* a = NewObject(ue::Cls("DisSeqAct_AIShoot"), Controller()); if (a) { ue::Set(a, "m_pShotTarget", foe); ue::Set(a, "m_iMaxNumShots", 2); ue::Call(ctl, "OnAIShoot", &a); } }
        return;
    }
    // unseen: from behind, over the rooftops, and nobody dies
    bool aware = Aware(target); Vec tf = target == you ? LookDir() : Facing(target);
    if (now > B.dvUntil && dist < 2500 && Pw(kCDark, kDGaze) && Spend(20)) DarkVision();
    if (B.td == target) {
        S.stuckAt = now; if (dist > 220) { B.td = nullptr; return; } if (now < B.tdAt) return; B.td = nullptr;
        if (target == you) KnockOut(Lethal() ? "cut your throat from behind" : "choked you out");
        else if (Lethal()) { Damage(target, 100000, p, "DisDamageType_Assassination", Vec()); Say("assassinates a soldier from behind"); }
        else { Damage(target, 1, p, "DisDamageType_InstantSleep", Vec()); ++B.sleeps; Say("chokes a soldier out"); Log("tally: kills %d, non-lethal %d", B.kills, B.sleeps); }
        B.goal = nullptr; return;
    }
    if (dist < 150 && !aware) { B.td = target; B.tdAt = now + 2; Log("%s grabs %s from behind", S.proName.c_str(), target == you ? "you" : Tweak(target).c_str()); return; }
    if (!aware && dist > 350 && dist < 1600 && B.darts > 0 && now > B.dartAt && !B.dartVictim && rand() % 3 == 0 && Clear(Eye(p), Eye(target))) { --B.darts; B.dartAt = now + 8; B.dartVictim = target; B.koAt = now + 2.5; Log("%s fires a %s at %s (%d left)", S.proName.c_str(), Lethal() ? "crossbow bolt" : "sleep dart", target == you ? "you" : Tweak(target).c_str(), B.darts); return; }
    Vec behind = tl - tf * 110, s;
    if (now > S.blinkAt && B.mana >= 20) {
        if (dist < BlinkRange() && dist > 300 && !aware && Floor(behind, 100, 200, &s) && Clear(Eye(p), {s.x, s.y, s.z + 30}) && !Watched(s, target)) { if (ProBlink(s, "behind his target")) { S.blinkAt = now + 4; B.onPerch = false; return; } }
        else if (dist > 600 && !B.onPerch && Perch(me, tl, target, &s)) { if (ProBlink(s, "up to a rooftop")) { B.onPerch = true; S.blinkAt = now + 4; B.goalAt = now + 30; B.tdAt = now + 14; return; } }
    }
    if (B.onPerch) { if (now < B.tdAt && dist < 1500) { S.stuckAt = now; return; } B.onPerch = false; }  // watches from above until the way behind his target opens
    if (Pw(kCPossess, -1) && dist > 1200 && now > B.powerAt && B.mana >= 60) for (UObject* h : foesAll) { if (h == target || Len(h->at<Vec>(0xc4) - me) > 900 || Aware(h) || !Clear(Eye(p), Eye(h))) continue; Spend(60); B.powerAt = now + 30; Possess(h, target); return; }
    if (!B.helper || !ue::Alive(B.helper)) B.helper = SpawnActor("DisDLC06_TeleportDest", behind);
    if (B.helper) { Teleport(B.helper, Floor(behind, 100, 200, &s) ? s : behind, true); if (!GoTo(p, dist < 400 ? B.helper : target, dist > 2500)) GoTo(p, target, false); } else GoTo(p, target, false);
}
void SandboxDamage(UObject* pawn, int* dmg, UObject* by) {
    if (S.phase != kPlaying && S.phase != kDead) return;
    if (pawn == S.pro) {  // the mission's soldiers wear him down slowly, so he stays a threat until you fight him too
        UObject* from = by ? ue::Get<UObject*>(by, "Pawn") : nullptr; S.proHitByYou = from == Player(); ++S.proHits;
        int d = S.proHitByYou ? *dmg : (*dmg + 4) / 5;  // the mission's soldiers wear him down slowly; you are the real threat
        S.proHp -= d; *dmg = S.proHp > 0 ? 0 : (std::max)(Health(pawn), 1) + 1000; return;
    }  // what he has left; anything lower that is not damage gets undone
    if (pawn != Player()) {  // his blows: high chaos kills, low chaos knocks out (the sleep itself is 1 damage and passes)
        if (S.pro && by && by == ue::Get<UObject*>(S.pro, "Controller") && Health(pawn) > 0 && *dmg >= Health(pawn)) {
            if (gBlows) Log("  blow %d on %s (health %d)", *dmg, Tweak(pawn).c_str(), Health(pawn));
            if (Lethal()) { ++B.kills; if (gPath == 1) AddDarkness(2); Log("%s kills %s (kills %d, non-lethal %d)", S.proName.c_str(), Tweak(pawn).c_str(), B.kills, B.sleeps); }
            else { *dmg = 0; if (std::find(B.spare.begin(), B.spare.end(), pawn) == B.spare.end()) B.spare.push_back(pawn); }
        } else if (gSwarm && Now() < gSwarmUntil && ue::Alive(gSwarm) && Health(pawn) > 0 && *dmg >= Health(pawn) && pawn != S.pro && Len(pawn->at<Vec>(0xc4) - gSwarm->at<Vec>(0xc4)) < 900) {
            ++B.kills; if (gPath == 1) AddDarkness(2); Log("%s's rats kill %s (kills %d, non-lethal %d)", S.proName.c_str(), Tweak(pawn).c_str(), B.kills, B.sleeps);  // bodies the rats eat count too
        } else if (gBlows && S.pro && by && by == ue::Get<UObject*>(S.pro, "Controller")) Log("  blow %d on %s (health %d)", *dmg, Tweak(pawn).c_str(), Health(pawn));
        return;
    }
    if (Now() < S.protectUntil || S.phase == kDead) { *dmg = 0; return; }
    UObject* from = by ? ue::Get<UObject*>(by, "Pawn") : nullptr;
    if (from && from != pawn && from != S.pro && Hostile(from)) { *dmg = 0; return; }   // no friendly fire from your own side
    if (*dmg >= Health(pawn)) Log("lethal hit %d by %s", *dmg, from ? (from == S.pro ? S.proName.c_str() : Tweak(from).c_str()) : by ? ue::Name(by).c_str() : "something");
    if (*dmg >= Health(pawn) && gSet[kGod].value == 2) { *dmg = (std::max)(Health(pawn) - 1, 0); return; }  // demigod: hurt, never killed
    if (*dmg >= Health(pawn) && S.lives != 0) { *dmg = 0; pawn->at<int>(0x344) = 1; Die(); }
}
static void Die() {
    ++S.deaths; S.deathPos = Player()->at<Vec>(0xc4); S.phase = kDead; S.at = Now() + Delay(); if (S.lives > 0) --S.lives;
    Player()->at<int>(0x344) = ue::Get<int>(Player(), "HealthMax"); S.protectUntil = Now() + Delay() + 3;
    Msg("You were killed." + std::string(Delay() > 0 ? " Back soon..." : ""), Delay() + 0.5f);
    if (S.pro) { Befriend(S.pro, Player()); S.proLeaveUntil = Now() + Delay() + 30; }  // like a player after a kill, he moves on before he comes for you again
}
bool SandboxDeath(UObject*) {
    if (S.phase == kDead) return true;
    if (!gSet[kRole].value || S.phase != kPlaying || S.lives == 0) return false;
    Die(); return true;
}
// A mission's opening: Samuel's boat ride, an intro cinematic, a lift. The player is carried or in a cinematic and has
// no control; the game cannot skip these, so the Matinee carrying him plays at eight times its rate until he stands
// on his own feet for two seconds (WorldInfo.TimeDilation cannot be used: the game sets it back to 1 every tick). In every Play As, the protagonist too. The sandbox starts only after it.
static struct { UObject* pawn; double since, freeAt, logAt, interpAt; bool open, fast; } O;
// The Matinees that carry the player (Samuel's boat, a lift, an intro camera) play at `rate`; 0 gives their own rate back.
static void InterpRate(UObject* p, float rate) {
    static std::vector<std::pair<UObject*, float>> sped;
    if (rate <= 0) { for (auto& s : sped) if (ue::Alive(s.first)) ue::Set(s.first, "PlayRate", s.second); sped.clear(); return; }
    UObject* base = ue::Get<UObject*>(p, "Base"); UObject* pc = Controller();
    for (UObject* i : ue::All(ue::Cls("SeqAct_Interp"))) {
        if (!ue::Bool(i, "bIsPlaying")) continue;
        bool mine = false; auto gi = ue::Get<TArray<UObject*>>(i, "GroupInst");
        for (int k = 0; k < gi.count && !mine; ++k) { UObject* a = gi.data[k] ? ue::Get<UObject*>(gi.data[k], "GroupActor") : nullptr; mine = a && (a == base || a == p || a == pc); }
        if (!mine) continue;
        bool known = false; for (auto& s : sped) known = known || s.first == i;
        if (!known) { sped.push_back({i, ue::Get<float>(i, "PlayRate")}); ue::Set(i, "PlayRate", rate); Log("opening: %s plays %g times faster", ue::Full(i).c_str(), rate); }
    }
}
static bool OpeningTick(UObject* p) {
    if (p != O.pawn) { if (O.fast) InterpRate(p, 0); O = {}; O.pawn = p; O.open = true; O.since = Now(); }
    if (!O.open) return true;
    bool cine = ue::Bool(Controller(), "bCinematicMode"), carried = cine || !Free(p);
    if (test::On() && Now() > O.logAt) { O.logAt = Now() + 2; UObject* b = ue::Get<UObject*>(p, "Base"); UObject* w = ue::Get<UObject*>(Controller(), "WorldInfo"); Log("opening: cinematic %d, base %s moving %.0f, physics %d, time dilation %.1f, game %.1f s real %.1f s", cine, b ? ue::Full(b).c_str() : "-", b ? Len(b->at<Vec>(0x1b4)) : 0.f, p->at<uint8_t>(0x104), w ? ue::Get<float>(w, "TimeDilation") : 0.f, w ? ue::Get<float>(w, "TimeSeconds") : 0.f, w ? ue::Get<float>(w, "RealTimeSeconds") : 0.f); }
    if (carried && Now() > O.since + 300) { if (O.fast) InterpRate(p, 0); O.open = false; Log("opening: still carried after 5 minutes, left alone"); return true; }
    if (carried) { O.freeAt = 0; if (!O.fast) { O.fast = true; Log("opening: the player is carried (%s)", cine ? "cinematic" : "boat or lift"); } if (Now() > O.interpAt) { O.interpAt = Now() + 0.5; InterpRate(p, 8); } return false; }
    if (!O.freeAt) O.freeAt = Now();
    if (Now() < O.freeAt + 2) return false;
    if (O.fast) InterpRate(p, 0); O.open = false; Vec at = p->at<Vec>(0xc4); Log("opening: the player has control %.1f s after the map, at %.0f %.0f %.0f", Now() - O.since, at.x, at.y, at.z); return true;
}
void SandboxTick(float) {
    UObject* p = Player();
    if (p && !OpeningTick(p)) return;
    if (!gSet[kRole].value) { if (S.phase != kIdle) { SandboxRestart(); } return; }
    if (S.phase == kPlaying) ChaosTick();
    if (p != S.pawn) { if (p != S.pawn && S.pawn) SandboxRestart(); S.pawn = p; if (S.phase == kIdle) { S.phase = kWaiting; S.at = Now() + 2; S.lives = Respawns(); S.start = p->at<Vec>(0xc4); } }
    switch (S.phase) {
    case kIdle: S.phase = kWaiting; S.at = Now() + 2; S.lives = Respawns(); break;
    case kWaiting: {
        if (Now() < S.at) break;
        S.at = Now() + 1;
        if (ue::Bool(Controller(), "bCinematicMode")) break;         // let intros finish
        bool ready = false; for (UObject* n : Npcs()) if (Hostile(n)) ready = true;
        static double freeSince; static UObject* seen; if (seen != p || !Free(p)) { seen = p; freeSince = Now(); }
        if (!ready || Now() - freeSince < 4) break;                   // let a mission start (boat ride, intro) finish first                                // safe places such as the Hound Pits have nobody to play
        static const int lives[] = {1, 2, 3, 5, 10, -1}; S.proLives = lives[gSet[kProLives].value]; S.start = p->at<Vec>(0xc4);
        UObject* body = FindBody(S.start, Distance(), gSet[kRole].value); if (!body) break;
        Vec at = S.start; if (!Become(body, S.start)) { S.at = Now() + 3; break; } S.phase = kPlaying;
        if (!SpawnPro(at)) Msg("The protagonist could not enter this mission.");
        break; }
    case kPlaying: {
        if (S.faction && ue::Get<UObject*>(p, "m_pCurFactionTweak") != S.faction) ue::Set(p, "m_pCurFactionTweak", S.faction);
        if (Now() > S.friendsAt) {  // the mission's enemies are your side now: allies, and calm towards you
            S.friendsAt = Now() + 3; int n = 0;
            for (UObject* x : Npcs()) if (x != S.pro && Hostile(x)) { Befriend(x, p); ++n; }
            static int logged; if (logged++ < 3) Log("befriended %d", n);
        }
        if (S.pro) {
            bool gone = true; for (UObject* n : Npcs()) if (n == S.pro) gone = false;
            if (gone) {
                { UObject* by = S.pro->at<UObject*>(0x3f4); UObject* dt = S.pro->at<UObject*>(0x3cc); Log("protagonist down at %.0f %.0f %.0f: health %d after %d hits, last hit by %s, damage type %s", S.pro->at<Vec>(0xc4).x, S.pro->at<Vec>(0xc4).y, S.pro->at<Vec>(0xc4).z, Health(S.pro), S.proHits, by ? ue::Full(by).c_str() : "-", dt ? ue::Name(dt).c_str() : "-"); }
                S.pro = nullptr; ++S.proDeaths; if (S.proLives > 0) --S.proLives;
                if (S.proLives == 0) Msg(S.proName + (S.proHitByYou ? " is dead by your hand." : " is dead.") + " You have won.", 10);
                else { S.at = Now() + 8; Msg(S.proName + " is down, but will return."); }
            } else {
                // NPCs drown at once in deep water; he climbs back out to where he last stood
                UObject* vol = S.pro->at<UObject*>(0x1b0); uint8_t ph = S.pro->at<uint8_t>(0x104);
                if ((vol && (vol->at<uint32_t>(0x280) & 0x800)) || ph == 3) { Teleport(S.pro, S.proSafe, true); Log("protagonist out of the water"); }
                else if (ph == 1 && Now() > S.proSafeAt) { S.proSafe = S.pro->at<Vec>(0xc4); S.proSafeAt = Now() + 1; }
                ProBrain();
            }
        } else if (S.proLives != 0 && Now() > S.at) { if (!SpawnPro(S.start)) S.at = Now() + 10; }
        break; }
    case kDead: {
        if (Now() < S.at) break;
        Vec danger = S.pro ? S.pro->at<Vec>(0xc4) : S.deathPos; UObject* body = FindBody(danger, Distance(), gSet[kRole].value);
        if (!body) { Msg("Nobody is left to take over. " + S.proName + " has won.", 10); S.phase = kOver; S.lives = 0; break; }
        if (Become(body, danger)) S.phase = kPlaying; else S.at = Now() + 1;
        break; }
    case kOver: break;
    }
}
void SandboxTest(const std::string& what) {
    std::istringstream in(what); std::string c; in >> c; float x = 0, y = 0, z = 0; in >> x >> y >> z; UObject* p = S.pro; UObject* me = Player(); if (!me) return;
    static UObject* helper; UObject* grd = nullptr; float nd = 1e18f; for (UObject* n : Npcs()) if (n != p && Hostile(n)) { float d = Len(n->at<Vec>(0xc4) - me->at<Vec>(0xc4)); if (d < nd) { nd = d; grd = n; } }
    if (c == "spawn") { std::string k; std::istringstream i2(what); i2 >> k >> k; UObject* a = SpawnActor(k.c_str(), me->at<Vec>(0xc4)); Log("  spawned %s", a ? ue::Full(a).c_str() : "nothing"); if (a) helper = a; }
    else if (c == "trace") { Vec m = me->at<Vec>(0xc4), h, n; bool hit = Trace(m, {m.x + x, m.y + y, m.z + z}, &h, &n); Log("  trace %d at %.0f %.0f %.0f normal %.2f %.2f %.2f clear %d", hit, h.x, h.y, h.z, n.x, n.y, n.z, Clear(m, {m.x + x, m.y + y, m.z + z})); }
    else if (c == "opt") { int i = static_cast<int>(x), v = static_cast<int>(y); if (i >= 0 && i < kCount && v >= 0 && v < static_cast<int>(gSet[i].names.size())) { gSet[i].value = v; Log("  %s = %s", gSet[i].key, gSet[i].names[v]); } }
    else if (c == "pow") { int i = static_cast<int>(x), v = static_cast<int>(y); if (i == 0) PowerPreset(v); else if (i > 0 && i < kPowCount && v >= 0 && v < static_cast<int>(gPow[i].names.size())) gPow[i].value = v; Log("  power %s = %d", gPow[i].key, v); }
    else if (c == "inv") {  // inventory slots, ammo, powers and the game's own loadouts
        UObject* inv = ue::Get<UObject*>(me, "m_pInventory"); auto* sl = inv ? ue::Field<TArray<uint8_t>>(inv, "m_Slots") : nullptr;
        for (int i = 0; sl && i < sl->count; ++i) { UObject* it = *reinterpret_cast<UObject**>(sl->data + i * 12); UObject* rt = *reinterpret_cast<UObject**>(sl->data + i * 12 + 4); Log("  slot %d %s (%s) req %s", i, it ? ue::Full(it).c_str() : "-", it ? ue::Class(it).c_str() : "", rt ? ue::Name(rt).c_str() : "-"); }
        for (int i = 0; i < 12; ++i) { auto* t = inv ? ue::Field<TArray<int>>(inv, "m_AmmoInfo") : nullptr; if (t && i < t->count) Log("  ammo %d %d/%d", i, t->data[i * 2], t->data[i * 2 + 1]); }
        UObject* pc = ue::Get<UObject*>(me, "m_pPowersComponent"); auto* pw = pc ? ue::Field<TArray<uint8_t>>(pc, "m_Powers") : nullptr;
        for (int i = 0; pw && i < pw->count; ++i) { uint8_t* d = pw->data + i * 0x1c; Log("  power %s ui %d levels %d cur %d", ue::Str(*reinterpret_cast<FName*>(d)).c_str(), d[8], *reinterpret_cast<int*>(d + 0x10), *reinterpret_cast<int*>(d + 0x18)); }
        if (auto* ap = ue::Field<TArray<UObject*>>(me, "m_ActivePowers")) for (int i = 0; i < ap->count; ++i) if (ap->data[i]) Log("  active %s level %d", ue::Str(ap->data[i]->at<FName>(0x6c)).c_str(), ap->data[i]->at<int>(0x88));
        for (UObject* l : ue::All(ue::Cls("DisTweaks_PlayerLoadout"))) { auto& it = l->at<TArray<UObject*>>(0x8c); auto& am = l->at<TArray<int>>(0x98); std::string s; for (int i = 0; i < it.count; ++i) s += " " + (it.data[i] ? ue::Name(it.data[i]) : std::string("-")); std::string a; for (int i = 0; i < am.count; ++i) a += " " + std::to_string(am.data[i * 2] & 0xff) + ":" + std::to_string(am.data[i * 2 + 1]);
            auto& pw2 = l->at<TArray<uint8_t>>(0xc0); std::string q; for (int i = 0; i < pw2.count; ++i) q += " " + ue::Str(*reinterpret_cast<FName*>(pw2.data + i * 12)) + ":" + std::to_string(*reinterpret_cast<int*>(pw2.data + i * 12 + 8));
            Log("  loadout %s items%s ammo%s powers%s charms %d", ue::Full(l).c_str(), s.c_str(), a.c_str(), q.c_str(), l->at<int>(0xd8)); }
    }
    else if (c == "rmslot") { UObject* inv = ue::Get<UObject*>(me, "m_pInventory"); auto* sl = inv ? ue::Field<TArray<uint8_t>>(inv, "m_Slots") : nullptr; int i = static_cast<int>(x); if (sl && i < sl->count) { *reinterpret_cast<UObject**>(sl->data + i * 12) = nullptr; Log("  slot %d cleared", i); } }
    else if (c == "roster") { int m = LevelRoles(); std::string s; for (int r = 1; r <= 6; ++r) if (m & 1 << r) s += std::string(" ") + kRoles[r].name; int sp = SpawnerRoles(); Log("  roster %d spawners %d map %s roles%s", m, sp, Map().c_str(), s.c_str()); }
    else if (c == "givepow") { GivePowers(static_cast<int>(x), y != 0); Log("  givepow done"); }
    else if (c == "givewep") { GiveWeapons(static_cast<int>(x), y != 0); Log("  givewep done"); }
    else if (c == "mine") { int i = static_cast<int>(x), v = static_cast<int>(y); if (i >= 0 && i < kMineCount) gMine[i].value = v; Log("  %s = %d", i >= 0 && i < kMineCount ? gMine[i].key : "?", v); }
    else if (c == "apply" || c == "additem") {  // the game's own loadout / add-item script actions, by object name
        std::string k; std::istringstream i2(what); i2 >> k >> k; UObject* t = nullptr;
        for (UObject* o : ue::All(ue::Cls(c == "apply" ? "DisTweaks_PlayerLoadout" : "DisTweaks_InventoryItem"))) if (_stricmp(ue::Name(o).c_str(), k.c_str()) == 0) t = o;
        UObject* act = t ? NewObject(ue::Cls(c == "apply" ? "DisSeqAct_ApplyPlayerLoadout" : "DisSeqAct_AddInventoryItem"), Controller()) : nullptr;
        if (act) { act->at<UObject*>(0xf8) = t; if (c == "additem") act->at<uint32_t>(0xfc) = 0; }
        Log("  %s %s: %d", c.c_str(), k.c_str(), act ? ue::Call(me, c == "apply" ? "OnApplyPlayerLoadout" : "OnAddInventoryItem", &act) : -1); }
    else if (c == "style") { gSet[kProSkill].value = static_cast<int>(x); gSet[kProHunt].value = static_cast<int>(y); Log("  style %d hunt %d", gSet[kProSkill].value, gSet[kProHunt].value); }
    else if (!p) Log("  no protagonist");
    else if (c == "blink") Log("  blink %d", Blink(p, me));
    else if (c == "blinkto") { Vec m = me->at<Vec>(0xc4); Log("  blinkto %d", BlinkTo(p, {m.x + x, m.y + y, m.z + z})); }
    else if (c == "disp") { int n = 0; for (UObject* g : Npcs()) if (g != p && Hostile(g)) { Disposition(p, g, static_cast<uint8_t>(x)); ++n; } Disposition(p, me, static_cast<uint8_t>(x)); Log("  disposition %d to %d", static_cast<int>(x), n); }
    else if (c == "dmg" && grd) { std::string k; std::istringstream i2(what); i2 >> k >> k >> k; Damage(grd, static_cast<int>(x), p, k.c_str(), Vec()); Log("  %s to %s: health %d", k.c_str(), ue::Name(grd).c_str(), Health(grd)); }
    else if (c == "dmgme") { std::string k; std::istringstream i2(what); i2 >> k >> k >> k; Damage(me, static_cast<int>(x), p, k.c_str(), Facing(p) * 60000); Log("  %s to you: health %d", k.c_str(), Health(me)); }
    else if (c == "forget") { int n = 0; for (UObject* g : Npcs()) if (g != p && Hostile(g)) { Disposition(p, g, 0); Forget(g, p); Forget(p, g); ++n; } Log("  forgot %d", n); }
    else if (c == "goto") { if (!helper || !ue::Alive(helper) || ue::Class(helper) != "DisDLC06_TeleportDest") helper = SpawnActor("DisDLC06_TeleportDest", me->at<Vec>(0xc4)); if (helper) { Vec m = me->at<Vec>(0xc4); Teleport(helper, {m.x + x, m.y + y, m.z + z}, true); Log("  goto %d helper at %.0f %.0f %.0f", GoTo(p, helper, false), helper->at<Vec>(0xc4).x, helper->at<Vec>(0xc4).y, helper->at<Vec>(0xc4).z); } }
    else if (c == "crouch") { struct { int b; } q = {static_cast<int>(x)}; ue::Call(p, "ShouldCrouch", &q); ue::SetBool(p, "bWantsToCrouch", x != 0); Log("  crouch: can %d is %d", ue::Bool(p, "bCanCrouch"), ue::Bool(p, "bIsCrouched")); }
    else if (c == "brain") { gBrainOff = x == 0; Log("  brain %s", gBrainOff ? "off" : "on"); }
    else if (c == "look") Face(p->at<Vec>(0xc4));
    else if (c == "lookg" && grd) { Face(grd->at<Vec>(0xc4)); FName st = {}; ue::Call(grd, "GetStateName", &st); UObject* fsm = grd->at<UObject*>(0xcec); Log("  guard %s health %d dying %d sleep timer %.1f state %s phys %d", Tweak(grd).c_str(), Health(grd), ue::Bool(grd, "m_bPlayedDying"), grd->at<float>(0x950), ue::Str(st).c_str(), grd->at<uint8_t>(0x104)); (void)fsm; }
    else if (c == "blinkh") { if (!helper || !ue::Alive(helper)) helper = SpawnActor("DisDLC06_TeleportDest", me->at<Vec>(0xc4)); Vec m = me->at<Vec>(0xc4); if (helper) { Teleport(helper, {m.x + x, m.y + y, m.z + z}, true); Log("  blink to helper %d at %.0f %.0f %.0f", Blink(p, helper), helper->at<Vec>(0xc4).x, helper->at<Vec>(0xc4).y, helper->at<Vec>(0xc4).z); } }
    else if (c == "cam") { Vec l = p->at<Vec>(0xc4); float d = x > 0 ? x : 350; for (int i = 0; i < 8; ++i) { float a = i * 0.785f + 0.4f; Vec q = {l.x + std::cos(a) * d, l.y + std::sin(a) * d, l.z + 30}; Vec h; if (!Clear({l.x, l.y, l.z + 40}, q) || !Trace(q, {q.x, q.y, q.z - 200}, &h, nullptr)) continue; if (Teleport(me, {q.x, q.y, h.z + 60}, false)) { me->at<Vec>(0x1b4) = Vec(); break; } } Face(l); }
    else if (c == "come") Log("  come %d", GoTo(p, me, x != 0));
    else if (c == "shoot") { UObject* ctl = ue::Get<UObject*>(p, "Controller"); UObject* a = NewObject(ue::Cls("DisSeqAct_AIShoot"), Controller()); ue::Set(a, "m_pShotTarget", grd ? grd : me); ue::Set(a, "m_iMaxNumShots", 2); Log("  shoot %d", ue::Call(ctl, "OnAIShoot", &a)); }
    else if (c == "slomo") { UObject* ch = ue::Get<UObject*>(Controller(), "CheatManager"); struct { float a, b; } q = {x, y}; Log("  slomo %d", ch && ue::Call(ch, "DisSlomoFull", &q)); }
    else if (c == "rats") Swarm(x ? p : me);
    else if (c == "rats3") { if (helper) Log("  swarm state %d since %.1f dur %.1f init %d groups %d spawner %p", helper->at<uint8_t>(0x290), helper->at<float>(0x294), helper->at<float>(0x298), helper->at<uint32_t>(0x28c) & 1, helper->at<TArray<void*>>(0x2d8).count, helper->at<void*>(0x288)); }
    else if (c == "summon") { UObject* t = LoadTweaks("L_Flooded_FAssassins_Script", "Pwn_Assassin_MTall_1.Pwn_Assassin_MTall_1"); Vec l = p->at<Vec>(0xc4); UObject* n = t ? SpawnNpc(t, {l.x + 120, l.y, l.z + 20}, Rot()) : nullptr; if (n) { ue::Set(n, "m_pCurFactionTweak", ue::Get<UObject*>(p, "m_pCurFactionTweak")); Befriend(n, p); } Log("  summon %s", n ? ue::Full(n).c_str() : "failed"); }
    else if (c == "info") { UObject* ctl = ue::Get<UObject*>(p, "Controller"); UObject* b = ctl ? ue::Get<UObject*>(ctl, "m_pAIBrain") : nullptr; Vec l = p->at<Vec>(0xc4); if (b) Log("  pro at %.0f %.0f %.0f brain flags %02x suspicion %d top enemy level %d rel %d, top level %d rel %d; nearest guard %s %.0f away fighting %d", l.x, l.y, l.z, b->at<uint8_t>(0x3c), b->at<uint8_t>(0x41), b->at<uint8_t>(0x42), b->at<uint8_t>(0x43), b->at<uint8_t>(0x44), b->at<uint8_t>(0x45), grd ? Tweak(grd).c_str() : "-", nd, grd ? Fighting(grd) : 0); }
    else if (c == "gotop") { if (!helper || !ue::Alive(helper) || ue::Class(helper) != "DisDLC06_TeleportDest") helper = SpawnActor("DisDLC06_TeleportDest", p->at<Vec>(0xc4)); Vec m = p->at<Vec>(0xc4), s; bool fl = Floor({m.x + x, m.y + y, m.z + z}, 200, 400, &s); if (helper && fl) { Teleport(helper, s, true); Log("  gotop %d floor %.0f %.0f %.0f helper %.0f %.0f %.0f", GoTo(p, helper, y != 0), s.x, s.y, s.z, helper->at<Vec>(0xc4).x, helper->at<Vec>(0xc4).y, helper->at<Vec>(0xc4).z); } else Log("  no floor"); }
    else if (c == "gotoe") { Refresh(); UObject* e = nullptr; float bd = 1e18f; for (UObject* o : B.errands) { float d = Len(o->at<Vec>(0xc4) - p->at<Vec>(0xc4)); if (d < bd) { bd = d; e = o; } } if (e) Log("  gotoe %d %s %.0f away at %.0f %.0f %.0f", GoTo(p, e, false), ue::Name(e).c_str(), bd, e->at<Vec>(0xc4).x, e->at<Vec>(0xc4).y, e->at<Vec>(0xc4).z); }
    else if (c == "tp") { Refresh(); UObject* e = nullptr; float bd = 1e18f; for (UObject* o : (x ? B.towers : B.errands)) { float d = Len(o->at<Vec>(0xc4) - p->at<Vec>(0xc4)); if (d < bd && !Done(o)) { bd = d; e = o; } } if (e) { if (x) if (UObject* rec = e->at<UObject*>(0x294)) e = rec; Vec l = e->at<Vec>(0xc4), s; if (!Floor({l.x + 250, l.y, l.z}, 150, 400, &s)) s = {l.x, l.y, l.z + 60}; B.goal = nullptr; Log("  tp %d to %s (%s) at %.0f %.0f %.0f", Teleport(p, s, true), ue::Name(e).c_str(), ue::Class(e).c_str(), l.x, l.y, l.z); } else Log("  none (%d errands, %d devices)", static_cast<int>(B.errands.size()), static_cast<int>(B.towers.size())); }
    else if (c == "cast") { std::string w; std::istringstream r(what.substr(what.find("cast") + 4)); r >> w; UObject* g = nullptr; float bd = 1e18f; for (UObject* n : Npcs()) if (n != p && Hostile(n)) { float d = Len(n->at<Vec>(0xc4) - p->at<Vec>(0xc4)); if (d < bd) { bd = d; g = n; } }
        if (w == "wind") WindBlast(); else if (w == "bend") BendTime(true); else if (w == "dark") DarkVision(); else if (w == "possess" && g) { B.goal = me; B.goalKind = 0; B.goalAt = Now() + 30; Possess(g, me); } else if (w == "summon" && g) Summon(g); else if (w == "pull" && g) Pull(g); else if (w == "swarm") Swarm(g ? g : me); Log("  cast %s (nearest soldier %.0f, his time dilation %.2f)", w.c_str(), bd, g ? ue::Get<float>(g, "CustomTimeDilation") : 0); }
    else if (c == "dil") { for (UObject* n : Npcs()) if (n != p && Hostile(n)) { Log("  soldier time dilation %.2f, yours %.2f", ue::Get<float>(n, "CustomTimeDilation"), ue::Get<float>(me, "CustomTimeDilation")); break; } }
    else if (c == "unplug") { for (UObject* t : B.towers) { UObject* rec = t->at<UObject*>(0x294); UObject* bat = rec ? rec->at<UObject*>(0x290) : nullptr; if (!bat) continue; if (x == 1) ue::Call(bat, "Detach", &rec); else if (x == 2) ue::Call(rec, "Detach", &bat); else if (x == 3) Damage(bat, 1000, p, "DisDamageType_Bullet", Vec()); else if (x == 5) { Teleport(p, rec->at<Vec>(0xc4) + Vec{120, 0, 40}, true); SwitchOff(t); } Log("  unplug %d %s: attached %d battery %p plug %p wall bits %x", static_cast<int>(x), ue::Name(t).c_str(), rec->at<uint32_t>(0x28c) & 1, rec->at<void*>(0x290), bat->at<void*>(0x42c), t->at<uint32_t>(0x2ac)); break; } }
    else if (c == "wall1") { static UObject* w; if (x) { Refresh(); for (UObject* t : B.towers) if (t->at<UObject*>(0x294) && t->at<UObject*>(0x294)->at<UObject*>(0x290)) w = t; } if (w) Log("  %s alive %d hidden %d collide %d deleteme %d flags %x bits %x  2a8 %x 2b0 %x", ue::Name(w).c_str(), ue::Alive(w), ue::Bool(w, "bHidden"), ue::Bool(w, "bCollideActors"), ue::Bool(w, "bDeleteMe"), w->flags[0], w->at<uint32_t>(0x2ac), w->at<uint32_t>(0x2a8), w->at<uint32_t>(0x2b0)); if (x && w) { UObject* bat = w->at<UObject*>(0x294)->at<UObject*>(0x290); Damage(bat, 1000, p, "DisDamageType_Bullet", Vec()); } }
    else if (c == "walls") { for (UObject* t : B.towers) { UObject* rec = t->at<UObject*>(0x294); Log("  %s hidden %d collide %d bits %x rec attached %d battery %p", ue::Name(t).c_str(), ue::Bool(t, "bHidden"), ue::Bool(t, "bCollideActors"), t->at<uint32_t>(0x2ac), rec ? rec->at<uint32_t>(0x28c) & 1 : -1, rec ? rec->at<void*>(0x290) : nullptr); } }
    else if (c == "objv") { for (UObject* ob : ue::All(ue::Cls("DishonoredObjective"))) { if (ob->flags[0] & 0x200) continue; auto& tasks = ob->at<TArray<UObject*>>(0x58); std::string s; for (int i = 0; i < tasks.count; ++i) { UObject* t = tasks.data[i]; if (!t) continue; auto& tg = t->at<TArray<uint8_t>>(0x68); s += " task state " + std::to_string(t->at<uint8_t>(0x5d)) + " targets " + std::to_string(tg.count); for (int k = 0; k < tg.count && k < 2; ++k) { UObject* a = *reinterpret_cast<UObject**>(tg.data + k * 0x24); s += std::string(" [") + (a ? ue::Class(a) + " " + ue::Name(a) : "null") + "]"; } } Log("  %s state %d optional %d '%s'%s", ue::Name(ob).c_str(), ob->at<uint8_t>(0x45), (ob->at<uint32_t>(0x48) >> 1) & 1, ue::A(ob->at<FString>(0x38)).c_str(), s.c_str()); } }
    else if (c == "marks") { Refresh(); for (auto& m : gMarks) Log("  marker %s %s '%s' %.0f away", ue::Class(m.first).c_str(), ue::Name(m.first).c_str(), m.second.c_str(), Len(m.first->at<Vec>(0xc4) - p->at<Vec>(0xc4))); }
    else if (c == "tpm") { Refresh(); if (!gMarks.empty()) { UObject* e = gMarks[static_cast<size_t>(x) % gMarks.size()].first; Vec l = e->at<Vec>(0xc4), s; if (!Floor({l.x + 300, l.y, l.z}, 150, 400, &s)) s = {l.x, l.y, l.z + 60}; B.goal = nullptr; Log("  tpm %d to %s", Teleport(p, s, true), ue::Name(e).c_str()); } }
    else if (c == "chaos") { auto& st = me->at<TArray<float>>(0xb70); UObject* gi = ue::Get<UObject*>(WorldInfo(), "Game"); std::string t; if (gi) for (int i = 0; i < 21; ++i) t += " " + std::to_string(gi->at<int>(0x15dc + i * 4));
        if (x >= 0 && y != 0 && st.count > 30) st.data[static_cast<int>(x)] = z;
        if (st.count > 31) Log("  stats %d: kills %.0f score %.1f level %.1f hostile kills %.0f asleep %.0f civilians %.0f / %.0f; thresholds%s; engine %d game %s", st.count, st.data[0], st.data[26], st.data[27], st.data[28], st.data[29], st.data[30], st.data[31], t.c_str(), ue::First(ue::Cls("DishonoredEngine"))->at<int>(0x710), gi ? ue::Class(gi).c_str() : "none"); else Log("  stats %d", st.count); }
    else if (c == "stats") { auto& st = me->at<TArray<float>>(0xb70); std::string t; for (int i = 0; i < st.count; ++i) t += " " + std::to_string(i) + ":" + std::to_string(static_cast<int>(st.data[i] * 10)); Log("  all%s", t.c_str()); }
    else if (c == "dark") { UObject* dm = me->at<UObject*>(0xa94); UObject* gi = ue::Get<UObject*>(WorldInfo(), "Game"); int before = dm ? dm->at<int>(0x38) : -1;
        if (x) { UObject* ch = ue::Get<UObject*>(Controller(), "CheatManager"); int v = static_cast<int>(x); if (ch) ue::Call(ch, "AddDarkness", &v); }
        Log("  darkness %d -> %d (manager %s), mission index %d, engine chaos %d", before, dm ? dm->at<int>(0x38) : -1, dm ? ue::Name(dm).c_str() : "none", gi ? gi->at<int>(0x448) : -9, ue::First(ue::Cls("DishonoredEngine"))->at<int>(0x710));
        for (UObject* t : ue::All(ue::Cls("DisTweaks_PlayerPawn"))) { auto& lv = t->at<TArray<int>>(0x2c4); std::string s; for (int i = 0; i < lv.count && i < 12; ++i) s += " " + std::to_string(lv.data[i]); Log("  %s levels%s deeds %d", ue::Full(t).c_str(), s.c_str(), t->at<TArray<uint8_t>>(0x2b8).count); } }
    else if (c == "hit") { UObject* g = nullptr; float bd = 1e18f; for (UObject* n : Npcs()) if (n != p && Hostile(n) && Health(n) > 0) { float d = Len(n->at<Vec>(0xc4) - p->at<Vec>(0xc4)); if (d < bd) { bd = d; g = n; } } if (g) { int h0 = Health(g); Damage(g, 100000, p, "DisDamageType_Assassination", Vec()); Log("  his blow on %s: health %d -> %d", Tweak(g).c_str(), h0, Health(g)); } }
    else if (c == "blows") { gBlows = x != 0; Log("  blows %d", gBlows); }
    else if (c == "picks") { Refresh(); auto& ht = Player()->at<TArray<UObject*>>(0x122c); Log("  heart targets %d", ht.count); for (int i = 0; i < ht.count; ++i) { UObject* o = ht.data[i]; if (!o) continue; UObject* tw = o->at<UObject*>(0x3b8); Log("  %s %s tweaks %s live %d listed %d", ue::Class(o).c_str(), ue::Full(o).c_str(), tw ? ue::Full(tw).c_str() : "none", Live(o), std::find(B.errands.begin(), B.errands.end(), o) != B.errands.end()); } }
    else if (c == "tpn") { Refresh(); std::string w; std::istringstream r(what.substr(what.find("tpn") + 3)); r >> w; for (UObject* e : B.errands) { std::string cn = ue::Class(e); UObject* tw = e; if (cn == "DisWhaleBoneCharm" || cn == "DisElixirHealth" || cn == "DisElixirMana" || Done(e)) continue; Vec l = e->at<Vec>(0xc4), s; if (!Floor({l.x + 150, l.y, l.z}, 150, 400, &s)) s = {l.x, l.y, l.z + 60}; B.goal = nullptr; Log("  tpn %d to %s (%s)", Teleport(p, s, true), ue::Name(e).c_str(), ue::Name(tw).c_str()); break; } }
    else if (c == "tw1") { static UObject* w; if (x) { Refresh(); for (UObject* t : B.towers) if (ue::Class(t) == "DisDefenceTower") w = t; } if (w) { UObject* rec = w->at<UObject*>(0x294); UObject* bat = rec ? rec->at<UObject*>(0x290) : nullptr; Log("  %s state %d charge %.2f statepct %.2f bits %x hidden %d receptacle %s tank %s attached %d", ue::Name(w).c_str(), w->at<uint8_t>(0x264), w->at<float>(0x25c), w->at<float>(0x260), w->at<uint32_t>(0x258), ue::Bool(w, "bHidden"), rec ? ue::Name(rec).c_str() : "none", bat ? ue::Name(bat).c_str() : "none", rec ? rec->at<uint32_t>(0x28c) & 1 : -1); if (x == 2 && bat) Damage(bat, 1000, p, "DisDamageType_Bullet", Vec()); if (x == 3) { Teleport(p, (rec ? rec : w)->at<Vec>(0xc4) + Vec{130, 0, 40}, true); SwitchOff(w); } } else Log("  no tower"); }
    else if (c == "ghost") { gGhost = x != 0; Log("  ghost %d", gGhost); }
    else if (c == "stat") { Vec l = p->at<Vec>(0xc4); Log("  pro %.0f %.0f %.0f hp %d/%d mana %.0f/%d alert %d seen %.2f rel %d fighting %d goal %s kind %d dist %.0f perch %d elixirs %d/%d darts %d runes %d charms %d sleeps %d", l.x, l.y, l.z, S.proHp, B.hpMax, B.mana, B.manaMax, B.alert, B.seen, B.rel, Fighting(p), B.goal ? (B.goal == me ? "you" : ue::Name(B.goal).c_str()) : "-", B.goalKind, B.goal ? Len(B.goal->at<Vec>(0xc4) - l) : 0, B.onPerch, B.elixH, B.elixM, B.darts, B.runes, B.charms, B.sleeps); Log("  chaos %d path %d kills %d non-lethal %d darkness %d", gChaos, gPath, B.kills, B.sleeps, me->at<UObject*>(0xa94) ? me->at<UObject*>(0xa94)->at<int>(0x38) : -1); }
    else if (c == "mana") B.mana = x;
    else if (c == "hp") S.proHp = static_cast<int>(x);
    else if (c == "where") { Vec l = p->at<Vec>(0xc4); Log("  pro at %.0f %.0f %.0f phys %d fighting %d hp %d", l.x, l.y, l.z, p->at<uint8_t>(0x104), Fighting(p), S.proHp); }
}
std::string SandboxMessage() { return !S.msg.empty() && Now() < S.msgUntil ? S.msg : std::string(); }
}
