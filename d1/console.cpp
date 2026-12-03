// Call of Duty style console, drawn with the engine's own Canvas. Nothing is drawn while it is closed.
#include "mod.h"
#include "gfx.h"
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <sstream>
namespace mod {
static bool gOpen; static std::string gInput; static size_t gCursor; static int gScroll, gHist = -1; static bool gSwallowChar;
static std::deque<std::string> gLines, gHistory;
bool ConsoleOpen() { return gOpen; }
void Print(const char* fmt, ...) {
    char b[1024]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); b[sizeof b - 1] = 0;
    std::istringstream in(b); std::string l; while (std::getline(in, l)) { gLines.push_back(l); if (gLines.size() > 400) gLines.pop_front(); }
    Log("con: %s", b);
}
static std::string Lower(std::string s) { for (char& c : s) c = static_cast<char>(tolower(static_cast<uint8_t>(c))); return s; }
void Exec(const std::string& line) {
    std::istringstream all(line); std::string part;
    while (std::getline(all, part, ';')) {
        std::istringstream in(part); std::vector<std::string> a; std::string w; while (in >> w) a.push_back(w);
        if (a.empty()) continue;
        if (a[0][0] == '/' || a[0][0] == '\\') a[0].erase(0, 1);
        a[0] = Lower(a[0]);
        if (a[0] == "clear") gLines.clear();
        else if (!Cheat(a)) Print("Unknown command \"%s\". Type help.", a[0].c_str());
    }
}
static void RefreshMovies();
static void Toggle() {
    gOpen = !gOpen; if (gOpen) RefreshMovies(); gScroll = 0; gHist = -1; gInput.clear(); gCursor = 0;
    if (gOpen && gLines.empty()) { gLines.push_back("Dishonored sandbox console. Type help for the list of commands."); }
    UObject* pc = Controller(); int v = gOpen; if (pc && InGame()) { ue::Call(pc, "IgnoreMoveInput", &v); ue::Call(pc, "IgnoreLookInput", &v); }
}
static void Complete() {
    std::string p = Lower(gInput); if (p.empty() || p.find(' ') != std::string::npos) return;
    std::vector<std::string> m; for (const char* const* n = CheatNames(); *n; ++n) if (!strncmp(*n, p.c_str(), p.size())) m.push_back(*n);
    if (m.empty()) return;
    std::string c = m[0]; for (auto& s : m) { size_t i = 0; while (i < c.size() && i < s.size() && c[i] == s[i]) ++i; c.resize(i); }
    if (m.size() == 1) c += ' '; else { std::string l; for (auto& s : m) l += s + "  "; Print("%s", l.c_str()); }
    gInput = c; gCursor = c.size();
}
static bool gShift;  // from the messages too, so a held Shift counts even when the key state lags
bool ConsoleKey(UINT m, WPARAM w, LPARAM l) {
    if (w == VK_SHIFT && (m == WM_KEYDOWN || m == WM_KEYUP)) gShift = m == WM_KEYDOWN;
    if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) {
        int sc = (l >> 16) & 0xff; bool ext = (l >> 24) & 1;
        bool toggle = w == VK_F1 || (w == VK_INSERT && ext) || sc == 0x29 || (w == VK_RETURN && (gShift || (GetKeyState(VK_SHIFT) & 0x8000))) || (gOpen && w == VK_ESCAPE);
        if (toggle && m == WM_KEYDOWN && (gOpen || gSet[kConsole].value)) { if (!((l >> 30) & 1)) Toggle(); gSwallowChar = sc == 0x29 || w == VK_RETURN || w == VK_ESCAPE; return true; }
        if (!gOpen) { gSwallowChar = false; return false; }
        if (w == VK_F4 && m == WM_SYSKEYDOWN) return false;
        gSwallowChar = false;
        switch (w) {
        case VK_RETURN: { gSwallowChar = true; std::string s = gInput; gInput.clear(); gCursor = 0; gHist = -1; gScroll = 0; if (s.empty()) break; gLines.push_back("]" + s); if (gHistory.empty() || gHistory.front() != s) gHistory.push_front(s); Exec(s); break; }
        case VK_BACK: gSwallowChar = true; if (gCursor) gInput.erase(--gCursor, 1); break;
        case VK_DELETE: if (gCursor < gInput.size()) gInput.erase(gCursor, 1); break;
        case VK_LEFT: if (gCursor) --gCursor; break;
        case VK_RIGHT: if (gCursor < gInput.size()) ++gCursor; break;
        case VK_HOME: gCursor = 0; break;
        case VK_END: gCursor = gInput.size(); break;
        case VK_UP: if (gHist + 1 < static_cast<int>(gHistory.size())) { gInput = gHistory[++gHist]; gCursor = gInput.size(); } break;
        case VK_DOWN: if (gHist > 0) gInput = gHistory[--gHist]; else { gHist = -1; gInput.clear(); } gCursor = gInput.size(); break;
        case VK_PRIOR: gScroll += 5; if (gScroll > static_cast<int>(gLines.size()) - 5) gScroll = static_cast<int>(gLines.size()) - 5; if (gScroll < 0) gScroll = 0; break;
        case VK_NEXT: gScroll = gScroll > 5 ? gScroll - 5 : 0; break;
        case VK_TAB: gSwallowChar = true; Complete(); break;
        }
        return true;
    }
    if (m == WM_CHAR) {
        if (gSwallowChar) { gSwallowChar = false; return true; }
        if (!gOpen) return false;
        if (w >= 32 && w < 127 && gInput.size() < 200) gInput.insert(gCursor++, 1, static_cast<char>(w));
        return true;
    }
    if (m == WM_DEADCHAR) return gOpen;
    return false;  // key releases always reach the game, so nothing stays pressed
}

