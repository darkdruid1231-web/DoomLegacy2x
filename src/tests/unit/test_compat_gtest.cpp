//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by Doom Legacy Team.
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Characterisation tests for the Boom/MBF/MBF21 compatibility state.
///
/// Every expectation here is taken from Doom Legacy 1.48.18 (SVN r1804,
/// legacy_one/trunk/src/g_game.c).  The line numbers quoted are from that
/// revision.  The tests are the spec: when 2x deliberately deviates from 1x,
/// the deviation is called out in a comment and in the test name.
///
/// Deliberate interface differences from 1x (behaviour is identical):
///  - 1x keeps these as ~40 loose globals (EN_boom, EN_mbf, ...).  2x keeps
///    them in one compat::State value so they can be unit tested and saved
///    with a demo without touching global state.
///  - 1x mixes the cvar defaults (cv_mbf_dropoff.EV, ...) with the EN_ bytes.
///    2x holds the same values as plain fields on the State; the cvars that
///    read them arrive with the follow-up tasks.

#include "compat.h"
#include "hexen_rules.h"

#include <gtest/gtest.h>

#include <cstring>

using namespace compat;

namespace
{

// A zeroed comp[] vector: "no compatibility quirk requested" = modern behaviour.
struct CompVec
{
    unsigned char v[COMP_TOTAL];
    CompVec() { std::memset(v, 0, sizeof(v)); }
    CompVec &set(int idx, unsigned char val = 1)
    {
        v[idx] = val;
        return *this;
    }
};

State DoomState(bool mbf21 = false)
{
    State s;
    SetGamemode(s, FAMILY_DOOM, mbf21);
    return s;
}

} // namespace

// ---------------------------------------------------------------------------
// comp[] indices.  These are the PrBoom/MBF demo option positions, so they are
// part of the demo format and must never be reordered.  (g_game.c:312-355)
// ---------------------------------------------------------------------------
TEST(CompatIndices, MatchPrBoomDemoOrder)
{
    EXPECT_EQ(0, comp_telefrag);
    EXPECT_EQ(1, comp_dropoff);
    EXPECT_EQ(2, comp_vile);
    EXPECT_EQ(3, comp_pain);
    EXPECT_EQ(4, comp_skull);
    EXPECT_EQ(5, comp_blazing);
    EXPECT_EQ(6, comp_doorlight);
    EXPECT_EQ(7, comp_model);
    EXPECT_EQ(8, comp_god);
    EXPECT_EQ(9, comp_falloff);
    EXPECT_EQ(10, comp_floors);
    EXPECT_EQ(11, comp_skymap);
    EXPECT_EQ(12, comp_pursuit);
    EXPECT_EQ(13, comp_doorstuck);
    EXPECT_EQ(14, comp_staylift);
    EXPECT_EQ(15, comp_zombie);
    EXPECT_EQ(16, comp_stairs);
    EXPECT_EQ(17, comp_infcheat);
    EXPECT_EQ(18, comp_zerotags);
    EXPECT_EQ(19, comp_moveblock);
    EXPECT_EQ(20, comp_respawn);
    EXPECT_EQ(21, comp_sound);
    EXPECT_EQ(22, comp_666);
    EXPECT_EQ(23, comp_soul);
    EXPECT_EQ(24, comp_maskedanim);
    EXPECT_EQ(25, comp_ouchface);
    EXPECT_EQ(26, comp_maxhealth);
    EXPECT_EQ(27, comp_translucency);
    EXPECT_EQ(28, comp_ledgeblock);
    EXPECT_EQ(29, comp_friendlyspawn);
    EXPECT_EQ(30, comp_voodooscroller);
    EXPECT_EQ(31, comp_reservedlineflag);
    EXPECT_EQ(32, COMP_NUM);
    EXPECT_EQ(32, COMP_TOTAL);
}

// ---------------------------------------------------------------------------
// G_set_gamemode  (g_game.c:3274-3322)
// ---------------------------------------------------------------------------
TEST(CompatGamemode, DoomEnablesDoomBoomMbfButNotMbf21)
{
    State s = DoomState();
    EXPECT_EQ(1, s.doom_etc);
    EXPECT_EQ(1, s.boom);
    EXPECT_EQ(1, s.mbf);
    EXPECT_EQ(0, s.mbf21);
    EXPECT_EQ(0, s.heretic);
    EXPECT_EQ(0, s.hexen);
    EXPECT_EQ(0, s.strife);
    EXPECT_EQ(0, s.heretic_hexen);
    EXPECT_EQ(0, s.inventory);
}

TEST(CompatGamemode, DoomWithMbf21DetectedEnablesMbf21)
{
    State s = DoomState(true);
    EXPECT_EQ(1, s.mbf21);
    EXPECT_EQ(1, s.mbf);
    EXPECT_EQ(1, s.boom);
}

TEST(CompatGamemode, HereticDisablesDoomFamilyAndEnablesInventory)
{
    State s;
    SetGamemode(s, FAMILY_HERETIC, false);
    EXPECT_EQ(1, s.heretic);
    EXPECT_EQ(0, s.hexen);
    EXPECT_EQ(1, s.heretic_hexen);
    EXPECT_EQ(0, s.doom_etc);
    EXPECT_EQ(0, s.boom);
    EXPECT_EQ(0, s.mbf);
    EXPECT_EQ(1, s.inventory);
}

