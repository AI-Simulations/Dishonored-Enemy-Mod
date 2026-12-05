# Void engine notes (Dishonored 2 and Death of the Outsider)

Facts found while building `void/`. RVAs are for Dishonored2.exe (timestamp 0x5c050611, image base 0x140000000)
unless a DOTO value is given (Dishonored_DO.exe, timestamp 0x5c0584aa). Each entry says how it was found.

## Tools

- `tools/x64.py`, `tools/voidre.py`: static helpers (strings, xrefs, RTTI vtables with `vtables(cls)`, `owner(fn)`,
  static singletons with `statobj(cls)`, cvar objects with `cvar(name)`).
- `tools/void_emu.py` + `tools/void_types.py`: the engine's type tables (class, parent, size, every reflected member
  with offset) are filled by static initializers at start. `void_emu.py` runs the exe's CRT initializer table in
  Unicorn (calls skipped, the string-interning helper returns its argument) and saves `.data`; `void_types.py` turns
  that into `build/d2_types.txt` / `build/do_types.txt` (8699 / 9218 classes). No game start needed.
  - class record (0x40): name, parent name, size at +0x10, member array at +0x28.
  - member record (0x48): type, array suffix, name, offset (u32 at +0x18), size (u32 at +0x1c).
- `tools/hidden_run_void.py`, `tools/voidlive.py`: hidden test session and its command channel.

## Engine objects

| What | D2 RVA | How found |
| --- | --- | --- |
| idCmdSystemLocal object | 0x24f6920 (DOTO 0x25d7e70) | first argument of every command registration |
| idConsoleLocal object | 0x288fc40 | `statobj('idConsoleLocal')`: atexit thunk `lea rcx,[obj]; jmp dtor` |
| idCommonLocal object | 0x288bc60 | same |
| idGameLocal* gameLocal | 0x2710d68 | `setviewpos` (0xa08500) reads it |
| player entity | `*(gameLocal + 0x312ff8)` | first slot of m_managedObjectContainer, used by `setviewpos` |
| input/sys object | 0x2ed4578 | idCommonLocal event loop: slot 28 pumps, slot 29 returns the next sysEvent |

## Console commands and cvars

- idCmdSystemLocal vtable (0x1e425b8): [2] AddCommand(name, fn, description), [8] ExecuteCommandText(text) (tokenizes
  and runs now), [9] AppendCommandText, [10] ExecuteCommandBuffer.
- Command functions get `idCmdArgs*`: argc at +0, argv[i] at +8+8*i.
- `idCommon::Printf` (0x57e70) is an empty stub in the retail build (three register spills and `ret`); patching it
  with a jump gives back the output of every engine command.
- Static idCVar objects: integer value at +0x28, float at +0x2c. `ark_god_player` (0x3bee580) is only read by the
  `god` command itself, so it does nothing for the player; `ark_god_npc` is read by game code.
- `com_allowConsole` is registered but never read.

## Console

- idConsoleLocal vtable 0x1e2dae8: [5] ProcessEvent(sysEvent*, bool force), [7] Active(), [10] Close(bool),
  [14] Draw(bool forceFullScreen, bool), [6] initialized flag (this+0x608379).
- The whole id Tech console is still in the exe: ProcessEvent toggles on a key event (type 1) with key 0x29 (grave),
  Draw draws the drop-down console when its display fraction (this+0x60836c) is not zero, and the event loop of
  idCommonLocal (0x630d0) hands every event to it.
- sysEvent: type at +0 (1 = key, 2 = console text), key at +4, down at +8, pointer at +0x10.
- Text drawing used by the console: 0x29a5a0(guiModel = console+0x340, x, y, text, &color, force), font size
  0x29a3e0(size), colour packing 0x1c5cf0.

## Options menu (Iggy / Flash UI driven from C++)

- arkMainMenuSectionOptions (vtable 0x1e9e3b8) owns four arkMenuSectionOption objects at +0x30..+0x48 and lists them
  in `optionsData.sections` (function 0x612bb0).
- arkMenuSectionOption::Show (0x5f1980) fills `optionsData.currentSection` and calls virtual slot 14 to add the rows.
- arkMenuSectionOptionGameplay (vtable 0x1e9bd38): slot 14 (0x5fb4b0) loops over the 26 values of arkSettingGameplay_t,
  takes `decl + 0xa0 + i*0x120` (arkMenuOptionSettingGameplay), asks slot 13 whether it is shown and calls
  AddSetting 0x5f20a0(this, iggyFile, rowObject, rowIndex, settingId, setting*, 0, 0, 0). The created Flash object is
  kept in `this->m_cachedFlashObjects[settingId]` (50 slots).
- arkMenuOptionSetting (0x120): label idStrId +0, runtime label (idStr) +0x38 (used when not empty), description
  +0x88, category index +0x8c, widget +0x90, platform +0x114 (1 = shown on PC), availability +0x118.
- arkMenuOptionWidget (0x80): type +0 (0 stepper, 1 boolean stepper, 2 slider, 3 drop box, 4 key binding, 5 link),
  selected value +8, string ids +0x28, runtime strings (idList<idStr>) +0x70, locked +0x68.
- Slot 7 (0x5fb200) polls every shown row with 0x5f3480(this, iggyFile, rowIndex, widget*) and returns whether a
  value changed; the C++ side pulls values out of Flash.

## Gameplay classes

- Entities are idEntity with components: `m_components` idList<arkComponent*> at +0x268; the class of a component
  is read from its RTTI.
- arkCpntHealth: m_health float +0x20, m_infiniteHealth +0x60. arkCpntFaction: m_factionIdx (char) +0x20.
- idGameLocal: m_factionManager +0x1f7bb8 (relationship table per faction), m_spawnedEntityList +0x601b8.
- arkCpntAIControlAsAPlayer (vtable 0x1e7ff58, an arkCpntInput): Arkane's "control an NPC as a player" component is
  compiled in (reads ark_ai_control_npc_* cvars at 0x4bb8cb and 0x4bc81a).

## Traps found while getting the game to run under the test runner

- Never give the game an affinity mask. The engine sees all 16 logical cores and its Wwise start (0x105960: sound
  engine init at 0x1294980, plug-in registration at 0x106b10) fails when some are not allowed; the failure path
  (0x105b10) then dereferences the missing Wwise command queue (0x26b5a80) and the game dies at exe+0x12b424a a few
  seconds after start, also without the mod. The runner limits CPU with a job object hard cap instead.
- The empty Printf stub (D2 0x57e70, DOTO 0x593c0) only homes rdx, r8 and r9 and returns. The exe was built with
  link-time code generation, so its callers keep values in volatile registers (r11, r10, rax, rcx) across the call:
  idDeclManager code at 0x14a320 keeps `this` in r11 over a Printf call inside its loop. A plain C detour crashed the
  first map change at exe+0x14a345. The detour is therefore a hand-written thunk that saves the flags, rax, rcx, rdx,
  r8-r11 and xmm0-xmm5, and the patch at the stub is `jmp [rip]` (14 of its 16 bytes), which uses no register.
- The command "god" is registered before idGameLocal exists (gameLocal pointer is null during the legal screens); the
  mod waits for both before it touches anything.
- Engine prints (via the Printf detour, test runs only) land in test/void_out/prints.log.
- Console commands registered by the exe (static scan, build/d2_cmds.txt): god, buddha, damage, killEntity, teleport,
  setviewpos, getviewpos, where, map, campaign, restartmap, restartmaphere, trigger, nextAI, prevAI, nextActiveAI,
  listDecls, reloadEntity, leaveGame, leaveGameToMainMenu, disconnect, gameError, vid_restart, writeConfig, quit...
  There is no noclip, notarget or give command: the mod supplies those.

## Facts found in the running game (Dishonored 2 RVAs; Death of the Outsider in brackets where known)

- Command system (idCmdSystemLocal vtable): slot 2 AddCommand, 8 ExecuteCommandText (runs now), 9 AppendCommandText
  (runs with the next frame's buffer; a map change has to go this way), 10 ExecuteCommandBuffer (the mod's frame hook).
  ExecuteCommandBuffer is not called while a loading screen or a video plays.
