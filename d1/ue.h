// Dishonored 1 (exe timestamp 0x5212F0D7) object layout, taken from a memory dump of the running game (tools/make_sdk.py).
#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>

struct FName { int32_t index = 0, number = 0; bool operator==(const FName& o) const { return index == o.index && number == o.number; } };
template <class T> struct TArray { T* data = nullptr; int32_t count = 0, max = 0; };
using FString = TArray<wchar_t>;
struct Vec { float x = 0, y = 0, z = 0; };
struct Rot { int pitch = 0, yaw = 0, roll = 0; };
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator*(Vec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Len(Vec v);

#pragma pack(push, 4)
struct UObject {
    void** vt;            // 00
    int32_t index;        // 04
    uint32_t flags[2];    // 08
    void* hashNext;       // 10
    void* hashOuterNext;  // 14
    void* stateFrame;     // 18
    UObject* linker;      // 1c
    void* linkerIndex;    // 20
    UObject* outer;       // 24
    FName name;           // 28
    UObject* cls;         // 30
    UObject* archetype;   // 34
    template <class T> T& at(int off) { return *reinterpret_cast<T*>(reinterpret_cast<uint8_t*>(this) + off); }
};
#pragma pack(pop)
static_assert(sizeof(UObject) == 0x38, "UObject");
// UField: next 38. UStruct: super 44, children 48, size 4c. UProperty: dim 3c, elem 40, flags 44, offset 5c, inner/struct/mask 6c.

namespace ue {
bool Init();                         // false while the engine is still starting
std::string Str(FName n);
std::string Name(UObject* o);        // "Foo_3"
std::string Class(UObject* o);
std::string Full(UObject* o);
int FindName(const char* s);         // name table index, -1 when the engine does not know it
FName MakeName(const char* s);       // without adding to the table; index 0 (None) when unknown
bool IsA(UObject* o, UObject* cls);
bool Alive(UObject* o);              // still in the object table
UObject* Find(const char* full);     // by full path, "Engine.Actor"; cached
UObject* Cls(const char* name);      // class by short name; cached
UObject* Default(const char* cls);   // class default object
void Each(UObject* cls, bool (*fn)(UObject*, void*), void* ctx);  // live instances, no defaults; false stops
std::vector<UObject*> All(UObject* cls);
UObject* First(UObject* cls);
UObject* Prop(UObject* cls, const char* name);     // UProperty by name in the class chain
int Off(UObject* cls, const char* name);           // its offset or -1
UObject* Func(UObject* cls, const char* name);     // UFunction in the class chain
bool Bool(UObject* o, const char* prop);
void SetBool(UObject* o, const char* prop, bool v);
template <class T> T* Field(UObject* o, const char* prop) { int f = o ? Off(o->cls, prop) : -1; return f < 0 ? nullptr : &o->at<T>(f); }
template <class T> T Get(UObject* o, const char* prop, T def = T()) { T* p = Field<T>(o, prop); return p ? *p : def; }
template <class T> void Set(UObject* o, const char* prop, T v) { if (T* p = Field<T>(o, prop)) *p = v; }
void Process(UObject* o, UObject* fn, void* parms);
bool Call(UObject* o, const char* fn, void* parms = nullptr);  // parms must match the function's parameter block
// Native functions called through Process need the native flag kept as is; the engine handles both kinds.
FString Wide(const wchar_t* s);      // not owned by the engine: only for parameters that are read
std::wstring W(const std::string& s);
std::string A(const FString& s);
}

// --- hooks ---
void* Hook(uintptr_t addr, void* to, int prologue);  // returns the trampoline
using ProcessEventFn = void(__thiscall*)(UObject*, UObject*, void*, void*);
extern ProcessEventFn gProcessEvent;
void UnhookAll();
void Log(const char* fmt, ...);
