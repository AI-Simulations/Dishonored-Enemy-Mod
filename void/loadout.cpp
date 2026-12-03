// What you carry: one row per power and per weapon or kind of ammunition, given and taken the game's own way
// (the inventory's set-quantity call, as a pick-up or a shop does). Rows of these two games only, saved in enemy_mode.ini.
// Dishonored 2 offers both characters' powers to either of them: the inventory of each holds them all (as in the game's
// own New Game +). The abilities of the witches are parts of their AI, not items: they cannot be given.
// The "Powers" and "Weapons" rows pick: As the campaign (nothing is touched), None, All, or Custom (the rows below).
#include "mod.h"
namespace mod {
using namespace eng;
namespace {
enum { kEmily = 1, kCorvo = 2, kBillie = 4, kD2 = 3, kAnyone = 7 };
struct Item { Setting s; int who; bool power; std::vector<const char*> base, more; bool own = false; };   // base: the items of the row; more: the upgrades of level 2; own: a story item, only given by its own row (never by "All")
#define LV {"Off", "Level 1", "Level 2"}, 2
#define ON {"Off", "On"}, 1
Item gItem[] = {
    {{"YourFarReach", "Your Far Reach", LV}, kD2, true, {"grapple", "grapple_corvo"}, {"grapple_greater_far_reach", "grapple_pull_objects", "grapple_pull_npcs"}},
    {{"YourDomino", "Your Domino", LV}, kD2, true, {"phantasmal_link"}, {"domino_link_3", "domino_link_4", "domino_death_link"}},
    {{"YourDoppelganger", "Your Doppelganger", LV}, kD2, true, {"doppelganger", "doppelganger_corvo"}, {"doppelganger_twinshade", "doppelganger_deadlyshade", "doppelganger_transposition", "doppelganger_baffling_shade"}},
    {{"YourMesmerize", "Your Mesmerize", LV}, kD2, true, {"mesmerize"}, {"mesmerize_three", "mesmerize_four", "mesmerize_duration", "mesmerize_incombat"}},
    {{"YourShadowWalk", "Your Shadow Walk", LV}, kD2, true, {"shadow_walk"}, {"shadow_walk_second_attack", "shadow_walk_third_attack", "shadow_walk_rat_shadow", "shadow_walk_run", "shadow_kill", "shadow_kill_greater"}},
    {{"YourBlink", "Your Blink", LV}, kD2, true, {"blink", "blink_emily"}, {"blink_distance", "blink_assault", "blink_bendtime"}},
    {{"YourPossession", "Your Possession", LV}, kD2, true, {"possession"}, {"possession_ext_duration", "possession_fast_swap", "possession_parasite", "possession_alchemist"}},
    {{"YourBendTime", "Your Bend Time", LV}, kD2, true, {"bendtime"}, {"bendtime_stoptime", "bendtime_extended_duration", "bendtime_relativity"}},
    {{"YourWindblast", "Your Windblast", LV}, kD2, true, {"windblast"}, {"windblast_greater", "windblast_shockwave"}},
    {{"YourDevouringSwarm", "Your Devouring Swarm", LV}, kD2, true, {"devouring_swarm"}, {"devouring_swarm_bigger", "devouring_swarm_double", "devouring_swarm_follow_player"}},
    {{"YourDarkVision", "Your Dark Vision", LV}, kD2, true, {"darkvision"}, {"darkvision_greater", "darkvision_premonition"}},
    {{"YourDisplace", "Your Displace", ON}, kBillie, true, {"blink_billie"}, {}},
    {{"YourForesight", "Your Foresight", ON}, kBillie, true, {"the_eye"}, {}},
    {{"YourSemblance", "Your Semblance", ON}, kBillie, true, {"mimic"}, {}},
    // Each character has its own pistol and crossbow item; the inventory only holds its owner's, the other name does nothing.
    {{"YourSword", "Sword", ON}, kD2, false, {"ply_sword"}, {}}, {{"YourSwordBillie", "Sword", ON}, kBillie, false, {"ply_billie_assassinsword01"}, {}},
    {{"YourKnife", "Twin-bladed Knife", {"Off", "On"}, 0}, kBillie, false, {"ply_billie_knife01"}, {}, true},
    {{"YourPistol", "Pistol", ON}, kD2, false, {"gun_emily", "gun_player"}, {}},
    {{"YourCrossbow", "Crossbow", ON}, kD2, false, {"crossbow_emily", "crossbow_corvo"}, {}},
    {{"YourVoltaicGun", "Voltaic Gun", ON}, kBillie, false, {"gaussgun"}, {}},
    {{"YourBullets", "Bullets", ON}, kAnyone, false, {"bullet", "makeshift"}, {}},
    {{"YourExplosiveBullets", "Explosive Bullets", ON}, kAnyone, false, {"bullet_explosive"}, {}},
    {{"YourElectricalBurst", "Electrical Bursts", ON}, kBillie, false, {"pellet_electrified"}, {}},
    {{"YourGumBullets", "Sticky Bullets", ON}, kBillie, false, {"gum_bullet"}, {}},
    {{"YourBolts", "Crossbow Bolts", ON}, kAnyone, false, {"bolt_regular"}, {}},
    {{"YourSleepDarts", "Sleep Darts", ON}, kD2, false, {"bolt_tranquilizer"}, {}},
    {{"YourIncendiaryBolts", "Incendiary Bolts", ON}, kAnyone, false, {"bolt_incendiary"}, {}},
    {{"YourHowlingBolts", "Howling Bolts", ON}, kAnyone, false, {"bolt_flashbang"}, {}},
    {{"YourStingingBolts", "Stinging Bolts", ON}, kD2, false, {"bolt_burning_venom"}, {}},
    {{"YourGrenades", "Grenades", ON}, kAnyone, false, {"regular_grenade"}, {}},
    {{"YourStickyGrenades", "Sticky Grenades", ON}, kAnyone, false, {"sticky_grenade"}, {}},
    {{"YourConcussionGrenades", "Hyperbaric Grenades", ON}, kBillie, false, {"concussion_grenade"}, {}},
    {{"YourSpringRazors", "Spring Razors", ON}, kAnyone, false, {"springrazor"}, {}},
    {{"YourStunMines", "Stun Mines", ON}, kAnyone, false, {"stun_mine"}, {}},
    {{"YourHookMines", "Hook Mines", ON}, kBillie, false, {"hook_mine"}, {}},
};
#undef LV
#undef ON
// Whose rows apply: Billie's in Death of the Outsider; in Dishonored 2 the character you play, or both before a mission is loaded.
int Who() { if (gGame == kDoto) return kBillie; void* p = Player(); return !p ? kD2 : strstr(DefName(p), "corvo") ? kCorvo : kEmily; }
}
std::vector<Setting*> LoadoutRows(int kind) {   // 0 powers, 1 weapons, -1 every row (the ini file)
    std::vector<Setting*> r; int who = kind < 0 ? kAnyone : Who(); for (auto& i : gItem) if ((i.who & who) && (kind < 0 || i.power == (kind == 0))) r.push_back(&i.s); return r;
}
// Gives and takes what the rows say. The presets: 1 as the campaign and 0 as the enemy leave the game's own state alone
// (as the enemy: sandbox.cpp hands out what that enemy carries), 2 none, 3 all, 4 the rows.
void LoadoutApply() {
    int who = Who(); if (!Player() || who == kD2) return;
    for (auto& i : gItem) { if (!(i.who & who)) continue; int preset = gSet[i.power ? kPowers : kGear].value; if (preset < 2) continue;
        int top = static_cast<int>(i.s.names.size()) - 1, v = preset == 2 ? 0 : preset == 3 ? (i.own ? -1 : top) : i.s.value; if (v < 0) continue;
        for (auto b : i.base) SetItem(b, v ? 9999 : 0);                       // the game clamps to the most that item allows
        for (auto m : i.more) SetItem(m, v >= 2 ? 1 : 0); }
    Log("loadout: powers %s, weapons %s", gSet[kPowers].names[gSet[kPowers].value], gSet[kGear].names[gSet[kGear].value]);
}
// A few seconds after a mission starts (the inventory is filled by then), and when a row changes.
void LoadoutTick() {
    static void* last; static double due; static unsigned seen; void* p = Player(); if (!p) { last = nullptr; return; }
    unsigned sig = gSet[kPowers].value * 7 + gSet[kGear].value * 131 + gSet[kRole].value * 977; for (auto& i : gItem) sig = sig * 31 + i.s.value;
    if (p != last) { last = p; due = Now() + 3; seen = sig; } else if (sig != seen) { seen = sig; due = Now() + 0.3; }
    if (due && Now() >= due) { due = 0; LoadoutApply(); }
}
}
