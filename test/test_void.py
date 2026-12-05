"""Checks of the Dishonored 2 / Death of the Outsider build that need no running game: python test/test_void.py
The exe checks are skipped when a game is not installed."""
import os, re, struct, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = {'d2': r'E:\Dishonored - Complete Collection\Dishonored 2\Dishonored2.exe', 'doto': r'E:\Dishonored - Complete Collection\Dishonored - Death of the Outsider\Dishonored_DO.exe'}
STAMP = {'d2': 0x5c050611, 'doto': 0x5c0584aa}
def read(p): return open(os.path.join(ROOT, p), encoding='utf-8', errors='replace').read()
def settings(src):
    body = src[src.index('Setting gSet[kCount] = {'):]; body = body[:body.index('\n};')]
    return [(m[0], m[1], re.findall(r'"([^"]*)"', m[2]), int(m[3])) for m in re.findall(r'\{"(\w+)", "([^"]+)", \{([^}]*)\}, (\d+)\}', body)]
class Pe:
    def __init__(self, path):
        self.d = open(path, 'rb').read(); e = struct.unpack_from('<I', self.d, 0x3c)[0]; self.machine, n, self.stamp = struct.unpack_from('<HHI', self.d, e + 4)
        opt = e + 24; size = struct.unpack_from('<H', self.d, e + 20)[0]; self.dirs = opt + 112; self.secs = []
        for i in range(n):
            s = opt + size + 40 * i; vs, va, rs, ro = struct.unpack_from('<IIII', self.d, s + 8); self.secs.append((va, max(vs, rs), ro))
    def off(self, rva):
        for va, size, ro in self.secs:
            if va <= rva < va + size: return ro + rva - va
        raise ValueError(hex(rva))
    def exports(self):
        rva = struct.unpack_from('<I', self.d, self.dirs)[0]; o = self.off(rva); n, names = struct.unpack_from('<I', self.d, o + 24)[0], struct.unpack_from('<I', self.d, o + 32)[0]
        out = []
        for i in range(n): p = self.off(struct.unpack_from('<I', self.d, self.off(names) + 4 * i)[0]); out.append(self.d[p:self.d.index(b'\0', p)].decode())
        return out
def test_settings_match_dishonored_1():
    a = settings(read('d1/main.cpp')); b = settings(read('void/main.cpp')); assert len(a) == len(b) == 17
    for x, y in zip(a, b):
        assert x[0] == y[0] and x[1] == y[1] and x[3] == y[3], (x[0], y[0])      # key, label, default
        assert len(x[2]) == len(y[2]), x[0]                                        # same number of choices
        if x[0] not in ('PlayAs', 'Protagonist'): assert x[2] == y[2], x[0]         # other enemies and protagonists in these games
    assert b[0][2][0] == 'The protagonist' and b[0][2][-1] == 'Nearest enemy' and b[0][3] == 0   # off by default
    ids = re.search(r'enum Id \{([^}]*)\}', read('void/mod.h'))[1]; assert ids == re.search(r'enum Id \{([^}]*)\}', read('d1/mod.h'))[1]
def test_doto_roles():
    r = re.search(r'kDotoRoles\[\] = \{([^}]*)\}', read('void/main.cpp'))[1]; names = re.findall(r'"([^"]*)"', r)
    assert len(names) == 8 and names[0] == 'The protagonist' and names[-1] == 'Nearest enemy'
def test_offsets_known_in_both_games():
    rows = re.findall(r'X\((\w+), (-?\w+), (-?\w+)\)', read('void/offsets.inc')); assert len(rows) > 40
    only_d2 = {'arkCpntMana_m_maxAttributeIndex'}                                 # Death of the Outsider has no mana pool attribute; the code checks for -1
    only_doto = {'idGameLocal_m_factionManagerDLC', 'arkFactionManagerDLC_m_factionRelationshipTable', 'arkFactionManagerDLC_m_declFactionList'}   # its own faction manager
    for n, a, b in rows: assert (a != '-1' or n in only_doto) and (b != '-1' or n in only_d2), n
def test_console_keys():
    s = read('void/console.cpp')
    for k, v in (('kKeyGrave', '0x29'), ('kKeyF1', '0x3b'), ('kKeyInsert', '0xd2'), ('kKeyEnter', '0x1c')): assert re.search(r'%s = %s\b' % (k, v), s), k
    assert 'gSet[kConsole].value' in s            # the Options row can switch the console off
def test_no_present_hook():
    for f in os.listdir(os.path.join(ROOT, 'void')):
        if f.endswith('.cpp') and f != 'probe.cpp':   # the test channel reads the back buffer, it hooks nothing either
            s = read('void/' + f); assert 'Present' not in s and 'd3d11' not in s.lower(), f