TEST(CompatGamemode, HexenIsHereticHexenAndNotHeretic)
{
    State s;
    SetGamemode(s, FAMILY_HEXEN, false);
    EXPECT_EQ(0, s.heretic);
    EXPECT_EQ(1, s.hexen);
    EXPECT_EQ(1, s.heretic_hexen);
    EXPECT_EQ(0, s.doom_etc);
    EXPECT_EQ(1, s.inventory);
}

TEST(CompatGamemode, StrifeIsNotHereticHexenButHasInventoryAndNoDoomFamily)
{
    State s;
    SetGamemode(s, FAMILY_STRIFE, false);
    EXPECT_EQ(1, s.strife);
    EXPECT_EQ(0, s.heretic_hexen); // heretic || hexen only, g_game.c:3319
    EXPECT_EQ(0, s.doom_etc);
    EXPECT_EQ(0, s.boom);
    EXPECT_EQ(0, s.mbf);
    EXPECT_EQ(1, s.inventory);
}

TEST(CompatGamemode, Mbf21DetectionIsIgnoredOutsideDoom)
{
    // The detect test sits after the switch, so non-Doom jumps past it. (3308-3313)
    State s;
    SetGamemode(s, FAMILY_HERETIC, true);
    EXPECT_EQ(0, s.mbf21);
    EXPECT_EQ(0, s.ledgeblock);
}

TEST(CompatGamemode, SwitchingFamilyClearsPreviousFamily)
{
    State s;
    SetGamemode(s, FAMILY_HERETIC, false);
    SetGamemode(s, FAMILY_DOOM, false);
    EXPECT_EQ(0, s.heretic);
    EXPECT_EQ(0, s.heretic_hexen);
    EXPECT_EQ(1, s.doom_etc);
    EXPECT_EQ(0, s.inventory);
}

// ---------------------------------------------------------------------------
// G_gamemode_EN_defaults  (g_game.c:3235-3265)
// ---------------------------------------------------------------------------
TEST(CompatGamemodeDefaults, DoomModernDefaults)
{
    State s = DoomState();
    EXPECT_EQ(1, s.skull_bounce_fix);
    EXPECT_EQ(1, s.skull_bounce_floor);
    EXPECT_EQ(1, s.catch_respawn_0);
    EXPECT_EQ(1, s.pushers);
    EXPECT_EQ(1, s.doorlight);
    EXPECT_EQ(1, s.invul_god);
    EXPECT_EQ(1, s.boom_physics);
    EXPECT_EQ(1, s.boom_floor);
    EXPECT_EQ(0, s.blazing_double_sound);
    EXPECT_EQ(0, s.vile_revive_bug);
    EXPECT_EQ(0, s.sleeping_sarg_bug);
    EXPECT_EQ(0, s.skull_limit);
    EXPECT_EQ(0, s.old_pain_spawn);
    EXPECT_EQ(0, s.doom_movestep_bug);
    EXPECT_EQ(1, s.mbf_telefrag);
}

TEST(CompatGamemodeDefaults, HereticGetsBoomFloorAndTelefragButNotBoomPhysics)
{
    State s;
    SetGamemode(s, FAMILY_HERETIC, false);
    EXPECT_EQ(1, s.boom_floor);    // EN_boom | EN_heretic
    EXPECT_EQ(1, s.mbf_telefrag);  // EN_mbf | EN_heretic
    EXPECT_EQ(0, s.pushers);       // = EN_boom
    EXPECT_EQ(0, s.doorlight);
    EXPECT_EQ(0, s.invul_god);
    EXPECT_EQ(0, s.boom_physics);
    EXPECT_EQ(1, s.skull_bounce_fix); // Heretic never fixed it, we default to fixed
}

TEST(CompatGamemodeDefaults, HexenHasNoBoomFloorOrTelefrag)
{
    State s;
    SetGamemode(s, FAMILY_HEXEN, false);
    EXPECT_EQ(0, s.boom_floor);
    EXPECT_EQ(0, s.mbf_telefrag);
}

TEST(CompatGamemodeDefaults, Mbf21DependentDefaults)
{
    State plain = DoomState(false);
    EXPECT_EQ(1, plain.ledgeblock);       // EN_boom | EN_mbf21
    EXPECT_EQ(0, plain.friendlyspawn);
    EXPECT_EQ(1, plain.voodooscroller);   // !EN_mbf21
    EXPECT_EQ(0, plain.reserved_line_flag);
    EXPECT_EQ(0, plain.mbf21_action);

    State m21 = DoomState(true);
    EXPECT_EQ(1, m21.ledgeblock);
    EXPECT_EQ(1, m21.friendlyspawn);
    EXPECT_EQ(0, m21.voodooscroller);
    EXPECT_EQ(1, m21.reserved_line_flag);
    EXPECT_EQ(1, m21.mbf21_action);
}

// ---------------------------------------------------------------------------
// Legacy demo version -> Boom/MBF enables  (g_game.c:4139-4141)
// ---------------------------------------------------------------------------
TEST(CompatLegacyDemo, BoomStartsAtDemoVersion129)
{
    State s = DoomState();
    SetFromLegacyDemoVersion(s, 128);
    EXPECT_EQ(0, s.boom);
    SetFromLegacyDemoVersion(s, 129);
    EXPECT_EQ(1, s.boom);
}