// --- drawing: a text field in the front Scaleform movie, so it sits above the game's own interface ---
static UObject* gMovie; static std::string gShown;
static std::vector<UObject*> gMovies;  // every Scaleform movie the game has sent an event to
static bool Alive(UObject* m) { auto& go = *reinterpret_cast<TArray<UObject*>*>(0x1417620); return m && m->index >= 0 && m->index < go.count && go.data[m->index] == m; }
void NoteMovie(UObject* m) { for (UObject* x : gMovies) if (x == m) return; gMovies.push_back(m); }
static void RefreshMovies() { static UObject* cls; if (!cls) cls = ue::Cls("GFxMoviePlayer"); for (UObject* m : ue::All(cls)) NoteMovie(m); }
static UObject* FrontMovie() {
    UObject* best = nullptr; int bp = -1;
    for (size_t i = 0; i < gMovies.size();) {
        UObject* m = gMovies[i]; if (!Alive(m)) { gMovies.erase(gMovies.begin() + i); continue; } ++i;
        if ((m->flags[0] & 0x200) || !(m->at<uint32_t>(0xc4) & 1) || !gfx::View(m)) continue;
        int p = m->at<uint8_t>(0x106); if (p >= bp) { bp = p; best = m; }
    }
    return best;
}
static void Remove() {
    if (gMovie && Alive(gMovie) && gfx::View(gMovie)) gfx::Invoke(gMovie, "_root.dmcon", "removeTextField");
    gMovie = nullptr; gShown.clear();
}
static std::wstring Esc(const std::string& s) { std::wstring o; for (char c : s) { if (c == '<') o += L"&lt;"; else if (c == '>') o += L"&gt;"; else if (c == '&') o += L"&amp;"; else o += static_cast<wchar_t>(static_cast<uint8_t>(c)); } return o; }
// Sandbox messages ("You are: Watch guard") in the same front movie, centred near the top, gone when they expire.
static UObject* gMsgMovie; static std::string gMsgShown;
static bool MenuOpen() {  // the pause menu, Game Over or a main menu: sandbox lines would cover them
    for (UObject* x : gMovies) if (Alive(x) && !(x->flags[0] & 0x200) && (x->at<uint32_t>(0xc4) & 1) && ue::Name(x->cls).find("Menu") != std::string::npos) return true;
    return false;
}
static void MessageGfx() {
    std::string m = SandboxMessage(); if (!m.empty() && MenuOpen()) m.clear();
    if (m == gMsgShown && (m.empty() || gMsgMovie)) return;
    if (gMsgMovie && Alive(gMsgMovie) && gfx::View(gMsgMovie)) gfx::Invoke(gMsgMovie, "_root.dmmsg", "removeTextField");
    gMsgMovie = nullptr; gMsgShown = m; if (m.empty()) return;
    if (gMovies.empty()) RefreshMovies();
    UObject* mv = FrontMovie(); if (!mv) { gMsgShown.clear(); return; }
    gfx::Value w, h; gfx::Get(mv, "Stage.width", &w); gfx::Get(mv, "Stage.height", &h);
    double W = w.kind() == 3 && w.num > 100 ? w.num : 1280, H = h.kind() == 3 && h.num > 100 ? h.num : 720;
    gfx::Value args[6] = {gfx::Value(L"dmmsg"), gfx::Value(16382.0), gfx::Value(0.0), gfx::Value(H * 0.17), gfx::Value(W), gfx::Value(60.0)};
    if (!gfx::Invoke(mv, "_root", "createTextField", args, 6)) return;
    gfx::Value f; if (!gfx::Get(mv, "_root.dmmsg", &f)) return;
    f.Set("html", gfx::Value(true)); f.Set("selectable", gfx::Value(false)); f.Set("multiline", gfx::Value(false));
    std::wstring t = L"<p align=\"center\"><font face=\"$NormalFont\" size=\"26\" color=\"#F0E0B0\">" + Esc(m) + L"</font></p>";
    f.Set("htmlText", gfx::Value(t.c_str())); gMsgMovie = mv;
}
void ConsoleGfx() {
    MessageGfx();
    static UObject* pc; if (Controller() != pc) { pc = Controller(); if (gOpen) Toggle(); }  // a new map: closed, so its controller takes input again
    if (!gOpen) { if (gMovie) Remove(); return; }
    static double next; UObject* m = gMovie;
    if (!m || Now() > next) { next = Now() + 0.5; m = FrontMovie(); if (!m) return; }
    if (m != gMovie) {
        Remove(); gMovie = m;
        gfx::Value w, h; gfx::Get(m, "Stage.width", &w); gfx::Get(m, "Stage.height", &h);
        double W = w.kind() == 3 && w.num > 100 ? w.num : 1280, H = h.kind() == 3 && h.num > 100 ? h.num : 720;
        gfx::Value args[6] = {gfx::Value(L"dmcon"), gfx::Value(16383.0), gfx::Value(0.0), gfx::Value(0.0), gfx::Value(W), gfx::Value(H * 0.5)};
        bool ok = gfx::Invoke(m, "_root", "createTextField", args, 6);
        gfx::Value f; if (gfx::Get(m, "_root.dmcon", &f)) {
            f.Set("background", gfx::Value(true)); f.Set("backgroundColor", gfx::Value(double(0x0a0b10))); f.Set("border", gfx::Value(true)); f.Set("borderColor", gfx::Value(double(0xbf9e59)));
            f.Set("multiline", gfx::Value(true)); f.Set("wordWrap", gfx::Value(false)); f.Set("html", gfx::Value(true)); f.Set("selectable", gfx::Value(false)); f.Set("_alpha", gfx::Value(92.0));
        }
        Log("console field on %s: %d %gx%g", ue::Full(m).c_str(), ok, W, H);
    }
    int rows = 17; std::string key = gInput + "|" + std::to_string(gCursor) + "|" + std::to_string(gLines.size()) + "|" + std::to_string(gScroll) + (static_cast<int>(Now() * 2) & 1 ? "_" : " ");
    if (key == gShown) return; gShown = key;
    std::wstring t = L"<font face=\"$NormalFont\" size=\"15\" color=\"#E0E0E0\">";
    int end = static_cast<int>(gLines.size()) - gScroll, beg = end - rows; if (beg < 0) beg = 0;
    for (int i = beg; i < end; ++i) t += (gLines[i][0] == ']' ? L"<font color=\"#BFA55F\">" + Esc(gLines[i]) + L"</font>" : Esc(gLines[i])) + L"<br>";
    for (int i = end - beg; i < rows; ++i) t += L"<br>";
    t += L"<font color=\"#FFE9B0\">]" + Esc(gInput.substr(0, gCursor)) + (key.back() == '_' ? L"_" : L"|") + Esc(gInput.substr(gCursor)) + L"</font></font>";
    gfx::Value f; if (gfx::Get(gMovie, "_root.dmcon", &f)) f.Set("htmlText", gfx::Value(t.c_str())); else gMovie = nullptr;
}
}