def test_engine_addresses_fit_the_exes():
    rows = re.findall(r'\{"(\w+)", (0x[0-9a-f]+|0), (0x[0-9a-f]+|0), "([^"]*)"\}', read('void/engine.cpp')); assert rows
    for game, col in (('d2', 1), ('doto', 2)):
        if not os.path.exists(EXE[game]): print('   (no %s exe, skipped)' % game); continue
        pe = Pe(EXE[game]); assert pe.stamp == STAMP[game]
        for r in rows:
            rva = int(r[col], 16)
            if not rva or not r[3]: continue
            o = pe.off(rva)
            for i, b in enumerate(r[3].replace(' ', '')[j:j + 2] for j in range(0, len(r[3].replace(' ', '')), 2)):
                assert b == '??' or pe.d[o + i] == int(b, 16), (game, r[0], i)
    s = read('void/proxy.cpp'); assert '0x5c050611' in s and '0x5c0584aa' in s
def test_dll():
    for name in ('d2_dinput8.dll', 'doto_dinput8.dll'):
        p = os.path.join(ROOT, 'build', name)
        if not os.path.exists(p): print('   (%s not built, skipped)' % name); continue
        pe = Pe(p); assert pe.machine == 0x8664 and 'DirectInput8Create' in pe.exports(), name
def test_hidden_runner_rules():
    s = read('tools/hidden_run_void.py')
    assert '"r_windowWidth": "1280"' in s and '"r_windowHeight": "720"' in s and '"r_fullscreen": "0"' in s and '"s_MasterBus_Gain": "0"' in s
    assert 'CreateDesktopW' in s and 'GAME_LOCK' in s and 'SetMute(1' in s and 'tree_hash' in s and 'min(opt.seconds, 1400)' in s
def test_cod_commands():
    s = read('void/cheats.cpp')
    for c in ('god', 'demigod', 'noclip', 'notarget', 'give', 'kill', 'killall', 'timescale', 'spawn', 'goto', 'bring', 'fast_restart', 'map_restart', 'devmap', 'mapname', 'cmdlist', 'clear'):
        assert re.search(r'"%s", "' % c, s), c                                        # registered with a description
    e = read('void/engine.cpp'); body = e[e.index('bool SetTimeScale'):]; body = body[:body.index('\n}\n')]
    assert body.index('if (s == 1) return true') < body.index('PatchImport')            # the clock is only touched once timescale is used
def test_setup_step_has_every_setting():
    s = read('void/menu.cpp'); assert 'Setting& s = *rows[gStep - 1]' in s and 'gStep = gStep == n ? 0 : gStep + 1' in s and 'auto rows = Rows(true)' in s   # the shared settings and the power rows
def test_protagonist_moves_on_after_a_kill():
    s = read('void/sandbox.cpp'); die = s[s.index('static void Die()'):]; die = die[:die.index('\n}\n')]
    assert 'proLeaveUntil = Now() + Delay() + 30' in die and 'Now() < S.proLeaveUntil' in s
def test_doto_factions_and_health():
    # Death of the Outsider keeps the faction relations in arkFactionManagerDLC; its max-health getter is one slot later
    npc, off = read('void/npc.cpp'), read('void/offsets.inc')
    assert 'X(idGameLocal_m_factionManagerDLC, -1, 0x1f8340)' in off and 'arkFactionManagerDLC_m_factionRelationshipTable' in npc
    assert 'gGame == kDoto ? 28 : 27' in npc
    assert 'if (base > 0) SetHealth(p, base)' in read('void/sandbox.cpp')
def test_animals_are_no_body():
    s = read('void/sandbox.cpp')
    assert 'static bool Animal(' in s and '|| Animal(n)) continue;' in s
def test_options_rows_on_gameplay_tab():
    m = read('void/menu.cpp')
    assert 'Prepare(i, 0)' in m and 'At<int>(setting, kSettingCategory) != 0) insert()' in m
def test_spawned_characters_are_woken_up():
    # a character is only pre-spawned by its spawner or by Create: it thinks and is drawn after idEntity's wake-up
    e, n = read('void/engine.cpp'), read('void/npc.cpp')
    assert '{"Wake", 0x9f6750, 0xa81bb0,' in e and '{"DeclGrow", 0x8a17b0, 0x91fdd0,' in e
    sp = e[e.index('void* Spawn('):]; sp = sp[:sp.index('\n}\n')]
    assert sp.index('Register') < sp.index('Sym("Wake")') and 'idEntity_m_savegameFlags' in sp
    assert 'Off(idEntity_renderModelInfo)' in n and 'X(idEntity_renderModelInfo, 0xf0, 0xf8)' in read('void/offsets.inc')   # woken only with its model loaded
def test_protagonist_has_a_fighting_mind():
    s, n = read('void/sandbox.cpp'), read('void/npc.cpp')
    assert 'deadlyshadow_entity.def' in s and 'deadlyshadow_entity_corvo.def' in s and 'kProDrop = "DeadlyShadow"' in s   # the power's own component crashes outside the power
    assert 'kProTake = "*,' in s and 'SpawnNpc(d, at, 0, donor, donor ? kProTake : "", drop, side)' in s
    assert 'void* FactionDecl(int idx)' in n and 'Sym("FindDecl"))(kind, name, 1, 0)' in n                              # its side is part of what it is made of
    sp = s[s.index('static bool SpawnPro('):]; assert sp.index('S.proFaction = ProFaction(); if (void* p = Player()) Sides(p);') < sp.index('MakePro(at)')
