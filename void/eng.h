// Shared base of the Dishonored 2 / Death of the Outsider mod (Void engine, x64).
#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
namespace eng {
enum Game { kNone, kD2, kDoto };
extern Game gGame;
extern uintptr_t gBase;
void Log(const char* fmt, ...);
bool Identify();                       // false: unknown exe, the mod stays off
inline uintptr_t Rva(uintptr_t r) { return gBase + r; }
template <class T> inline T& At(void* p, size_t off) { return *reinterpret_cast<T*>(static_cast<char*>(p) + off); }
bool Readable(const void* p, size_t n);
extern bool gFastRead;                 // Readable remembers readable regions for a frame (test runs can switch it off)
HWND Window();
// Runs fn on the thread that owns the game window (the engine's main thread) and waits for it.
uintptr_t OnMain(uintptr_t (*fn)(void*), void* arg);
std::string TestDir();                 // empty outside test runs
// --- engine.cpp ---
const std::string& Rtti(const void* obj);   // class name of a C++ object of the game, "" when it is none
bool Patch(void* at, const void* bytes, size_t n);
bool EngineInit();                     // resolves and verifies addresses; false: leave the game alone
void Exec(const char* text);           // runs console text now (main thread only)
using PrintFn = void (*)(const char* line);
void CapturePrints(PrintFn fn);        // engine console output goes to fn (null: off); used by the test channel
void ConsolePrints(PrintFn fn);        // the same for the mod's console
bool OnMainThread();
template <class R, class... A> inline R VCall(void* obj, int slot, A... a) { return reinterpret_cast<R (*)(void*, A...)>((*static_cast<uintptr_t**>(obj))[slot])(obj, a...); }
struct SysEvent { int type, key, down, pad; void* ptr; };   // type 1: key (DirectInput scan code), 2: console text
void InjectKey(int key, bool down);    // test channel: a key press as if it came from the keyboard
extern bool (*gKeyFilter)(SysEvent* e); // sees every event the engine takes from its queue; may change it
extern void (*gFrame)();               // called once per game frame on the main thread
extern volatile long gFrames;
uintptr_t Sym(const char* name);       // address of a known engine function or object, 0 when unknown
#define X(n, a, b) n,
enum OffId {
#include "offsets.inc"
    kOffCount };
#undef X
uintptr_t* Vtable(const char* cls);    // main vtable of an engine class (found through RTTI), null when missing
int Off(OffId id);                     // member offset in this game, -1 when the game has no such member
struct List { void* data; uint32_t num, cap; int Num() const { return static_cast<int>(num & 0xffffff); } template <class T> T& at(int i) { return static_cast<T*>(data)[i]; } };
struct Vec3 { float x, y, z; };
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Len(Vec3 v);
// The engine's global game pointer is only set while the engine is inside a game call: set it around calls into the game.
struct GameScope { GameScope(); ~GameScope(); void* old; };
void* GameLocal();
Vec3 Origin(void* ent);                // where the entity is now
float Yaw(void* ent);                  // degrees
void* EntityDef(const char* name);     // idDeclEntityDef of that name, null when the game has none
void* Spawn(void* def, Vec3 at, float yaw, const char* name, void (*edit)(void* entity) = nullptr);   // a new, living entity from the def, null on failure
bool PatchImport(const char* dll, const char* name, void* fn, void** old);   // replaces one import of the exe
float TimeScale(); bool SetTimeScale(float s);   // speed of the whole game (its clock), 1 normal
void* Detour(uintptr_t at, void* mine, int len);   // jump at a function's start (len: whole position-independent instructions, 14 bytes or more); returns the way to call the original
int Relationship(void* from, void* to, bool game);   // how from sees to (0 friend, 1 neutral, 2 enemy, 3 none); game: without No Target
extern void* volatile gFriendOfAll;   // No Target: every other entity sees this one (the player) as a friend; null: the game's own answer
extern float (*gHealthFilter)(void* healthComponent, float newHealth);   // sees every health change; returns the health to set (any thread)
void* Player();                        // the human's entity, null in menus
std::string GameStates();              // the game's screen states (arkGameLogicManager stack), bottom first: "InGame Cinematic", "" when unknown
bool SkipCinematic();                  // gives the game's own "skip" to the cinematic on screen when it can be skipped now; true when it did
int CinematicState(void* player);      // the player's arkPlayerCinematicController state (0: none), -1 when unknown
bool DoubleWithoutPower(bool on);      // Dishonored 2: lets the power's double live as a character of the sandbox; false when it cannot
std::vector<void*> Entities();
const char* EntName(void* ent);        // "" when unknown
const char* DefName(void* ent);        // name of its entityDef
void* Component(void* ent, const char* cls, bool exact = true);
std::vector<void*> Components(void* ent);
}
namespace probe { void Start(); void WrapInput(void** directInput); }
