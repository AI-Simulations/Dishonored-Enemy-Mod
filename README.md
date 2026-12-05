# Dishonored enemy-play mod

Play Dishonored missions as the enemy soldiers while a computer-controlled Corvo or Daud hunts through the level, with a Call of Duty style cheat console.

## Dishonored 1 (`NativeMods\enemy_mode.dll`, 32-bit)

Settings live in the game's own menus:

- **Options → Sandbox** (main menu and pause menu) shows only the pages that apply. Playing as the protagonist: Play As, Your Weapons, Your Powers and Cheats. Playing as a soldier: Play As, Your Weapons, Your Powers, Protagonist, the computer protagonist's power page (Corvo's or Daud's, by who he is in this mission) and Cheats. Changing Play As, Protagonist or a Your Weapons / Your Powers preset updates the rows in place at once (the list is not closed and opened again; the title, the scroll position and the cursor on that row stay).
- **New Game** and **Missions → pick a mission** first show a **Mission Setup** page with the same settings. The **Start new game** / **Start mission** button at the bottom of every page (Enter, A or a click) continues. New Game then goes on to the game's own difficulty screen; Missions goes on to the game's own "overwrite autosaves" question. The Knife of Dunwall's and The Brigmore Witches' own main menus (the DLC tab of Missions) have no Options screen: there the Mission Setup page opens in the game's pause-menu screen over the DLC menu before New Game and before a mission; Back returns to the DLC menu.

| Page | Settings |
| --- | --- |
| Play As | Play As: the protagonist, the enemy types that live in this mission (Watch guard, Watch officer, Overseer, Thug, Whaler assassin, Witch) and nearest enemy. In a level the list comes from its living NPCs; on Mission Setup from a per-mission table (`d1/roster.inc`, made by `tools/mission_roster.py` from the game's own mission list: the living enemies of each level after 12 s and after 75 s, plus the types its spawners bring in later). As a soldier also Your Respawns (none … 20, unlimited), Respawn Distance (10–90 m), Respawn Delay, Your Health |
| Your Weapons | As the enemy (soldiers only), As the campaign, None, All, Custom. Custom adds one On/Off row per item and ammo type of the character played: sword, pistol, crossbow or Daud's wristbow, sleep darts, incendiary bolts, explosive bullets, grenades; Corvo's sticky grenades and spring razors; Daud's explosive bolts, arc mines, stun mines and chokedust |
| Your Powers | The same presets. Custom adds one row per power of the character played (off, level 1, level 2). Corvo: Blink, Dark Vision, Bend Time, Possession, Devouring Swarm, Windblast, Vitality, Shadow Kill, Agility, Blood Thirsty. Daud: Blink, Void Gaze, Summon Assassin, Pull (The Brigmore Witches), Bend Time, Arcane Bond, Vitality, Shadow Kill, Agility, Blood Thirsty |
| Protagonist | Who (Corvo, Daud, or the campaign's own), Lives, Health, Style, whom he hunts first, Protagonist Chaos (low: knock-outs only; high: kills; random), Ending Path (As the campaign, the default, leaves the game's own chaos score alone; Low chaos, High chaos or Random set it) |
| Corvo's Powers / Daud's Powers | Powers Preset (all, none, campaign default) and one row per power: off, level 1, level 2 |
| Cheats | God Mode, Infinite Mana, Infinite Ammo, No Target, Cheat Console on/off |

Your Weapons and Your Powers apply when you take over a body and, playing as the protagonist, at mission start and after every map load (also after a mission script hands out its own loadout). They go through the game's own paths: the add-item script action for items, the cheat manager's AddPower / RemovePower for powers. An item you hold is put away before it is taken. "As the campaign" changes nothing.

When you play as a soldier you take over a living soldier's body of the chosen type; the mod never spawns one. If none of that type is left, you take the nearest other enemy and the message says so. The other soldiers are on your side and the protagonist hunts you. When you die with respawns left, you continue as another soldier at least the chosen distance away, and the protagonist moves on for about 30 seconds before he hunts you again. He is spared by arc pylons and walls of light (as if he had rewired them), and the mission's soldiers hurt him at a fifth of their damage, so you are his real threat. With no respawns left you get the normal Game Over. When the protagonist runs out of lives, you win.

The protagonist plays like a player. Unseen he is neutral to the soldiers: he walks up from behind and chokes them, fires sleep darts, blinks behind his target or up to a rooftop, and breaks away with Blink when he is spotted (Stealth style); Aggressive fights in the open. He spends mana on the powers switched on for him (Corvo: Blink, Dark Vision, Bend Time, Possession, Devouring Swarm, Windblast; Daud: Blink, Void Gaze, Summon Assassin, Pull, Bend Time), drinks elixirs, picks up runes, bone charms and elixirs, goes to the mission's objective markers, pulls the whale oil tank of a wall of light or arc pylon and is rewired past the ones in his way. In low chaos his killing blows knock out instead and he calls neither rats nor assassins. The mission's active objectives come first: he takes only the loot, soldiers and devices on his way there. Soldiers his rats eat count as his kills. A random chaos or ending path is rolled once per mission and shown in the start message; with Ending Path "As the campaign" the mod never changes the chaos score of a save.

At a mission's start the scripted arrival (Samuel's boat ride, an intro cinematic, a lift) runs at eight times the speed until you stand on your own feet; only then does the sandbox begin (the soldier you take over, the protagonist, the start message). This holds in every Play As, the protagonist too.