def test_respawn_is_far_from_the_death_and_the_protagonist():
    s = read('void/sandbox.cpp'); fb = s[s.index('static void* FindBody('):]; fb = fb[:fb.index('\n}\n')]
    assert 'd < distance ? 100000.f' in fb and 'dp < kProClear ? 50000.f' in fb and 'FindBody(S.deathPos,' in s
def test_dead_protagonists_are_no_target():
    s, c = read('void/sandbox.cpp'), read('void/cheats.cpp')
    assert 'pro && Health(pro) > 0 &&' in c                                              # name lookups skip a corpse
    assert 'gBodies' in s and 'Bodies(true);' in s and '"sandbox_", 8)' in s             # old bodies leave, and are no body to play
def test_options_poll_checks_the_screen_first():
    m = read('void/menu.cpp'); poll = m[m.index('PollMine'):]
    assert 'SectionAlive(' in m and 'Rtti' in m[m.index('SectionAlive('):][:400] and poll.index('SectionAlive(') < 600
    tick = m[m.index('static void PollTick()'):]; tick = tick[:tick.index('\n}\n')]
    assert 'Off(idGameLocal_m_gameTimeManager)' in tick and 'frame != lastFrame' in tick and tick.index('gFirstRow = -1') < tick.index('PollMine(gSection)')   # the pause menu is closed once the game counts frames again
def test_test_commands_stay_out_of_a_normal_run():
    c = read('void/cheats.cpp'); names = c[c.index('kNames[]'):c.index('CheatNames()')]
    assert names.index('nullptr, nullptr') < names.index('"graft"') and 'if (!eng::TestDir().empty()) for (const char* const* n = TestNames()' in read('void/console.cpp')
def test_spawn_refuses_defs_that_crash():
    c = read('void/cheats.cpp'); f = c[c.index('bool SpawnAllowed('):]; f = f[:f.index('\n}\n')]
    assert '"models/powers/"' in f and '"mimic"' in f and '"models/characters/"' in f            # allow-list, the powers' parts stay out
    assert c.index('!SpawnAllowed(def)') < c.index('e = SpawnNpc(def.c_str()')                  # asked before anything is made
def test_watch_is_a_test_command():
    c = read('void/cheats.cpp'); names = c[c.index('kNames[]'):c.index('CheatNames()')]
    assert names.index('nullptr, nullptr') < names.index('"watch"') and names.index('nullptr, nullptr') < names.index('"pro"')
def test_protagonist_powers_cost_mana():
    p = read('void/pro.cpp'); spend = p[p.index('bool ProSpend('):]; spend = spend[:spend.index('\n}\n')]
    assert 'gPro.mana -= cost' in spend and 'gPro.manaElixirs' in spend and 'return false' in spend     # no mana and no vial: no power
    for name in ('Far Reach', 'Domino', 'Doppelganger', 'Mesmerize', 'Shadow Walk', 'Blink', 'Possession', 'Bend Time', 'Windblast', 'Devouring Swarm', 'Displace', 'Foresight', 'Semblance'): assert '"%s"' % name in p, name
    assert 'if (!ProSpend(pro, power)) return false;' in p[p.index('bool ProHop('):]              # her travel power too
    assert 'ProDrink(pro, S.proPool, S.proMax)' in read('void/sandbox.cpp')                       # hurt, she drinks an elixir (a counted one)
def test_protagonist_travels_by_the_games_own_power():
    e, p, s = read('void/engine.cpp'), read('void/pro.cpp'), read('void/sandbox.cpp')
    assert '{"DoubleFarReach", 0x582f70, 0,' in e and '{"DoubleBlink", 0x582e60, 0,' in e and 'bool DoubleWithoutPower(bool on)' in e
    assert 'Sym(farReach ? "DoubleFarReach" : "DoubleBlink")' in p and 'DoubleWithoutPower(false)' in s   # the engine patch only lasts while the sandbox has a double
def test_protagonist_style_decides_stealth():
    s = read('void/sandbox.cpp'); b = s[s.index('static void Brain()'):]; b = b[:b.index('\n}\n')]
    assert 'style == 0 ? !alert : style == 1 ? !alert && d > 12 : false' in b and 'SeenBy(pro)' in b and 'isBehind' in b and 'Knock(prey)' in b
    assert 'S.sneak ? 1 : 2' in s                                                               # sneaking, her side and yours are not at war
def test_protagonist_plays_the_mission():
    p, s = read('void/pro.cpp'), read('void/sandbox.cpp')
    assert 'arkEntityMarkerObjective' in p and 'arkGameLogicStateInGame' in p and 'arkCpntPickable' in p and 'arkCpntWallOfLight' in p and 'arkCpntOpenable' in p
    b = s[s.index('static void Brain()'):]; assert 'ProGoal(at,' in b and 'ProReached(pro, goal)' in b and 'gSet[kProHunt].value == 1 && !leaving' in b