TEST(CompatLegacyDemo, MbfStartsAtDemoVersion147)
{
    State s = DoomState();
    SetFromLegacyDemoVersion(s, 146);
    EXPECT_EQ(0, s.mbf);
    SetFromLegacyDemoVersion(s, 147);
    EXPECT_EQ(1, s.mbf);
}

TEST(CompatLegacyDemo, OldLegacyDemoHasNeitherBoomNorMbf)
{
    State s = DoomState();
    SetFromLegacyDemoVersion(s, 111);
    EXPECT_EQ(0, s.boom);
    EXPECT_EQ(0, s.mbf);
}

// ---------------------------------------------------------------------------
// Boom / MBF / PrBoom demo header  (g_game.c:4147-4211)
// ---------------------------------------------------------------------------
TEST(CompatBoomHeader, BoomSignatureWithoutCompatibilityFlagEnablesBoomNotMbf)
{
    State s = DoomState();
    BoomHeaderResult r = SetFromBoomDemoHeader(s, 202, 'B', false);
    EXPECT_EQ(1, s.boom);
    EXPECT_EQ(0, s.mbf);
    EXPECT_EQ(202, r.compat_level);
    EXPECT_EQ(202, r.demoversion);
    EXPECT_EQ(32, r.max_players); // level >= 200
}

TEST(CompatBoomHeader, MbfSignatureLevel203EnablesMbf)
{
    State s = DoomState();
    BoomHeaderResult r = SetFromBoomDemoHeader(s, 203, 'M', false);
    EXPECT_EQ(1, s.boom);
    EXPECT_EQ(1, s.mbf);
    EXPECT_EQ(203, r.compat_level);
}

TEST(CompatBoomHeader, MbfSignatureBelow203DoesNotEnableMbf)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 202, 'M', false);
    EXPECT_EQ(0, s.mbf);
}

TEST(CompatBoomHeader, CompatibilityFlagTurnsBoomOffAndImitatesDoom2)
{
    State s = DoomState();
    BoomHeaderResult r = SetFromBoomDemoHeader(s, 202, 'B', true);
    EXPECT_EQ(0, s.boom);
    EXPECT_EQ(0, s.mbf);
    EXPECT_EQ(110, r.demoversion); // "imitate non-Boom demo", g_game.c:4435
}

TEST(CompatBoomHeader, CompatibilityFlagOnOldBoomClampsLevelTo200)
{
    State s = DoomState();
    BoomHeaderResult r = SetFromBoomDemoHeader(s, 201, 'B', true);
    EXPECT_EQ(200, r.compat_level);
}

TEST(CompatBoomHeader, CompatibilityFlagOnLevel203KeepsLevel)
{
    State s = DoomState();
    BoomHeaderResult r = SetFromBoomDemoHeader(s, 203, 'M', true);
    EXPECT_EQ(203, r.compat_level);
    EXPECT_EQ(0, s.boom);
    EXPECT_EQ(0, s.mbf); // mbf requires boom
}

TEST(CompatBoomHeader, LxDoomIsBoomLevel200AndIgnoresCompatibilityFlag)
{
    // demoversion 203 with signature 'B' is LxDoom. (g_game.c:4166-4175)
    State s = DoomState();
    BoomHeaderResult r = SetFromBoomDemoHeader(s, 203, 'B', true);
    EXPECT_EQ(1, s.boom);
    EXPECT_EQ(0, s.mbf);
    EXPECT_EQ(200, r.compat_level);
    EXPECT_EQ(203, r.demoversion); // not forced to 110: compat mode treated as 0
}

TEST(CompatBoomHeader, Level200AndAboveHave32Players)
{
    State s = DoomState();
    BoomHeaderResult r = SetFromBoomDemoHeader(s, 200, 'B', true); // level clamps to 200
    EXPECT_EQ(32, r.max_players);
}

// ---------------------------------------------------------------------------
// G_demo_defaults  (g_game.c:3351-3410)
// ---------------------------------------------------------------------------
TEST(CompatDemoDefaults, VanillaDemoTurnsAllBoomFeaturesOff)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 202, 'B', true); // boom = 0, mbf = 0
    SetDemoDefaults(s, 110);
    EXPECT_EQ(0, s.pushers);
    EXPECT_EQ(0, s.variable_friction);
    EXPECT_EQ(0, s.boom_floor);
    EXPECT_EQ(0, s.boom_physics);
    EXPECT_EQ(0, s.doorlight);
    EXPECT_EQ(0, s.invul_god);
    EXPECT_EQ(0, s.invul_skymap);
    EXPECT_EQ(0, s.zerotags);
    EXPECT_EQ(0, s.rndsoundpitch);
    EXPECT_EQ(0, s.doorstuck);
    EXPECT_EQ(0, s.skull_bounce_fix);
    EXPECT_EQ(0, s.catch_respawn_0);
}

TEST(CompatDemoDefaults, VanillaDoomDemoKeepsDoomBugs)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 202, 'B', true);
    SetDemoDefaults(s, 110);
    EXPECT_EQ(1, s.doom_movestep_bug);     // doom_etc && !boom
    EXPECT_EQ(1, s.blazing_double_sound);  // doom_etc_before_201
    EXPECT_EQ(1, s.skull_limit);
    EXPECT_EQ(1, s.old_pain_spawn);
    EXPECT_EQ(1, s.vile_revive_bug);
    EXPECT_EQ(1, s.sleeping_sarg_bug);     // doom_etc && dv < 204
}