- Retail commands that still work: `map <name>`, `damage <entity name> <points>`, `setviewpos x y z yaw pitch`,
  `getviewpos`, `teleport <entity>`, `killEntity`, `restartmap`, `RestartFromCheckpoint`. `god` and `buddha`
  only flip the cvars ark_god_player / ark_buddha_player, which no player code reads (buddha + 500 damage kills).
- Cvar object: idStr value at +0 (inline text at +0x10), integer value at +0x28, name at +0x30. Cvars are
  "archived in production mode": the console cannot change them, memory writes can.
- The engine's console overlay and com_showFPS draw nothing in the retail build (the gui draw calls are compiled out).
  Text is shown through the HUD movie instead: arkHUDElementInformationMessage, vtable slot 2 runs once per frame while
  the HUD is active, movie at +0x30. Request for 0x435ca0 [0x47c0e0]: text pointer +0 [+8], length +8 [+0x10], hide flag
  +0x28 [+0x38], stay flag +0x29 [+0x39]. Hide in Death of the Outsider is 0x47c2b0(element).
- Console edit field: idConsoleLocal + 0x608390 in both games, its text is an idStr at +0x10.
- Loading screens: idCommonLocal + 0x78 is a list of pending screens (count at +0x80); byte +0x240 of an entry holds
  bit 0 loaded, bit 1 video playing, bit 2 waits for a key. com_loadScreenUserConfirmationDisabled (integer at
  exe+0x288ebd8) clears bit 2 when the screen is created.
- Entities: position idVec3 at idEntity+0x300, axis idMat3 at +0x30c (m_currentReferenceFrame). gameLocal vtable slot
  65 finds an entity by name, slot 56 creates an entity from an idDeclEntityDef (arkCpntSpawner::Spawn at 0x8a0260
  shows the full sequence: create, set spawnPosition +0x78 / spawnOrientation +0x84, name 0x9f6990, register 0xa39fa0).
- Components: vtable, +0x10 owner entity. arkCpntHealthEvolved: m_health float +0x20, m_infiniteHealth +0x60 and
  m_cannotLoseHealth +0x100 both stop all damage (checked with `damage player1 10`).
- Factions: arkCpntFaction m_factionIdx (char) +0x20. arkFactionManager at gameLocal+0x1f7bb8 [0x1f82f0]: list of
  arkFactionRelationShip_t (0x38 each, m_relationship int list at +0x10), names list at +0x10. Relationship 0 friend,
  1 neutral, 2 enemy. Dishonored 2 indices on the Dunwall maps: 9 player, 12 guards, 18 dunwall_guards, 11 overseers,
  3 howlers, 7 witches, 5 mechanicals, 10 civilians (the list is built per map: look the names up, do not keep indices).
- Player entity "player1" (arkPlayer), 88 components; m_cpntPowers[14] at +0x370 holds only the unlocked powers.
- Maps: campaign/dunwall/escape/tower/dunwall_escape_tower_p (opens with a long cinematic),
  campaign/dunwall/escape/streets/dunwall_escape_streets_p (30 guards, play starts at once), campaign/<mission>/..._p.
- Input: keyboard and mouse through DirectInput 8 (buffered device data), pad through XInputGetState; no raw input.
  Events injected into the engine's own queue reach the console but not the Flash menus.
- A map started with `map` from the title screen has no signed-in profile: the game says "No connected user. You
  won't be able to save" and saves nothing.


## Facts found in the second live session (Dishonored 2)

- Spawning a character: the game's own Doppelganger power (0x7364a0 [DOTO 0x7a31b0]) is the model to copy.
  Enter the critical section whose pointer is at gameLocal+0x3414d8 [DOTO +0x355b68], set the global game pointer,
  call gameLocal vt[56] [57] Create(def, flags {int 0; int 0x101; short 0x100; byte 0}), write spawnPosition (+0x78),
  the 3x3 spawnOrientation (+0x84) and m_spawnerEntity = 0x3fff0010 (+0xac), then Register(gameLocal, entity, -1)
  (0xa39fa0 [0xac7d10]), leave the lock, and set bit 0x10 of the byte at flags+4.
  Setting bits of the bytes at +0xd0/+0xd1 before Register leaves the entity registered but never drawn and never in an
  area (+0x294 stays 0); it later disappears from the entity table.
- gameLocal vt[58] SpawnEntityDef(def, int, name) = Create, SetName, 0xa40500(gameLocal, entity, def), Register. It
  spawns at the def's origin (0 0 0): the body falls out of the world ("exited broad phase, removing it now") unless it
  is teleported in the same frame. Calling 0xa40500 by hand before Register on a Doppelganger def crashed the game.
- idEntity::Teleport_r(entity, &origin, &axis3x3, false, 0) at 0x9fd300 [0xa88830] moves any entity, the player too
  (the "teleport" console command uses it).
- models/powers/doppelganger/deadlyshadow_entity.def is a full arkNPC (42 components: AI decision, combat attack,
  navigation, vision, health, faction, arkCpntDeadlyShadow). Its faction component holds the player's faction (9) and
  its maximum health is 40.
- Message boxes: the manager is gameLocal+0x30f260 [DOTO +0x323aa0] (arkMessageBoxManagerLocal; list of open boxes at
  +8, count at +0x10). vt[3] Open(info, priority, confirmedCallback, updateCallback) -> handle, vt[4] Close(handle).
  arkMessageBoxInfo (0x2e8 bytes): text id +4, own text idStr +8, button layout +0x30 (2 = Yes / No), an
  arkIggyAS3Object at +0x38. The callback is an object with a vtable {destructor, Invoke(this, handle, choice)}.
  Closing the "No connected user" box with vt[4] lets a map loaded with the map command start.
- The difficulty screen starts the game through 0x5ebe60 [DOTO 0x650c70] (section, difficulty index); index 4 is the
  custom difficulty.
- The HUD information message shows a line of text in the middle of the screen (shot test/void_out/t5.png).
- god: with the health filter on arkCpntHealth::SetHealth a 60 point "damage player1" leaves 70 of 70; switched off, 20
  points leave 50 of 70.
- The engine's key input does not come from window messages (WM_KEYDOWN posted to the window does nothing at the title
  screen). The DirectInput object is kept at exe+0x340eb38.
- Dunwall streets (campaign/dunwall/escape/streets/dunwall_escape_streets_p): 30 guards of faction_guards (index 12),
  2 hatters, civilians, meagan_foster.

## Found 2026-12-02 (Dishonored 2 RVAs; Death of the Outsider in brackets)
- Keyboard: while the console is closed the engine queues no key sysEvents at all. The dword at exe+0x288ac50 is a
  counter the console raises when it opens (inc 0x72a9a, dec 0x71c80; checked in 0x53b10 and 0x62310 before 0x54820).
  The console keys are therefore read from the DirectInput keyboard object arkDirectInputKeyboard (exe+0x340d790
  [exe+0x34f83d0], returned by idSysLocal slot 22, vtable 0x1e3a828 [0x1ece598]): slot 5 polls, and the events of that
  poll are an idList at +0xe10 (count +0xe18 & 0xffffff), 16 bytes each: key int at +0, down byte at +0xc.
  WM_KEYDOWN posted to the window does not reach it.
- Each key reaches idConsoleLocal slot 5 twice; the engine echoes the typed line ("]help") itself through its print,
  so the mod adds no echo of its own.
- Timescale: com_timeScaler is not game time (capture related). Game time follows QueryPerformanceCounter: the mod
  replaces the exe's KERNEL32 import slot with a scaled clock, only the first time a scale other than 1 is asked for.
  Verified: 2 s of walking covers 4.25 m at 0.5 and 8.9 m at 1.
- Message boxes (arkMessageBoxManagerLocal): the answer callback gets choice No = 0, Yes = 1; Esc does nothing; No has
  the focus. Four lines of text overflow the box, three fit.
- Options rows: a row's category (arkMenuOptionSetting +0x8c) picks its tab; 0 is the Gameplay tab the screen opens on.
  The sandbox rows are added before the first game row of another category, so they close the Gameplay tab.
- arkCpntSpawner: decl at +8 (arkDeclCpntSpawner), m_entityDef at decl+0x68 in both games. Swapping that def does not
  change what SpawnerSpawn makes (it made models/characters/base/human_dead).