def test_power_rows_are_a_table_of_their_own():
    m = read('void/main.cpp'); body = m[m.index('Setting gPower[kRowCount] = {'):]; body = body[:body.index('\n};')]
    keys = re.findall(r'\{"(Power\w+)", "([^"]+)"', body); assert len(keys) == 14 and 'Setting gPower[kRowCount]' in m and keys[0] == ('PowerPreset', 'Protagonist Powers')
    assert [k[1].split(':')[0] for k in keys[1:]] == ['Emily'] * 5 + ['Corvo'] * 5 + ['Billie'] * 3            # labelled per character
    assert '{"All", "None", "Campaign default"}, 0}' in body and 'LV {"Off", "Level 1", "Level 2"}, 2' in m and 'ON {"Off", "On"}, 1' in m   # everything on by default
    assert len(settings(m)) == 17                                                                              # the shared table is untouched
    assert 'for (auto& s : gPower) job->rows.push_back({s.key, s.value})' in m and 'for (auto& s : gPower) { int v = GetPrivateProfileIntA' in m
    assert 'bool ProHas(int power) { return PowerLevel(power) > 0 &&' in read('void/pro.cpp')                  # a power that is off is never cast
    menu = read('void/menu.cpp'); assert 'gShown = Rows()' in menu and 'gIds[i], gRows[i].setting' in menu and 'kMaxRows = 28' in menu
def test_chaos_rows():
    m, s, h = read('void/main.cpp'), read('void/sandbox.cpp'), read('void/mod.h')
    assert '{"ProtagonistChaos", "Protagonist Chaos", {"Low", "High", "Random"}, 0}' in m and '{"EndingPath", "Ending Path", {"As the campaign", "Low chaos", "High chaos", "Random"}, 0}' in m
    assert 'enum { kRowChaos = kPowerCount + 1, kRowEnding, kRowPage, kRowCount };' in h and 'r.push_back(&gPower[kRowChaos]); r.push_back(&gPower[kRowEnding]);' in m
    assert 'if (S.player) SandboxRestart(); DecideChaos();' in s                                   # once per mission
    c = s[s.index('static void ChaosTick('):]; c = c[:c.index('\n}\n')]
    assert 'arkCpntPlayerChaos' in c and 'if (S.lowEnding) { level = 0; points = 0; }' in c        # the game's own chaos state
    assert c.index('if (!S.ownEnding)') < c.index('if (S.lowEnding)') and 'return; }' in c[c.index('if (!S.ownEnding)'):c.index('if (S.lowEnding)')]   # as the campaign: never written
    k = read('void/npc.cpp'); k = k[k.index('bool Knock(void* e)'):]; k = k[:k.index('\n}\n')]
    assert 'Sym("SleepHealth")' in k and 'return false' in k and '{"SleepHealth", 0x855c60, 0x8d2e10,' in read('void/engine.cpp')   # asleep, not dead
    assert 'X(arkCpntPlayerChaos_m_currentChaosLevel, 0x20, 0x20)' in read('void/offsets.inc')
    assert '" plays " + (S.lowChaos ? "low" : "high") + " chaos"' in s and 'bool choke = S.lowChaos' in s and 'if (S.lowChaos) { AcquireSRWLockExclusive(&gSpareLock)' in s
def test_protagonist_does_not_fall_to_her_death():
    s = read('void/sandbox.cpp')
    assert 'S.hopTo = to; S.hopAt = Now(); }' in s and 'if (S.hopAt) return;' in s and 'if (n != pro && Health(n) > 0) Remember(Origin(n))' in s and 'falling && at.z < S.safe.z - 6' in s and 'if (!falling && ProGround(at, 1.5f, ground)' in s and 'gPro.visited.push_back(S.goalKey)' in s
def test_objective_places_without_markers():
    p = read('void/pro.cpp'); f = p[p.index('std::vector<Goal> ProMarkers()'):p.index('std::vector<Goal> ProLoot()')]
    assert 'if (!r.empty()) return r;' in f and 'n.find("marker")' in f and '"contract"' in f
def test_enemy_rows_only_when_playing_an_enemy():
    m = read('void/main.cpp'); r = m[m.index('std::vector<Setting*> Rows(bool all)'):]; r = r[:r.index('\n}\n')]
    assert 'r.push_back(&gPageSolo); if (gPageSolo.value == 0) add({kGod, kMana, kAmmo, kNoTarget, kConsole}); else mine(gPageSolo.value - 1); return r; }' in r      # no enemy mode rows for the protagonist
    assert 'int page = all ? -1 : gPower[kRowPage].value' in r                                                # pages: never more rows than setting ids
    menu = read('void/menu.cpp'); assert 'if (IsRoleRow(&s) || IsPageRow(&s)) { gRebuild = true; gChanged = &s; gRebuildDue = Now() + 0.4; }' in menu and 'vt[8])(s); reinterpret_cast<void (*)(void*, void*)>(vt[4])(s, file)' in menu