TEST(CompatDemoDefaults, Boom200AddsFrictionAndFloorsOnly)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 200, 'B', false);
    SetDemoDefaults(s, 200);
    EXPECT_EQ(1, s.pushers);
    EXPECT_EQ(1, s.variable_friction);
    EXPECT_EQ(1, s.boom_floor);
    EXPECT_EQ(0, s.boom_physics);
    EXPECT_EQ(0, s.doorlight);
    EXPECT_EQ(0, s.invul_god);
    EXPECT_EQ(0, s.zerotags);
    EXPECT_EQ(1, s.rndsoundpitch);
    EXPECT_EQ(0, s.doom_movestep_bug); // boom on
    EXPECT_EQ(1, s.blazing_double_sound); // still before 2.01
}

TEST(CompatDemoDefaults, Boom201AddsPhysicsDoorlightGodZerotagsAndFixesDoomBugs)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 201, 'B', false);
    SetDemoDefaults(s, 201);
    EXPECT_EQ(1, s.boom_physics);
    EXPECT_EQ(1, s.doorlight);
    EXPECT_EQ(1, s.invul_god);
    EXPECT_EQ(1, s.invul_skymap);
    EXPECT_EQ(1, s.zerotags);
    EXPECT_EQ(0, s.blazing_double_sound);
    EXPECT_EQ(0, s.skull_limit);
    EXPECT_EQ(0, s.old_pain_spawn);
    EXPECT_EQ(0, s.vile_revive_bug);
    EXPECT_EQ(0, s.doorstuck); // needs 2.02
    EXPECT_EQ(1, s.sleeping_sarg_bug); // fixed in 2.04
}

TEST(CompatDemoDefaults, Boom202AddsDoorstuck)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 202, 'B', false);
    SetDemoDefaults(s, 202);
    EXPECT_EQ(1, s.doorstuck);
}

TEST(CompatDemoDefaults, Boom204FixesSleepingSarg)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 204, 'B', false);
    SetDemoDefaults(s, 204);
    EXPECT_EQ(0, s.sleeping_sarg_bug);
    SetDemoDefaults(s, 203);
    EXPECT_EQ(1, s.sleeping_sarg_bug);
}

TEST(CompatDemoDefaults, MbfDemoEnablesAllMbfBehaviours)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 203, 'M', false);
    SetDemoDefaults(s, 203);
    EXPECT_EQ(1, s.mbf_dropoff);
    EXPECT_EQ(1, s.mbf_falloff);
    EXPECT_EQ(1, s.mbf_avoid_hazard);
    EXPECT_EQ(1, s.mbf_backing);
    EXPECT_EQ(1, s.mbf_pursuit);
    EXPECT_EQ(1, s.mbf_staylift);
    EXPECT_EQ(1, s.mbf_help_friend);
    EXPECT_EQ(1, s.mbf_monkeys);
    EXPECT_EQ(1, s.enable_friend);
    EXPECT_EQ(1, s.friend_enabled);
    EXPECT_EQ(1, s.mbf_dogs);
    EXPECT_EQ(1, s.mbf_dog_jumping);
}

TEST(CompatDemoDefaults, BoomOnlyDemoTurnsAllMbfBehavioursOff)
{
    State s = DoomState();
    SetFromBoomDemoHeader(s, 202, 'B', false);
    SetDemoDefaults(s, 202);
    EXPECT_EQ(0, s.mbf_dropoff);
    EXPECT_EQ(0, s.mbf_pursuit);
    EXPECT_EQ(0, s.mbf_staylift);
    EXPECT_EQ(0, s.mbf_help_friend);
    EXPECT_EQ(0, s.mbf_monkeys);
    EXPECT_EQ(0, s.enable_friend);
    EXPECT_EQ(0, s.friend_enabled);
    EXPECT_EQ(0, s.mbf_dogs);
}

TEST(CompatDemoDefaults, DoesNotTouchTelefragOrSkullBounceFloor)
{
    // G_demo_defaults leaves these as G_gamemode_EN_defaults set them.
    State s = DoomState();
    s.mbf_telefrag = 0;
    s.skull_bounce_floor = 0;
    SetDemoDefaults(s, 110);
    EXPECT_EQ(0, s.mbf_telefrag);
    EXPECT_EQ(0, s.skull_bounce_floor);
}

TEST(CompatDemoDefaults, Mbf21FlagsFollowMbf21Enable)
{
    State s = DoomState(true);
    SetDemoDefaults(s, 221);
    EXPECT_EQ(1, s.ledgeblock);
    EXPECT_EQ(1, s.friendlyspawn);
    EXPECT_EQ(0, s.voodooscroller);
    EXPECT_EQ(1, s.reserved_line_flag);
    EXPECT_EQ(1, s.mbf21_action);
}