- arkCpntAIDecision: m_defaultTreePtr +0x20, m_treeToSwitchToPtr +0x28.
- Characters made from a bare entity def (gameLocal slot 56 [57] + RegisterEntity) never think or animate. Story
  bodies (emily_kaldwin.def, meagan_foster_2arms.def) have no faction component and render normally; generic fighters
  made that way render white. SpawnerSpawn (0x8a0260) also copies the spawner's world section (+0x2e0), names the
  entity "%s_%d", calls 0x8a0a90(spawner, e) before and 0x8a0650 / 0x8a12c0 after RegisterEntity. Spawner copies in
  Death of the Outsider exist (positions valid) but were not drawn after being teleported next to the player.
- Story characters' arkCpntHealth has m_ignoredDamageTypes (+0x48) set for almost all damage; clear it (also after
  their own setup runs) or "damage" does nothing. Their health is 1 point.
- Death of the Outsider factions: idGameLocal::m_factionManager (+0x1f82f0) stays empty. The game uses
  m_factionManagerDLC (+0x1f8340, arkFactionManagerDLC): m_factionRelationshipTable +0x0 is an idList of 63 idLists,
  one per faction, of relationshipCouple_t {current, initial} ints; m_declFactionList +0x30 holds the names.
  faction_player is 9, faction_guards 13 in maps/dlc01/boxing/boxing_p.
- Death of the Outsider arkCpntHealth: max health is virtual slot 28 (Dishonored 2: 27); there is one more slot before it.
- Death of the Outsider maps: map dlc01/boxing/boxing_p (mission 1 streets), dlc01/boat/boat_01/boat_01_p (the ship);
  others under maps/dlc01/<name>/<name>_p in base/game*.index.

## Spawning characters that live, and the computer-played protagonist (2026-12)

- arkCpntSpawner::SpawnerSpawn (D2 0x8a0260, DOTO 0x91e890) only pre-spawns: it sets entity flags byte 0 bit 0 and
  byte 1 bit 0 (m_isStopped), registers the entity and applies the spawner's arkNpcVariation_t (head, materials). The
  def comes from arkSpawner.m_NPCType (+0x360 / +0x370; decl +0x58 def, +0x60 dead def) or arkDeclCpntSpawner.m_entityDef
  (+0x68). The spawner's activation (D2 0x89f4b0, DOTO 0x91dbb0) teleports the entity (override origin at component
  +0x100, axis +0xdc, +0x110 bit 2 = has an origin), sets idEntity.m_savegameFlags |= 4 and calls idEntity's wake-up
  (D2 0x9f6750, DOTO 0xa81bb0: clears m_isStopped, vt[17], resets the LOD and registers with the LOD manager).
- A character made with Create alone is never drawn or thinking. The working order: Create, position, m_spawnerEntity,
  world section, SetName, flags byte 0 |= 1 and byte 1 |= 1, Register, m_savegameFlags |= 4, wake-up. Register only
  queues the components; they start in the next game frame.
- arkCpntPhysicsSystem::Start crashes (D2 exe+0x8b09c5, access 0x1fe8) when the entity's render model
  (idEntity.renderModelInfo, +0xf0 / +0xf8, vt[4](2)) is not loaded: generic defs without a spawner variation head, or a
  wake-up before the model arrived. The mod wakes a spawner copy only when that model answers.
- Death of the Outsider stops characters far from the player or not yet sent out by their spawner (m_isStopped);
  never-sent-out ones have m_savegameFlags bit 2 clear and stand where they will come out.
- Component decls of an entity before Register: idEntity.m_componentDecls (+0x240 / +0x248), arkEditList {data, int num,
  int cap}, 12-byte entries {int id, decl* at +4}; the list grows with D2 0x8a17b0 / DOTO 0x91fdd0 (list, new capacity).
  Entries can be replaced, added or nulled before Register; arkNPC.m_defaultComponentDeclCount (+0x390 / +0x3a0) follows.
- Story defs (emily_kaldwin.def) are white outside their own missions (materials not loaded) and have no fighter parts.
  models/powers/doppelganger/deadlyshadow_entity.def (Emily; _corvo for Corvo) is loaded with the player in every
  mission: a textured, masked double with a sword and 42 decls. Its arkDeclCpntDeadlyShadow must be dropped (the
  component looks for arkCpntDeadlyShadowTargetSensor on its own entity, null: crash at exe+0x57ea85). It only fights
  whom the power points out, so it gets every decl of a soldier of the mission except its body, voice and health
  (AnimEvolved, Cloth, Speech, Retargeting, PhysicsSystem, MidnightProxy, EngineAudio, ReferenceFrame, LODDriver,
  HealthEvolved, Face, Lookat, Attributes, AICharacterDescription, Navigation, ...). Then it walks, runs, draws and
  strikes like the game's own fighters.
- A mind takes its side from its faction decl when its components start: SetFaction or relations changed later make
  it circle but never strike. The faction decl has to be swapped before Register. With the guards' mind it struck the
  player as faction_howlers (also hatters, guards); as gooddoctor/faction_grim_alex it never did.
- Decl layout: +0 vtable, +8 name, +0x10 the decl type (entity defs: D2 exe+0x2710ff0, DOTO exe+0x27fbaa0; faction
  decls in DOTO: exe+0x3d51350). FindDecl(type, name, create = 1, 0) loads a faction decl that no character of the
  mission uses. D2 also keeps each faction's decl in arkFactionRelationShip_t.m_declFaction (+0x30); DOTO keeps names only.
- Death of the Outsider: models/powers/the_eye/fake_player.def (4 decls) is Billie in a T pose;
  swapper_clone_persistent.def is an arkNPC that looks like Billie but stays frozen whatever decls it gets;
  models/powers/mimic/mimic.def crashes on spawn (exe+0xa85f2c). models/characters/def/story/meagan_foster_2arms.def
  is textured in the DLC's missions and fights with a guard's decls: that is the protagonist there (Billie in her
  Dishonored 2 coat, both arms).
- The Options screen in a mission belongs to the pause menu: its Iggy movie is freed a few seconds after play goes on
  (the arkIggyFile at section +0x70 is freed memory then, the section object stays). Asking a row after that crashed in
  IggyPlayerCreateFastNameUTF8 (exe+0x11d84ef, player null). idGameTimeManager.m_frameNum (idGameLocal +0x2e7428 /
  +0x2f7c48) stands still while the pause menu is open; idGameLocal.m_gamestate changes when a map is loaded or left.
- A map started with the map command and no profile shows "No connected user" / "Do you want to disable auto-save?"
  boxes again whenever the game wants to save (after a respawn teleport); Enter closes them. Test runs only.

## The protagonist as a player (void/pro.cpp), chaos and sleep