Settings are saved to `NativeMods\enemy_mode.ini`.

### Console

Open and close it with **F1**, **Shift+Enter**, **Insert** or the key left of 1. Esc also closes it. It is drawn only while open. Tab completes a command, Up/Down browse the history, PgUp/PgDn scroll.

Commands:

- **Cheats:** `god`, `demigod` (hurt but never killed), `noclip`, `ufo`, `notarget`, `give all|health|mana|ammo|elixirs|money|runes|charms|upgrades|powers|<power>`, `take`, `infmana`, `infammo`.
- **Game:** `timescale`, `g_speed`, `jump_height`, `g_gravity`, `cg_fov`.
- **Characters and AI:** `kill`, `killall`, `ai_killall`, `ai_freeze`, `ai_list`, `spawn <daud|corvo|guard|officer|overseer|thug|assassin|hound|weeper>`, `resurrect`, `heal`, `health`, `mana`, `power`.
- **Moving around:** `setviewpos x y z`, `viewpos`, `goto <corvo|daud|protagonist|name>`, `bring`.
- **Maps:** `map <level>`, `devmap`, `fast_restart`, `map_restart`, `mapname`, `difficulty`, `disconnect`, `quit`.
- **Sandbox:** `playas`, `sandbox`, `sandbox_restart`, `respawns`, `distance`, `status`.
- **Console:** `pause`, `help`, `cmdlist`, `clear`.

## Dishonored 2 and Death of the Outsider (`dinput8.dll` in the game folder, 64-bit)

The same settings appear at the end of the game's own **Options → Gameplay** tab, and as a setup step before New Game. The console keys, cheats and respawn rules are the same as in Dishonored 1. The hunting protagonist is Emily (Dishonored 2) or Billie (Death of the Outsider). In DOTO she wears her Dishonored 2 coat: the DOTO character models do not run an AI. Settings are saved to `enemy_mode.ini` next to the game exe.

A mission's opening cinematic is skipped as holding the skip key does (in every Play As); a choice the game asks for, such as Emily or Corvo in the first mission, is left to you. The sandbox starts two seconds after you have control, and the protagonist enters where you got it (on the dock of Edge of the World, not on the skiff).

## Install

Download the DLLs from the latest release:

- Dishonored 1: `enemy_mode.dll` goes to `Dishonored\Binaries\Win32\NativeMods\` (the game's own NativeMods loader picks it up).
- Dishonored 2: `d2_dinput8.dll` goes next to `Dishonored2.exe`, renamed to `dinput8.dll`.
- Death of the Outsider: `doto_dinput8.dll` goes next to `Dishonored_DO.exe`, renamed to `dinput8.dll`.

Remove the file to uninstall. Settings are kept in `enemy_mode.ini`.

## Build, test, deploy

```powershell
python build.py            # builds d1 (build.bat) and the Dishonored 2 / DOTO dinput8.dll (void\build.bat)
python -B test_enemy_mod.py
python build.py --deploy   # copies the DLLs into the game folders
```

`tools/hidden_run.py` runs Dishonored 1 on a hidden desktop with the test channel (`DISHMOD_TEST_DIR`) for in-game checks.