// ---------------------------------------------------------------------------
// comp[] vector -> enables  (g_game.c:4380-4410)
// Each comp[] bit set to 1 means "emulate the old/buggy behaviour".
// ---------------------------------------------------------------------------
TEST(CompatCompVector, AllZeroGivesModernBehaviour)
{
    State s = DoomState();
    CompVec c;
    ApplyCompVector(s, c.v, 203);
    EXPECT_EQ(1, s.mbf_telefrag);
    EXPECT_EQ(1, s.mbf_dropoff);
    EXPECT_EQ(0, s.vile_revive_bug);
    EXPECT_EQ(0, s.skull_limit);
    EXPECT_EQ(0, s.old_pain_spawn);
    EXPECT_EQ(0, s.blazing_double_sound);
    EXPECT_EQ(1, s.doorlight);
    EXPECT_EQ(1, s.boom_physics);
    EXPECT_EQ(1, s.invul_god);
    EXPECT_EQ(1, s.mbf_falloff);
    EXPECT_EQ(1, s.boom_floor);
    EXPECT_EQ(1, s.mbf_pursuit);
    EXPECT_EQ(2, s.doorstuck); // comp_doorstuck clear -> MBF value 2
    EXPECT_EQ(1, s.mbf_staylift);
    EXPECT_EQ(1, s.catch_respawn_0);
    EXPECT_EQ(1, s.skull_bounce_fix);
    EXPECT_EQ(1, s.zerotags);
    EXPECT_EQ(0, s.doom_movestep_bug);
}

TEST(CompatCompVector, EachBitMapsToItsEnable)
{
    struct Case
    {
        int idx;
        int State::*field;
        int expect_when_set;
    };
    // field, value after comp[idx]=1 starting from all-zero vector
    const Case cases[] = {
        {comp_telefrag, &State::mbf_telefrag, 0},
        {comp_dropoff, &State::mbf_dropoff, 0},
        {comp_vile, &State::vile_revive_bug, 1},
        {comp_pain, &State::skull_limit, 1},
        {comp_skull, &State::old_pain_spawn, 1},
        {comp_blazing, &State::blazing_double_sound, 1},
        {comp_doorlight, &State::doorlight, 0},
        {comp_model, &State::boom_physics, 0},
        {comp_god, &State::invul_god, 0},
        {comp_falloff, &State::mbf_falloff, 0},
        {comp_floors, &State::boom_floor, 0},
        {comp_pursuit, &State::mbf_pursuit, 0},
        {comp_doorstuck, &State::doorstuck, 0},
        {comp_staylift, &State::mbf_staylift, 0},
        {comp_respawn, &State::catch_respawn_0, 0},
        {comp_soul, &State::skull_bounce_fix, 0},
        {comp_zerotags, &State::zerotags, 0},
        {comp_moveblock, &State::doom_movestep_bug, 1},
    };
    for (const Case &c : cases)
    {
        State s = DoomState();
        CompVec v;
        v.set(c.idx);
        ApplyCompVector(s, v.v, 203);
        EXPECT_EQ(c.expect_when_set, s.*(c.field)) << "comp index " << c.idx;
    }
}

TEST(CompatCompVector, InvulSkymapFollowsCompSkymap_DeliberateFixOf1xBug)
{
    // DELIBERATE DEVIATION from 1x.  1x (g_game.c:4396) reads comp[comp_pursuit]
    // for invul_skymap, which is a typo: its own level table (g_game.c:436-451)
    // groups comp_skymap with Boom 2.01 and comp_pursuit with MBF.  Only
    // MBF/PrBoom demos carry this vector (1x writes its own invul_skymap byte,
    // g_game.c:3914), so reading comp_skymap makes those demos play as the
    // port that recorded them intended.
    State s = DoomState();
    CompVec v;
    v.set(comp_skymap);
    ApplyCompVector(s, v.v, 203);
    EXPECT_EQ(0, s.invul_skymap);

    State t = DoomState();
    CompVec w;
    w.set(comp_pursuit);
    ApplyCompVector(t, w.v, 203);
    EXPECT_EQ(1, t.invul_skymap); // comp_pursuit still turns pursuit off, not the skymap
    EXPECT_EQ(0, t.mbf_pursuit);
}

TEST(CompatCompVector, UnmappedBitsChangeNothing)
{
    const int unmapped[] = {comp_zombie, comp_stairs, comp_infcheat, comp_sound,
                            comp_666,    comp_maskedanim, comp_ouchface,
                            comp_maxhealth, comp_translucency};
    State base = DoomState();
    CompVec zero;
    ApplyCompVector(base, zero.v, 203);
    for (int idx : unmapped)
    {
        State s = DoomState();
        CompVec v;
        v.set(idx);
        ApplyCompVector(s, v.v, 203);
        EXPECT_EQ(0, std::memcmp(&base, &s, sizeof(State))) << "comp index " << idx;
    }
}

TEST(CompatCompVector, Mbf21BitsOnlyApplyFromDemoVersion221)
{
    CompVec v;
    v.set(comp_ledgeblock, 0).set(comp_friendlyspawn).set(comp_voodooscroller).set(comp_reservedlineflag);

    State old = DoomState();
    ApplyCompVector(old, v.v, 203);
    EXPECT_EQ(1, old.ledgeblock);  // untouched gamemode defaults
    EXPECT_EQ(0, old.friendlyspawn);
    EXPECT_EQ(1, old.voodooscroller);

    State m21 = DoomState();
    ApplyCompVector(m21, v.v, 221);
    EXPECT_EQ(0, m21.ledgeblock);  // = comp[comp_ledgeblock] (not inverted)
    EXPECT_EQ(1, m21.friendlyspawn);
    EXPECT_EQ(1, m21.voodooscroller);
    EXPECT_EQ(1, m21.reserved_line_flag);
}