- **arkCpntDeadlyShadow** (the doppelganger's power component, D2): state machine +0xc8, states Blink +0x1a0 and
  FarReach +0x210, m_fastMoveTimer +0xfc. exe+0x580c80 tries a Blink, exe+0x580d50 a Far Reach: vtable slots 29
  (CanFastMove) and 30 (GetDestination), then exe+0x582e60 / exe+0x582f70 (state machine, {idVec3 dest, idMat3 axis})
  and exe+0x810f70 to commit. decl+0xd0 != 0 means Far Reach, decl+0xd4 is the cooldown.
- **Keeping that component on a body with a guard's mind crashes.** Its target search exe+0x57e980 asks the entity for
  arkCpntDeadlyShadowTargetSensor, which the grafted body has not (exe+0x57ea85); called from its think and from the
  idle state's enter. With the search answered "nothing" the game still crashed 0.15 s after the spawn on a job thread
  (exe+0x456505, access 0xb8, stack b05ac6 567ad8 d3e65). So the component is dropped (kProDrop) and her Blink /
  Far Reach is a teleport by the mod; `pro native 1` (test builds) keeps the component for another attempt.
- **Objective markers**: arkGameLogicStateInGame (found in idGameLocal.m_gameLogic by RTTI) -> m_entityMarkerManager
  +0xe8 (DOTO +0xe0) -> m_markers idList<arkEntityMarker*> +0x18. In "A Long Day in Dunwall" (streets) the list held 16
  arkEntityMarkerAwareness and 36 arkEntityMarkerObjective, all 36 pooled and unused: m_target 0x3fff0010 (the null
  handle), origin 0 0 0, m_isHiding 1. An objective marker counts only with a live target handle and not hiding.
- **Loot**: arkPickup entities carry arkCpntPickable_Simple / arkCpntPickable_BoneCharm. Dunwall streets: 13
  pickups_life_potion_*, 538 others, no rune and no bone charm.
- **listDecls** takes no filter: "listDecls entityDef" prints the type table (5270 entityDef, 151 md6Def ...), not names.
- **Sleep is a second health.** arkCpntHealthEvolved: m_currentHealthType +0x110 (DOTO +0x118; 0 health, 1 asleep),
  m_healthBeforeSwitch[2] +0x114, the asleep maximum from arkDeclCpntHealthEvolved.m_asleepHealth +0xb4. exe+0x855c60
  (DOTO exe+0x8d2e10; called by the damage code at exe+0x9fcfef for a sleep damage) stores the health, sets
  min(health, asleep health) and type 1, unless the entity flag byte +0xd1 (DOTO +0xd9) bit 8 is set. Damage after
  that empties the asleep health. Knock() calls it and then the "damage" command.
- **Chaos**: arkCpntPlayerChaos on the player, m_currentChaosLevel +0x20 (0 low, 1 high, 2 very high),
  m_currentChaosPoints +0x24, both games. A new game in Dunwall has level 0 with 0 points.
- **Options ids**: the Flash settings list has 50 ids; D2 uses 26 and hides none on PC, so 24 sandbox rows fit. D2 needs
  25 with five power rows, so the preset row "Protagonist Powers" is left out of Options there (setup step has it).
- The "damage" command (exe+0xa08900) takes an entity name and points only; it prints no usage.
- **Objective places without markers** (DOTO "One Last Fight"): the level's script keeps idEntity places named
  script_streets_target_marker_coven, script_coven_target_marker_machine, script_coven_target_marker_investigate (main)
  and script_coven_target_contract01_marker_a / _c, script_coven_target_contract02_marker (contracts). Dunwall streets
  in D2 has only ld_minimap_marker*. ProMarkers() falls back on "...target...marker..." names when the pool is unused.
- **The trail of known ground** (sandbox.cpp gTrail) must not hold the protagonist's own positions: falling she wrote her
  fall into it and the fall guard put her back in mid-air. A straight hop over ground nobody stood on ended in the
  water under the DOTO docks (z -35 to -65, death); from there TeleportEnt back up did not hold. Hops to an objective
  therefore need known ground.
- **No console command grants items or powers** in either game (command lists: only damage, killEntity, find, ...).
  The player's weapons and powers are arkInventoryItem entries; the mod only changes quantities of what is owned.
- Screenshots of DOTO come out 1600x900 although hidden_run_void.py asks for a 1280x720 window (D2: 1280x720).

## Options screen: building the rows again (2026-12-02)

The Options menu (exe+0x612ac0 in Dishonored 2) keeps its sections at menu+0x30+index*8. To show another set of rows without
leaving the section, call what the menu itself calls when a tab is opened, on the section object: vtable slot 8 (takes the rows
down, exe+0x5fb9a0), slot 4 with the settings file kept at section+0x70 (builds the rows through slot 14, exe+0x5f1980), then
slot 6 (exe+0x5f17d0). Done from the frame (not from inside the poll of a row) it refills the list at once, no crash.
The mod uses it when "Play As" or the "Sandbox Options" page row changes. A section has 50 setting ids; the game uses 26 (D2)
or 23 (DOTO), so at most 24 rows of ours fit: the rows come in pages (Enemy mode, Protagonist, Cheats, Your powers, Your weapons).

## Inventory: giving and taking items the game's way (2026-12-02)

arkCpntInventory.m_items (idList of arkInventoryItem, 0x38 bytes each: decl +0, quantity +0x20, most +0x24) of the player holds
EVERY item kind of the game from the start (817 entries in the first Dishonored 2 mission), nearly all with quantity 0:
weapons (gun_emily, crossbow_emily, gun_item, crossbow), ammunition (bullet, bullet_explosive, bolt_regular, bolt_tranquilizer,
bolt_incendiary, bolt_flashbang = howling, bolt_burning_venom = stinging, regular_grenade, sticky_grenade, springrazor, stun_mine),
the powers (grapple = Far Reach, phantasmal_link = Domino, doppelganger, mesmerize, shadow_walk, blink_emily, possession, bendtime,
windblast, devouring_swarm, darkvision) and every upgrade of a power as an item of its own (blink_distance, mesmerize_three,
domino_link_3, grapple_pull_npcs, ...). Owning something = quantity 1.
The call: SetQuantity(inventory, item index, quantity) at exe+0x72e3c0 (D2) / exe+0x79ac50 (DOTO), signature
40534883ec204863d2418bd833c0486bd238. It clamps to the item's most, marks the item new and sends the game's own inventory
messages (through exe+0x7317f0). Verified live in Dishonored 2: possession 0 -> 1, bolt_tranquilizer 0 -> 5, crossbow_emily 0 -> 1.
Death of the Outsider item names (from its index files): blink_billie (Displace), darkvision_billie, mimic (Semblance), gaussgun
(Voltaic Gun), pellet_electrified, gum_bullet, makeshift, concussion_grenade, hook_mine, rat_whisper, old_game_plus.
Who killed whom: arkCpntHealth.m_attackerResponsibleForIncapacitated (+0x24, a spawn id).
Death of the Outsider draws a 1600x900 window for r_windowWidth 1280 on this machine although the system DPI is 96.

Correction after tests in the game: slot 6 (exe+0x5f17d0) is what sends the rows to the screen (the ActionScript call
_C_ShowOptionSection); slots 8 + 4 alone leave the old rows on the screen. After slots 8, 4, 6 the list no longer takes
the keyboard (Enter and Tab do not bring it back, Esc and Enter on "Gameplay" do). Calling slot 11 with 0 first (what the
menu's OnBackFromSettingsList handler exe+0x6132c0 does, _C_BackFromOptionSection) keeps the keyboard on the list; the
selection starts at the first row again.
The main menu has a player entity and a running frame counter (idGameLocal.m_gameTimeManager): "the frame counter moved"
only means "the pause menu was closed" when the counter stood still before.
Pause menu of Dishonored 2: Resume, Save Game, Load Game, Restart Mission, Options, Tutorials, Stats, Quit Game; the
selection is remembered between openings.

Death of the Outsider inventory, read in the game (395 item kinds): powers blink_billie (Displace), the_eye (Foresight), mimic
(Semblance); also darkvision_billie, phantasmal_link_billie, rat_whisper, void_strike, old_game_plus. Weapons and ammunition:
gaussgun (Voltaic Gun), bullet, makeshift, bullet_explosive, pellet_electrified, gum_bullet, bolt_regular, bolt_incendiary,
bolt_flashbang, regular_grenade, sticky_grenade, concussion_grenade, springrazor, stun_mine, hook_mine. No bolt_tranquilizer
and no bolt_burning_venom. Its Options section has the same vtable slots (11, 8, 4, 6) as Dishonored 2's.


## Session notes: mission rosters, setup step, menu keys, objectives (2026-12-02)

- **Roster per mission.** `tools/void_roster.py d2|do` loads every campaign map on the hidden rig and asks the test
  command `roster` which enemy kinds live there; `--inc` writes `void/roster.inc` (22 maps). Before a mission the
  Play As row offers the kinds of the mission about to start (setup step) or of the map played last (main menu; ini key
  `LastMap`); in a mission it offers what is really alive.
- **Replay from the Missions screen.** The menu calls LoadGame(save manager, slot, nullptr) from exe+0x5eaa54 (D2) /
  exe+0x64f9d4 (DOTO). The slot is the save the mission starts from: 21 for mission 1, 25 for mission 5 in campaign
  slot 1 of Dishonored 2 (seen in game), so mission index = slot - 21. The other value the movie passes
  (`m_replayCampaignIndex`, section+0x2190 / +0x1b7c) is the campaign, not the mission.
- **The setup box holds three lines.** A fourth line, or a line that wraps, runs out of the frame.
- **Keys of the menu movies.** The Flash menus do not read the engine's event queue (`input` slot 29): the game turns
  its DirectInput key list into Iggy key events itself (exe+0x4b5f3: IggyMakeEventKey(event, 10 pressed | 9 released,
  key code, 0) at exe+0x11f79a0 / 0x12a19e0, then IggyPlayerDispatchEventRS(player, event, result) at exe+0x11d7d20 /
  0x1281a10). The player of a section's movie is `[section+0x70 (arkIggyFile)] + 0x1608` in both games. The window's
  WM_KEYDOWN/WM_KEYUP only feed one pending-key slot (+0x32ec/+0x32f0) of another movie object and do not move the
  options list. The mod sends Down keys this way to put the selection back on the row that was changed.
- **Objectives.** `idGameLocal.m_gameflowManager.m_notifierNodes` lists every objective and task node of the whole
  campaign (arkGameflowNodeObjective / arkGameflowNodeTask). `m_state`: 0 inactive, 1 pending, 2 active, then
  complete/failed/canceled. A task's `m_targetsToMark` (0x30 each: idStrId name, idStrEntity at +8) names the entities
  the HUD marks; most belong to other maps, so each name is looked up among the live entities. Test command:
  `pro tasks`.
- **The first-chance exception at 7fff48e17ab4** once per run is inside C:\WINDOWS\SYSTEM32\dxgi.dll (+0x7ab4), on a
  render thread, before the swap chain exists; no frame of the mod or the game is on its stack. Not the mod's.
- **Inventory names.** Corvo's pistol and crossbow are `gun_player` and `crossbow_corvo`, Emily's `gun_emily` and
  `crossbow_emily`; the sword is `ply_sword` (no ".inventoryitem" ending), Billie's `ply_billie_assassinsword01` and
  `ply_billie_knife01`. Corvo's Blink has no item of its own in Emily's inventory list (`blink_emily` only).
- **Kinds by def name (seen on every campaign map, tools/void_roster.py prints them).** Dishonored 2: guard_male/
  lower_guard/dunwall_guard (Grand Guard), elite_male/elite_female (Guard officer), overseer_*, howler_*, witch_female_*
  and singing_witch_* (Witch), clockwork. Death of the Outsider: m_guard_01, m_lower_guard_01, m/f_elite_01 (Grand
  Guard), m/f_eyeless_01_* (Eyeless), m_overseer_01_*, f_sister_01, m/f_cultist_01 and c_elder_01 (the Envisioned).
  A hostile character that is none of these (Jindosh, Paolo, Breanna Ashworth, the Hatters of Dunwall, Alvaro Cordoza,
  bank staff) is no kind: before, each counted as a Grand Guard, which put "Grand Guard" in lists of maps without one
  and let Play As pick a story character. Only "Nearest enemy" takes them now.
- **A mission's first map can be the boat** (`boat_01_p` in Death of the Outsider mission 1, the Dreadful Wale in
  Dishonored 2 mission 5): nobody is hostile there, so enemy mode starts with the next map.
- **Death of the Outsider's window** stays 1600x900 on the hidden rig: r_windowWidth/r_windowHeight in the config file
  (the game drops them when it rewrites the file), the same as "+set" arguments and set at run time with r_restart do
  not change it.
- **Test command `size <w> <h>`** (probe.cpp, test runs only) resizes the game's window: in Death of the Outsider the
  window becomes 1280x720 but the back buffer (and a `shot`) stays 1600x900.
- **A mission's first task often has no marked place** (m_targetsToMark empty, e.g. the first task of Dishonored 2
  mission 1): Gameflow() then returns the places of the pending tasks (state 1) that exist in the level.