def test_play_as_lists_the_enemies_of_the_level():
    m, s = read('void/main.cpp'), read('void/sandbox.cpp')
    assert 'if (r == 0 || r == 7 || (live >> r & 1) || r == cur)' in m and 'r.push_back(RoleRow());' in m
    assert 'unsigned RoleMask() { if (InMission()) return SandboxRoles(); return RosterOf(!gPending.empty() ? gPending : gLastMap); }' in m   # before a mission: the table
    inc = read('void/roster.inc'); assert '#include "roster.inc"' in m and os.path.exists(os.path.join(ROOT, 'tools', 'void_roster.py'))
    for k in re.findall(r'"([a-z0-9_ ]+_p[a-z0-9_ ]*)"', m[m.index('kMissionsD2'):m.index('std::string MapKey')]):
        for name in k.split(): assert 'R("%s",' % name in inc, name                # every mission map has its kinds
    f = s[s.index('unsigned SandboxRoles()'):]; f = f[:f.index('\n}\n')]; assert 'Hostile(n) && Health(n) > 0' in f and '1u << RoleOf(n)' in f
    b = s[s.index('static bool Become(void* body)'):]; b = b[:b.index('\n}\n')]
    assert 'Remove(body); Teleport(at, yaw, 0);' in b and 'SpawnNpc' not in b                    # always a body that lived in the level
    assert 'bool other = chosen && chosen != 7 && chosen != raw;' in b and '" is left)"' in b      # none of the chosen kind: said in the message
def test_loadout_rows():
    l, m = read('void/loadout.cpp'), read('void/main.cpp')
    keys = re.findall(r'\{\{"(Your\w+)", "([^"]+)"', l); assert len(keys) == len(set(k for k, _ in keys)) >= 30    # one ini key per row
    for stem in ('grapple', 'blink_billie', 'bolt_tranquilizer', 'stun_mine', 'gaussgun'): assert '"%s"' % stem in l
    assert 'if (preset < 2) continue;' in l                                    # As the campaign / As the enemy: the inventory is not touched
    assert 'for (Setting* s : LoadoutRows(-1)) job->rows.push_back({s->key, s->value})' in m and 'mine(gPageSolo.value - 1)' in m and 'if (page == 3 || page == 4) mine(page - 3);' in m
    assert 'if (stem != part) continue;' in read('void/sandbox.cpp') and '"gun_player"' in l and '"ply_sword"' in l and 'ItemSetQuantity' in read('void/engine.cpp')
def test_options_rows_stay_open_at_the_main_menu():
    assert 'frame != lastFrame && gArmed && still >= 3' in read('void/menu.cpp')
def test_a_hop_is_not_a_fall():
    s = read('void/sandbox.cpp'); assert 'if (hopped && ProGround(at, 3, known)) { S.safe = at; lastZ = at.z; }' in s and '!hopped && lastZ - at.z > 2.5f' in s
def test_no_hop_into_the_air_towards_a_prey():
    assert 'if (!found && !onMission && ProGround(dest - dir * (2.2f / l), 6.f, sure)) { to = sure; found = true; }' in read('void/sandbox.cpp') and 'if (!found) { static double said;' in read('void/sandbox.cpp')
def test_kills_are_counted_by_who_struck():
    s, n = read('void/sandbox.cpp'), read('void/npc.cpp')
    assert 'arkCpntHealth_m_attackerResponsibleForIncapacitated' in s and '(by != Player() && StruckByMod(id))' in s
    assert 'if (!gNoCredit)' in n and 'gNoCredit = true; for (void* e : Npcs())' in read('void/cheats.cpp')
def test_selection_returns_to_the_changed_row():
    menu = read('void/menu.cpp'); assert 'gMoveDown = gFirstRow + i' in menu
    assert 'gMoveAt = Now() + 0.07; MovieKey(gSection, down); return;' in menu and 'Sym("IggyDispatch")' in menu and 'InjectKey(0xd0' not in menu   # the movie gets Iggy key events; the engine's event queue does not reach it
    assert 'PendingMission(chapter > 0 ? chapter - 1 : (slot - 21) % 30, map.c_str())' in menu and 'game.details' in menu and 'if (gStep == 0 && !gSet[kRole].value)' in menu and 'if (gStep < 1 || gStep > n) return "";' in menu
    for gone in ('no row answers', 'the section is gone', 'is not a settings list', 'rows closed', 'Log("options:'): assert gone not in menu
    m = read('void/main.cpp'); assert 'gSet[id].names[0] = gSet[kRole].value ? "As the enemy" : "Unchanged";' in m and 'custom();' in m
