// The sandbox mod itself: settings, console commands, cheats, play-as-the-enemy rules, options rows.
#pragma once
#include "eng.h"
#include <functional>
namespace mod {
struct Setting { const char *key, *label; std::vector<const char*> names; int value; };
// Same settings, keys and order as the Dishonored 1 build (d1/mod.h).
enum Id { kRole, kRespawns, kDistance, kDelay, kGear, kPowers, kHealth, kProWho, kProLives, kProHealth, kProSkill, kProHunt, kGod, kMana, kAmmo, kNoTarget, kConsole, kCount };
extern Setting gSet[kCount];
extern Setting gPower[];            // main.cpp: the rows of these two games only (not shared with Dishonored 1): [0] the powers preset, [1 + power] a power, then kRowChaos and kRowEnding
int PowerLevel(int power);          // 0 off; 1, 2: the level picked in its row
int PowerOwner();                   // whose power rows are shown: 0 Emily, 1 Corvo, 2 Billie
std::vector<Setting*> Rows(bool all = false); bool IsRoleRow(const Setting* s); unsigned SandboxRoles(); std::string SandboxOthers(); std::string MapKey(); void PendingMission(int mission, const char* start = ""); unsigned RoleMask(); int SetItem(const std::string& part, int quantity);       // every row of the Options screen and the setup step
void RowChanged(Setting* s);        // a row was changed on a screen
// main.cpp
void Init();                       // called once from DllMain after the exe has been recognised
void LoadSettings(); void SaveSettings();
double Now();                      // seconds of real time
std::string PerfText();
void Took(int part, double from);   // adds the time since from to a part of PerfText            // frame time of the game and of the mod's parts since the last call
const char* ProtagonistName();     // "Emily", "Corvo" or "Billie"
// console.cpp
void Print(const char* fmt, ...);  // a line in the game's console
void ConsoleInit();                // registers the commands
void ConsoleTick();                // opens and closes the console on F1, Shift+Enter, Insert and the key left of 1
bool ConsoleOpen();
void Hud(const std::string& text, float seconds);   // a message on the game's HUD
int HudCalls();
void ConsoleToggle();
void ConsoleClear();
void Exec(const std::string& line);
// cheats.cpp
bool Cheat(const std::vector<std::string>& a);
bool SpawnAllowed(const std::string& def);   // "spawn <def path>" refuses defs that crash outside their power or level
void CheatTick(float dt);
const char* const* CheatNames(); const char* const* TestNames();
// npc.cpp: the game's characters and factions
struct Npc { void* ent; int id; };                 // id: spawn id, checked before every use (entities come and go)
void* Resolve(int spawnId);                        // null when that entity is gone
int IdOf(void* ent);
std::vector<void*> Npcs(bool alive = true);        // arkNPC entities with a health component
void* HealthOf(void* ent);
float Health(void* ent); float MaxHealth(void* ent);
void SetHealth(void* ent, float h);
int FactionCount(); const char* FactionName(int i); int FactionByName(const char* part);
int FactionOf(void* ent); void SetFaction(void* ent, int idx);
int Relation(int from, int to, bool initial = false);   // 0 friend, 1 neutral, 2 enemy, -1 unknown
void SetRelation(int from, int to, int rel);
int ProtagonistFaction();
bool Hostile(void* npc);                           // on a side that fights the protagonist
void SandboxBrainPause(double seconds);   // test: her brain leaves her alone for a while
bool NavPoint(void* ent, const eng::Vec3& at, eng::Vec3& out);   // the navmesh under a place
int WalkTo(void* ent, const eng::Vec3* to, int oldRequest); extern int gWalkPriority, gWalkSpeed;   // the game's navigation walks the character there
void Damage(void* ent, float points); bool StruckByMod(int spawnId); extern bool gNoCredit;   // a death within 5 s of the mod's blow is the protagonist's kill
void Remove(void* ent);
bool Knock(void* npc);                              // puts a character to sleep (a choke); false when the game gives no way
void Teleport(eng::Vec3 at, float yaw, float pitch);     // the player
void TeleportEnt(void* ent, eng::Vec3 at, float yaw);
float ViewYaw(); float ViewPitch(); eng::Vec3 ViewOrigin(); bool KeepDetailed(void* e);
void* SpawnNpc(const char* def, eng::Vec3 at, float yaw, void* donor = nullptr, const char* take = "", const char* drop = "", void* extraDecl = nullptr);   // donor, take, drop, extraDecl: see Graft
void* FactionDecl(int idx);                        // null when the mission has none for that faction
void* SpawnLike(void* like, eng::Vec3 at, float yaw);
bool Dormant(void* ent);                          // made, not woken up yet
void SpawnTick();
void Graft(void* ent, void* donor, const std::string& take, const std::string& drop, void* extraDecl = nullptr);
std::string Lower(std::string s);
// pro.cpp: what the computer's protagonist can do as a player would
enum Power { kFarReach, kDomino, kDoppelganger, kMesmerize, kShadowWalk, kBlink, kPossession, kBendTime, kWindblast, kSwarm, kDisplace, kForesight, kSemblance, kPowerCount };
enum { kRowChaos = kPowerCount + 1, kRowEnding, kRowPage, kRowCount };
enum GoalKind { kGoalNone, kGoalObjective, kGoalSide, kGoalRune, kGoalCharm, kGoalElixir, kGoalLoot };
struct Goal { int kind = 0; eng::Vec3 at{}; int ent = 0, key = 0; std::string name; };
struct ProState {
    bool corvo = false; std::string name, markerDef, mesmerizeDef, swarmDef, windDef = "models/powers/windblast/windblast_object.def"; /* the game's own blast (its rings were seen, d2b_wind1); the two other defs spawned without showing anything and stay off */ float mana = 0, max = 0, regenTo = 0, reach = 12; double regenAt = 0, nextCast = 0, reachUntil = 0, lastHopAt = 0, nextUse[kPowerCount] = {};
    int manaElixirs = 0, healthElixirs = 0, rewireTools = 0, runes = 0, charms = 0, coins = 0, objectives = 0, sideDone = 0, casts = 0, taken = 0, rewired = 0, opened = 0, hops = 0, native = 0, forced = 0, used[kPowerCount] = {};
    eng::Vec3 lastHop{}; std::vector<int> visited, doors; };
extern ProState gPro;
const char* PowerName(int power); bool ProHas(int power); bool ProCan(int power);
void ProReset(void* pro, bool corvo); void ProForget(); void ProEnd();
bool ProSpend(void* pro, int power); bool ProDrink(void* pro, float& pool, float max);
bool ProHop(void* pro, eng::Vec3 to, float yaw, const char* why);       // her travel power: Far Reach, Blink or Displace
void ProPowers(void* pro, void* prey, float d, int style, bool sneaking, float healthPart);
void ProTick(void* pro, int proFaction);
std::vector<Goal> ProMarkers(); std::vector<Goal> ProLoot();
Goal ProGoal(eng::Vec3 from, bool sideToo, int keep); void ProReached(void* pro, const Goal& g);
bool ProNearDevice(eng::Vec3 at, float within);
bool ProUnseen(); bool ProDisguised(); bool ProBending(); int ProSummoned();
void ProDamaged(void* healthComponent, float points);
std::string ProStatus(); void ProTest(const std::vector<std::string>& a);
// sandbox.cpp
bool ProGround(eng::Vec3 near_, float within, eng::Vec3& out);         // a place somebody has stood on near that point
void* SandboxDouble(eng::Vec3 at); void SandboxKeepPower(bool on);
bool SandboxLowChaos();                                           // how the protagonist plays this mission: without killing
float SandboxHealth(void* healthComponent, float cur, float h);   // the sandbox's say in a health change
void* SandboxProtagonist();
void SandboxProtagonistDef(const std::string& def);
std::string ItemStem(const std::string& declName); bool IsAmmo(const std::string& stem);
void EachItem(const std::function<void(const std::string& name, int& quantity, int most)>& fn);
void SandboxTick(float dt);
void SandboxRestart();
bool SandboxWatch();
std::string SandboxStatus();
// menu.cpp
std::vector<Setting*> LoadoutRows(int kind); void LoadoutApply(); void LoadoutTick(); bool IsPageRow(const Setting* s);   // loadout.cpp, main.cpp
void MenuInit();
void MenuTick();
}
namespace probe { void Tick(); void Guard(); void WatchWrite(void* addr); void FindText(const char* text, int span); }
