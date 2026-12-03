// Spawning of computer-controlled characters from the game's own pawn tweaks, also ones that live in another mission's package.
#include "mod.h"
#include <cmath>
namespace mod {
static void* World() { return *reinterpret_cast<void**>(0x143d878); }
UObject* LoadPackage(const char* name) {
    return reinterpret_cast<UObject*(__cdecl*)(UObject*, const wchar_t*, uint32_t)>(0x4a9640)(nullptr, ue::W(name).c_str(), 0);
}
// Objects of a foreign mission package are only kept while something refers to them: keep tweaks alive through the root flag.
UObject* LoadTweaks(const char* package, const char* path) {
    UObject* o = ue::Find(path);
    if (!o && package && *package) { LoadPackage(package); o = ue::Find(path); }
    if (o) o->flags[0] |= 0x4000;
    return o;
}
UObject* SpawnNpc(UObject* tweaks, Vec loc, Rot rot) {
    if (!tweaks) return nullptr;
    UObject* p = reinterpret_cast<UObject*(__thiscall*)(UObject*, UObject*, UObject*, FName, Vec*, Rot*, UObject*, int, int, int, int, int)>(0xb71780)(tweaks, nullptr, ue::Default("DishonoredSpawner"), FName(), &loc, &rot, nullptr, 1, 0, 0, 0, 0);
    if (!p) return nullptr;
    if (!ue::Get<UObject*>(p, "Controller")) {
        UObject* cls = reinterpret_cast<UObject*(__cdecl*)()>(0xa62260)();
        UObject* c = reinterpret_cast<UObject*(__thiscall*)(void*, UObject*, FName, Vec*, Rot*, int, int, int, int, int, int, int, int)>(0x656d90)(World(), cls, FName(), &loc, &rot, 0, 0, 0, 0, 0, 0, 0, 0);
        if (c) reinterpret_cast<void(__thiscall*)(UObject*, UObject*)>(c->vt[0x3bc / 4])(c, p);
        if (c && ue::IsA(c, ue::Cls("DishonoredNPCController")) && !ue::Get<UObject*>(c, "m_pAIBrain"))
            reinterpret_cast<void(__thiscall*)(UObject*, UObject*, int)>(0xb62ec0)(c, ue::Get<UObject*>(tweaks, "m_pBrainTweak"), 0);
        Log("npc %s controller %s", ue::Name(p).c_str(), ue::Full(c).c_str());
    }
    return p;
}

int Health(UObject* p) { return p->at<int>(0x344); }
std::vector<UObject*> Npcs(bool alive) {  // the world's own pawn list: cheap enough for every frame
    std::vector<UObject*> v; UObject* pc = Controller(); UObject* w = pc ? ue::Get<UObject*>(pc, "WorldInfo") : nullptr; if (!w) return v;
    static UObject* cls; if (!cls) cls = ue::Cls("DishonoredNPCPawn");
    static int next = ue::Off(ue::Cls("Pawn"), "NextPawn");
    int guard = 0; for (UObject* p = ue::Get<UObject*>(w, "PawnList"); p && ++guard < 2000; p = p->at<UObject*>(next)) if (ue::IsA(p, cls) && (!alive || (Health(p) > 0 && !ue::Bool(p, "m_bPlayedDying")))) v.push_back(p);
    return v;
}
bool Hostile(UObject* npc) {
    UObject* t = ue::Get<UObject*>(npc, "m_pPawnTweaks"); std::string n = ue::Name(t); for (char& c : n) c = static_cast<char>(tolower(c));
    for (const char* s : {"guard", "overseer", "thug", "assassin", "tallboy", "torturer", "executioner", "witch", "butcher", "eel", "hatter", "geezer", "daud", "prison", "elite", "assn"}) if (n.find(s) != std::string::npos) return n.find("dead") == std::string::npos && n.find("eaten") == std::string::npos;
    UObject* f = ue::Get<UObject*>(npc, "m_pCurFactionTweak"); n = ue::Name(f); for (char& c : n) c = static_cast<char>(tolower(c));
    return n.find("guard") != std::string::npos || n.find("overseer") != std::string::npos || n.find("thug") != std::string::npos;
}
static UObject* Action(const char* cls) {  // one action object per use: the AI keeps latent ones while it carries them out
    UObject* a = NewObject(ue::Cls(cls), Controller()); return a;
}
static UObject* Ctrl(UObject* npc, const char* fn) { UObject* c = npc ? ue::Get<UObject*>(npc, "Controller") : nullptr; return c && ue::Func(c->cls, fn) && ue::Get<UObject*>(c, "m_pAIBrain") ? c : nullptr; }
bool GoTo(UObject* npc, UObject* to, bool run) {
    UObject* c = Ctrl(npc, "OnAIGoToActor"); if (!c || !to) return false;
    UObject* a = Action("DisSeqAct_AIGoToActor"); if (!a) return false;
    ue::SetBool(a, "m_bInterruptable", true); ue::SetBool(a, "m_bTrackMovingTarget", true); ue::Set(a, "m_pDestinationActor", to); ue::Set<uint8_t>(a, "m_DesiredMovementSpeed", run);
    ue::Call(c, "OnAIGoToActor", &a); return true;
}
bool Blink(UObject* npc, UObject* to) {
    if (!npc || !to || !ue::Func(npc->cls, "OnNPCDoTeleportSpell")) return false;
    UObject* a = Action("DisSeqAct_NPCDoTeleportSpell"); if (!a) return false;
    ue::Set(a, "m_pDestinationActor", to); ue::Set(a, "m_fReappearanceDelay", 0.25f); ue::Call(npc, "OnNPCDoTeleportSpell", &a); return true;
}
void Notice(UObject* npc, UObject* target) {
    UObject* c = Ctrl(npc, "OnAIPsychicAttention"); if (!c) return;
    UObject* a = Action("DisSeqAct_AIPsychicAttention"); ue::Set(a, "m_pPsychicAttentionOnMe", target); ue::Call(c, "OnAIPsychicAttention", &a);
}
void Disposition(UObject* npc, UObject* target, uint8_t d) {  // 0 neutral, 1 ally, 2 enemy, both ways
    if (!npc || !target || !ue::Func(npc->cls, "OnSetDisposition")) return;
    UObject* a = Action("DisSeqAct_SetDisposition"); if (!a) return;
    ue::Set<uint8_t>(a, "m_SetDispositionKismetInput", 0); ue::Set<uint8_t>(a, "m_Disposition", d); ue::SetBool(a, "m_bReciprocate", true);
    auto* r = ue::Field<TArray<UObject*>>(a, "m_Recipients"); UObject* one[1] = {target}; r->data = one; r->count = r->max = 1;
    ue::Call(npc, "OnSetDisposition", &a); r->data = nullptr; r->count = r->max = 0;
}
void Forget(UObject* npc, UObject* whom) {  // drops what the character knows about someone
    UObject* c = Ctrl(npc, "OnAIClearAttention"); if (!c) return; UObject* a = Action("DisSeqAct_AIClearAttention"); if (!a) return;
    auto* r = ue::Field<TArray<UObject*>>(a, "m_ClearAttentionForUs"); UObject* one[1] = {whom}; r->data = one; r->count = r->max = 1; ue::Set(a, "m_fForHowLong", 1.f);
    ue::Call(c, "OnAIClearAttention", &a); r->data = nullptr; r->count = r->max = 0;
}
void Attack(UObject* npc, UObject* target) { Disposition(npc, target, 2); }
void Befriend(UObject* npc, UObject* target) { Disposition(npc, target, 1); }
bool Fighting(UObject* npc) { UObject* c = npc ? ue::Get<UObject*>(npc, "Controller") : nullptr; UObject* b = c ? ue::Get<UObject*>(c, "m_pAIBrain") : nullptr; return b && (b->at<uint8_t>(0x3c) & 1); }
// --- engine helpers for the protagonist's brain ---
UObject* WorldInfo() { UObject* pc = Controller(); return pc ? ue::Get<UObject*>(pc, "WorldInfo") : nullptr; }
UObject* SpawnActor(const char* cls, Vec at) {
    struct { UObject* c; UObject* owner; FName tag; Vec loc; Rot rot; UObject* tmpl; int noFail; UObject* ret; } p = {ue::Cls(cls), nullptr, FName(), at, Rot(), nullptr, 1, nullptr};
    if (!p.c || !Controller()) return nullptr; ue::Call(Controller(), "Spawn", &p); return p.ret;
}
// World geometry between two points: false when nothing is hit.
// UWorld::SingleLineCheck (0x64ef30) against the level's geometry only (flags 0x2086, what Actor.Trace uses without actors).
bool Trace(Vec from, Vec to, Vec* hit, Vec* normal) {
    struct Check { void* next; UObject* actor; Vec loc, nrm; float time; int item; int rest[10]; } h = {}; h.time = 1; h.item = -1; h.rest[7] = -1;
    void* world = World(); UObject* src = Controller(); if (!world || !src) return false; Vec ext;
    reinterpret_cast<int(__thiscall*)(void*, Check*, UObject*, Vec*, Vec*, uint32_t, Vec*, void*)>(0x64ef30)(world, &h, src, &to, &from, 0x2086, &ext, nullptr);
    if (!h.actor) return false;
    if (hit) *hit = h.loc; if (normal) *normal = h.nrm; return true;
}
bool Clear(Vec a, Vec b) { return !Trace(a, b, nullptr, nullptr); }
// life: seconds after which the effect is switched off again (the hand and marker effects loop); 3 when not given.
void Fx(UObject* particles, Vec at, float life) {
    static std::vector<std::pair<UObject*, double>> timed;
    for (size_t i = 0; i < timed.size();) if (Now() > timed[i].second) { UObject* c = timed[i].first; static UObject* pc; if (!pc) pc = ue::Cls("ParticleSystemComponent"); if (ue::Alive(c) && ue::IsA(c, pc)) { ue::Call(c, "DeactivateSystem"); ue::Call(c, "KillParticlesForced"); } timed.erase(timed.begin() + i); } else ++i;
    UObject* w = WorldInfo(); UObject* pool = w ? ue::Get<UObject*>(w, "MyEmitterPool") : nullptr; if (!pool || !particles) return;
    struct { UObject* t; Vec loc; Rot rot; UObject* attach; int inherit; UObject* ret; } p = {particles, at, Rot(), nullptr, 0, nullptr}; ue::Call(pool, "SpawnEmitter", &p);
    if (p.ret) timed.push_back({p.ret, Now() + (life > 0 ? life : 3)});  // none of these effects outlives its cast
}
void Sound(UObject* actor, UObject* akEvent) { if (actor && akEvent) ue::Call(actor, "PostAkEvent", &akEvent); }
void Damage(UObject* victim, int dmg, UObject* by, const char* type, Vec momentum) {
    struct { int dmg; UObject* by; Vec loc, mom; UObject* type; int hit[7]; UObject* causer; } p = {}; p.dmg = dmg; p.by = by ? ue::Get<UObject*>(by, "Controller") : nullptr; p.loc = victim->at<Vec>(0xc4); p.mom = momentum;
    p.type = ue::Cls(type); if (!p.type) p.type = ue::Cls("DamageType"); p.causer = by; ue::Call(victim, "TakeDamage", &p);
}
Vec Facing(UObject* a) { float y = a->at<Rot>(0xd0).yaw * 3.14159265f / 32768; return {std::cos(y), std::sin(y), 0}; }
// The whalers' and Corvo's own teleport spell: its vanishing and arriving effects and sounds, around a move to any spot (rooftops are off the walkable mesh).
bool BlinkTo(UObject* npc, Vec to) {
    static UObject* tw; if (!tw) tw = ue::Find("DishonoredGame.Default__DisTweaks_NPCAssassinHand.pNPCSpecific.pNPCTeleportSpell");
    Vec from = npc->at<Vec>(0xc4);
    if (tw) { Fx(tw->at<UObject*>(0xc4), from); Sound(npc, tw->at<UObject*>(0xe4)); }
    if (!Teleport(npc, to, false)) return false;
    npc->at<Vec>(0x1b4) = Vec();
    if (tw) { Fx(tw->at<UObject*>(0xd4), npc->at<Vec>(0xc4)); Sound(npc, tw->at<UObject*>(0xe8)); }
    return true;
}
}
