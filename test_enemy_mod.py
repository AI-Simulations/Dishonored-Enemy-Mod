"""Checks that need no game: the built DLLs and the rules the user set for the mod."""
import re, struct, unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parent; D1 = ROOT / "d1"

def machine(p):
    d = p.read_bytes(); o = struct.unpack_from("<I", d, 0x3C)[0]
    return d[o:o + 4] == b"PE\0\0" and struct.unpack_from("<H", d, o + 4)[0]

def src(*names): return "\n".join((D1 / n).read_text(encoding="utf-8") for n in names)

class D1Mod(unittest.TestCase):
    def test_dll_is_32_bit(self):
        p = ROOT / "build" / "enemy_mode.dll"
        if not p.exists(): self.skipTest("run build.bat")
        self.assertEqual(machine(p), 0x14C)

    def test_console_keys_without_tilde_key(self):
        c = src("console.cpp")
        for key in ("VK_F1", "VK_INSERT", "sc == 0x29", "VK_RETURN && (gShift || (GetKeyState(VK_SHIFT)"): self.assertIn(key, c)
        self.assertIn("if (!gOpen) { if (gMovie) Remove(); return; }", c, "the console field exists only while open")
        self.assertNotIn("DrawText", src("console.cpp", "sandbox.cpp", "main.cpp"), "the canvas is covered by the interface; text goes through Scaleform")

    def test_sandbox_messages_through_scaleform(self):
        c = src("console.cpp"); self.assertIn('"dmmsg"', c); self.assertIn("SandboxMessage()", c)

    def test_cod_cheats_exist(self):
        c = src("cheats.cpp"); names = re.search(r"kNames\[\] = \{(.*?)nullptr", c, re.S).group(1)
        for n in ("god", "demigod", "noclip", "ufo", "notarget", "give", "take", "timescale", "kill", "killall", "spawn", "map", "fast_restart", "playas", "respawns", "help", "cg_fov", "g_speed"):
            self.assertIn('"%s"' % n, names)
        for n in re.findall(r'"([a-z_]+)"', names):
            self.assertTrue(n in ("clear", "playas", "sandbox", "respawns", "distance", "help", "cmdlist", "quit", "map", "devmap", "disconnect") or ('c == "%s"' % n) in c, n)

    def test_no_d3d_hooks_outside_test_channel(self):
        shipped = src("main.cpp", "console.cpp", "menu.cpp", "cheats.cpp", "sandbox.cpp", "npc.cpp", "ue.cpp")
        self.assertNotRegex(shipped, r"Present|EndScene|IDirect3D|d3d9")
        self.assertIn("DISHMOD_TEST_DIR", src("testchan.cpp"))

    def test_settings_live_in_game_menus(self):
        m = src("menu.cpp")
        for fn in ("0xbe3690", "0xbdb450", "OnMissionSelected", "OnNewGameClicked", "SetNewGame", "OnSettingChange", "OnLeaveOptions"): self.assertTrue(fn in m, fn)  # FillCategories, BuildSetting
        self.assertNotRegex(src("main.cpp", "console.cpp"), r"VK_F[235-9]\b|VK_F1[0-2]\b", "no function-key cheats")

    def test_respawn_choices(self):
        c = src("main.cpp", "sandbox.cpp")
        self.assertIn("static const int v[] = {0, 1, 2, 3, 5, 10, 20, -1}", c)  # none ... unlimited
        self.assertIn("Distance()", c)

    def test_protagonist_choice_and_health(self):
        c = src("main.cpp", "sandbox.cpp")
        self.assertIn('{"Of the campaign", "Corvo", "Daud"}', c)
        self.assertIn("gSet[kProWho].value ? gSet[kProWho].value == 2 : DaudCampaign()", c)
        self.assertIn("S.proHp -= d; *dmg = S.proHp > 0 ? 0 :", c, "the mod keeps his health pool: the engine clamps his health to his type")
        self.assertIn("static void Rewire(UObject* faction)", c, "arc pylons spare him")
        self.assertIn("NPCs drown at once in deep water", c)
        self.assertIn("static Vec Entry(", c, "he enters next to a character, where the AI can walk")

    def test_critic_fixes(self):
        s = src("sandbox.cpp"); m = src("menu.cpp"); c = src("console.cpp"); ch = src("cheats.cpp")
        self.assertIn("S.proLeaveUntil = Now() + Delay() + 30", s, "after your death he moves on before hunting you again")
        self.assertIn("gSet[kGod].value == 2) { *dmg = (std::max)(Health(pawn) - 1, 0); return; }", s, "demigod is never killed by the sandbox")
        self.assertIn("for (int i = 0; i < c->subs.count; ++i) Grow(c->subs.data[i].settings)->id = kStartId", m, "Begin on every Mission Setup page")
        self.assertIn('L"MISSION SETUP"', m)
        self.assertIn('out->Set("DeviceSelectionMenu", gfx::Value(true))', m, "Mission Setup start is a link button, not a stepper")
        self.assertIn('fn == "DisplayStorageDeviceSelection" && gPending.open', m, "the button's click starts the mission")
        self.assertNotIn('"Not yet"', m)
        self.assertIn('._stepper_mc._txtValue_mc.txt", i);', m, "START shows on the button while it is not selected")
        self.assertIn('gfx::Invoke(gHideMain, "_root.newGame_mc._menu_mc", "InitInputs")', m, "the difficulty list gets its inputs back after the main bar closes")
        self.assertNotIn('"CloseMissionsMenu"', m, "MissionsMenu.Close reopens the main bar, which takes A and B from the setup page")
        self.assertIn("if (!m.empty() && MenuOpen()) m.clear();", c, "no sandbox line over Game Over or the pause menu")
        self.assertIn("int god = gSet[kGod].value; gSet[kGod].value = 0;", ch, "kill works in god mode, as in CoD")
        self.assertIn('return Map().find("MainMenu") == std::string::npos;', src("main.cpp"))

    def test_protagonist_plays_like_a_player(self):
        s = src("sandbox.cpp"); n = src("npc.cpp")
        for why, text in (("blink costs mana and plays the player's Blink", 'B.mana -= 20;'), ("blink needs the power", 'int level = Pw(kCBlink, kDBlink); if (!level || B.mana < 20) return false;'),
                          ("stealth: neutral to the soldiers until he is spotted", 'uint8_t d = B.alert ? 2 : 0;'), ("non-lethal takedown", '"DisDamageType_InstantSleep"'),
                          ("sleep darts", '"crossbow bolt" : "sleep dart"'), ("rooftops", "up to a rooftop"), ("elixirs", "drinks a health elixir"), ("loot", '"DisWhaleBoneCharm"'),
                          ("objectives", '"DishonoredObjective"'), ("security devices", "static void SwitchOff(UObject* t)"), ("stuck re-entry kept", "protagonist stuck: re-enters near his target")):
            self.assertIn(text, s, why)
        self.assertIn("0x64ef30", n, "line checks go to UWorld::SingleLineCheck")
        self.assertNotIn("ue::All", s[s.index("static void ProBrain()"):s.index("void SandboxDamage")], "no object scans in the brain: Refresh() caches them")

    def test_protagonist_powers_page(self):
        m = src("main.cpp"); menu = src("menu.cpp"); s = src("sandbox.cpp"); h = src("mod.h")
        rows = re.findall(r'\{"(\w+)", "([^"]+)", (LEVELS|\{[^}]*\}), (\d)\}', m[m.index("Setting gPow[kPowCount] = {"):m.index("Setting gMine[kMineCount]")])
        self.assertEqual([r[1] for r in rows], ["Powers Preset", "Blink", "Dark Vision", "Bend Time", "Possession", "Devouring Swarm", "Windblast", "Blink", "Void Gaze", "Summon Assassin", "Pull", "Bend Time", "Protagonist Chaos", "Ending Path"])
        self.assertTrue(all(r[3] == "2" for r in rows[1:12]), "every power is on by default")
        self.assertEqual(len(re.search(r"enum Pow \{([^}]*)\}", h)[1].split(",")), len(rows) + 1)
        self.assertIn('{"All", "None", "Campaign default"}', m)
        self.assertIn('WritePrivateProfileStringA("Powers"', m); self.assertIn('GetPrivateProfileIntA("Powers"', m)
        self.assertIn("Corvo's Powers", menu); self.assertIn("Daud's Powers", menu)
        self.assertLess(menu.index("Daud's Powers"), menu.index("Grow(c->subs.data[i].settings)->id = kStartId"), "Begin on the power pages too")
        brain = s[s.index("static void ProBrain()"):s.index("void SandboxDamage")]
        for cast, gate in (("BendTime(true)", "Bend"), ("WindBlast()", "Pw(kCWind, -1)"), ("Swarm(foe)", "Pw(kCSwarm, -1)"), ("Summon(foe)", "Pw(-1, kDSummon)"), ("Pull(foe)", "Pw(-1, kDPull)"), ("DarkVision()", "Pw(kCDark, kDGaze)"), ("Possess(h, target)", "Pw(kCPossess, -1)")):
            for line in brain.split("\n"):
                if cast in line: self.assertRegex(line[:line.index(cast)], r"Pw\([^)]*" + re.escape(gate.replace("Pw(", "")), cast)

    def test_player_loadout_and_play_as(self):
        m = src("main.cpp"); menu = src("menu.cpp"); ch = src("cheats.cpp"); s = src("sandbox.cpp"); h = src("mod.h")
        self.assertIn('{"As the enemy", "As the campaign", "None", "All", "Custom"}', m, "weapon and power presets")
        rows = re.findall(r'\{"(\w+)", "[^"]+", (?:ONOFF|LEVELS), \d\}', m[m.index("Setting gMine[kMineCount] = {"):m.index("void PowerPreset")])
        self.assertEqual(len(re.search(r"enum Mine \{([^}]*)\}", h)[1].split(",")), len(rows) + 1, "one row per item and power")
        self.assertIn('WritePrivateProfileStringA("Loadout"', m); self.assertIn('GetPrivateProfileIntA("Loadout"', m)
        self.assertIn('"Transversal", "DaudDarkVision", "SummonAssassin"', ch, "Daud's engine power names")
        self.assertIn('ue::Call(p, "OnAddInventoryItem", &act)', ch, "items through the game's own add-item action")
        self.assertIn('ue::Call(c, "AddPower", &p); else ue::Call(c, "RemovePower", &p.n)', ch)
        self.assertIn("LoadoutApplied(); return; }", m, "yours again after a mission script's own loadout")
        self.assertIn("if (gSet[k].value == kCustom)", menu, "item rows only under Custom")
        self.assertIn("if (enemy) for (int i : {kRespawns, kDistance, kDelay, kHealth})", menu, "enemy rows only when playing a soldier")
        self.assertIn('reinterpret_cast<void(__thiscall*)(UObject*, DisCategory*)>(0xbe3840)(m, &c)', menu, "rebuilt in place through RefreshCategory")
        self.assertIn('#include "roster.inc"', menu); self.assertTrue((ROOT / "tools" / "mission_roster.py").exists())
        inc = (D1 / "roster.inc").read_text()
        self.assertGreaterEqual(len(re.findall(r"\{-?\d+, 0x[0-9a-f]+\}", inc)), 9, "the campaign's missions at least")
        self.assertIn("(role != 7 && RoleMatch(n) != role ? 1e9f : 0)", s, "a living soldier of the chosen type first")
        self.assertNotIn("SpawnNpc", s[s.index("static UObject* FindBody"):s.index("static void Loadout")], "takeovers never spawn a body")

    def test_setup_page_everywhere(self):
        menu = src("menu.cpp"); s = src("sandbox.cpp"); tool = (ROOT / "tools" / "mission_roster.py").read_text()
        self.assertIn('HideStartScreen(m);', menu, "no PRESS ANY KEY / logo through the page")
        self.assertIn('ui->at<UObject*>(0x2ec)', menu, "DLC menus: the page in the UI manager's pause-menu movie")
        self.assertIn('LoadPackage("UI_PauseMenu_SF")', menu)
        self.assertIn('|| DLCMenu(o))) {', menu, "New Game and missions of the DLC menus get the page too")
        self.assertIn('gPending.movie->at<int>(0x310)', menu, "DLC missions by the menu's own first mission number")
        self.assertIn('m_MissionsGame', tool, "missions and levels from the game's own list")
        self.assertIn('loaded + 75', tool, "a second sample after a minute of play")
        self.assertIn('ue::Cls("DishonoredSpawner")', s, "scripted arrivals from the level's spawners")
        inc = (D1 / "roster.inc").read_text()
        for n in (0, 8, 12, 14, 17, 19): self.assertRegex(inc, r"\{%d, 0x" % n)

    def test_chaos_rows(self):
        m = src("main.cpp"); menu = src("menu.cpp"); s = src("sandbox.cpp")
        self.assertIn('{"ProtagonistChaos", "Protagonist Chaos", {"Low", "High", "Random"}, 0}', m)
        self.assertIn('{"EndingPath", "Ending Path", {"As the campaign", "Low chaos", "High chaos", "Random"}, 0}', m, "a save is left alone by default")
        self.assertIn("if (gPath == 2) return;  // never touches a save the player did not ask to change", s); self.assertNotIn("AddDarkness(2); Log", s.replace("if (gPath == 1) AddDarkness(2); Log", ""))
        self.assertIn("rats kill %s (kills %d, non-lethal %d)", s, "bodies the rats eat count")
        self.assertIn("static bool Marked(UObject* o)", s, "objective targets are hidden TargetPoints"); self.assertIn("if (Marked(m.first)) consider(m.first, 2,", s)
        self.assertIn("Player()->at<TArray<UObject*>>(0x122c)", s, "runes come from the Heart's target list"); self.assertNotIn('"DisStatPickup"}) for', s)
        self.assertNotIn("Chaos", m[m.index("Setting gSet[kCount] = {"):m.index("#define LEVELS")], "not in the table both games share")
        self.assertIn("for (int i : {kChaos, kPath}) v.push_back(kPowId + i);\n        AddSub(c, \"Protagonist\", v);", menu, "on the Protagonist page, Begin row after them")
        self.assertIn("for (int i = 1; i <= kDBend; ++i)", m, "the powers preset leaves them alone")
        self.assertIn("if (gChaos >= 0) return;", s, "Random is rolled once per mission"); self.assertIn("void SandboxRestart() { gChaos = gPath = -1;", s)
        self.assertIn('" plays high chaos" : " plays low chaos"', s, "shown in the start message")
        self.assertIn("want = gPath ? (std::max)(v, 200) : (std::min)(v, 11)", s, "below the first darkness level, or above the one every mission asks for")
        self.assertIn('ue::Call(ch, "AddDarkness", &v)', s, "the game's own chaos counter")
        self.assertIn("else { *dmg = 0; if (std::find(B.spare.begin(), B.spare.end(), pawn) == B.spare.end()) B.spare.push_back(pawn); }", s, "low chaos: his killing blows knock out")
        self.assertIn('"DisDamageType_Assassination"', s); self.assertIn("Lethal() && Pw(kCSwarm, -1)", s); self.assertIn("Lethal() && Pw(-1, kDSummon)", s)

    def test_mission_opening_runs_fast_and_is_waited_for(self):
        s = src("sandbox.cpp"); c = src("cheats.cpp"); t = s[s.index("void SandboxTick(float) {"):]
        self.assertLess(t.index("!OpeningTick(p)"), t.index("if (!gSet[kRole].value)"), "in every Play As, before the sandbox's own phases")
        self.assertIn("InterpRate(p, 8)", s, "the Matinee that carries the player (Samuel's boat) plays faster")
        self.assertIn("if (O.fast) InterpRate(p, 0); O.open = false;", s, "and gets its own rate back once the player has control")
        self.assertIn('ue::Set(i, "PlayRate", rate)', s); self.assertIn("a == base || a == p || a == pc", s, "only the Matinees that move the player, his boat or his camera")

    def test_timescale_scales_the_world_dilation_the_game_sets(self):
        c = src("cheats.cpp"); m = src("main.cpp")   # SetGameSpeed and TimeDilation writes were undone every tick by DishonoredGameInfo's time update
        self.assertIn("0xd9, 0x98, 0x84, 0x03, 0x00, 0x00", c); self.assertIn("Hook(0x9fd784, reinterpret_cast<void*>(ScaledDilation), 6)", c)
        self.assertIn("fmul dword ptr [gWorldScale]", c); self.assertIn("static void SetWorld(float timescale) { gWorldScale = timescale; }", c); self.assertIn("HookTimeScale(); }", m)

if __name__ == "__main__": unittest.main()
