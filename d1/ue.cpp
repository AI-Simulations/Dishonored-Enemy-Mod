#include "ue.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <unordered_map>

static TArray<uint8_t*>& gNames = *reinterpret_cast<TArray<uint8_t*>*>(0x1429664);
static TArray<UObject*>& gObjects = *reinterpret_cast<TArray<UObject*>*>(0x1417620);
ProcessEventFn gProcessEvent = reinterpret_cast<ProcessEventFn>(0x46fd30);
float Len(Vec v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

void Log(const char* fmt, ...) {
    static CRITICAL_SECTION cs; static bool init = (InitializeCriticalSection(&cs), true); (void)init;
    EnterCriticalSection(&cs);
    static FILE* f = _fsopen("NativeMods\\enemy_mode.log", GetEnvironmentVariableA("DISHMOD_RELOADED", nullptr, 0) ? "a" : "w", 0x40);
    if (f) { va_list a; va_start(a, fmt); fprintf(f, "%7.2f ", GetTickCount() / 1000.0); vfprintf(f, fmt, a); fputc('\n', f); va_end(a); fflush(f); }
    LeaveCriticalSection(&cs);
}

struct Saved { uint8_t* p; uint64_t bytes; }; static std::vector<Saved> gSaved;
void UnhookAll() { for (auto& s : gSaved) { DWORD o; VirtualProtect(s.p, 8, PAGE_EXECUTE_READWRITE, &o); InterlockedExchange64(reinterpret_cast<LONG64*>(s.p), static_cast<LONG64>(s.bytes)); VirtualProtect(s.p, 8, o, &o); } gSaved.clear(); }
void* Hook(uintptr_t addr, void* to, int n) {
    uint8_t* t = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    uint8_t* p = reinterpret_cast<uint8_t*>(addr);
    gSaved.push_back({p, *reinterpret_cast<uint64_t*>(p)});
    memcpy(t, p, n);
    t[n] = 0xE9; *reinterpret_cast<int32_t*>(t + n + 1) = static_cast<int32_t>(p + n - (t + n + 5));
    DWORD old; VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old);
    // 8 byte write so that no thread ever runs half a jump (the prologue is at least 5 bytes and aligned to 16)
    uint64_t v = *reinterpret_cast<uint64_t*>(p); uint8_t* b = reinterpret_cast<uint8_t*>(&v);
    b[0] = 0xE9; *reinterpret_cast<int32_t*>(b + 1) = static_cast<int32_t>(static_cast<uint8_t*>(to) - (p + 5));
    InterlockedExchange64(reinterpret_cast<LONG64*>(p), static_cast<LONG64>(v));
    VirtualProtect(p, n, old, &old); FlushInstructionCache(GetCurrentProcess(), p, n);
    return t;
}