- **Marked places off the walkable floor** (ld_target_mark_openvault, 7 m from the nearest floor she can stand on): after
  45 s within 8 m the objective counts as reached. Other objectives she found no way to are tried again 90 s later.
  She crosses only ground somebody has stood on (gTrail), so in conservatory_p (replay of mission 4 starts there, 60 m
  from script_target_task_a_01) she reached no objective in 9 minutes.
- **The replay save of Death of the Outsider mission 4 starts in conservatory_p**, not rich_district_02_p; the mission's
  roster is the union of both maps, so the setup step offers Grand Guard and Eyeless though the start map has none
  (the game then takes another enemy: "none of the chosen kind is left").
- **Power entity defs** (for `pro def`): models/powers/mesmerize/mesmerize_object.def,
  models/powers/windblast/windblast_object.def, models/characters/animals/rat/devouring_swarm.def. `pro cast` only
  fires while she fights, so on her way to loot or an objective the forced cast never ran: not yet seen in game.
- **Iggy key dispatch re-enters the poll hook**: set the walk state before IggyPlayerDispatchEventRS.
- **Death of the Outsider's main menu** has no Tutorial row: Options is one Down from Campaign.
- **`pro hurt 100000`** does nothing (the damage filter drops it); 150 per call works and ends her last life with
  "hud: <name> is dead. You have won."


## Navigation, save details, boxes and window size (2026-12-03)

- Walking by the game's navigation. arkNavigationRequestData's constructor (out[0x70], goal, speed index, speed index at
  the goal, tolerance) is 0x434820 / 0x4593d0 (Dishonored 2 / Death of the Outsider). A request is added to a character's
  arkCpntNavigation by 0x70eca0 / 0x77db10 (nav, int* handle out, {int 0, int priority, u64 0, int flags, pad,
  data[0x70]}) and taken back by 0x70efa0 / 0x77de10 (nav, int[2]{2, handle}). That is what the behaviour tree's GoTo
  task does (arkBTTask_Action_GoTo, StartNav 0x6e5f10: priority from the task's +0x48, an existing handle is updated by
  0x70ed80). The destination check of the game is 0x709b50 / 0x7784f0 (nav, pos, out): the navmesh point at a place,
  false when there is none ("NPC '%s' destination is not on NavMesh").
- Measured in conservatory_p (mission 4 of Death of the Outsider) with the protagonist (meagan_foster_2arms with the
  grafted guard mind): on the level's connected navmesh she walks to the request (30.0 30.5 -> 39.4 37.5, goal 39.7
  37.8; then on to the next two goals), her guard mind's own requests run beside ours (handles 11..29 between ours).
  Where the player starts (-58.8 -40.0 -0.2, a room the player climbs out of) and on small navmesh islands (ledges,
  a spot 7 m under it) a request is accepted and "in progress", but m_desiredVelocityForSteering stays 0 and she
  does not move: no path leads out. NavPoint says yes on such islands, so "is on navmesh" is not "can be walked to".
  The mod therefore walks first, hops (to a NavPoint nearer the goal) after six seconds without progress, and after
  30 s on one spot goes to the floor beside the nearest soldier.
- A blind hop to "where a guard stands" ended 9 m under him and she stood there for eight minutes: hops now land only
  on a NavPoint or on ground somebody has stood on.
- Saves: <Saved Games>/Arkane Studios/<Dishonored2|Dishonored_DO>/base/savegame/SLOTnn/game.details holds chapter=
  (mission number from 1) and mapName=. The Missions screen replays slots 21.. for the first campaign slot, 51.. for the
  second. The setup step takes the roster of that map only (mission 4 of Death of the Outsider starts in conservatory_p).
- The health filter saw at most the body's own health per hit (40 points in Dishonored 2, a flat 25 for 1-point story
  bodies), so "pro hurt 100000" took 25 of 200. The protagonist's body is now kept at 100000 points and the whole hit
  goes to her pool: one "pro hurt 100000" kills her ("Billie is down, but will return.").
- First-chance exceptions at DINPUT8.dll+4767b are the test run's capture of the game's printf (a %s with a bad
  pointer), guarded; not part of a shipped run.
- "Apply settings?": the Options section's slot 7 walks its settings and compares each with the list row of the same
  running number. With the sandbox rows inserted, every setting after them was compared with the wrong row and the
  section always found a change. The mod now makes that comparison itself (PollRow with the row the setting really
  has); leaving after only sandbox rows changed asks nothing (seen in Death of the Outsider, do7_after_esc).