// ---------------------------------------------------------------------------
// Zero-tag handling  (1x p_spec.c P_CheckTag 1444-1525, and its three callers)
//
// Boom refuses to run most tag-using linedef specials when the line has tag 0,
// because in vanilla Doom such lines acted on every untagged sector.  A few
// specials legitimately need no tag (manual doors, light/teleport/exit/scroll
// types) and are always allowed.
// ---------------------------------------------------------------------------
namespace
{
// The complete whitelist, in 1x source order (p_spec.c:1451-1517).  The
// "case 105" in 1x sits inside #if 0 and is not part of it.
const int kZeroTagOk[] = {
    1,   26,  27,  28,  31,  32,  33,  34,  117, 118,           // manual doors
    139, 170, 79,  35,  138, 171, 81,  13,  192, 169, 80,  12,  // lighting
    194, 173, 157, 104, 193, 172, 156, 17,
    195, 174, 97,  39,  126, 125, 210, 209, 208, 207,           // thing teleporters
    11,  52,  197, 51,  124, 198,                               // exits
    48,  85,                                                    // scrolling walls
    272, 273, 274, 275, 276, 277, 278, 279                      // FraggleScript types
};
} // namespace

TEST(CompatZeroTag, WhitelistHas56Specials)
{
    EXPECT_EQ(56u, sizeof(kZeroTagOk) / sizeof(kZeroTagOk[0]));
}

TEST(CompatZeroTag, EveryWhitelistedSpecialIsAllowedWithoutATag)
{
    for (int sp : kZeroTagOk)
        EXPECT_TRUE(ZeroTagAllowed(sp)) << "special " << sp;
}

TEST(CompatZeroTag, EverySpecialOutsideTheWhitelistIsRefused)
{
    for (int sp = 0; sp <= 400; ++sp)
    {
        bool listed = false;
        for (int ok : kZeroTagOk)
            listed |= (ok == sp);
        EXPECT_EQ(listed, ZeroTagAllowed(sp)) << "special " << sp;
    }
}

TEST(CompatZeroTag, CommonTaggedSpecialsAreRefusedWithTagZero)
{
    EXPECT_FALSE(ZeroTagAllowed(2));   // W1 open door
    EXPECT_FALSE(ZeroTagAllowed(10));  // W1 lift
    EXPECT_FALSE(ZeroTagAllowed(36));  // W1 floor turbo lower
    EXPECT_FALSE(ZeroTagAllowed(105)); // 1x: "Boom 105 does not allow zero tag"
}

TEST(CompatZeroTag, CheckTagPassesAnyNonZeroTag)
{
    EXPECT_TRUE(CheckTag(1, 2));
    EXPECT_TRUE(CheckTag(666, 10));
    EXPECT_TRUE(CheckTag(1, 0));
}

TEST(CompatZeroTag, CheckTagWithTagZeroFollowsWhitelist)
{
    EXPECT_TRUE(CheckTag(0, 1));   // manual door
    EXPECT_TRUE(CheckTag(0, 11));  // exit
    EXPECT_FALSE(CheckTag(0, 2));
    EXPECT_FALSE(CheckTag(0, 0));
}

// Callers.  Walking over a line checks only when zerotags is on; shooting and
// using a line check whenever Boom is on.  (p_spec.c:1759, 2611; p_switch.c:520)
TEST(CompatZeroTag, WalkoverChecksOnlyWhenBoomAndZerotagsOn)
{
    State s = DoomState();
    s.boom = 1;
    s.zerotags = 1;
    EXPECT_TRUE(ZeroTagCheckApplies(s, ZEROTAG_WALKOVER));
    s.zerotags = 0;
    EXPECT_FALSE(ZeroTagCheckApplies(s, ZEROTAG_WALKOVER));
    s.zerotags = 1;
    s.boom = 0;
    EXPECT_FALSE(ZeroTagCheckApplies(s, ZEROTAG_WALKOVER));
}

TEST(CompatZeroTag, ShootAndUseCheckWheneverBoomIsOn_RegardlessOfZerotags)
{
    State s = DoomState();
    s.boom = 1;
    s.zerotags = 0;
    EXPECT_TRUE(ZeroTagCheckApplies(s, ZEROTAG_SHOOT));
    EXPECT_TRUE(ZeroTagCheckApplies(s, ZEROTAG_USE));
    s.boom = 0;
    EXPECT_FALSE(ZeroTagCheckApplies(s, ZEROTAG_SHOOT));
    EXPECT_FALSE(ZeroTagCheckApplies(s, ZEROTAG_USE));
}

TEST(CompatZeroTag, BlocksOnlyWhenCheckAppliesAndTagFails)
{
    State s = DoomState();
    s.boom = 1;
    s.zerotags = 1;
    EXPECT_TRUE(ZeroTagBlocks(s, ZEROTAG_WALKOVER, 0, 2));   // tag 0, not whitelisted
    EXPECT_FALSE(ZeroTagBlocks(s, ZEROTAG_WALKOVER, 0, 11)); // whitelisted
    EXPECT_FALSE(ZeroTagBlocks(s, ZEROTAG_WALKOVER, 5, 2));  // has a tag
    s.zerotags = 0;
    EXPECT_FALSE(ZeroTagBlocks(s, ZEROTAG_WALKOVER, 0, 2));  // check not applied
    EXPECT_TRUE(ZeroTagBlocks(s, ZEROTAG_USE, 0, 2));        // use still checks
}