def test_objectives_come_from_the_gameflow_tasks():
    p = read('void/pro.cpp'); f = p[p.index('static std::vector<Goal> Gameflow('):p.index('std::vector<Goal> ProMarkers()')]
    assert 'arkGameflowNodeTask' in f and 'arkGameflowNodeTask_m_targetsToMark' in f and 'state != 2' in f
    assert 'return r.empty() ? next : r;' in f     # an active task without a place: the pending ones
    assert 'again.push_back({goal.key, Now() + 90})' in read('void/sandbox.cpp')     # given up is not for good
    assert '(RoleMask() >> gSet[kRole].value & 1) ? Val(kRole) : "Nearest enemy"' in read('void/menu.cpp')   # the summary names no kind the mission lacks
    assert 'goal.kind <= kGoalSide && Len(goal.at - at) < 8) { ProReached(pro, goal); return; }' in read('void/sandbox.cpp')   # a place off the floor
    assert 'if (!flow.empty()) return flow;' in p
def test_apply_question_is_answered_when_only_sandbox_rows_changed():
    m = read('void/menu.cpp'); assert 'Detour(Sym("MsgOpen"), MyMsgOpen, 16)' in m and 'if (gOurRow && !gGameRow && h >= 0)' in m and 'if (gAutoBox >= 0) AutoAnswer();' in m
def test_she_walks_by_the_games_navigation():
    n = read('void/npc.cpp'); s = read('void/sandbox.cpp'); e = read('void/engine.cpp')
    for sym in ('"NavInit"', '"NavAdd"', '"NavRemove"'): assert sym in e and sym in n, sym
    assert 'if (NavPoint(pro, c, on) && Len(on - c) < 1.5f' in s and '"NavPoint"' in e      # a hop lands on navmesh
    assert 'Hostile(n) && !Dormant(n) &&' in s      # the level's spare characters parked under the floor are nobody's prey
    assert '(At<uint32_t>(navC, 0x1c) & 0x7ffffc0)' in s and 'if (walk >= 0 && !stopped && Now() < moved + 6) return;' in s
    assert 'if (stepped && Len(to - hopFrom) < 2) stepped = false;' in s and 'hopFrom = at; ++S.blinks;' in s
    assert 'First the floor beside a soldier in reach' in s and 'if (NavPoint(pro, o + Vec3{1.2f, 0, 0}, on) && Len(on - o) < 3)' in s
    assert 'else if (Now() > stuckSince + (d < 6 ? 60 : 30))' in s and 'protagonist stood still for half a minute' in s and 'NavPoint(pro, behind, floor_)' in s      # no standing for minutes
    assert 'walk = WalkTo(pro, &dest, walk)' in s
def test_the_setup_step_is_a_page_of_the_options_menu():
    m = read('void/menu.cpp'); e = read('void/engine.cpp')
    for sym in ('"OptReg"', '"OptPick"', '"OptBack"', '"HomeShow"', '"EnableInputs"', '"MainMenuShow"'): assert sym in e and sym in m, sym
    assert 'if (gPage) shown = false;' in m and 'gShown.insert(gShown.begin(), &gStartRow)' in m          # only the sandbox rows, START first
    assert 'if (&s == &gStartRow) { s.value = v; PageStart(); return false; }' in m                        # START goes on with the held start
    assert 'gHeldGo = false; gStartSelf = nullptr; gStep = -1;' in m and 'gHomeDue = true;' in m           # Back drops it and shows the main menu
    assert 'At<int>(w, 0) = IsLink(&s) ? 5 : 0;' in m      # START is the menu's own button (a link row)
    assert 'char gLinkFn[48] = "_C_BackFromOptionSection";' in m and 'if (id == kSoundList && now - gAcceptAt < 0.4) InterlockedExchange(&gLinkHit, 1);' in m and 'if (now - gPageAt < 1.0) gAcceptAt = 0;' in m and 'return s == &gStartRow && gStartLink && gSound;' in m   # pressed: accept, then the list closing
    assert 'else if (id == kSoundList) gListAt = now;' in m and 'gRebuildAt = Now();' in m and 'if (gPage && !gRebuild && (at - gRebuildAt > 1.0 || gRebuildAt - at > 0.5))' in m   # a click or the pad closes the list without the accept sound: that close is a press too, not our own Rebuild
    assert 'ArgsReadable(fmt, a)' in e   # engine prints whose %s is no string are dropped, not formatted into an access violation
    assert 'Labels("Start", "Mission Setup");' in m and m.count('Labels(nullptr, nullptr)') >= 6          # the lent texts are given back
    assert 'gStill = 0;' in m                                                               # a page opened again is polled again
    assert 'if (!OpenPage() && !ShowStep()) Go();' in m                                                     # the question box stays as the way out
def test_native_travel_needs_the_components_states():
    p = read('void/pro.cpp')
    assert 'if (!TravelStates(c, &At<char>(c, Off(arkCpntDoppelganger_m_stateMachine)))) return false;' in p   # no state call on an empty list
    assert 'static void* tried;' in p and 'At<uintptr_t*>(c, 0)[3])(c)' in p                                   # the start is tried once per component
def test_she_stays_at_full_detail_far_from_the_player():
    assert '{"SetLod", 0x9fef40, 0,' in read('void/engine.cpp') and 'most = 0; GameScope s; return SetLodRaw(' in read('void/npc.cpp') and 'if (KeepDetailed(pro))' in read('void/sandbox.cpp')