- Message boxes: arkMessageBox's constructor (0x52c350) takes the button set from arkMessageBoxInfo+0x30 (0..6) and
  stores the buttons' texts as hashes of ui_common_yes, ui_common_no, ui_common_OK, ui_common_cancel,
  ui_common_confirm, ui_common_back, ui_loadgame, ui_common_continueGame, ui_backtomainmenu; there is no field for an
  own label. The texts are looked up when the box is shown (0x52d660 -> 0x41200), in the language table at exe+0x3577e60
  / exe+0x36635c0: entries of 0x58 bytes, +0 hash (FNV-1a of the lower-case key), +8 key, +0x30 text. 0x1c6870 / 0x1cbad0
  (unused, key) gives the entry's index. The setup box swaps the two texts for "Start"/"Settings" ("Next"/"Change")
  while it is open.
- Death of the Outsider sizes its window by r_mode, an index into the display's mode list (renderSystem object at
  exe+0x368b7d0, vtable+0x298 = GetModeInfo(mode, &w, &h, &hz)); r_windowWidth is not read. On this display 177 is
  1280x720, 301 is 1600x900. tools/hidden_run_void.py writes r_mode 177 into the test copy of the config; "modes" on
  the test channel lists the indices.

- Later the same day. The level's spare characters (made by spawners, not sent out yet, parked under the floor: 46
  m_overseer_01_office in conservatory_p) counted as her prey: she hopped down to one and stood there for eight
  minutes. Dormant characters are nobody's prey now. A hop "behind her prey" lands on a NavPoint or is not made, hops
  shorter than 1.5 m are not made (ten Blinks of 0.0 m were paid for in Dishonored 2's first mission).
- Goals: loot is a detour of 20 m at most (was 45: a level full of bone charms kept her off the objective for a whole
  run), the goal she is on stays hers until reached or given up, loot is given up after 25 s, objectives after 45 s.
  conservatory_p shows only the contract (side) at first; the main target (script_target_57, later
  script_target_task_a_01) appears a little later. Measured from the menu: "protagonist reaches the objective
  script_target_57" 105 s after she went for it, 9 Displaces and 4 navigation requests, 5 knocked out on the way.
  Dishonored 2 mission 1: "reaches the objective ld_target_mark_openvault" 72 s after the start.
- Native power defs with the grafted body ("pro def", "pro cast"): models/powers/windblast/windblast_object.def shows
  the game's own rings (d2b_wind1) and is the default now. models/powers/mesmerize/mesmerize_object.def and
  models/characters/animals/rat/devouring_swarm.def spawn without a fault but nothing of them was seen in eight
  screenshots: the mod's own effect stays for those two.
- In Dishonored 2 the protagonist's body is the Doppelganger's def (deadlyshadow_entity.def, _corvo for Corvo), which
  is what "goto protagonist" names.
- The Respawns row changed during a mission counts from that moment (it used to count from the next mission: "None"
  still gave two more lives). With None the game's own Game Over screen comes (d2b_over1).
- Dishonored 2's main menu is Campaign, Tutorial, Options, Credits, Quit Game and takes no key for some seconds after
  "Press any key"; a test has to read the highlight off a screenshot before pressing Enter (Tutorial is one row away).

## 2026-12-03, third pass: why she does not walk in Dishonored 2, native Blink, the setup page

- **Dishonored 2 stops a character's components away from the player.** Every arkComponent has flags at +0x1c: bit 4
  "queued to stop", bit 5 "out of the update list", bits 6-26 a count of stop requests. Stop is exe+0x94ba00 (takes the
  component out of its type's sorted update list, exe+0x565ab0), resume exe+0x94baa0 (puts it back, exe+0x565a10); both
  are queued (lists at +0xbc8 / +0xbd8 of the object at [exe+0x2710d68]+0x1e8960, run by exe+0x94dbe0 through the
  component's vtable +0x50 / +0x58). Measured in mission 1 (dust_p replay): the protagonist 107 m from the player had
  38 components stopped, arkCpntNavigation among them (flags a000006a), and a navigation request stayed "not in
  progress" for good; with the player beside her the same component read a000000a and requests ran (desired velocity
  1.5 m/s, request numbers counting up). That, not the navmesh layer, agent size or priority, is why mission 1 requests
  did not move her. Clearing the bits by hand crashes within a second (exe+0x565b03, the game takes the component out
  of the list a second time). Who raises the count was not found (it is not written with an immediate add to +0x1c).
  The mod now reads the count on her arkCpntNavigation and does not wait for walking while it is set: she travels by
  her power until the player is near. `pro awake` prints the stopped components.
- Death of the Outsider (conservatory_p) stops single components the same way (21 of hers, AI reasoners and sensors),
  but not arkCpntNavigation: there she walks far from the player.
- A fresh body can read "component flags 20000005, character 0, requests 0" for arkCpntNavigation: the component has
  not started (seen after `sandbox_restart` in a run where the player had died before); no request is accepted then.
- Hops prefer the floor beside a living soldier in reach who is no farther from the goal: soldiers stand on the
  connected navmesh, a navmesh point as such may be an island (built, not yet seen to fire in a game run).
- **Native Blink / Far Reach with the power component kept** (`pro native 1`, D2 mission 1, one batch): the body
  spawned and lived this time (no crash on the job thread), but every fast move faulted inside the game's own state
  call: access violation writing 0x10 at exe+0x582ffe, a copy of the 12 floats of the destination into the state's data
  block whose pointer is null (the block of arkDoppelgangerStateFarReach is not allocated on a body whose power
  component never ran its own start). The mod catches it and moves her itself ("moved by the mod"). Together with the
  earlier target sensor crash (exe+0x57ea85) this means the component needs the player's power instance behind it;
  the default stays: component dropped, the mod moves her. Displace's marker def for Death of the Outsider was not
  found and not tried in the game.
- **Setup page from the Options section: not done.** arkMainMenuSection* objects exist per section
  (Home/Campaign/Missions/NewGame/Difficulty/Load/Options/...), but no native "go to section" entry was found: the
  section change is asked for by the Flash movie itself (the engine only answers its callbacks and keeps
  m_currentOption), so opening Options from the held New Game / replay start needs a call into the movie's
  ActionScript that was not identified. The dialog stays.
- In-game checks of this pass: main-menu Play As follows LastMap (D2 dust_p: Guard officer, Overseer, Howler, Nearest
  enemy; D2 palace_p: Guard officer, Nearest enemy; DOTO conservatory_p: Overseer, Oracular sister, Nearest enemy;
  DOTO bank_p: Nearest enemy only; read from "setting PlayAs" lines while pressing Right from the first entry, which is
  therefore not in these lists);
  "Apply settings?" still comes up after a real row changed (d2c_box); `respawns 0` in a mission logs "respawns changed
  in the mission: 0 left" in both games.
- D2 mission 1 with the stop count read and the to-and-fro step refused: she stood in the start room for about 25 s
  ("finds no ground"), then the stand-still rule took her 106 m to the floor beside a soldier (39.8 -191.4 -3.5) and she
  fought there. Before the refusal she hopped 6 m to and fro between -36.6 -168.8 66.6 and -37.8 -163.0 66.4 for
  minutes: Step() over known ground answered the place she had come from.
- **Open, seen once (D2 mission 1, God on):** seven seconds after she linked the player and a guard with Domino and
  sleep-darted the guard, the log's distance to the player grew without end (51 m, 295 m, 618 m ... 138 km in 100 s)
  while she stood: the player's body falls out of the level or its position is read wrong. Not diagnosed.

## 2026-12-03, fourth pass: the thrown player, the setup page, level of detail, native travel

This corrects three statements of the third pass above: who raises the stop count is known, the setup page is done,
and the runaway position is diagnosed.

- **The player thrown out of the level (51 m, then 138 km).** The body really moved; the read path was right. The
  console call `damage <player> <points>` pushes the body with a force that grows with the points. Measured at the
  start of Dishonored 2 mission 1 under God "demigod" (1 hp left): 50, 170 and 300 points each shoved the body about
  2 m along the floor (z unchanged at -3.49); 1000 points put it through the floor (z -89.7 two seconds later, -504.6
  at the next log line). Five hits of 100000 went z -3.5, -214, -969 ... -22367, screen black. Domino handed a knocked
  out guard's 100000 points on to the player, who was one of the linked.
  Fix: the player is never a member of Domino's linked list (`gDominoYou` notes that the cast took him in, the hurt of
  the linked is mirrored to him through `Damage`), and `Damage` on the player is at most `min(health * 4 + 20, 300)`
  points and nothing under full God. Checked in the game: Domino "links you", Doppelganger, knock-outs and sleep
  darts with the fix, the player stayed at 37.3 -193.7 -3.5 for 35 s. The 2 s test log line now ends with the
  player's health, origin and view origin. Test commands: `pro hityou <points> [raw]` (raw skips the cap).
- The game scales this damage down and does not let one hit kill: in Death of the Outsider, 28 hp, a capped 500
  (130 points) left 8 hp, a raw 250 after the health was back left 8 hp again; the health then comes back by itself.
- **Level of detail is what stops her far from the player (Dishonored 2).** idEntity SetLod exe+0x9fef40(entity,
  wanted): actual (+0x294) = min(wanted, m_requestedMaxLODLevel +0x29c), optimal at +0x298; a higher number is
  farther and less alive (7 and up is culled). Components whose flag bit 31 is set are told through vtable +0x68(old,
  new); that raises their stop count at exe+0x94bc00 (count in bits 6 to 26 of the flags at +0x1c) and lowers it at
  exe+0x94bce0. The manager exe+0x7724e0 only applies levels that changed. A hardware write breakpoint on her
  navigation component's flags (`pro watchnav`, probe::WatchWrite: DR0 on every thread, logged by the exception
  handler) showed the raise coming from exe+0x94bc62, called from exe+0x9fefcd, on a job thread. Far away she had
  level 4, optimal 7, most 4. `KeepDetailed` sets her m_requestedMaxLODLevel to 0 and calls SetLod with her actual
  level; after that she walked by navigation 105 m from the player (-37.3,-169.6 to -42.8,-179.1, request in
  progress). Something sets the field back now and then, so it is done at every tick ("kept at full detail"). Clearing
  the stop bits by hand crashed; this does not. Death of the Outsider has no SetLod address in the table and did not
  need it. `pro awake [0|1]` prints the levels and the stopped components.
