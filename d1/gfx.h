// Scaleform values as the game itself builds them (0xBDB450 and 0xBE2020 in Dishonored.exe).
#pragma once
#include "ue.h"
namespace gfx {
struct Value {  // types: 0 undefined, 2 bool, 3 number, 4 string, 5 wide string, 6 object, 7 array, 8 display object; 0x40 = owned by the movie
    void* iface = nullptr; uint32_t type = 0; union { double num; const char* str; const wchar_t* wstr; bool b; void* data; };
    Value() { num = 0; } explicit Value(double d) { type = 3; num = d; } explicit Value(const wchar_t* s) { type = 5; num = 0; wstr = s; }
    explicit Value(bool v) { type = 2; num = 0; b = v; }
    Value(const Value&) = delete; Value& operator=(const Value&) = delete;
    ~Value() { Release(); }
    void Release() { if (type & 0x40) reinterpret_cast<void(__thiscall*)(void*, Value*, void*)>(0xda73d0)(iface, this, data); type = 0; iface = nullptr; }
    int kind() const { return type & 0x8f; }
    void Set(const char* name, const Value& v) { reinterpret_cast<bool(__thiscall*)(void*, void*, const char*, const Value*, bool)>(0xda58f0)(iface, data, name, &v, kind() == 8); }
    void Push(const Value& v) { reinterpret_cast<bool(__thiscall*)(void*, void*, const Value*)>(0xda5a20)(iface, data, &v); }
    bool Invoke(const char* fn, Value* args = nullptr, int n = 0, Value* res = nullptr) {
        Value tmp; if (kind() < 6) return false;
        return reinterpret_cast<bool(__thiscall*)(void*, void*, Value*, const char*, const Value*, int, bool)>(0xda8230)(iface, data, res ? res : &tmp, fn, args, n, kind() == 8);
    }
};
static_assert(sizeof(Value) == 16, "GFx value");
inline void* View(UObject* movie) { void* m = movie ? movie->at<void*>(0x38) : nullptr; return m ? reinterpret_cast<void**>(m)[0x34 / 4] : nullptr; }
inline void* Vt(void* view, int off) { return (*reinterpret_cast<void***>(view))[off / 4]; }
inline void Object(UObject* movie, Value* out) { void* v = View(movie); reinterpret_cast<void(__thiscall*)(void*, Value*, const char*, const Value*, int)>(Vt(v, 0x34))(v, out, nullptr, nullptr, 0); }
inline void Array(UObject* movie, Value* out) { void* v = View(movie); reinterpret_cast<void(__thiscall*)(void*, Value*)>(Vt(v, 0x38))(v, out); }
inline bool Get(UObject* movie, const char* path, Value* out) { void* v = View(movie); return v && reinterpret_cast<bool(__thiscall*)(void*, Value*, const char*)>(Vt(v, 0x44))(v, out, path); }
inline bool Invoke(UObject* movie, const char* path, const char* fn, Value* args = nullptr, int n = 0) { Value o; return Get(movie, path, &o) && o.Invoke(fn, args, n); }
}