namespace ue {
static std::unordered_map<std::string, int> sNames; static int sNamesDone = 0;
static std::unordered_map<std::string, UObject*> sCls, sFind;
struct Key { UObject* c; std::string n; bool operator==(const Key& o) const { return c == o.c && n == o.n; } };
struct KH { size_t operator()(const Key& k) const { return std::hash<void*>()(k.c) ^ std::hash<std::string>()(k.n); } };
static std::unordered_map<Key, UObject*, KH> sProp, sFunc;

bool Init() { return gNames.count > 50000 && gObjects.count > 50000; }
std::string Str(FName n) {
    if (n.index < 0 || n.index >= gNames.count || !gNames.data[n.index]) return "?";
    std::string s = reinterpret_cast<char*>(gNames.data[n.index] + 0x10);
    if (n.number > 0) s += "_" + std::to_string(n.number - 1);
    return s;
}
std::string Name(UObject* o) { return o ? Str(o->name) : "None"; }
std::string Class(UObject* o) { return o ? Name(o->cls) : "None"; }
std::string Full(UObject* o) { std::string s; for (; o; o = o->outer) s = s.empty() ? Name(o) : Name(o) + "." + s; return s; }
int FindName(const char* s) {
    auto low = [](std::string v) { for (char& c : v) c = static_cast<char>(tolower(static_cast<uint8_t>(c))); return v; };
    for (; sNamesDone < gNames.count; ++sNamesDone)
        if (gNames.data[sNamesDone]) sNames.emplace(low(reinterpret_cast<char*>(gNames.data[sNamesDone] + 0x10)), sNamesDone);
    auto i = sNames.find(low(s)); return i == sNames.end() ? -1 : i->second;
}
FName MakeName(const char* s) {
    FName n; int i = FindName(s);
    if (i >= 0) { n.index = i; return n; }
    const char* u = strrchr(s, '_');  // "Foo_3" is stored as Foo + 4
    if (u && u[1] >= '0' && u[1] <= '9') { i = FindName(std::string(s, u).c_str()); if (i >= 0) { n.index = i; n.number = atoi(u + 1) + 1; } }
    return n;
}
bool IsA(UObject* o, UObject* c) { for (UObject* k = o ? o->cls : nullptr; k; k = k->at<UObject*>(0x44)) if (k == c) return c != nullptr; return false; }
bool Alive(UObject* o) {
    if (!o) return false;
    for (int i = 0; i < gObjects.count; ++i) if (gObjects.data[i] == o) return !(o->at<uint32_t>(0x8) & 0) ;
    return false;
}
UObject* Find(const char* full) {
    auto i = sFind.find(full); if (i != sFind.end()) return i->second;
    const char* dot = strrchr(full, '.'); int n = FindName(dot ? dot + 1 : full);
    FName want = n >= 0 ? FName{n, 0} : MakeName(dot ? dot + 1 : full);
    for (int k = 0; k < gObjects.count; ++k) { UObject* o = gObjects.data[k]; if (o && o->name == want && _stricmp(Full(o).c_str(), full) == 0) return o; }
    return nullptr;
}
UObject* Cls(const char* name) {
    auto i = sCls.find(name); if (i != sCls.end()) return i->second;
    int n = FindName(name); if (n < 0) return nullptr;
    for (int k = 0; k < gObjects.count; ++k) {
        UObject* o = gObjects.data[k];
        if (o && o->name.index == n && !o->name.number && o->cls && Name(o->cls) == "Class") return sCls[name] = o;
    }
    return nullptr;
}
UObject* Default(const char* c) { UObject* k = Cls(c); return k ? Find((Full(k->outer) + ".Default__" + c).c_str()) : nullptr; }
void Each(UObject* c, bool (*fn)(UObject*, void*), void* ctx) {
    if (!c) return;
    for (int i = 0; i < gObjects.count; ++i) {
        UObject* o = gObjects.data[i];
        if (o && IsA(o, c) && !(o->flags[0] & 0x200) && Name(o).compare(0, 9, "Default__")) if (!fn(o, ctx)) return;
    }
}
std::vector<UObject*> All(UObject* c) {
    std::vector<UObject*> v; Each(c, [](UObject* o, void* x) { static_cast<std::vector<UObject*>*>(x)->push_back(o); return true; }, &v); return v;
}
UObject* First(UObject* c) { UObject* r = nullptr; Each(c, [](UObject* o, void* x) { *static_cast<UObject**>(x) = o; return false; }, &r); return r; }
static UObject* Member(std::unordered_map<Key, UObject*, KH>& m, UObject* c, const char* name, bool func) {
    Key k{c, name}; auto i = m.find(k); if (i != m.end()) return i->second;
    int n = FindName(name); UObject* r = nullptr;
    for (UObject* s = c; s && n >= 0 && !r; s = s->at<UObject*>(0x44))
        for (UObject* f = s->at<UObject*>(0x48); f; f = f->at<UObject*>(0x38))
            if (f->name.index == n && (Class(f) == "Function") == func) { r = f; break; }
    return m[k] = r;
}
UObject* Prop(UObject* c, const char* n) { return Member(sProp, c, n, false); }
UObject* Func(UObject* c, const char* n) { return Member(sFunc, c, n, true); }
int Off(UObject* c, const char* n) { UObject* p = Prop(c, n); return p ? p->at<int>(0x5c) : -1; }
bool Bool(UObject* o, const char* p) { UObject* f = o ? Prop(o->cls, p) : nullptr; return f && (o->at<uint32_t>(f->at<int>(0x5c)) & f->at<uint32_t>(0x6c)); }
void SetBool(UObject* o, const char* p, bool v) {
    UObject* f = o ? Prop(o->cls, p) : nullptr; if (!f) return;
    uint32_t& w = o->at<uint32_t>(f->at<int>(0x5c)); w = v ? w | f->at<uint32_t>(0x6c) : w & ~f->at<uint32_t>(0x6c);
}
void Process(UObject* o, UObject* fn, void* parms) { gProcessEvent(o, fn, parms, nullptr); }
bool Call(UObject* o, const char* name, void* parms) {
    UObject* f = o ? Func(o->cls, name) : nullptr;
    if (!f) { Log("no function %s on %s", name, Full(o).c_str()); return false; }
    Process(o, f, parms); return true;
}
FString Wide(const wchar_t* s) { FString f; f.data = const_cast<wchar_t*>(s); f.count = f.max = static_cast<int>(wcslen(s)) + 1; return f; }
std::wstring W(const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], static_cast<int>(w.size())); w.pop_back(); return w; }
std::string A(const FString& f) { std::string s; for (int i = 0; i + 1 < f.count; ++i) s += f.data[i] < 128 ? static_cast<char>(f.data[i]) : '?'; return s; }
}