TEST(CompatZeroTag, DemoDefaultsMakeBoom200AllowZeroTagsOnWalkoverButBoom201Block)
{
    // zerotags comes from G_demo_defaults: only Boom >= 2.01 turns it on.
    State a = DoomState();
    SetFromBoomDemoHeader(a, 200, 'B', false);
    SetDemoDefaults(a, 200);
    EXPECT_FALSE(ZeroTagBlocks(a, ZEROTAG_WALKOVER, 0, 2));

    State b = DoomState();
    SetFromBoomDemoHeader(b, 201, 'B', false);
    SetDemoDefaults(b, 201);
    EXPECT_TRUE(ZeroTagBlocks(b, ZEROTAG_WALKOVER, 0, 2));
}

// ---------------------------------------------------------------------------
// The engine-wide instance.  It replaces 2x's old `int boomsupport = 1;`, so it
// must start with Boom on, and GameInfo::Downgrade used `boomsupport =
// (version >= 129)` (engine/g_demo.cpp), which SetFromLegacyDemoVersion matches.
// ---------------------------------------------------------------------------
TEST(CompatGlobal, StartsWithBoomOnLikeTheOldBoomsupportDefault)
{
    Reset();
    EXPECT_EQ(1, Get().boom);
    EXPECT_EQ(1, Get().doom_etc);
}

TEST(CompatGlobal, StartsAsPlainDoomDefaults)
{
    Reset();
    State expected = DoomState();
    EXPECT_EQ(0, std::memcmp(&expected, &Get(), sizeof(State)));
}

TEST(CompatGlobal, ResetRestoresDefaultsAfterAChange)
{
    Get().boom = 0;
    Get().zerotags = 1;
    Reset();
    EXPECT_EQ(1, Get().boom);
    EXPECT_EQ(0, Get().zerotags);
}

TEST(CompatGlobal, GetReturnsTheSameObjectEveryTime)
{
    EXPECT_EQ(&Get(), &Get());
}