- **The menus are Iggy, not Scaleform**, and nothing here unpacks .iggy files; the calls were found in the exe.
  C++ to ActionScript calls carry names that begin with `_C_` (`_C_ShowOptionSection`, `_C_BackFromOptionSection`,
  `_C_ShowMainHome`, `_C_ShowMissions`, `_C_EnableInputs`); the caller is exe+0x11d7b00(player, result, name, count,
  arguments). ActionScript to C++ callbacks are registered by each section's vtable slot 1.
  Dishonored 2 / Death of the Outsider addresses:
  arkMainMenuSectionOptions registration 0x612b00 / 0x6788f0 (gives the section and its arkIggyFile);
  OnOptionSectionSelected handler 0x613230 / 0x679020 (this, file, {pointer to {+0x10 double index}, count}), index 3 is
  Gameplay; OnBackFromSettingsList handler 0x6132c0 / 0x6790b0; arkGameLogicStateMainMenu show 0x8daf50 / 0x95d190
  (shows "Press Any Key", input dead after it: no way back); the Home section is [state+0x98], its show
  0x5ecbd0 / 0x651b20 (home, false) fills the list and calls `_C_ShowMainHome`; arkMainMenuSectionCredits
  0x5eb2c0 / 0x6500d0 (this) calls `_C_EnableInputs(true)`. The registration runs during the boot, before the mod's
  menu start, so the detours are placed from the engine start (`MenuEarly`).
- **The setup step is now a page of the Options menu.** The held replay (or new game) opens Options, Gameplay with
  the game's own rows hidden (`MyVisible` answers no) and a first row START MISSION; Right on it goes on with the held
  start, Back drops it and shows the main menu's Home list. Three things were needed beyond opening the list:
  the movie takes no keys after a replay was confirmed, until `_C_EnableInputs(true)`; the Campaign screen keeps the
  mission it asked for (+0x2190 / +0x1b7c, -1 before) and asks for no other while that stands, so Back writes -1
  there; and the rows' "pause menu closed" count (ticks at which the frame counter stood still) is set to 0 at every
  fill, or a page opened a second time was not polled. Without the page (another build of the game) the question box
  of before is shown. Checked in both games: page, Back, Home, the same mission again, a row changed on the page
  (saved), START, the mission loads. The row was an ordinary two-value row in this pass; the fifth pass made it a link widget (type 5).
- **Native Blink / Far Reach.** The fault at exe+0x582ffe is not a missing data block: exe+0x582f70 (state machine,
  destination) looks through the machine's list of states (+0x10 pointers, +0x18 count) for the one whose vtable
  +0x28 answers 6 (Far Reach), finds none and writes the destination through null. The states are members of
  arkCpntDoppelganger (Far Reach at +0x210, built in its constructor exe+0x57f470) and are entered in the list by the
  component's own start, vtable slot 3 (exe+0x57fa00), which also looks up its sister components. `NativeHop` now
  runs that start once when the list is empty and gives up when it stays empty. One batch (`pro native 1`,
  `sandbox_restart`): the game died right after the body was spawned with the component kept, access violation
  reading 0xb8 at exe+0x456505 on a job thread, the same crash as two passes ago, before any fast move was asked
  for. So the start was never reached in a game run; the default stays, component dropped, the mod moves her.
- "Apply settings?" in Death of the Outsider: asked after a game row was changed (Autosave in Journal), not asked
  when only looked at.
- One hit does not kill the player here; six raw hits of 80 within 2 s did (28 hp guard, 70 hp in another save). The
  Game Over screen of Death of the Outsider comes up about 20 s after the death with Respawns at None (Restart From
  Last Checkpoint, Load Game, Restart Mission, Quit Game).
- The page was also checked from New Game in Death of the Outsider (slot, difficulty, page, START, the intro plays).

## 2026-12-03, fifth pass: the start button and the title of the setup page

