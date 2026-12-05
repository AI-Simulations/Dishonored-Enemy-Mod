#pragma once
#include "ue.h"
namespace mod {
struct Setting { const char *key, *label; std::vector<const char*> names; int value; };
enum Id { kRole, kRespawns, kDistance, kDelay, kGear, kPowers, kHealth, kProWho, kProLives, kProHealth, kProSkill, kProHunt, kGod, kMana, kAmmo, kNoTarget, kConsole, kCount };
extern Setting gSet[kCount];
// The computer protagonist's powers: this game's own rows, kept apart from the table both games share.
enum Pow { kPowPreset, kCBlink, kCDark, kCBend, kCPossess, kCSwarm, kCWind, kDBlink, kDGaze, kDSummon, kDPull, kDBend, kChaos, kPath, kPowCount };
extern Setting gPow[kPowCount];
void PowerPreset(int preset);  // 0 all, 1 none, 2 campaign default
// Your Weapons / Your Powers set to Custom: the human's own loadout, item by item, in both modes.
enum Mine { kWSword, kWPistol, kWCrossbow, kWSleep, kWFire, kWExplosive, kWGrenade, kWSticky, kWRazor, kWBolt, kWArcMine, kWStunMine, kWChoke,
    kCPBlink, kCPDark, kCPBend, kCPPossess, kCPSwarm, kCPWind, kCPVitality, kCPShadow, kCPAgility, kCPBlood,
    kDPBlink, kDPGaze, kDPSummon, kDPPull, kDPBend, kDPArcane, kDPVitality, kDPShadow, kDPAgility, kDPBlood, kMineCount };
enum Preset { kAsEnemy, kAsCampaign, kNone, kAll, kCustom };  // the values of Your Weapons and Your Powers
extern Setting gMine[kMineCount];
bool MineApplies(int i, bool enemy, int hero);  // hero 0 Corvo, 1 Daud, -1 not known yet
extern int gTrace;
// main.cpp
UObject* Player();      // the human's pawn, null in menus
UObject* Controller();
std::string Map();
bool InGame();
HWND Window();
double Now();           // seconds of real time
void Detach();
void LoadSettings(); void SaveSettings();
bool Teleport(UObject* actor, Vec where, bool force);  // force: even when the engine finds the spot blocked
UObject* NewObject(UObject* cls, UObject* outer);
// npc.cpp
UObject* LoadTweaks(const char* package, const char* path);
UObject* LoadPackage(const char* name);
UObject* SpawnNpc(UObject* tweaks, Vec loc, Rot rot);
std::vector<UObject*> Npcs(bool alive = true);
bool Hostile(UObject* npc);  // a fighter: guard, thug, overseer, assassin...
int Health(UObject* pawn);
bool GoTo(UObject* npc, UObject* destination, bool run);
bool Blink(UObject* npc, UObject* destination);
void Notice(UObject* npc, UObject* target);   // makes a character aware of someone
void Attack(UObject* npc, UObject* target);
void Forget(UObject* npc, UObject* whom);
void Befriend(UObject* npc, UObject* target);  // allies of each other, and calm towards him   // enemies of each other from now on
bool Fighting(UObject* npc);
UObject* WorldInfo();
UObject* SpawnActor(const char* cls, Vec at);
bool Trace(Vec from, Vec to, Vec* hit, Vec* normal);  // world geometry between two points
bool Clear(Vec a, Vec b);                             // nothing in between
void Fx(UObject* particles, Vec at, float life = 0);
void Sound(UObject* actor, UObject* akEvent);
void Damage(UObject* victim, int dmg, UObject* by, const char* type, Vec momentum);
Vec Facing(UObject* actor);
bool BlinkTo(UObject* npc, Vec to);                   // with the teleport spell's effects, to any spot
void Disposition(UObject* npc, UObject* target, uint8_t d);  // 0 neutral, 1 ally, 2 enemy, both ways
// console.cpp
void Exec(const std::string& line);
void Print(const char* fmt, ...);
bool ConsoleOpen();
void ConsoleGfx();
void NoteMovie(UObject* movie);  // keeps the console text field in the front Scaleform movie
bool ConsoleKey(UINT msg, WPARAM w, LPARAM l);  // true: the game must not see the message
// cheats.cpp
bool Cheat(const std::vector<std::string>& a);
void CheatTick(float dt);
bool OnDamage(UObject* pawn, int* damage, UObject* instigator);  // true: no damage at all
void HookTimeScale();  // the console's timescale scales the world's time dilation the game sets every tick
const char* const* CheatNames();
void SetAmmo(UObject* pawn, int type, int count);  // count < 0: as many as fit
void AddPower(const char* name, int level);
void Powers(bool all);
std::vector<std::string> PowerNames();
void GivePowers(int preset, bool daud);  // kNone, kAll or kCustom
void GiveWeapons(int preset, bool daud);
void LoadoutApplied();  // the game just gave its own mission loadout: yours again on top
// sandbox.cpp
void SandboxTick(float dt);
std::string SandboxMessage();  // the line to show right now, empty when none
bool SandboxDeath(UObject* pawn);
void SandboxRestart();
UObject* SandboxProtagonist();  // the computer-controlled Corvo or Daud, when there is one
void SandboxDamage(UObject* pawn, int* damage, UObject* instigator);
std::string SandboxStatus();
void SandboxTest(const std::string& what);  // test channel only
int LevelRoles();               // bit r set: a living enemy of Play As value r is in the level
// menu.cpp
bool MenuEvent(UObject* o, const std::string& fn, void* parms);  // true: swallow
void MenuInit();
void MenuTest(const std::string& what, int a, float b);
void MenuTick();
}
namespace test { void Attach(); void Tick(); bool On(); }