def test_the_player_is_never_thrown_out_of_the_level():
    n = read('void/npc.cpp'); p = read('void/pro.cpp')
    assert 'if (e == Player() && !gRawDamage) { if (gSet[kGod].value == 1) return; float most = Health(e) * 4 + 20; if (most > 300) most = 300;' in n and 'if (points > most) points = most; }' in n
    assert 'if (foes[i] == p) gDominoYou = true; else gLinked.push_back' in p and 'for (auto& h : hurt) Damage(p, h.points);' in p
def test_the_setup_list_is_that_of_the_map_the_save_starts_in():
    m = read('void/main.cpp'); f = m[m.index('void PendingMission('):m.index('static bool InMission()')]
    assert 'gPending.find(start)' in f and "gPending.find(' ')" in f
def test_no_hop_on_the_spot_and_the_games_windblast():
    assert 'if (Len(to - at) < 1.5f) return;' in read('void/sandbox.cpp') and 'windDef = "models/powers/windblast/windblast_object.def"' in read('void/mod.h')
def test_objectives_come_before_far_loot():
    p = read('void/pro.cpp'); assert 'if (d < 20 && s < score)' in p and '(g.key == keep ? 1000.f : 0)' in p and 'const double patience = goal.kind >= kGoalRune ? 25 : 45;' in read('void/sandbox.cpp')
def test_respawns_row_counts_at_once():
    assert 'if (rule != -2 && S.phase == kPlaying) { S.lives = now;' in read('void/sandbox.cpp')
def test_a_big_hit_on_the_protagonist_counts_in_full():
    s = read('void/sandbox.cpp'); assert 'SetHealth(pro, kBodyHealth);' in s and 'return S.proPool > 0 ? (std::max)(cur, kBodyHealth) : 0;' in s
def test_setup_box_buttons_say_what_they_do():
    m = read('void/menu.cpp'); assert 'Labels(gStep == 0 ? "Start" : "Next", gStep == 0 ? "Settings" : "Change")' in m and 'if (gStep < 0) { Labels(nullptr, nullptr); return; }' in m and '"StrFind"' in read('void/engine.cpp')
def test_test_commands_are_refused_outside_a_test_run():
    c = read('void/cheats.cpp'); assert 'if (TestDir().empty()) for (const char* const* n = TestNames(); *n; n += 2) if (c == *n) return false;' in c
    names = c[c.index('nullptr, nullptr,'):c.index('const char* const* CheatNames()')]
    for n in ('"watch"', '"pro"', '"item"', '"optmode"', '"roster"'): assert n in names, n      # all after the first end mark: the test-only part
def test_an_unknown_enemy_is_no_grand_guard():
    s = read('void/sandbox.cpp'); f = s[s.index('static int RoleOf('):s.index('void* SandboxProtagonist()')]
    assert 'return 0;' in f and 'return 1;' not in f and 'role = raw ? raw : 1' in s