- **The start row is a link widget** (`arkMenuOptionWidget` type 5, the game's own "Custom Difficulty" row). `AddSetting`
  (exe+0x5f20a0 / 0x6569f0) makes its Flash object (kept at `[section+0x90][setting id]`); the fields the section's
  virtual 18 fills afterwards, and the mod fills for its own row: +0x2b8 text id of the caption while selected (drawn
  with the Enter glyph), +0x2d0 text id while not selected, +0x2e8 `m_as3callback` (string), +0x300
  `m_gameCallbackConfirmation`, +0x318 `m_gameCallbackCancel`. Setters: string exe+0x410f0 / 0x411e0
  `(rcx = [field+8], rdx = char*, r8 = field)`, int exe+0x41200 / 0x412f0 `(rcx = [field+8], rdx = int*, r8 = field)`.
- **`m_as3callback` is the name of a function of the movie, not of a game callback.** A name bound with exe+0x4ecb0
  (`(?, name, handler, context, file)`, the map at exe+0x2880608) is not called by the press. Seen: with
  `_C_BackFromOptionSection` the list closes back to the screen before it (Missions, difficulty) and nothing is told
  to the game; `_C_DisplayGammaSettings` opens the brightness screen; `_C_ShowCustomDifficulty` the difficulty list.
  Left and Right do nothing on a link (no sound either).
- **How the press is read.** The rows of the list read the same before and after it, and none of the 200-odd bound
  callbacks is called except `PostSoundEvent` (handler exe+0x43b30 / 0x44030, which goes on to exe+0x439c0 / 0x43ec0
  `(arkIggyFile, sound event)`, hooked as `MovieSound`). Sound events, the same numbers in both games: -513060305 a
  row selected, 610989608 a row's value changed, -287457199 accept (Enter on any row), 1045562404 then 3201920 the
  list shown or closed. Enter on the button gives accept, then 1045562404 at once; Enter on another row gives accept
  alone; a changed Play As gives 610989608 and then the list twice. So: accept followed within 0.4 s by 1045562404 is
  the button (the first second of the page is not listened to: the box before it posts its own accept). Where the hook
  is missing the row stays the two-value row of before. A test run logs every sound of the page and every callback the
  movie calls ("movie calls <name>").
- **Texts.** Menu text ids are the hashes of the string table (entries of 0x58 bytes: +0 id, +8 key, +0x30 text,
  +0x38 length); `ui_common_yes` is 0x684dc5a1, `ui_common_no` 0x6cc6f685. The page lends both: "Start" is the
  button's caption, "Mission Setup" the title; they are put back when the page closes or starts.
- **Title.** `arkMenuSectionOption::Show` (exe+0x5f1980) reads the text id of the title at +0x60 of the section's
  declaration (`[section+0x78]`; Gameplay 0x18b78c5b); it is swapped only around the call that opens the page. The
  string at +0x68 is not the title: with it changed the list never comes up and the menu takes no more keys.
- **Checked:** D2 replay (button, title, Enter starts, mission loads), D2 New Game through the page ("Start new game", Enter, the new game loads as a guard),
  DOTO replay (the same, mission loads), D2 without the page (`setuppage 1 1 1`): the question box, Start, the
  mission loads. Not possible to try in the hidden runs: a mouse click and the pad's A on the button.

## 2026-12-04: Play As changes the list in place

- Changing Play As (or a page row) used to leave the options section and show it again (vtable slots 11, 8, 4, 6, then Down
  keys to walk back to the row): the whole screen closed and reopened. Now only slots 8 and 4 run (they put the new rows
  in optionsData.currentSection), then the screen's ActionScript is driven through Iggy's value-path API the way its tab
  buttons do it: read currentSection.settingsTabs (maps the rows into tabs again), optionsList.data =
  currentSection.settingsSorted[0], selection.initSelectedIndex = the changed row, optionsList.enabled = true. The old
  path stays as the fallback when any step fails. The screen is the first display object with an optionsList under the
  movie root (main menu: a child of the root; pause menu: deeper), found by getChildAt.
- Iggy (1.2.48, linked into the exe) functions used, D2 / DOTO: CreateFastNameUTF8 0x11d4fa0 / 0x127ec10, ValuePathMakeNameRef
  0x11d5420 / 0x127f090, MakeArrayRef 0x11d53e0 / 0x127f050, PathFromRef 0x11d53c0 / 0x127f030, RefFromPath 0x11d5850 /
  0x127f4c0, ref of a returned atom 0x11d7720 / 0x12813a0, RefFree 0x11d57b0 / 0x127f420, CallMethodRS 0x11d7b00 /
  0x1281780, SetBooleanRS 0x11d5950 / 0x127f5c0, SetS32RS 0x11d5a20 / 0x127f690, SetValueRefRS 0x11d5c00 / 0x127f870,
  GetS32RS 0x11d5230 / 0x127eea0. Getters and calls answer 0 when done, the Set*RS functions true.
- Checked in both games (main menu Gameplay, Mission Setup from Missions and New Game, the pause menu in a mission):
  rows change where they are, the title stays, the cursor ends on Play As, START still starts the mission, the
  "Apply settings?" box still comes after a game row was changed.
- Pause menu, first row lit for one frame (fixed 2026-12-05): the movie applies frame changes (gotoAndStop of the rows'
  selection states) only at its next tick, while text changes show at once, and the mod's MenuTick runs after the
  movie's tick and before the frame is drawn. So the first frame after the change had the new texts with the old states:
  the pooled element that had been Play As (selected) now sat on row 0, lit. Fix: after the data is set every row
  element gets state = state_UP twice (Up after Up is gotoAndStop(STATE_UP), no out animation), then the selection is
  enabled, then IggyPlayerTickRS (D2 0x11d8320, DOTO 0x1282010, found by its "IggyPlayerTickRS" reentrancy string)
  runs 15 times so the selected-in animation is done before the frame is drawn. One tick alone left the Play As row dark
  for a frame while its selected-in animation began.
- Killcam drawn mid-slide ("Normal ---- Frequent" in D2, "Off ---- Nor" in DOTO; fixed 2026-12-05): each stepper is a
  little carousel (zone, container/_container with every value as a label, and dashed separators) that slides when its
  value changes. The rows were shown again while the Play As carousel was still sliding, the pool gave that widget to
  Killcam, and the slide stopped half way for good. The in-place change now waits 0.4 s after the value change
  (gRebuildDue), when the slide is over. The carousel code is not in the main-menu SWF dumps (abc_2a2884/abc_c5e7c have
  only the plain OptionStepper).
- Proof frames (0/50/100/300/700 ms after the rows change): test/void_out/d2_pause_*ms.png, doto_pause_*ms.png;
  DOTO New Game through Mission Setup with Play As changed to Grand Guard then Start: mission 1 loads
  (doto_newgame_loaded.png).
- Stall on a change (measured 2026-12-05 with the test-run timing lines "change:", "in place:", "rebuild"): SaveSettings
  took 57-60 ms (every WritePrivateProfileString rewrites the whole ini file, about 60 rows); the rebuild 19-30 ms
  (slots 8 and 4 about 11 ms, the Iggy data set 9-21 ms, RestRows under 1 ms, the 15 IggyTick calls about 2 ms).
  SaveSettings now takes a snapshot and writes it on a pool thread (a newer snapshot drops an older unwritten one):
  "change: save 0.0 ms". The change frame and the rebuild frame now take one frame each (about 25 ms at worst).
- Death of the Outsider mission 1 with Play As Grand Guard showed no takeover: its first map is boat_01_p (the
  Dreadful Wale), 706 entities and not one character, so nobody can be taken over, not even the nearest enemy. FindBody
  already falls back to any hostile (another kind costs a 20000 penalty, it is not excluded). The mod now says so once
  per map on the HUD ("Nobody to play here: you take over an enemy in the next map.", doto_wale_notice.png). Fresh map
  loads with Play As set take over 3 s after the player has control (rich_district_02_p: opening at 4085.67, became
  m_elite_01_veteran at 4088.67, doto_takeover_hud.png; D2 eotw_p from Mission Setup Start: d2_m2_takeover.png).
- Final build, proof: d2_final_*ms.png and doto_final_*ms.png (pause menu Play As change), doto_setup_m1_final.png and
  d2_setup_m2_final.png (Mission Setup, then Start loads the mission). The `map` console command hangs Death of the
  Outsider's main thread ("main thread call timed out"): do not use it on the rig. The probe's `ents` lines now show
  each entity's position.

## 2026-12-04: mission start and the frame time

- **Why missions ran at 1-2 frames a second.** `Readable` called VirtualQuery for every pointer check. A look through the
  entity table (Npcs every 0.5 s, doors, devices, loot, markers, objective targets by name) made tens of thousands of
  them; in the 4-5 GB Dishonored 2 process each costs microseconds, so one scan took 0.5-1.3 s. Once a frame took that
  long, every 0.5 s throttle fired in every frame. Measured in eotw_p with the sandbox playing (test command `perf`,
  mean/worst per frame): VirtualQuery every time (`perf slow`): frame 45-214 / 512-1352 ms, sandbox 37-237 / 534-1342 ms;
  with readable regions remembered per thread for the frame (at most 50 ms): frame 7-10 / 24-90 ms, sandbox 0.5-1 /
  16-60 ms. `Rtti` returns a reference into its cache and `Component` walks the list in place (no string or vector
  copies); doors are checked by distance before their components; objective targets are found through one name map
  per pass.
- **Screen states.** idGameLocal.m_gameLogic (arkGameLogicManager): m_states[17] at +0x18, m_stateStack (idList of ids)
  at +0x528, top last. Seen: "MapTransition" while loading, "InGame Cinematic" during an opening, "InGame" when playing,
  "InGame Cinematic CharacterChoice" for Emily or Corvo in mission 1. arkPlayerCinematicController
  (arkCpntPlayerController +0x1d0 [DOTO +0x1d8]) m_state +0x54 [+0x5c]: 2 during the map transition, 3 in a cinematic,
  0 in play (`gstate`).
- **Skipping a cinematic the game's way.** arkGameLogicStateCinematic registers the movie callback
  "OnSkipCinematicConfirmed" (D2 exe+0x8d7160, DOTO exe+0x9591b0, same bytes): it starts the skip fade and the scene is
  skipped. Its flags byte +0x9c0: bit 2 the skip prompt is allowed (cleared by "OnSkipCinematicDisabled", exe+0x8d7280),
  bits 3/4 a skip under way. The mod calls it while a mission's opening lasts. eotw_p: the skiff ride to the docks is
  skipped 4 s after the map, the player stands on the dock at -30.8 192.7 1.3 at 7.4 s, the sandbox starts 3 s later.
  Before, the sandbox took over a guard 3 s after the map, in the middle of the ride, and spawned the protagonist on
  the skiff in front of the camera.