TEST(CompatGlobal, DowngradeRuleMatchesTheOldBoomsupportAssignment)
{
    // Old code: version < 129 -> boomsupport = 0, else 1.
    for (int version = 120; version <= 148; ++version)
    {
        Reset();
        SetFromLegacyDemoVersion(Get(), version);
        EXPECT_EQ(version >= 129 ? 1 : 0, Get().boom) << "version " << version;
    }
    Reset();
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

// SetFamily: the game family sticks across Reset() (a demo reset must not turn Heretic into Doom).
TEST(CompatFamily, HereticSticksAcrossReset)
{
    compat::SetFamily(compat::FAMILY_HERETIC);
    EXPECT_EQ(0, compat::Get().boom);
    EXPECT_EQ(1, compat::Get().heretic);
    EXPECT_EQ(1, compat::Get().boom_floor);
    EXPECT_EQ(0, compat::Get().boom_physics);
    EXPECT_EQ(0, compat::Get().doorlight);
    compat::Reset();
    EXPECT_EQ(0, compat::Get().boom);
    EXPECT_EQ(1, compat::Get().heretic_hexen);
    compat::SetFamily(compat::FAMILY_DOOM);
    EXPECT_EQ(1, compat::Get().boom);
    EXPECT_EQ(1, compat::Get().boom_physics);
}

TEST(CompatFamily, HexenKeepsBoomFloorRules)
{
    compat::SetFamily(compat::FAMILY_HEXEN);
    EXPECT_EQ(1, compat::Get().hexen);
    EXPECT_EQ(0, compat::Get().boom);
    EXPECT_EQ(1, compat::Get().boom_floor); // 2x deviation, see compat.cpp
    compat::Reset();
    EXPECT_EQ(1, compat::Get().boom_floor);
    compat::SetFamily(compat::FAMILY_DOOM);
}

TEST(CompatFamily, Mbf21ContentOnlyAppliesToDoom)
{
    compat::SetFamily(compat::FAMILY_DOOM);
    compat::Get().all_detect |= compat::DET_MBF21;
    compat::SetFamily(compat::FAMILY_DOOM);
    EXPECT_EQ(1, compat::Get().mbf21);
    compat::SetFamily(compat::FAMILY_HERETIC);
    EXPECT_EQ(0, compat::Get().mbf21);
    compat::Get().all_detect = 0;
    compat::SetFamily(compat::FAMILY_DOOM);
}

// Vanilla Hexen (chocolate-doom src/hexen/p_inter.c P_FallingDamage), not 1x, which had no Hexen.
// Momentum is raw 16.16 downward speed.
TEST(HexenFallingDamage, FixedPointLikeVanilla)
{
    const int U = 1 << 16;
    EXPECT_EQ(2, hexen::FallingDamage(47 * U / 2, 100));
    EXPECT_EQ(6, hexen::FallingDamage(25 * U, 100));
    EXPECT_EQ(28, hexen::FallingDamage(33 * U, 100));
    EXPECT_EQ(19, hexen::FallingDamage(38 * U, 20));  // below 39 the fall leaves 1 health
    EXPECT_EQ(53, hexen::FallingDamage(40 * U, 20));
    EXPECT_EQ(10000, hexen::FallingDamage(63 * U, 100));
}

// Vanilla Hexen (PTR_AimTraverse, PIT_CheckThing): in co-op neither the aim nor the Wraithverge's spirits
// touch another player.
TEST(HexenCoop, FellowPlayersAreSpared)
{
    EXPECT_TRUE(hexen::CoopSparesPlayer(true, false, true));
    EXPECT_FALSE(hexen::CoopSparesPlayer(true, false, false)); // a monster
    EXPECT_FALSE(hexen::CoopSparesPlayer(true, true, true));   // deathmatch
    EXPECT_FALSE(hexen::CoopSparesPlayer(false, false, true)); // single player (voodoo)
}

// Vanilla Hexen P_DamageMobj: fire burns a player only if the hit was over 25 and left the health above -50. This is
// judged before a fourth weapon's kill forces the health to -5000.
TEST(HexenDeath, FlameDeath)
{
    EXPECT_TRUE(hexen::FlameDeath(true, -6, 32));
    EXPECT_FALSE(hexen::FlameDeath(false, -6, 32)); // not fire
    EXPECT_FALSE(hexen::FlameDeath(true, -50, 90)); // too far below
    EXPECT_FALSE(hexen::FlameDeath(true, -1, 25));  // too small a hit
}

// Vanilla Hexen TryPickupWeapon (p_inter.c): another class' weapon stays on the floor in co-op and is mana
// elsewhere.
TEST(HexenCoop, ClassWeaponPickup)
{
    using hexen::WeaponPickup;
    EXPECT_EQ(WeaponPickup::Take, hexen::ClassWeaponPickup(true, true, false));
    EXPECT_EQ(WeaponPickup::Refuse, hexen::ClassWeaponPickup(false, true, false));
    EXPECT_EQ(WeaponPickup::ManaOnly, hexen::ClassWeaponPickup(false, true, true));  // deathmatch
    EXPECT_EQ(WeaponPickup::ManaOnly, hexen::ClassWeaponPickup(false, false, false)); // single player
}

// Vanilla Hexen EV_StartFloorWaggle / T_FloorWaggle (p_floor.c): the integer ramp and the bob table step.
TEST(HexenFloorWaggle, FixedPointLikeVanilla)
{
    // height 16: target scale 16 << 10, reached in steps of target / (35 + 105 * 16 / 255)
    EXPECT_EQ(16384 / 41, hexen::WaggleScaleDelta(16 << 10, 16));
    // FixedMul of a bob table entry by the scale, rounding down
    EXPECT_EQ((524287LL * 16384) >> 16, hexen::WaggleOffset(524287, 16384));
    EXPECT_EQ(-1, hexen::WaggleOffset(-1, 16384));
}

// Vanilla Hexen PIT_CheckThing: who passes over or under a thing (p_map.c, the MF2_PASSMOBJ and missile checks).
TEST(HexenPassMobj, OnlyFlaggedMoversAndMissilesGetAHeightTest)
{
    const int z = 100, h = 8;
    // a mover with neither is blocked at any height
    EXPECT_FALSE(hexen::PassesThing(false, false, false, z + 64, z + 64 + h, z, z + 16));
    // MF2_PASSMOBJ: over when level with the top, under only when strictly below; never an item
    EXPECT_TRUE(hexen::PassesThing(true, false, false, z + 16, z + 16 + h, z, z + 16));
    EXPECT_FALSE(hexen::PassesThing(true, false, false, z - h, z, z, z + 16));
    EXPECT_TRUE(hexen::PassesThing(true, false, false, z - h - 1, z - 1, z, z + 16));
    EXPECT_FALSE(hexen::PassesThing(true, false, true, z + 64, z + 64 + h, z, z + 16));
    // a missile: strictly over or under, items included
    EXPECT_FALSE(hexen::PassesThing(false, true, false, z + 16, z + 16 + h, z, z + 16));
    EXPECT_TRUE(hexen::PassesThing(false, true, true, z + 17, z + 17 + h, z, z + 16));
}

// Normal play lets things pass over each other as 2.x did; only the original games' demos block as vanilla does.
TEST(HexenPassMobj, VanillaBlockingIsForOriginalDemosOnly)
{
    EXPECT_TRUE(hexen::TypeBlocksAtAnyHeight(true, false, false));   // vanilla: unflagged type
    EXPECT_FALSE(hexen::TypeBlocksAtAnyHeight(true, true, true));    // vanilla: flagged type
    EXPECT_FALSE(hexen::TypeBlocksAtAnyHeight(false, false, false)); // normal play: the thing table decides
    EXPECT_TRUE(hexen::TypeBlocksAtAnyHeight(false, true, true));
}

// Vanilla Hexen TryPickupWeaponPiece: the three pieces of a fourth weapon build it on the last pickup. Pieces are
// bits 1, 2, 4.
TEST(HexenWeaponPiece, AloneEachPickupCountsOnlyItself)
{
    EXPECT_EQ(1, hexen::PiecesGained(0, false));
    EXPECT_EQ(2, hexen::PiecesGained(1, false));
    EXPECT_EQ(4, hexen::PiecesGained(2, false));
}

TEST(HexenWeaponPiece, InCoopTheFirstPieceCountsAsAllThree)
{
    EXPECT_EQ(7, hexen::PiecesGained(0, true));
    EXPECT_EQ(6, hexen::PiecesGained(1, true));
    EXPECT_EQ(4, hexen::PiecesGained(2, true));
}

TEST(HexenWeaponPiece, TheWeaponIsBuiltFromAllThree)
{
    EXPECT_FALSE(hexen::WeaponBuilt(1 | 2));
    EXPECT_FALSE(hexen::WeaponBuilt(6));
    EXPECT_TRUE(hexen::WeaponBuilt(7));
}