def test_no_target_is_the_engines_relationship_answer():
    e = read('void/engine.cpp'); c = read('void/cheats.cpp'); t = c[c.index('void CheatTick('):]
    d2, doto = re.search(r'\{"Relationship", 0x71d1d0, 0x454e20, "(\w+)", "(\w+)"\}', e).groups()
    assert 'MyRelationship, gGame == kDoto ? %d : %d)' % (len(doto) // 2 - 5, len(d2) // 2) in e   # whole instructions: d2 all 19 bytes, doto the three 5-byte movs
    assert '__except (EXCEPTION_EXECUTE_HANDLER) { return -1; }' in e[e.index('int Relationship('):]   # a character the manager does not hold made the game's own answer fault
    assert 'return f && to == f && from != f ? 0 : GameRelationship(m, from, to);' in e and '__except (EXCEPTION_EXECUTE_HANDLER) { return 1; }' in e[e.index('static int GameRelationship('):] and 'gFriendOfAll = p && gSet[kNoTarget].value ? p : nullptr;' in t
    assert 'SetRelation(' not in t and 'At<int>(r, 0xc) != me' in t and 'int rel = Relationship(e, p, !ntWas); if (rel < 0) continue;' in t   # no faction table; records of characters already fighting you
def test_sideless_spawns_go_after_the_game_gave_no_faction():   # the index is set a frame after the spawn: not checked at once
    n = read('void/npc.cpp'); c = read('void/cheats.cpp')
    assert n.count('gSided.push_back(') == 2 and 'Now() > gSided[i].since + 3' in n and 'has no side' not in c
def test_play_as_changes_the_list_in_place():   # no close and reopen of the screen: what the movie's tab buttons do (optionsList.data = settingsSorted[tab])
    m = read('void/menu.cpp'); e = read('void/engine.cpp'); r = m[m.index('static void Rebuild('):m.index('static uintptr_t gPollRet')]
    assert '"settingsSorted"' in m and '"settingsTabs"' in m and 'Iggy<int>("IggySetRef", &list, uintptr_t(0), "data", rows)' in m and '"initSelectedIndex", select' in m and '"enabled", 1' in m and 'FindScreen(f, &child' in m   # the pause menu has the screen deeper than the root's children
    assert r.index('inPlace = InPlace(') < r.index('vt[11]') and 'if (inPlace != 0) {' in r   # leaving and showing the section again only where the in-place change failed
    for n in ('IggyName', 'IggyNameRef', 'IggyArrayRef', 'IggyPathOfRef', 'IggyRefOfPath', 'IggyRefOfValue', 'IggyRefFree', 'IggyCall', 'IggySetBool', 'IggySetS32', 'IggySetRef', 'IggyGetS32', 'IggyTick'): assert '{"%s", 0x' % n in e, n
    p = m[m.index('static int InPlace2('):m.index('static int InPlace(void* s')]
    assert p.index('RestRows(f, &cont') < p.index('"enabled", 1') < p.index('Iggy<void>("IggyTick", f)')   # rows at rest before the selection, the movie ticked before the frame is drawn (no first row lit for a frame)
    assert 'gRebuildDue = Now() + 0.4' in m and 'Now() >= gRebuildDue' in m   # after the changed row's slide: a widget recycled mid-slide stayed frozen (Killcam)
def test_settings_are_written_off_the_frame():   # every WritePrivateProfileString rewrites the ini file: 60 ms of a frozen menu per change
    m = read('void/main.cpp'); f = m[m.index('void SaveSettings() {'):]; f = f[:f.index('\n}\n')]
    assert 'QueueUserWorkItem(' in f and 'if (j->gen > gSaveDone)' in f and f.index('job->rows.push_back') < f.index('QueueUserWorkItem(')
def test_a_map_without_enemies_says_so():   # Death of the Outsider's mission 1 starts on the Dreadful Wale, where nobody lives
    s = read('void/sandbox.cpp')
    assert 'static void* told; if (!h && told != p) { told = p; Msg("Nobody to play here: you take over an enemy in the next map.", 8); }' in s
    assert "(role != 7 && RoleOf(n) != role ? 20000.f : 0)" in s   # another kind is a penalty, not excluded: the nearest enemy when the kind is missing
def test_readable_remembers_regions_for_a_frame():   # VirtualQuery per pointer check stalled the game for most of a second at every scan
    p = read('void/proxy.cpp'); f = p[p.index('bool Readable('):]; f = f[:f.index('\n}\n')]
    assert 'thread_local Known known[512]' in f and 'gFastRead && k.frame == frame && tick - k.tick < 50' in f and 'k = {from, to, frame, tick}' in f
    assert 'const std::string& Rtti(const void* obj)' in read('void/eng.h') and 'static const std::string none;' in read('void/engine.cpp')
    e = read('void/engine.cpp'); c = e[e.index('void* Component(void* e, const char* cls, bool exact) {'):]; c = c[:c.index('\n}\n')]; assert 'Components(' not in c
    r = read('void/pro.cpp'); assert 'if (Len(Origin(e) - at) > 2.5f || !*EntName(e) || !Component(e, "arkCpntOpenable")) continue;' in r and 'ByName(name, names)' in r
def test_mission_opening_is_skipped_and_waited_for():
    e = read('void/engine.cpp'); s = read('void/sandbox.cpp')
    assert '{"SkipConfirmed", 0x8d7160, 0x9591b0, "4883ec488089c009000008"}' in e and 'if (!(flags & 4) || (flags & 0x18)) return false;' in e and 'Rtti(st) != "arkGameLogicStateCinematic"' in e
    assert 'return (a == std::string::npos ? s : s.substr(a + 1)) == "InGame" && CinematicState(p) == 0;' in s
    t = s[s.index('void SandboxTick(float) {'):]; assert t.index('!OpeningTick(p)') < t.index('if (!gSet[kRole].value)')   # in every Play As, before the sandbox's own phases
    assert 'if (Now() < O.handAt + 2) return false;' in s
    for n in ('arkGameLogicManager_m_stateStack', 'arkPlayerCinematicController_m_state', 'arkCpntPlayerController_m_cinematicController'): assert re.search(r'X\(%s, 0x[0-9a-f]+, 0x[0-9a-f]+\)' % n, read('void/offsets.inc')), n
def test_frame_time_is_measured_in_test_runs():
    c = read('void/cheats.cpp'); names = c[c.index('nullptr, nullptr,'):c.index('const char* const* CheatNames()')]; assert '"perf"' in names and '"gstate"' in names
    assert 'Took(5, t)' in read('void/main.cpp')
def test_notes(): assert len(read('docs/void_notes.md')) > 2000
if __name__ == '__main__':
    bad = 0
    for n, f in sorted(globals().items()):
        if n.startswith('test_') and callable(f):
            try: f(); print('ok  ', n)
            except Exception as e: bad += 1; print('FAIL', n, repr(e)[:300])
    sys.exit(1 if bad else 0)
