// What the mod knows about the Void engine executables: addresses, checks and the few patches.
#include "eng.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <map>
#include <cmath>
namespace mod { void MenuEarly(); }
namespace eng {
// name, RVA in Dishonored 2, RVA in Death of the Outsider, bytes expected there (hex, ?? = any; empty for data)
struct SymDef { const char* name; uintptr_t d2, doto; const char* bytes; const char* bytesDoto = nullptr; };   // bytesDoto: when the two games differ
static const SymDef kSyms[] = {
    {"cmdSystem", 0x24f6920, 0x25d7e70, ""},                                   // idCmdSystemLocal object
    {"Printf", 0x57e70, 0x593c0, "4889542410 4c89442418 4c894c2420 c3"},              // empty in the retail build
    {"gameLocal", 0x2710d68, 0x27fb818, ""},                                           // idGameLocal*
    {"common", 0x288bc60, 0x2976800, ""},                                              // idCommonLocal object
    {"console", 0x288fc40, 0x297a850, ""},                                             // idConsoleLocal object
    {"input", 0x2ed4578, 0x2fbf5c8, ""},                                               // event source of idCommonLocal's event loop
    // Options menu (arkMenuSectionOption)
    {"AddSetting", 0x5f20a0, 0x6569f0, "488bc4 4489482055"},                   // (section, iggyFile, rows, rowIndex, settingId, setting*, 0, 0, 0)
    {"MakeRows", 0xa43050, 0xad1590, "488bc4 565741564883ec60"},               // (rows, file + 0x300, count)
    {"RowIndex", 0x11d5530, 0x127f1a0, "837924017503895120"},                  // (rows + 0x2a8, index)
    {"RowNext", 0x3f850, 0x3f970, "40534883ec20488b5110"},                     // (rows)
    {"PollRow", 0x5f3480, 0x657dd0, "488bc455574156"},                         // (section, iggyFile, rowIndex, widget*): true when the value changed
    {"FillRet", 0x5fb587, 0x661d37, "84c00f84"},                               // after "is this setting shown" in the loop that adds the rows
    {"CountRet", 0x5fb45f, 0x661c0f, "84c07402ffc7"},                          // the same in the loop that counts them
    // HUD information message (arkHUDElementInformationMessage): (element, request) calls the movie's _C_ShowMessage(text, seconds)
    {"SetHealth", 0x852830, 0x8cf550, "488bc448895808574881eca0000000"},            // arkCpntHealth::SetHealth(this, float): clamps and tells the listeners
    {"Relationship", 0x71d1d0, 0x454e20, "405355565741564883ec204c8bf1bb1000ff3f", "48895c240848896c24184889742420574883ec20"},   // arkFactionManager(DLC)::GetRelationship(manager, from, to): every AI question "how do I see him", entity overrides first, then the faction table
    {"FindDecl", 0x318b0, 0x31c60, "4488442418555657415441554156"},                 // (decl type, name, create, 0)
    {"entityDefs", 0x2710ff0, 0x27fbaa0, ""},                                          // the decl type of entity defs
    {"SetName", 0x9f6990, 0xa81e30, "4889542410 48894c2408 55"},                    // idEntity::SetName(this, name)
    {"Register", 0xa39fa0, 0xac7d10, "40565741564883ec3048c74424"},                 // idGameLocal::RegisterEntity(this, entity, -1): spawns it
    {"StartGame", 0x5ebe60, 0x650c70, "405355574883ec20488be9488b4908", "48895c2420565741564883ec20488b7908"},   // arkMainMenuSectionDifficulty: start with this difficulty
    {"MsgOpen", 0x52efe0, 0x590480, "488bc4574883ec6048c740e8"},                   // arkMessageBoxManagerLocal::Open(info, priority, confirmed, update)
    {"LoadGame", 0x77e580, 0x7ed470, "40574883ec6048c7442430feffffff"},            // (unused, slot, name): asks for the "LoadGame <slot> <name>" command
    {"AS3ObjectVt", 0x1e27050, 0x1ebaa60, ""},
    {"Teleport", 0x9fd300, 0xa88830, "488bc4448848204889501048"},                    // idEntity::Teleport_r(this, origin, axis, false, 0)
    {"SpawnerSpawn", 0x8a0260, 0x91e890, "488bc455488da828f4ffff48"},                    // arkCpntSpawner: spawn its character, with the looks the level gave it
    {"SpawnerActivate", 0x89f4b0, 0x91dbb0, "405556574154415541564157488d6c24e0"},   // arkCpntSpawner: bring its character in (pre-spawn, looks, squad, wake-up); true when it did
    {"Wake", 0x9f6750, 0xa81bb0, "40534883ec200fb681"},                           // idEntity: a pre-spawned (dormant) entity starts to live: think, animate, draw
    {"DeclGrow", 0x8a17b0, 0x91fdd0, "488974242041564883ec504863f24c8bf13b710c"},      // arkEditList of an entity's component decls: room for n entries
    // The player's double (arkCpntDoppelganger): its travel states and the place its think asks for targets
    {"DoubleBlink", 0x582e60, 0, "48896c241856415641574883ec204c8b"},              // (state machine, {idVec3 to, idMat3 axis}): next state Blink
    {"DoubleFarReach", 0x582f70, 0, "48896c241856415641574883ec204c8b"},           // the same for Far Reach
    {"StateCommit", 0x810f70, 0, "40534883ec208b5108488bd93b510c74"},              // arkStateMachine: go to the state asked for
    {"ItemSetQuantity", 0x72e3c0, 0x79ac50, "40534883ec204863d2418bd833c0486bd238"},   // arkCpntInventory: quantity of the item at an index (clamped to its maximum), with the game's own messages
    {"IggyKeyEvent", 0x11f79a0, 0x12a19e0, "4885c9744f4181f8ff0000007f374963c04c8d1d"},   // IggyMakeEventKey(event, 10 down | 9 up, key code, location)
    {"IggyDispatch", 0x11d7d20, 0x1281a10, "48895c241048896c2418564883ec20498bf0488bea488bd94885c9752d4c8d0d"},   // IggyPlayerDispatchEventRS(player, event, result)
    {"StrTable", 0x3577e60, 0x36635c0, ""},                                          // the texts of the game's language: entries of 0x58 bytes, +0 the key's hash, +8 the key, +0x30 the text
    {"StrFind", 0x1c6870, 0x1cbad0, "40534883ec20488bdabac59d1c"},                  // (unused, key): the entry's index, -1 for none
    {"renderSystem", 0, 0x368b7d0, ""},                                              // Death of the Outsider: its window size is a mode of the display's list (r_mode), not r_windowWidth
    {"MainMenuShow", 0x8daf50, 0x95d190, "488bc45541564157488da8a8fdffff4881ec40030000"},   // arkGameLogicStateMainMenu: calls the movie's _C_ShowMainMenu (this): the "press any key" screen; its Home part is at +0x98
    {"HomeShow", 0x5ecbd0, 0x651b20, "488bc4554154415541564157488da8"},              // arkMainMenuSectionHome (this, bool wait for a key): false fills and shows the Home list (_C_ShowMainHome)
    {"EnableInputs", 0x5eb2c0, 0x6500d0, "488bc455488da8b8fdffff4881ec40030000"},    // arkMainMenuSectionCredits (this): calls the main menu movie's _C_EnableInputs(true); the movie stops taking keys once a mission's replay is confirmed
    {"IggyBind", 0x4ecb0, 0, "48894c2408534883ec5048c7442420feffffff"},   // (?, name, handler, context, arkIggyFile): a callback the movie can call by name (test runs note which are called)
    {"MovieSound", 0x439c0, 0x43ec0, "48895c24084889742410574883ec40f6817c170000108bf2488b"},   // (arkIggyFile, sound event): what the movie's PostSoundEvent callback goes on to
    {"ObjSetInt", 0x41200, 0x412f0, "488bc456574155415641574883ec6048c740a8feffffff4889581048"},      // ([field + 8], int*, field): a number member of a Flash object the game made
    {"ObjSetStr", 0x410f0, 0x411e0, "48895c241048896c24184889742420574883ec6033ff498bf0488bea"},      // ([field + 8], text, field): a string member of a Flash object the game made
    {"OptReg", 0x612b00, 0x6788f0, "48895c24104889742418574883ec20488bfa488b"},      // arkMainMenuSectionOptions: registers the movie's callbacks (this, arkIggyFile)
    {"OptPick", 0x613230, 0x679020, "40574883ec20418b4008"},                         // its "OnOptionSectionSelected" (this, arkIggyFile, {values, count}): shows one of the four option lists, from any screen of the main menu
    {"OptBack", 0x6132c0, 0x6790b0, "40534883ec20418b4008488bd925ffffff00"},         // its "OnBackFromSettingsList" (same arguments): Back in a list
    // Iggy 1.2.48, the menus' Flash player (linked into the exe): enough of its API to change an option list in place
    {"IggyName", 0x11d4fa0, 0x127ec10, "48895c2420574881ec50080000488b05"},          // IggyPlayerCreateFastNameUTF8(player, text, length)
    {"IggyNameRef", 0x11d5420, 0x127f090, "48895c2408574883ec20498bc0488bda"},       // IggyValuePathMakeNameRef(out path, parent path, name)
    {"IggyArrayRef", 0x11d53e0, 0x127f050, "4885d275134c8d05????????ba980100"},       // IggyValuePathMakeArrayRef(out path, array path, index)
    {"IggyPathOfRef", 0x11d53c0, 0x127f030, "c74124040000004889114c89411848c7"},     // IggyValuePathFromRef(out path, player, value ref)
    {"IggyRefOfPath", 0x11d5850, 0x127f4c0, "48895c24188954241048894c24085748"},     // IggyValueRefFromPath(path, weak): a value held until IggyRefFree
    {"IggyRefOfValue", 0x11d7720, 0x12813a0, "40534883ec20488bd94883fa07746248"},    // (player, ActionScript value, weak): the value ref the line above makes
    {"IggyRefFree", 0x11d57b0, 0x127f420, "4c8bc94885d20f8488000000488b8940"},       // IggyValueRefFree(player, value ref)
    {"IggyCall", 0x11d7b00, 0x1281780, "48895c241048896c2418488974242041", "48895c241048896c2418574156415748"},   // IggyPlayerCallMethodRS(player, result, object path, name, count, arguments)
    {"IggySetBool", 0x11d5950, 0x127f5c0, "40534883ec30488d05????????33db45"},       // IggyValueSetBooleanRS(object path, 0, field, value)
    {"IggySetS32", 0x11d5a20, 0x127f690, "48895c240848896c2410488974241857"},        // IggyValueSetS32RS(object path, 0, field, value)
    {"IggySetRef", 0x11d5c00, 0x127f870, "48895c241048896c2418488974242057"},        // IggyValueSetValueRefRS(object path, 0, field, value ref)
    {"IggyTick", 0x11d8320, 0x1282010, "48895c2408574883ec204533c0488bd94881c184350000"},   // IggyPlayerTickRS(player): one frame of the movie
    {"IggyGetS32", 0x11d5230, 0x127eea0, "40534883ec40488d442430498bd94533"},        // IggyValueGetS32RS(object path, 0, field, out): 0 when it has the field
    {"SetLod", 0x9fef40, 0, "48896c2418574883ec208b819c020000"},                    // idEntity: takes a level of detail (entity, the wanted level); the actual one is the lower of it and m_requestedMaxLODLevel. Its components stop and resume by it
    {"NavInit", 0x434820, 0x4593d0, "48895c2408574883ec308b0233ff0f29742420f30f107424608901"},   // arkNavigationRequestData(out, goal, speed, speed at the goal, tolerance)
    {"NavPoint", 0x709b50, 0x7784f0, "4883ec684c8b89"},                           // arkCpntNavigation: the navmesh point at a position (pos, out), false when there is none near it
    {"NavAdd", 0x70eca0, 0x77db10, "40574881ecd000000048c7442430feffffff48899c24e8000000"},   // arkCpntNavigation: add a request (out handle, {0, priority, 0, flags, data})
    {"NavRemove", 0x70efa0, 0x77de10, "48895c24084889742410574883ec208b42044533c9488bd9"},   // arkCpntNavigation: remove a request ({2, handle})
    {"SleepHealth", 0x855c60, 0x8d2e10, "40534883ec20488b4110488bd9f680"},        // arkCpntHealthEvolved: from now on damage empties the "asleep" health, and at none he sleeps instead of dying
    {"DoubleTargets", 0x57e980, 0, "4c894424184889542410"},                        // arkCpntDeadlyShadow: its target search (called by its think and by its idle state)
    {"SkipConfirmed", 0x8d7160, 0x9591b0, "4883ec488089c009000008"},                 // arkGameLogicStateCinematic's "OnSkipCinematicConfirmed" (this): what holding the skip key ends in (fade out, then the scene is skipped)
    {"HudShow", 0x435ca0, 0x47c0e0, "48895c241048897c241855488d6c24a94881ecc0", "488bc448895810488970184889782055488d68a1"},
    {"HudHide", 0x435ca0, 0x47c2b0, "48895c241048897c241855488d6c24a94881ecc0", "4c8bdc534881ec80000000"},
};
uintptr_t Sym(const char* name) {
    for (auto& s : kSyms) if (!strcmp(s.name, name)) { uintptr_t r = gGame == kD2 ? s.d2 : s.doto; return r ? gBase + r : 0; }   // 0: this game has no such thing
    return 0;
}
static bool Match(uintptr_t at, const char* hex) {
    for (const char* p = hex; *p;) {
        if (*p == ' ') { ++p; continue; }
        if (!Readable(reinterpret_cast<void*>(at), 1)) return false;
        if (p[0] != '?') { char b[3] = {p[0], p[1], 0}; if (*reinterpret_cast<uint8_t*>(at) != strtoul(b, nullptr, 16)) return false; }
        p += 2; ++at;
    }
    return true;
}
static std::string RttiOf(uintptr_t vt);
const std::string& Rtti(const void* obj) {   // a reference into the cache: the mod asks this tens of thousands of times a scan
    static const std::string none; if (!Readable(obj, 8)) return none;
    uintptr_t vt = *static_cast<const uintptr_t*>(obj);
    thread_local std::map<uintptr_t, std::string> cache; auto i = cache.find(vt);
    if (i == cache.end()) i = cache.emplace(vt, RttiOf(vt)).first;
    return i->second;
}
static std::string RttiOf(uintptr_t vt) {
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(gBase + reinterpret_cast<IMAGE_DOS_HEADER*>(gBase)->e_lfanew);
    uintptr_t end = gBase + nt->OptionalHeader.SizeOfImage;
    if (vt < gBase + 0x1000 || vt >= end || (vt & 7) || !Readable(reinterpret_cast<void*>(vt - 8), 8)) return "";
    uintptr_t col = *reinterpret_cast<uintptr_t*>(vt - 8); if (col < gBase || col >= end - 0x18 || !Readable(reinterpret_cast<void*>(col), 0x18)) return "";
    auto* c = reinterpret_cast<uint32_t*>(col); if (c[0] != 1 || gBase + c[5] != col) return "";
    uintptr_t td = gBase + c[3]; if (td >= end - 0x20 || !Readable(reinterpret_cast<void*>(td), 0x40)) return "";
    const char* n = reinterpret_cast<const char*>(td + 16); if (n[0] != '.' || n[1] != '?') return "";
    std::string s = n + 4; size_t e = s.find("@@"); if (e != std::string::npos) s.resize(e);
    return s;
}
bool Patch(void* at, const void* bytes, size_t n) {
    DWORD old; if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, bytes, n); VirtualProtect(at, n, old, &old); FlushInstructionCache(GetCurrentProcess(), at, n); return true;
}
static PrintFn gPrint, gConPrint; static thread_local bool tInPrint;
// The retail callers of the empty Printf pass whatever their registers hold (see below): a %s whose argument is no
// readable string made vsnprintf fault on every such line. Each argument slot of the x64 va_list is 8 bytes.
static bool ArgsReadable(const char* f, va_list a) {
    const uintptr_t* slot = reinterpret_cast<const uintptr_t*>(a); int i = 0;
    for (; *f; ++f) {
        if (*f != '%' || *++f == '%') { if (!*f) break; continue; }
        while (*f && strchr("-+ #0", *f)) ++f;
        if (*f == '*') { ++i; ++f; } else while (*f >= '0' && *f <= '9') ++f;
        if (*f == '.') { ++f; if (*f == '*') { ++i; ++f; } else while (*f >= '0' && *f <= '9') ++f; }
        while (*f && strchr("hlLjztwqI0123456789", *f)) ++f;
        if (!*f || i > 31) return false;
        if ((*f == 's' || *f == 'S' || *f == 'Z') && !Readable(reinterpret_cast<const void*>(slot[i]), 1)) return false;
        ++i;
    }
    return true;
}
static void OnPrintf(const char* fmt, va_list a) {
    PrintFn fn = gPrint, con = gConPrint; if ((!fn && !con) || tInPrint || !fmt || !Readable(fmt, 1) || !ArgsReadable(fmt, a)) return;
    tInPrint = true; char b[2048];
    __try { vsnprintf(b, sizeof b, fmt, a); b[sizeof b - 1] = 0; if (fn) fn(b); if (con) con(b); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    tInPrint = false;
}
// The retail Printf is an empty function and the optimiser knows it: its callers keep values in rax, rcx, r8-r11 across
// the call. The detour therefore has to return with every register and flag as it found them.
static void* PrintfThunk() {
    static const uint8_t head[] = {
        0x48, 0x89, 0x54, 0x24, 0x10, 0x4c, 0x89, 0x44, 0x24, 0x18, 0x4c, 0x89, 0x4c, 0x24, 0x20,   // what the stub did: home rdx, r8, r9
        0x9c, 0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,                     // pushfq; push rax rcx rdx r8 r9 r10 r11
        0x48, 0x81, 0xec, 0x88, 0, 0, 0,                                                            // sub rsp, 0x88
        0x0f, 0x29, 0x44, 0x24, 0x20, 0x0f, 0x29, 0x4c, 0x24, 0x30, 0x0f, 0x29, 0x54, 0x24, 0x40,   // movaps [rsp+0x20..], xmm0-5
        0x0f, 0x29, 0x5c, 0x24, 0x50, 0x0f, 0x29, 0x64, 0x24, 0x60, 0x0f, 0x29, 0x6c, 0x24, 0x70,
        0x48, 0x8d, 0x94, 0x24, 0xd8, 0, 0, 0,                                                      // lea rdx, [rsp+0xd8]: the homed arguments
        0x48, 0xb8};                                                                                // mov rax, OnPrintf
    static const uint8_t tail[] = {
        0xff, 0xd0,                                                                                 // call rax
        0x0f, 0x28, 0x44, 0x24, 0x20, 0x0f, 0x28, 0x4c, 0x24, 0x30, 0x0f, 0x28, 0x54, 0x24, 0x40,
        0x0f, 0x28, 0x5c, 0x24, 0x50, 0x0f, 0x28, 0x64, 0x24, 0x60, 0x0f, 0x28, 0x6c, 0x24, 0x70,
        0x48, 0x81, 0xc4, 0x88, 0, 0, 0,                                                            // add rsp, 0x88
        0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x5a, 0x59, 0x58, 0x9d, 0xc3};              // pop ...; popfq; ret
    uint8_t* p = static_cast<uint8_t*>(VirtualAlloc(nullptr, 256, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)); if (!p) return nullptr;
    uintptr_t f = reinterpret_cast<uintptr_t>(OnPrintf); DWORD old;
    memcpy(p, head, sizeof head); memcpy(p + sizeof head, &f, 8); memcpy(p + sizeof head + 8, tail, sizeof tail);
    VirtualProtect(p, 256, PAGE_EXECUTE_READ, &old); FlushInstructionCache(GetCurrentProcess(), p, 256); return p;
}
bool PatchImport(const char* dll, const char* name, void* fn, void** old) {
    uintptr_t gBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));   // runs before the exe has been identified
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(gBase + reinterpret_cast<IMAGE_DOS_HEADER*>(gBase)->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if (!dir.VirtualAddress) return false;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(gBase + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp(reinterpret_cast<const char*>(gBase + d->Name), dll)) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA64*>(gBase + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk)); auto* slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(gBase + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG64) continue;
            if (strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(gBase + names->u1.AddressOfData)->Name, name)) continue;
            if (old) *old = reinterpret_cast<void*>(slots->u1.Function);
            return Patch(&slots->u1.Function, &fn, 8);
        }
    }
    return false;
}
// --- timescale: the exe reads every clock through its QueryPerformanceCounter import. The slot is only replaced the
// first time a timescale other than 1 is asked for; the scaled clock keeps running on from where it was. ---
static SRWLOCK gClockLock = SRWLOCK_INIT; static BOOL (WINAPI* gRealQpc)(LARGE_INTEGER*); static LONGLONG gRealBase, gFakeBase; static double gScale = 1;
static BOOL WINAPI ScaledQpc(LARGE_INTEGER* out) {
    LARGE_INTEGER r; BOOL ok = gRealQpc(&r); if (!ok || !out) return ok;
    AcquireSRWLockShared(&gClockLock); out->QuadPart = gFakeBase + static_cast<LONGLONG>((r.QuadPart - gRealBase) * gScale); ReleaseSRWLockShared(&gClockLock); return ok;
}
float TimeScale() { return static_cast<float>(gScale); }
bool SetTimeScale(float s) {
    if (!(s >= 0.05f && s <= 10.f)) return false;
    if (!gRealQpc) { if (s == 1) return true; LARGE_INTEGER r; QueryPerformanceCounter(&r); gRealBase = gFakeBase = r.QuadPart; if (!PatchImport("KERNEL32.dll", "QueryPerformanceCounter", reinterpret_cast<void*>(ScaledQpc), reinterpret_cast<void**>(&gRealQpc)) || !gRealQpc) return false; }   // the real one is known before the slot changes
    LARGE_INTEGER r; gRealQpc(&r); AcquireSRWLockExclusive(&gClockLock); gFakeBase += static_cast<LONGLONG>((r.QuadPart - gRealBase) * gScale); gRealBase = r.QuadPart; gScale = s; ReleaseSRWLockExclusive(&gClockLock);
    Log("timescale %g", s); return true;
}
void CapturePrints(PrintFn fn) { gPrint = fn; }
void ConsolePrints(PrintFn fn) { gConPrint = fn; }
static std::map<std::string, uintptr_t*>& Vtables() {
    static std::map<std::string, uintptr_t*> m;
    if (m.empty()) {
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(gBase + reinterpret_cast<IMAGE_DOS_HEADER*>(gBase)->e_lfanew); auto* s = IMAGE_FIRST_SECTION(nt); uintptr_t size = nt->OptionalHeader.SizeOfImage;
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
            if (memcmp(s->Name, ".rdata", 6)) continue;
            uintptr_t* p = reinterpret_cast<uintptr_t*>(gBase + s->VirtualAddress); size_t n = s->Misc.VirtualSize / 8;
            for (size_t k = 0; k + 1 < n; ++k) {
                uintptr_t col = p[k]; if (col < gBase + s->VirtualAddress || col >= gBase + s->VirtualAddress + s->Misc.VirtualSize - 0x18 || (col & 3)) continue;
                auto* c = reinterpret_cast<uint32_t*>(col); if (c[0] != 1 || c[1] != 0 || gBase + c[5] != col || c[3] >= size - 0x20) continue;
                const char* name = reinterpret_cast<const char*>(gBase + c[3] + 16); if (name[0] != '.' || name[1] != '?' || name[2] != 'A') continue;
                std::string t = name + 4; size_t e = t.find("@@"); if (e != std::string::npos) t.resize(e);
                m.emplace(t, &p[k + 1]);
            }
        }
        Log("%zu engine classes", m.size());
    }
    return m;
}
uintptr_t* Vtable(const char* cls) { auto& m = Vtables(); auto i = m.find(cls); return i == m.end() ? nullptr : i->second; }
#define X(n, a, b) {a, b},
static const int kOff[][2] = {
#include "offsets.inc"
};
#undef X
int Off(OffId id) { return kOff[id][gGame == kDoto]; }
// The global idGameLocal pointer is only set while the engine is inside a game call; idCommonLocal keeps the game at
// +0x19a8 in both games (its getter is virtual slot 50 in Dishonored 2, 51 in Death of the Outsider).
void* GameLocal() {
    void* c = reinterpret_cast<void*>(Sym("common")); if (Rtti(c) != "idCommonLocal") return nullptr;
    void* g = At<void*>(c, 0x19a8); return g && Readable(g, 8) && Rtti(g) == "idGameLocal" ? g : nullptr;
}
static bool IsEntity(void* p) {
    if (!p || (reinterpret_cast<uintptr_t>(p) & 7) || !Readable(p, Off(sizeof_idEntity))) return false;
    if (Rtti(p).empty()) return false;
    void* def = At<void*>(p, Off(idEntity_entityDef)); if (def && !Readable(def, 0x10)) return false;
    return Readable(At<void*>(p, Off(idEntity_name)), 1);
}
GameScope::GameScope() { void*& g = *reinterpret_cast<void**>(Sym("gameLocal")); old = g; if (!g) g = GameLocal(); }
GameScope::~GameScope() { *reinterpret_cast<void**>(Sym("gameLocal")) = old; }
float Len(Vec3 v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }
Vec3 Origin(void* e) { return At<Vec3>(e, Off(idEntity_m_currentReferenceFrame)); }
float Yaw(void* e) { float* m = &At<float>(e, Off(idEntity_m_currentReferenceFrame) + 12); return atan2f(m[1], m[0]) * 57.29578f; }
void* EntityDef(const char* name) {
    return reinterpret_cast<void* (*)(void*, const char*, int, int)>(Sym("FindDecl"))(reinterpret_cast<void*>(Sym("entityDefs")), name, 0, 0);
}
// The way the game's own spawners make a character: create, place, mark it dormant, register, then wake it up. Without
// the dormant mark and the wake-up call a character never thinks or animates. edit sees the entity before it is
// registered: its list of component decls can still be changed then.
void* Spawn(void* def, Vec3 at, float yaw, const char* name, void (*edit)(void*)) {
    void* g = GameLocal(); if (!g || !def) return nullptr; bool doto = gGame == kDoto;
    CRITICAL_SECTION* lock = At<CRITICAL_SECTION*>(g, doto ? 0x355b68 : 0x3414d8); if (!Readable(lock, sizeof *lock)) return nullptr;
    EnterCriticalSection(lock); void* e;
    {
        GameScope scope; struct { int a, b; short c; char d; } flags = {0, 0x101, 0x100, 0};
        e = VCall<void*>(g, doto ? 57 : 56, def, &flags);
        if (e) {
            At<Vec3>(e, Off(idEntity_spawnPosition)) = at; float r = yaw / 57.29578f, c = cosf(r), s = sinf(r), m[9] = {c, s, 0, -s, c, 0, 0, 0, 1};
            memcpy(&At<float>(e, Off(idEntity_spawnOrientation)), m, sizeof m); At<int>(e, Off(idEntity_m_spawnerEntity)) = 0x3fff0010;
            if (void* p = Player()) At<int>(e, Off(idEntity_m_worldSection)) = At<int>(p, Off(idEntity_m_worldSection));
            if (name && *name) reinterpret_cast<void (*)(void*, const char*)>(Sym("SetName"))(e, name);
            if (edit) edit(e);
            if (Rtti(e) == "arkNPC") At<int>(e, Off(arkNPC_m_defaultComponentDeclCount)) = At<int>(e, Off(idEntity_m_componentDecls) + 8);
            uint8_t* f = &At<uint8_t>(e, Off(idEntity_flags)); f[0] |= 1; f[1] |= 1;   // dormant, as a spawner's character is before its activation
            reinterpret_cast<void (*)(void*, void*, int)>(Sym("Register"))(g, e, -1);
            At<uint8_t>(e, Off(idEntity_m_savegameFlags)) |= 4; reinterpret_cast<void (*)(void*)>(Sym("Wake"))(e);
        }
    }
    LeaveCriticalSection(lock);
    return e;
}
// The double of the Doppelganger power looks for its targets through a sensor that only the power's own cast gives it
// (arkCpntDeadlyShadowTargetSensor: without it the search crashes at exe+0x57ea85). While the sandbox has such a
// double of its own, that search answers "no target"; the double then fights with the mind it
// was given and travels when the sandbox says so. Put back as soon as the sandbox has no double.
bool DoubleWithoutPower(bool on) {
    static bool patched; static const uint8_t call[5] = {0x4c, 0x89, 0x44, 0x24, 0x18}, none[5] = {0x31, 0xc0, 0xc3, 0x90, 0x90};   // xor eax, eax; ret: "no target"
    uintptr_t at = Sym("DoubleTargets"); if (!at) return false;
    if (on != patched && memcmp(reinterpret_cast<void*>(at), on ? call : none, 5) == 0 && Patch(reinterpret_cast<void*>(at), on ? none : call, 5)) { patched = on; Log("double's own target search %s", on ? "off" : "back on"); }
    return patched;
}
void* Player() { void* g = GameLocal(); if (!g) return nullptr; void* p = At<void*>(g, Off(idGameLocal_m_managedObjectContainer)); return IsEntity(p) ? p : nullptr; }
std::string GameStates() {
    void* g = GameLocal(); if (!g || Off(arkGameLogicManager_m_stateStack) < 0) return ""; char* m = &At<char>(g, Off(idGameLocal_m_gameLogic));
    List& l = At<List>(m, Off(arkGameLogicManager_m_stateStack)); int n = l.Num(); if (n <= 0 || n > 17 || !Readable(l.data, n * 4)) return "";
    std::string s; for (int i = 0; i < n; ++i) { int id = l.at<int>(i); std::string r = id >= 0 && id < 17 ? Rtti(At<void*>(m, Off(arkGameLogicManager_m_states) + id * 8)) : ""; if (!r.compare(0, 17, "arkGameLogicState")) r.erase(0, 17); s += (i ? " " : "") + (r.empty() ? std::to_string(id) : r); }
    return s;
}
// The top screen state when it is a cinematic the player may skip now (its flags byte +0x9c0 in both games: bit 2 the
// skip prompt is allowed, bits 3 and 4 a skip is under way): the game's own skip confirmation is given.
bool SkipCinematic() {
    void* g = GameLocal(); uintptr_t f = Sym("SkipConfirmed"); if (!g || !f || Off(arkGameLogicManager_m_stateStack) < 0) return false; char* m = &At<char>(g, Off(idGameLocal_m_gameLogic));
    List& l = At<List>(m, Off(arkGameLogicManager_m_stateStack)); int n = l.Num(); if (n <= 0 || n > 17 || !Readable(l.data, n * 4)) return false;
    int id = l.at<int>(n - 1); void* st = id >= 0 && id < 17 ? At<void*>(m, Off(arkGameLogicManager_m_states) + id * 8) : nullptr;
    if (!st || Rtti(st) != "arkGameLogicStateCinematic" || !Readable(st, 0x9d0)) return false;
    uint8_t flags = At<uint8_t>(st, 0x9c0); if (!(flags & 4) || (flags & 0x18)) return false;
    GameScope s; reinterpret_cast<void (*)(void*)>(f)(st); return true;
}
int CinematicState(void* p) {
    void* c = p ? Component(p, "arkCpntPlayerController") : nullptr; if (!c || Off(arkPlayerCinematicController_m_state) < 0) return -1;
    return At<int>(c, Off(arkCpntPlayerController_m_cinematicController) + Off(arkPlayerCinematicController_m_state));
}
std::vector<void*> Entities() {
    std::vector<void*> r; void* g = GameLocal(); if (!g) return r;
    void** slot = &At<void*>(g, Off(idGameLocal_m_managedObjectContainer));
    for (int i = 0; i < 0x4800; ++i) if (slot[i] && IsEntity(slot[i])) r.push_back(slot[i]);
    return r;
}
const char* EntName(void* e) { const char* s = At<const char*>(e, Off(idEntity_name)); return Readable(s, 1) ? s : ""; }
const char* DefName(void* e) { void* d = At<void*>(e, Off(idEntity_entityDef)); if (!d || !Readable(d, 0x10)) return ""; const char* s = At<const char*>(d, 8); return Readable(s, 1) ? s : ""; }
std::vector<void*> Components(void* e) {
    std::vector<void*> r; List& l = At<List>(e, Off(idEntity_m_components)); int n = l.Num();
    if (n <= 0 || n > 400 || !Readable(l.data, n * 8)) return r;
    for (int i = 0; i < n; ++i) if (void* c = l.at<void*>(i)) r.push_back(c);
    return r;
}
void* Component(void* e, const char* cls, bool exact) {   // asked for every entity of a level by some scans: no copies
    List& l = At<List>(e, Off(idEntity_m_components)); int n = l.Num(); if (n <= 0 || n > 400 || !Readable(l.data, n * 8)) return nullptr;
    for (int i = 0; i < n; ++i) if (void* c = l.at<void*>(i)) { const std::string& r = Rtti(c); if (exact ? r == cls : r.find(cls) != std::string::npos) return c; }
    return nullptr;
}
// --- health: one function sets it for every component, player and characters alike ---
float (*gHealthFilter)(void*, float); static void (*gSetHealth)(void*, float);
static float Filtered(void* self, float h) { __try { return gHealthFilter(self, h); } __except (EXCEPTION_EXECUTE_HANDLER) { return h; } }
static void MySetHealth(void* self, float h) { if (gHealthFilter) h = Filtered(self, h); gSetHealth(self, h); }
// --- No Target: whoever asks how he sees this entity is told "friend" (0). The answer the game would give otherwise also
// comes from per-entity overrides (hurt by the player, saw magic, a restricted area; Death of the Outsider keeps a table
// per entity), so a change of the faction table alone does not reach those characters. ---
void* volatile gFriendOfAll; static int (*gRelationship)(void*, void*, void*);
static int GameRelationship(void* m, void* from, void* to) { __try { return gRelationship(m, from, to); } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; } }   // a character without a faction of this map made it fault: neutral
static int MyRelationship(void* m, void* from, void* to) { void* f = gFriendOfAll; return f && to == f && from != f ? 0 : GameRelationship(m, from, to); }
int Relationship(void* from, void* to, bool game) {   // -1: unknown (the manager's tables do not hold one of them)
    void* g = GameLocal(); if (!g || !gRelationship) return -1; void* m = &At<char>(g, Off(gGame == kDoto ? idGameLocal_m_factionManagerDLC : idGameLocal_m_factionManager));
    __try { return game ? gRelationship(m, from, to) : MyRelationship(m, from, to); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// Jump at a function's start; the bytes it replaces (whole instructions, none of them position dependent) run from a copy.
void* Detour(uintptr_t at, void* mine, int len) {
    uint8_t* t = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)); if (!t) return nullptr;
    uint8_t j[14] = {0xff, 0x25, 0, 0, 0, 0}; uintptr_t back = at + len; memcpy(t, reinterpret_cast<void*>(at), len); memcpy(j + 6, &back, 8); memcpy(t + len, j, 14);
    DWORD old; VirtualProtect(t, 64, PAGE_EXECUTE_READ, &old); memcpy(j + 6, &mine, 8); return Patch(reinterpret_cast<void*>(at), j, 14) ? t : nullptr;
}
void (*gFrame)(); volatile long gFrames; static uintptr_t gOldBuffer; static DWORD gMainThread;
bool OnMainThread() { return GetCurrentThreadId() == gMainThread; }
// --- the engine's event queue: slot 29 of the input object hands idCommonLocal the next event ---
bool (*gKeyFilter)(SysEvent* e); static uintptr_t gOldGetEvent; static SysEvent gInject[64]; static volatile long gInjectHead, gInjectTail;
void InjectKey(int key, bool down) { long t = gInjectTail; gInject[t & 63] = {1, key, down ? 1 : 0, 0, nullptr}; gInjectTail = t + 1; }
static uintptr_t MyGetEvent(void* self, SysEvent* out, uintptr_t a, uintptr_t b) {
    uintptr_t r = reinterpret_cast<uintptr_t (*)(void*, SysEvent*, uintptr_t, uintptr_t)>(gOldGetEvent)(self, out, a, b);
    __try {
        if (out && out->type == 0 && gInjectHead != gInjectTail) { *out = gInject[gInjectHead & 63]; ++gInjectHead; }
        if (out && out->type == 1 && gKeyFilter) gKeyFilter(out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
static void HookEvents() {
    void* in = reinterpret_cast<void*>(Sym("input")); if (!in || gOldGetEvent) return;
    std::string cls = Rtti(in); uintptr_t* vt = *static_cast<uintptr_t**>(in); uintptr_t mine = reinterpret_cast<uintptr_t>(MyGetEvent);
    if (cls.empty()) return;   // not constructed yet
    if (vt[29] < gBase || vt[29] > gBase + 0x1d70000) { Log("no event source"); gOldGetEvent = 1; return; }
    gOldGetEvent = vt[29]; Patch(&vt[29], &mine, 8); Log("event source %s", cls.c_str());
}
static bool Started();
static void SafeFrame() { __try { if (gFrame) gFrame(); } __except (EXCEPTION_EXECUTE_HANDLER) { static int bad; if (++bad < 20) Log("frame failed %08x", GetExceptionCode()); } }
// idCmdSystem::ExecuteCommandBuffer runs once per frame on the main thread: the mod's frame function.
static uintptr_t MyExecuteBuffer(void* self, uintptr_t a, uintptr_t b, uintptr_t c) {
    uintptr_t r = reinterpret_cast<uintptr_t (*)(void*, uintptr_t, uintptr_t, uintptr_t)>(gOldBuffer)(self, a, b, c);
    if (!gMainThread) { gMainThread = GetCurrentThreadId(); Log("frame thread %u", gMainThread); }
    else if (GetCurrentThreadId() != gMainThread) { static DWORD other; if (other != GetCurrentThreadId()) { other = GetCurrentThreadId(); Log("command buffer also runs on thread %u", other); } }
    if (GetCurrentThreadId() == gMainThread && gFrame && Started()) { if (!gOldGetEvent) HookEvents(); InterlockedIncrement(&gFrames); SafeFrame(); }
    return r;
}
// The game's own commands exist once its start has finished; the mod does nothing before that.
static bool Started() {
    static bool yes; if (yes) return true;
    struct Node { Node* next; const char* name; }; void* cs = reinterpret_cast<void*>(Sym("cmdSystem")); int n = 0;
    if (!GameLocal()) return false;
    for (Node* c = At<Node*>(cs, 8); c && Readable(c, 16) && n < 20000; c = c->next, ++n) if (Readable(c->name, 4) && !strcmp(c->name, "god")) { yes = true; Log("game started"); break; }
    return yes;
}
void Exec(const char* text) {
    void* cs = reinterpret_cast<void*>(Sym("cmdSystem")); uintptr_t* vt = *static_cast<uintptr_t**>(cs);
    reinterpret_cast<void (*)(void*, const char*)>(vt[8])(cs, text);
}
bool EngineInit() {
    for (auto& s : kSyms) { uintptr_t a = Sym(s.name); if (!a && (gGame == kD2 ? s.d2 : s.doto) == 0 && s.d2 + s.doto) continue; if (!a || !Match(a, gGame == kDoto && s.bytesDoto ? s.bytesDoto : s.bytes)) { Log("%s does not look as expected", s.name); return false; } }
    // Runs inside DllMain, before the game has a single thread of its own: nothing can be executing the patched bytes.
    uintptr_t* vt = Vtable("idCmdSystemLocal"); if (!vt || !Vtable("idConsoleLocal")) { Log("no command system"); return false; }
    gOldBuffer = vt[10]; uintptr_t mine = reinterpret_cast<uintptr_t>(MyExecuteBuffer);
    if (!Patch(&vt[10], &mine, 8)) return false;
    if (void* t = PrintfThunk()) { uint8_t j[14] = {0xff, 0x25, 0, 0, 0, 0}; memcpy(j + 6, &t, 8); Patch(reinterpret_cast<void*>(Sym("Printf")), j, sizeof j); }   // jmp [rip]: the stub is 16 bytes
    gSetHealth = reinterpret_cast<void (*)(void*, float)>(Detour(Sym("SetHealth"), MySetHealth, 15));   // mov rax,rsp; mov [rax+8],rbx; push rdi; sub rsp,0xa0
    gRelationship = reinterpret_cast<int (*)(void*, void*, void*)>(Detour(Sym("Relationship"), MyRelationship, gGame == kDoto ? 15 : 19));   // d2 (19 bytes): push rbx (with REX)..r14; sub rsp,0x20; mov r14,rcx; mov ebx,imm32. doto: three mov [rsp+n],reg
    mod::MenuEarly();
    Log("engine ready"); return true;
}
}
