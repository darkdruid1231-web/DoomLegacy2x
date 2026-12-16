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
/// \brief Characterisation tests for the MBF behaviour switches: dropoff (with
/// dog jumping and monkeys), pursuit, staylift and helpfriend.
///
/// Expectations come from Doom Legacy 1.48.18 (SVN r1804, legacy_one/trunk/src):
///   dropoff   p_map.c:174-232 (setup) and 2214-2321 (P_TryMove decision)
///   staylift  p_enemy.c:1546 (P_SmartMove)
///   pursuit   p_enemy.c:2251, 2933, 4324
///   helpfriend p_enemy.c:2917
///
/// Deliberate interface differences from 1x (behaviour is identical):
///  - the dropoff decision is a pure function of its inputs instead of reading
///    the tmr_* globals and mutating tmr_felldown / tmr_dropoffline;
///  - heights are plain floats in map units (1x: fixed_t, FIXINT(24) == 24.0).

#include "compat.h"
#include "demo_format.h"
#include "netfile.h"

#include <gtest/gtest.h>

using namespace compat;

namespace
{

State DoomState(bool mbf21 = false)
{
    State s;
    SetGamemode(s, FAMILY_DOOM, mbf21);
    return s;
}

// Doom with MBF and ledgeblock OFF: the state in which 1x's MBF dropoff branch
// runs for ordinary monsters.  (Default Doom has ledgeblock ON, see
// DefaultDoomIsLedgeblocked below.)
State M()
{
    State s = DoomState();
    s.ledgeblock = 0;
    return s;
}

// A monster on a ledge: floor at 0, dropoff `drop` units below.
DropoffInput Ledge(float drop, DropoffKind kind = DROPOFF_STEP)
{
    DropoffInput in;
    in.kind = kind;
    in.floorz = 0;
    in.dropoffz = -drop;
    in.thing_z = 0;
    in.thing_floorz = 0;
    in.thing_dropoffz = -drop;
    in.has_target = false;
    in.target_z = 0;
    in.ignores_dropoff = false;
    in.no_gravity = false;
    in.standing_on_thing = false;
    in.scrolling = false;
    in.demoversion = 0;
    return in;
}

DropoffSetup MbfSetup()
{
    // cvar dropoff = 1 (On), dogjump = 1, current Legacy version.
    return SetupDropoff(DoomState(), 1, 1, 148);
}

} // namespace

// ---------------------------------------------------------------------------
// Dropoff setup  (DemoAdapt_p_map, p_map.c:187-217)
// ---------------------------------------------------------------------------
TEST(DropoffSetup, CvarOffMeansNoMbfDropoff)
{
    DropoffSetup d = SetupDropoff(DoomState(), 0, 1, 148);
    EXPECT_EQ(0, d.mbf_dropoff);
}

TEST(DropoffSetup, CvarOnEnablesMbfDropoffOnlyWhenMbfIsOn)
{
    EXPECT_EQ(1, SetupDropoff(DoomState(), 1, 0, 148).mbf_dropoff);

    State boom_only = DoomState();
    boom_only.mbf = 0;
    EXPECT_EQ(0, SetupDropoff(boom_only, 1, 0, 148).mbf_dropoff);
}

TEST(DropoffSetup, CvarThreeMakesDogsImmuneToLedgeblock)
{
    DropoffSetup d = SetupDropoff(DoomState(), 3, 0, 148);
    EXPECT_EQ(1, d.mbf_dropoff);
    EXPECT_EQ(1, d.ledgeblock_dog_immune);
    EXPECT_EQ(0, SetupDropoff(DoomState(), 1, 0, 148).ledgeblock_dog_immune);
}

TEST(DropoffSetup, AutoForcesDropoffAndDogImmunityFromLegacy148)
{
    DropoffSetup now = SetupDropoff(DoomState(), 2, 0, 148);
    EXPECT_EQ(1, now.mbf_dropoff);
    EXPECT_EQ(1, now.ledgeblock_dog_immune);

    DropoffSetup old = SetupDropoff(DoomState(), 2, 0, 147);
    EXPECT_EQ(1, old.mbf_dropoff); // cvar >= 1 and mbf on
    EXPECT_EQ(0, old.ledgeblock_dog_immune);
}

TEST(DropoffSetup, AutoForcesDropoffEvenWithoutMbf_1xQuirk)
{
    // The Auto branch is not gated by EN_mbf in 1x (p_map.c:195-201).
    State boom_only = DoomState();
    boom_only.mbf = 0;
    DropoffSetup d = SetupDropoff(boom_only, 2, 0, 148);
    EXPECT_EQ(1, d.mbf_dropoff);
    EXPECT_EQ(1, d.ledgeblock_dog_immune);
}

TEST(DropoffSetup, DogLimitsWithMbf)
{
    DropoffSetup d = SetupDropoff(DoomState(), 1, 1, 148);
    EXPECT_FLOAT_EQ(24.0f, d.dog_step_max);
    EXPECT_FLOAT_EQ(128.0f, d.dog_jumpdown_max);
}

TEST(DropoffSetup, DogLimitsWithoutMbfAreDoomSized)
{
    State boom_only = DoomState();
    boom_only.mbf = 0;
    DropoffSetup d = SetupDropoff(boom_only, 1, 1, 148);
    EXPECT_FLOAT_EQ(24.0f, d.dog_step_max);
    EXPECT_FLOAT_EQ(24.0f, d.dog_jumpdown_max);
}

TEST(DropoffSetup, ExtraDogJumpingRaisesStepAndForcesDropoff)
{
    DropoffSetup d = SetupDropoff(DoomState(), 0, 4, 148);
    EXPECT_FLOAT_EQ(48.0f, d.dog_step_max);
    EXPECT_EQ(1, d.mbf_dropoff); // forced, even though the cvar is Off
}

TEST(DropoffSetup, ExtraDogJumpingNeedsLegacy148)
{
    DropoffSetup d = SetupDropoff(DoomState(), 0, 4, 147);
    EXPECT_FLOAT_EQ(24.0f, d.dog_step_max);
    EXPECT_EQ(0, d.mbf_dropoff);
}

// ---------------------------------------------------------------------------
// Dropoff decision  (P_TryMove, p_map.c:2214-2321)
// ---------------------------------------------------------------------------
TEST(DropoffDecision, DefaultDoomIsLedgeblocked_SoOrdinaryMonstersSkipTheMbfBranch)
{
    // G_gamemode_EN_defaults: EN_ledgeblock = EN_boom | EN_mbf21 (g_game.c:3257).
    // A 30 unit ledge that the MBF branch would block at 24 but ALLOW for kind
    // ALWAYS is instead decided by the Boom rule: blocked, because of ledgeblock.
    State s = DoomState();
    EXPECT_EQ(1, s.ledgeblock);
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, MbfSetup(), Ledge(30, DROPOFF_ALWAYS)).result);
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, DecideDropoff(M(), MbfSetup(), Ledge(30, DROPOFF_ALWAYS)).result);
}

TEST(DropoffDecision, ThingsThatMayDropOffAlwaysIgnoreTheLedge)
{
    // MF_DROPOFF | MF_FLOAT: players, missiles, puffs, flying monsters.
    DropoffInput in = Ledge(200);
    in.ignores_dropoff = true;
    EXPECT_EQ(DROPOFF_RESULT_IGNORE, DecideDropoff(M(), MbfSetup(), in).result);
}

TEST(DropoffDecision, MbfStepAllowedWithin24)
{
    DropoffResult r = DecideDropoff(M(), MbfSetup(), Ledge(24, DROPOFF_STEP));
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, r.result);
}

TEST(DropoffDecision, MbfStepAbove24IsBlocked)
{
    DropoffResult r = DecideDropoff(M(), MbfSetup(), Ledge(25, DROPOFF_STEP));
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, r.result);
}

TEST(DropoffDecision, MbfNoneAbove24IsBlockedAndAtOrBelow24IsIgnored)
{
    EXPECT_EQ(DROPOFF_RESULT_BLOCK,
              DecideDropoff(M(), MbfSetup(), Ledge(25, DROPOFF_NONE)).result);
    EXPECT_EQ(DROPOFF_RESULT_IGNORE,
              DecideDropoff(M(), MbfSetup(), Ledge(24, DROPOFF_NONE)).result);
}

TEST(DropoffDecision, MbfAlwaysKindAllowsAnyHeight)
{
    DropoffResult r = DecideDropoff(M(), MbfSetup(), Ledge(500, DROPOFF_ALWAYS));
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, r.result);
}

TEST(DropoffDecision, DogStepUsesDogStepMax)
{
    DropoffSetup extra = SetupDropoff(DoomState(), 1, 4, 148); // step max 48
    EXPECT_EQ(DROPOFF_RESULT_ALLOW,
              DecideDropoff(M(), extra, Ledge(48, DROPOFF_DOG_STEP)).result);
    EXPECT_EQ(DROPOFF_RESULT_BLOCK,
              DecideDropoff(M(), extra, Ledge(49, DROPOFF_DOG_STEP)).result);
    // plain: 24
    EXPECT_EQ(DROPOFF_RESULT_BLOCK,
              DecideDropoff(M(), MbfSetup(), Ledge(25, DROPOFF_DOG_STEP)).result);
}

TEST(DropoffDecision, DogJumpdownNeedsATargetBelowTheLedgeTop)
{
    DropoffInput in = Ledge(100, DROPOFF_DOG_JUMPDOWN);
    in.has_target = true;
    in.target_z = -100; // target at the bottom, not above the dropoff
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, DecideDropoff(M(), MbfSetup(), in).result);
}

TEST(DropoffDecision, DogJumpdownWithoutTargetIsBlocked)
{
    DropoffInput in = Ledge(100, DROPOFF_DOG_JUMPDOWN);
    in.has_target = false;
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(M(), MbfSetup(), in).result);
}

TEST(DropoffDecision, DogJumpdownTargetAboveTheDropoffIsBlocked)
{
    DropoffInput in = Ledge(100, DROPOFF_DOG_JUMPDOWN);
    in.has_target = true;
    in.target_z = 10; // above dropoffz (-100)
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(M(), MbfSetup(), in).result);
}

TEST(DropoffDecision, DogJumpdownBeyond128IsBlocked)
{
    DropoffInput in = Ledge(129, DROPOFF_DOG_JUMPDOWN);
    in.has_target = true;
    in.target_z = -129;
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(M(), MbfSetup(), in).result);
    in = Ledge(128, DROPOFF_DOG_JUMPDOWN);
    in.has_target = true;
    in.target_z = -128;
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, DecideDropoff(M(), MbfSetup(), in).result);
}

TEST(DropoffDecision, FellDownIsSetWhenThingIsMoreThan24AboveTheNewFloor)
{
    DropoffInput in = Ledge(24, DROPOFF_STEP);
    in.thing_z = 25; // above floorz (0) by more than 24
    EXPECT_TRUE(DecideDropoff(M(), MbfSetup(), in).felldown);
    in.thing_z = 24;
    EXPECT_FALSE(DecideDropoff(M(), MbfSetup(), in).felldown);
}

TEST(DropoffDecision, FellDownNeverSetForNoGravityThings)
{
    DropoffInput in = Ledge(24, DROPOFF_STEP);
    in.thing_z = 50;
    in.no_gravity = true;
    EXPECT_FALSE(DecideDropoff(M(), MbfSetup(), in).felldown);
}

TEST(DropoffDecision, MonkeysUseTheThingsOwnFloorAndDropoffWhenTooHigh)
{
    State s = M();
    s.mbf_monkeys = 1;

    // Too high for a normal step (30).  Thing's own floorz/dropoffz within 24 of
    // the new ones -> IGNORE (monkeys climb), not BLOCK.
    DropoffInput in = Ledge(30, DROPOFF_STEP);
    in.thing_floorz = 10;
    in.thing_dropoffz = -30;
    EXPECT_EQ(DROPOFF_RESULT_IGNORE, DecideDropoff(s, MbfSetup(), in).result);

    // Thing's floorz is 25 higher than the new floor: too high for monkeys.
    in.thing_floorz = 25;
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, MbfSetup(), in).result);

    // Thing's dropoffz is 25 higher than the new dropoffz.
    in.thing_floorz = 0;
    in.thing_dropoffz = -30 + 25;
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, MbfSetup(), in).result);
}

TEST(DropoffDecision, MonkeysOffUsesTheHeightRule)
{
    State s = M();
    s.mbf_monkeys = 0;
    DropoffInput in = Ledge(30, DROPOFF_STEP);
    in.thing_floorz = 10;
    in.thing_dropoffz = -30;
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, MbfSetup(), in).result);
}

TEST(DropoffDecision, MonkeysNeedMbfEnabled)
{
    State s = M();
    s.mbf_monkeys = 1;
    s.mbf = 0;
    DropoffInput in = Ledge(30, DROPOFF_STEP);
    in.thing_floorz = 10;
    in.thing_dropoffz = -30;
    // mbf off: the MBF path is not taken at all (setup says no mbf dropoff);
    // falls to the Doom/Boom rule: height 30 > 24, boom on, kind STEP -> GOT.
    DropoffSetup off = SetupDropoff(s, 0, 0, 148);
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, DecideDropoff(s, off, in).result);
}

// Ledgeblock (MBF21): blocks MBF dropoff handling
TEST(DropoffDecision, LedgeblockTurnsOffMbfDropoffAndFallsToBoomRule)
{
    State s = DoomState();
    s.ledgeblock = 1;
    // Step of 30 with MBF dropoff would be blocked, but ledgeblock skips the MBF
    // branch and the Boom rule blocks it because ledgeblock is set.
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, MbfSetup(), Ledge(30, DROPOFF_STEP)).result);
    // Within 24: ignored in the Boom rule.
    EXPECT_EQ(DROPOFF_RESULT_IGNORE, DecideDropoff(s, MbfSetup(), Ledge(24, DROPOFF_STEP)).result);
}

TEST(DropoffDecision, LedgeblockDoesNotApplyToDogJumpdown)
{
    State s = DoomState();
    s.ledgeblock = 1;
    DropoffInput in = Ledge(100, DROPOFF_DOG_JUMPDOWN);
    in.has_target = true;
    in.target_z = -100;
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, DecideDropoff(s, MbfSetup(), in).result);
}

TEST(DropoffDecision, LedgeblockDoesNotApplyToDogStepWhenDogsAreImmune)
{
    State s = DoomState();
    s.ledgeblock = 1;
    DropoffSetup immune = SetupDropoff(s, 3, 1, 148);
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, DecideDropoff(s, immune, Ledge(24, DROPOFF_DOG_STEP)).result);
    // not immune: ledgeblock applies, Boom rule, height 24 -> IGNORE
    EXPECT_EQ(DROPOFF_RESULT_IGNORE,
              DecideDropoff(s, MbfSetup(), Ledge(24, DROPOFF_DOG_STEP)).result);
}

TEST(DropoffDecision, ScrollingThingsInMbf21AreNotLedgeblocked)
{
    State s = DoomState(true); // mbf21 on
    s.ledgeblock = 1;
    DropoffInput in = Ledge(24, DROPOFF_STEP);
    in.scrolling = true;
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, DecideDropoff(s, MbfSetup(), in).result);

    State plain = DoomState(false);
    plain.ledgeblock = 1;
    EXPECT_EQ(DROPOFF_RESULT_IGNORE, DecideDropoff(plain, MbfSetup(), in).result);
}

// The Doom/Boom rule, used when MBF dropoff is off.
TEST(DropoffDecision, BoomRuleBlocksDropoffsAbove24WhenKindIsNone)
{
    State s = DoomState();
    DropoffSetup off = SetupDropoff(s, 0, 0, 148);
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, off, Ledge(30, DROPOFF_NONE)).result);
}

TEST(DropoffDecision, BoomRuleWithMbfDemoUpTo210BlocksDemosyncFix)
{
    // "Fix demosync bug in mbf compatibility mode", p_map.c:2312.
    State s = M();
    DropoffSetup off = SetupDropoff(s, 0, 0, 148);
    DropoffInput in = Ledge(30, DROPOFF_STEP);
    in.demoversion = 210;
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, off, in).result);
    in.demoversion = 211;
    EXPECT_EQ(DROPOFF_RESULT_ALLOW, DecideDropoff(s, off, in).result);
}

TEST(DropoffDecision, PreBoomBlocksAnyDropoffAbove24)
{
    State s = DoomState();
    s.boom = 0;
    s.mbf = 0;
    DropoffSetup off = SetupDropoff(s, 0, 0, 148);
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, off, Ledge(30, DROPOFF_STEP)).result);
}

TEST(DropoffDecision, StandingOnAThingIgnoresTheLedgeInTheBoomRule)
{
    State s = DoomState();
    DropoffSetup off = SetupDropoff(s, 0, 0, 148);
    DropoffInput in = Ledge(30, DROPOFF_NONE);
    in.standing_on_thing = true;
    EXPECT_EQ(DROPOFF_RESULT_IGNORE, DecideDropoff(s, off, in).result);
}

TEST(DropoffDecision, SmallLedgeIsIgnoredInTheBoomRule)
{
    State s = DoomState();
    DropoffSetup off = SetupDropoff(s, 0, 0, 148);
    EXPECT_EQ(DROPOFF_RESULT_IGNORE, DecideDropoff(s, off, Ledge(24, DROPOFF_NONE)).result);
}

// ---------------------------------------------------------------------------
// staylift  (P_SmartMove, p_enemy.c:1546)
// ---------------------------------------------------------------------------
TEST(Staylift, StaysOnLiftWhenTargetIsAliveOnTheSameTaggedSectorAndActorIsOnALift)
{
    State s = DoomState();
    s.mbf_staylift = 1;
    EXPECT_TRUE(StayOnLift(s, true, 50, true, true));
}

TEST(Staylift, EachConditionIsRequired)
{
    State s = DoomState();
    s.mbf_staylift = 1;
    EXPECT_FALSE(StayOnLift(s, false, 50, true, true)); // no target
    EXPECT_FALSE(StayOnLift(s, true, 0, true, true));   // target dead
    EXPECT_FALSE(StayOnLift(s, true, -10, true, true));
    EXPECT_FALSE(StayOnLift(s, true, 50, false, true)); // different sector tag
    EXPECT_FALSE(StayOnLift(s, true, 50, true, false)); // not on a lift
    s.mbf_staylift = 0;
    EXPECT_FALSE(StayOnLift(s, true, 50, true, true));  // cvar off
}

// ---------------------------------------------------------------------------
// pursuit  (p_enemy.c:2251, 4324, 2933)
// ---------------------------------------------------------------------------
TEST(Pursuit, FindingAPlayerSetsThreshold60WhenPursuitIsOn)
{
    State s = DoomState();
    s.mbf_pursuit = 1;
    EXPECT_EQ(60, PursuitThresholdOnPlayerTarget(s));
    s.mbf_pursuit = 0;
    EXPECT_EQ(-1, PursuitThresholdOnPlayerTarget(s)); // leave threshold alone
}

TEST(Pursuit, FindingATargetSetsThreshold60ButNotForFriends)
{
    State s = DoomState();
    s.mbf_pursuit = 1;
    EXPECT_EQ(60, PursuitThresholdOnTarget(s, false));
    EXPECT_EQ(-1, PursuitThresholdOnTarget(s, true));
    s.mbf_pursuit = 0;
    EXPECT_EQ(-1, PursuitThresholdOnTarget(s, false));
}

TEST(Pursuit, ReconsiderTargetWhenThereIsNoneOrItIsDead)
{
    State s = DoomState();
    EXPECT_TRUE(ReconsiderTarget(s, false, false, false, false, false, false, false));
    EXPECT_TRUE(ReconsiderTarget(s, false, true, false, false, false, false, true));
}

TEST(Pursuit, KeepsAnAliveTargetWhenPursuitAndMultiplayerAreOff)
{
    State s = DoomState();
    s.mbf_pursuit = 0;
    // even if it cannot be seen
    EXPECT_FALSE(ReconsiderTarget(s, false, true, true, false, false, false, false));
}

TEST(Pursuit, ReconsidersAnUnseenTargetWhenPursuitIsOn)
{
    State s = DoomState();
    s.mbf_pursuit = 1;
    EXPECT_TRUE(ReconsiderTarget(s, false, true, true, false, false, false, false));
}

TEST(Pursuit, MultiplayerBehavesLikePursuitForReconsidering)
{
    State s = DoomState();
    s.mbf_pursuit = 0;
    EXPECT_TRUE(ReconsiderTarget(s, true, true, true, false, false, false, false));
}

TEST(Pursuit, KeepsAVisibleEnemyTarget)
{
    State s = DoomState();
    s.mbf_pursuit = 1;
    // target is not an ally and can be seen -> keep
    EXPECT_FALSE(ReconsiderTarget(s, false, true, true, false, false, false, true));
}

TEST(Pursuit, ReconsidersAVisibleAllyUnlessAMonsterMayInfight)
{
    State s = DoomState();
    s.mbf_pursuit = 1;
    // ally target, actor not a friend, infighting on -> keep
    EXPECT_FALSE(ReconsiderTarget(s, false, true, true, true, false, true, true));
    // ally target, no infighting -> reconsider
    EXPECT_TRUE(ReconsiderTarget(s, false, true, true, true, false, false, true));
    // ally target, actor is itself a friend -> reconsider even with infighting
    EXPECT_TRUE(ReconsiderTarget(s, false, true, true, true, true, true, true));
}

// ---------------------------------------------------------------------------
// helpfriend  (p_enemy.c:2917)
// ---------------------------------------------------------------------------
TEST(HelpFriend, GateFollowsTheCvar)
{
    State s = DoomState();
    s.mbf_help_friend = 1;
    EXPECT_TRUE(HelpFriendEnabled(s));
    s.mbf_help_friend = 0;
    EXPECT_FALSE(HelpFriendEnabled(s));
}

TEST(HelpFriend, GateDoesNotRequireMbfEnable_1xBehaviour)
{
    State s = DoomState();
    s.mbf = 0;
    s.mbf_help_friend = 1;
    EXPECT_TRUE(HelpFriendEnabled(s));
}

TEST(DropoffEngineDefaults, GlobalDefaultStateBlocksOrdinaryMonsterAtTallDropoff)
{
    // Engine default (cvar dropoff=1, global state after Reset): the move is refused,
    // matching 1x default play and the old 2x "!allowdropoff" check.
    Reset();
    State &s = Get();
    DropoffSetup setup = SetupDropoff(s, 1, 1, 148);
    DropoffInput in = {};
    in.kind = DROPOFF_NONE;
    in.floorz = 0;
    in.dropoffz = -64;
    in.thing_z = 0;
    EXPECT_EQ(DROPOFF_RESULT_BLOCK, DecideDropoff(s, setup, in).result);
    in.dropoffz = -24; // exactly one step: fine
    EXPECT_EQ(DROPOFF_RESULT_IGNORE, DecideDropoff(s, setup, in).result);
    in.dropoffz = -64;
    in.standing_on_thing = true; // 2x: standing on a thing never blocked
    EXPECT_EQ(DROPOFF_RESULT_IGNORE, DecideDropoff(s, setup, in).result);
}

TEST(StayLift, LiftSpecialWhitelistMatches1x)
{
    // 1x p_enemy.c P_IsOnLift (MBF list of Doom/Boom lift specials).
    static const int lifts[] = {10,  14,  15,  20,  21,  22,  47,  53,  62,  66,  67,  68,
                                87,  88,  95,  120, 121, 122, 123, 143, 162, 163, 181, 182,
                                144, 148, 149, 211, 227, 228, 231, 232, 235, 236};
    int n = 0;
    for (int sp = 0; sp < 400; sp++)
    {
        bool expect = false;
        for (size_t i = 0; i < sizeof(lifts) / sizeof(lifts[0]); i++)
            if (lifts[i] == sp)
                expect = true;
        EXPECT_EQ(expect, IsLiftSpecial(sp)) << sp;
        n += expect;
    }
    EXPECT_EQ(34, n);
}

TEST(StayLift, VetoRollIsBelow230)
{
    EXPECT_TRUE(StayOnLiftVeto(0));
    EXPECT_TRUE(StayOnLiftVeto(229));
    EXPECT_FALSE(StayOnLiftVeto(230));
    EXPECT_FALSE(StayOnLiftVeto(255));
}

TEST(Friend, SameAndBothFriend)
{
    EXPECT_TRUE(SameFriend(true, true));
    EXPECT_TRUE(SameFriend(false, false));
    EXPECT_FALSE(SameFriend(true, false));
    EXPECT_TRUE(BothFriend(true, true));
    EXPECT_FALSE(BothFriend(false, false)); // "both not friend" is not BOTH_FRIEND
}

TEST(Friend, MissileRangeAfterHit_NonFriendAlwaysFights)
{
    EXPECT_TRUE(MissileRangeAfterHit(false, 0, true, false, true, false, 0));
}

TEST(Friend, MissileRangeAfterHit_FriendNoFriendlyFireAtCorpses)
{
    EXPECT_FALSE(MissileRangeAfterHit(true, 0, false, false, false, true, 255));
    EXPECT_TRUE(MissileRangeAfterHit(true, 10, false, false, false, false, 0));
}

TEST(Friend, MissileRangeAfterHit_FriendVsFriendNeedsRoll)
{
    // vs player: infighting on always, else roll > 128
    EXPECT_TRUE(MissileRangeAfterHit(true, 10, true, true, false, true, 0));
    EXPECT_FALSE(MissileRangeAfterHit(true, 10, true, true, false, false, 128));
    EXPECT_TRUE(MissileRangeAfterHit(true, 10, true, true, false, false, 129));
    // vs friendly monster: not if it was just hit, else roll > 128
    EXPECT_FALSE(MissileRangeAfterHit(true, 10, true, false, true, true, 255));
    EXPECT_FALSE(MissileRangeAfterHit(true, 10, true, false, false, true, 128));
    EXPECT_TRUE(MissileRangeAfterHit(true, 10, true, false, false, true, 129));
}

TEST(Friend, MissileRangeBlockedOnlyWhenBothFriends)
{
    EXPECT_TRUE(MissileRangeBlockedByFriendship(true, true));
    EXPECT_FALSE(MissileRangeBlockedByFriendship(true, false));
    EXPECT_FALSE(MissileRangeBlockedByFriendship(false, false));
}

TEST(Friend, FindTargetCandidate)
{
    EXPECT_FALSE(FindTargetCandidate(true, true, 10, true, false));   // same side
    EXPECT_FALSE(FindTargetCandidate(false, false, 10, true, false)); // same side
    EXPECT_FALSE(FindTargetCandidate(true, false, 0, true, false));   // dead
    EXPECT_FALSE(FindTargetCandidate(true, false, 10, false, false)); // not a monster
    EXPECT_TRUE(FindTargetCandidate(true, false, 10, true, false));
    EXPECT_TRUE(FindTargetCandidate(false, true, 10, false, true)); // lost soul counts
}

TEST(Friend, FindTargetSkipEngaged)
{
    EXPECT_FALSE(FindTargetSkipEngaged(false, false, 100, 100, 255)); // no duel
    EXPECT_FALSE(FindTargetSkipEngaged(true, false, 100, 100, 100));  // roll must exceed 100
    EXPECT_TRUE(FindTargetSkipEngaged(true, false, 100, 100, 101));
    EXPECT_FALSE(FindTargetSkipEngaged(true, true, 100, 100, 255));   // t2 on mo's side
    EXPECT_TRUE(FindTargetSkipEngaged(true, false, 50, 100, 255));    // exactly half is healthy
    EXPECT_FALSE(FindTargetSkipEngaged(true, false, 49, 100, 255));
}

TEST(Friend, HelpFriendRules)
{
    EXPECT_TRUE(HelpFriendSelfPreservation(32, 100));
    EXPECT_FALSE(HelpFriendSelfPreservation(34, 100));
    EXPECT_FALSE(HelpFriendSelfPreservation(33, 99)); // 99 < 99 false
    EXPECT_TRUE(HelpFriendStopSearch(50, 100, 179));
    EXPECT_FALSE(HelpFriendStopSearch(50, 100, 180));
    EXPECT_FALSE(HelpFriendStopSearch(49, 100, 0)); // in need of help: do not stop
}

TEST(Friend, JustHitAllowed)
{
    EXPECT_TRUE(JustHitAllowed(false, true, false, true)); // not MBF: always
    EXPECT_TRUE(JustHitAllowed(true, false, false, true)); // no current target
    EXPECT_TRUE(JustHitAllowed(true, true, true, true));   // hit by the one it targets
    EXPECT_FALSE(JustHitAllowed(true, true, false, true)); // friend vs friend, hit by a third
    EXPECT_TRUE(JustHitAllowed(true, true, false, false));
}

TEST(Dogs, DropoffKindForMonsters)
{
    EXPECT_EQ(DROPOFF_NONE, MonsterDropoffKind(false, 1, true, true, 10, 0));
    EXPECT_EQ(DROPOFF_DOG_STEP, MonsterDropoffKind(true, 0, true, true, 10, 0)); // dogjump off
    EXPECT_EQ(DROPOFF_DOG_JUMPDOWN, MonsterDropoffKind(true, 1, true, true, 143, 234));
    // 1x p_enemy.c:1572: 250 while "come here" is on
    EXPECT_EQ(DROPOFF_DOG_STEP, MonsterDropoffKind(true, 1, true, true, 200, 0));
    EXPECT_EQ(DROPOFF_DOG_JUMPDOWN, MonsterDropoffKind(true, 1, true, true, 200, 0, 250.0f));
    EXPECT_EQ(DROPOFF_DOG_STEP, MonsterDropoffKind(true, 1, true, true, 144, 0));   // too far
    EXPECT_EQ(DROPOFF_DOG_STEP, MonsterDropoffKind(true, 1, true, true, 10, 235));  // roll
    EXPECT_EQ(DROPOFF_DOG_STEP, MonsterDropoffKind(true, 1, false, true, 10, 0));   // no target
    EXPECT_EQ(DROPOFF_DOG_STEP, MonsterDropoffKind(true, 4, true, false, 10, 0));   // enemy target
    EXPECT_EQ(DROPOFF_DOG_JUMPDOWN, MonsterDropoffKind(true, 4, true, true, 10, 0)); // extra
}

TEST(DehBits, MbfBitsAreDecoded)
{
    DehMbfBits b = ConvertDehNumericMbfBits(0x10000000u | 0x20000000u);
    EXPECT_TRUE(b.touchy);
    EXPECT_TRUE(b.bounces);
    EXPECT_FALSE(b.friendly);
    EXPECT_FALSE(b.translucent);
    b = ConvertDehNumericMbfBits(0x40000000u | 0x4u);
    EXPECT_TRUE(b.friendly);
    EXPECT_FALSE(b.touchy);
}

TEST(DehBits, TopBitIsTranslucentOnlyWithTranslucentCompanions)
{
    // DRCRYPT.WAD style: translucent + COUNTKILL + SHADOW + SOLID + SHOOTABLE
    DehMbfBits b = ConvertDehNumericMbfBits(0x80000000u | 0x400000u | 0x40000u | 0x2u | 0x4u);
    EXPECT_TRUE(b.translucent);
    EXPECT_FALSE(b.floorhugger);
    // a monster with only solid+shootable+countkill: it was meant as FLOORHUGGER
    b = ConvertDehNumericMbfBits(0x80000000u | 0x400000u | 0x2u | 0x4u);
    EXPECT_FALSE(b.translucent);
    EXPECT_TRUE(b.floorhugger);
    b = ConvertDehNumericMbfBits(0x80000000u | 0x10000u); // missile
    EXPECT_TRUE(b.translucent);
}

static TouchyTouch Mine()
{
    TouchyTouch t = {};
    t.thing_touchy = t.thing_alive = t.thing_armed = true;
    t.toucher_solid = true;
    t.thing_z = 0;
    t.thing_top = 16;
    t.toucher_z = 0;
    t.toucher_top = 56;
    return t;
}

TEST(Touchy, ArmedMineIsKilledByADifferentSolidThing)
{
    EXPECT_TRUE(TouchyKills(Mine()));
}

TEST(Touchy, NeedsTouchyAliveAndArmedOrSentient)
{
    TouchyTouch t = Mine();
    t.thing_touchy = false;
    EXPECT_FALSE(TouchyKills(t));
    t = Mine();
    t.thing_alive = false;
    EXPECT_FALSE(TouchyKills(t));
    t = Mine();
    t.thing_armed = false; // a mine that has not come to rest yet
    EXPECT_FALSE(TouchyKills(t));
    t.thing_sentient = true; // but a sentient touchy thing counts
    EXPECT_TRUE(TouchyKills(t));
}

TEST(Touchy, ToucherMustBeSolidAndOfAnotherSpecies)
{
    TouchyTouch t = Mine();
    t.toucher_solid = false;
    EXPECT_FALSE(TouchyKills(t));
    t = Mine();
    t.same_type = true;
    EXPECT_FALSE(TouchyKills(t));
    t.players = true; // different players still set each other off
    EXPECT_TRUE(TouchyKills(t));
}

TEST(Touchy, MustTouchVerticallyAndPainElementalsDoNotCountAsSpecies)
{
    TouchyTouch t = Mine();
    t.toucher_z = 17; // standing above the mine
    EXPECT_FALSE(TouchyKills(t));
    t = Mine();
    t.toucher_top = -1; // below it
    EXPECT_FALSE(TouchyKills(t));
    t = Mine();
    t.pain_skull_pair = true;
    EXPECT_FALSE(TouchyKills(t));
}

TEST(Touchy, CrushAndRest)
{
    EXPECT_TRUE(TouchyDiesWhenCrushed(true, true, false));
    EXPECT_TRUE(TouchyDiesWhenCrushed(true, false, true));
    EXPECT_FALSE(TouchyDiesWhenCrushed(true, false, false));
    EXPECT_FALSE(TouchyDiesWhenCrushed(false, true, true));
    EXPECT_TRUE(ArmsAtRest(0, 0, false));
    EXPECT_FALSE(ArmsAtRest(1, 0, false));
    EXPECT_FALSE(ArmsAtRest(0, 0, true));
}

TEST(Bounce, FloorBounceDecay)
{
    const float g = 1.0f;
    EXPECT_FLOAT_EQ(20.0f, BouncerFloorMomz(-20, true, false, false, false, 100, g)); // no gravity
    EXPECT_FLOAT_EQ(9.0f, BouncerFloorMomz(-20, false, false, false, false, 100, g));
    EXPECT_FLOAT_EQ(14.0f, BouncerFloorMomz(-20, false, false, false, true, 100, g));
    EXPECT_FLOAT_EQ(17.0f, BouncerFloorMomz(-20, false, false, true, false, 100, g));
    // rest threshold is mass * 4/256: mass 100 => 1.5625
    EXPECT_FLOAT_EQ(0.0f, BouncerFloorMomz(-3.0f, false, false, false, false, 100, g));
    EXPECT_FLOAT_EQ(0.0f, BouncerFloorMomz(-3.0f, false, false, false, true, 1000, g)); // heavy
}

TEST(Bounce, WallBounceReflectsMomentum)
{
    float mx = 10, my = 5;
    // vertical wall (dx=0, dy=10): x component flips, y stays; no gravity keeps full speed
    BounceOffWall(0, 10, mx, my, true);
    EXPECT_FLOAT_EQ(-10.0f, mx);
    EXPECT_FLOAT_EQ(5.0f, my);
    // under gravity the part perpendicular to the wall is halved
    mx = 10;
    my = 5;
    BounceOffWall(0, 10, mx, my, false);
    EXPECT_FLOAT_EQ(-5.0f, mx);
    EXPECT_FLOAT_EQ(5.0f, my);
    // degenerate wall: untouched
    mx = 3;
    my = 4;
    BounceOffWall(0, 0, mx, my, false);
    EXPECT_FLOAT_EQ(3.0f, mx);
    EXPECT_FLOAT_EQ(4.0f, my);
}

TEST(Bounce, StepUpLimitForBouncers)
{
    EXPECT_TRUE(BouncerStepTooHigh(true, false, false, 17));
    EXPECT_FALSE(BouncerStepTooHigh(true, false, false, 16));
    EXPECT_FALSE(BouncerStepTooHigh(true, true, false, 40)); // missile or no gravity
    EXPECT_FALSE(BouncerStepTooHigh(true, false, true, 40)); // sentient
    EXPECT_FALSE(BouncerStepTooHigh(false, false, false, 40));
}

TEST(Bounce, GravityIceAndHangingParity)
{
    // 1x apply_gravity (p_mobj.c:1299)
    EXPECT_FLOAT_EQ(-1.0f, GravityAdd(1.0f, false, false, false));
    EXPECT_FLOAT_EQ(-2.0f, GravityAdd(1.0f, false, false, true));  // at rest: double push
    EXPECT_FLOAT_EQ(-0.25f, GravityAdd(1.0f, true, false, false)); // underwater: quartered
    EXPECT_FLOAT_EQ(0.0f, GravityAdd(1.0f, true, true, false));    // swimming: none
    // underwater floor bounce: reversed, gravity added, no decay, then rest test (p_mobj.c:1719)
    EXPECT_FLOAT_EQ(19.75f, BouncerFloorMomz(-20, false, true, false, false, 100, 1.0f, -0.25f));
    // 1x ice bounce condition (p_mobj.c:997-1006)
    const float N = 0.90625f;
    EXPECT_TRUE(BouncesOffWall(true, true, false, false, false, false, N, N));     // MF_BOUNCES
    EXPECT_FALSE(BouncesOffWall(false, true, true, true, false, true, 1.0f, N));   // needs MBF
    EXPECT_TRUE(BouncesOffWall(true, false, true, true, false, true, 0.95f, N));   // ice
    EXPECT_FALSE(BouncesOffWall(true, false, true, true, false, true, N, N));      // normal floor
    EXPECT_FALSE(BouncesOffWall(true, false, true, true, true, true, 0.95f, N));   // player
    EXPECT_FALSE(BouncesOffWall(true, false, true, true, false, false, 0.95f, N)); // airborne
    EXPECT_FALSE(BouncesOffWall(true, false, false, true, false, true, 0.95f, N)); // no var friction
    EXPECT_FALSE(BouncesOffWall(true, false, true, false, false, true, 0.95f, N)); // no wall line
    // hanging bouncer (p_mobj.c:1092)
    EXPECT_TRUE(HangingBouncer(true, 10, 0));
    EXPECT_FALSE(HangingBouncer(true, 0, 0));
    EXPECT_FALSE(HangingBouncer(false, 10, 0));
}

TEST(Friend, LastEnemyAndInfightingRules)
{
    // p_inter.c:3598 MBF: remember when there is no/dead last enemy, or when not already chasing
    // the attacker and the last enemy is on the victim's side
    EXPECT_TRUE(RemembersLastEnemy(true, false, 0, false, false, false));
    EXPECT_TRUE(RemembersLastEnemy(true, true, 0, false, false, false));   // dead
    EXPECT_TRUE(RemembersLastEnemy(true, true, 10, false, true, true));
    EXPECT_FALSE(RemembersLastEnemy(true, true, 10, false, false, true));  // already chasing attacker
    EXPECT_FALSE(RemembersLastEnemy(true, true, 10, false, true, false));
    // vanilla: remember unless the last enemy is a player
    EXPECT_TRUE(RemembersLastEnemy(false, true, 10, false, false, false));
    EXPECT_FALSE(RemembersLastEnemy(false, true, 10, true, true, true));
    // p_enemy.c:2187 and :2264 Boom (not MBF) with monster_remember
    EXPECT_EQ(4, PlayerSearchLimit(false, true, true, 4));
    EXPECT_EQ(2, PlayerSearchLimit(true, true, true, 4));
    EXPECT_EQ(2, PlayerSearchLimit(false, true, false, 4));
    EXPECT_TRUE(LastEnemyAfterPlayers(false, true, true, true, 5));
    EXPECT_FALSE(LastEnemyAfterPlayers(true, true, true, true, 5));
    EXPECT_FALSE(LastEnemyAfterPlayers(false, true, true, true, 0));
    EXPECT_FALSE(LastEnemyAfterPlayers(false, false, true, true, 5));
    // p_enemy.c:2308
    EXPECT_TRUE(LastEnemyInMonsterSearch(true, true, true, 5, false));
    EXPECT_FALSE(LastEnemyInMonsterSearch(true, true, true, 5, true));  // friends
    EXPECT_FALSE(LastEnemyInMonsterSearch(true, false, true, 5, false)); // cvar off
    EXPECT_FALSE(LastEnemyInMonsterSearch(false, true, true, 5, false)); // not Boom
    // p_inter.c:3589
    EXPECT_TRUE(InfightingAllowsRetaliation(true, true, true));
    EXPECT_FALSE(InfightingAllowsRetaliation(false, true, true));
    EXPECT_TRUE(InfightingAllowsRetaliation(false, true, false));
    EXPECT_TRUE(InfightingAllowsRetaliation(false, false, true));
}

TEST(Recoil, BoomWeaponRecoilTable)
{
    // 1x p_pspr.c:789: fist, pistol, shotgun, chaingun, missile, plasma, bfg, chainsaw, ssg
    const int expect[9] = {10, 10, 30, 10, 100, 20, 100, 0, 80};
    for (int i = 0; i < 9; i++)
        EXPECT_EQ(expect[i], WeaponRecoilValue(i)) << i;
    EXPECT_EQ(0, WeaponRecoilValue(-1));
    EXPECT_EQ(0, WeaponRecoilValue(9)); // not a Doom weapon
    // P_Thrust(.., 2048 * value) in 16.16: the rocket launcher pushes 100*2048/65536 = 3.125
    EXPECT_FLOAT_EQ(3.125f, WeaponRecoilThrust(4));
    EXPECT_FLOAT_EQ(0.0f, WeaponRecoilThrust(7));
}

TEST(TeleControl, MethodsDelaysAndTables)
{
    // p_telept.c:182 auto table rows, indexed by the low 3 bits of the roll
    EXPECT_EQ(7, TeleMethod(1, 0));
    EXPECT_EQ(13, TeleMethod(1, 7));
    EXPECT_EQ(13, TeleMethod(1, 15)); // only 3 bits
    EXPECT_EQ(6, TeleMethod(2, 0));
    EXPECT_EQ(16, TeleMethod(3, 7));
    EXPECT_EQ(0, TeleMethod(4, 1)); // hard1 can pick a normal teleport
    EXPECT_EQ(18, TeleMethod(5, 7));
    EXPECT_EQ(0, TeleMethod(0, 3));
    EXPECT_EQ(9, TeleMethod(9, 3)); // explicit methods are used as they are
    // p_telept.c:285: kinds by method range
    EXPECT_EQ(TELE_NORMAL, TeleKindOf(0));
    EXPECT_EQ(TELE_STUN, TeleKindOf(6));
    EXPECT_EQ(TELE_STUN, TeleKindOf(8));
    EXPECT_EQ(TELE_RATE, TeleKindOf(9));
    EXPECT_EQ(TELE_RATE, TeleKindOf(11));
    EXPECT_EQ(TELE_SCATTER, TeleKindOf(12));
    EXPECT_EQ(TELE_SCATTER, TeleKindOf(15));
    EXPECT_EQ(TELE_DUP, TeleKindOf(16));
    EXPECT_EQ(TELE_DUP, TeleKindOf(18));
    // p_telept.c:196-224: byte table = secs*TICRATE/4 (integer), times 4 on lookup
    EXPECT_EQ(68, TeleDelayTics(6, 35));   // stun2: 2*35/4=17, *4
    EXPECT_EQ(140, TeleDelayTics(7, 35));  // stun4
    EXPECT_EQ(208, TeleDelayTics(8, 35));  // stun6: 6*35/4=52
    EXPECT_EQ(104, TeleDelayTics(12, 35)); // scatter1: 3*35/4=26
    EXPECT_EQ(208, TeleDelayTics(13, 35)); // scatter2
    EXPECT_EQ(172, TeleDelayTics(14, 35)); // scatter3: 5*35/4=43
    EXPECT_EQ(140, TeleDelayTics(15, 35));
    EXPECT_EQ(68, TeleDelayTics(18, 35));  // dup60
    EXPECT_EQ(0, TeleDelayTics(0, 35));
    EXPECT_EQ(0, TeleDelayTics(19, 35));
    // p_telept.c:228: distance table doubled (FRACBITS+1)
    EXPECT_FLOAT_EQ(180.0f, TeleScatterDist(12));
    EXPECT_FLOAT_EQ(504.0f, TeleScatterDist(15));
    EXPECT_FLOAT_EQ(320.0f, TeleScatterDist(18));
    EXPECT_FLOAT_EQ(0.0f, TeleScatterDist(9));
    // p_telept.c:245: dup percentages as bytes
    EXPECT_EQ(63, TeleDupThreshold(16));
    EXPECT_EQ(102, TeleDupThreshold(17));
    EXPECT_EQ(153, TeleDupThreshold(18));
    EXPECT_EQ(0, TeleDupThreshold(12));
}

// ---- MBF actions (1x p_enemy.c:6631-6830) -------------------------------------------------

TEST(MbfActions, TurnAndFaceAngleConversion)
{
    // p_enemy.c:6724, 6732: (uint32)(((uint64)parm1 << 32) / 360)
    EXPECT_EQ(0u, compat::DegreesToAngle(0));
    EXPECT_EQ(0x40000000u, compat::DegreesToAngle(90));
    EXPECT_EQ(0x80000000u, compat::DegreesToAngle(180));
    EXPECT_EQ(0xC0000000u, compat::DegreesToAngle(270));
    // 1x quirk, kept for parity: a negative parm1 is sign-extended to 64 bits before the shift,
    // so -90 does NOT give the same angle as 270 (it comes out as 1980457142).
    EXPECT_EQ(1980457142u, compat::DegreesToAngle(-90));
    EXPECT_NE(compat::DegreesToAngle(270), compat::DegreesToAngle(-90));
}

TEST(MbfActions, MushroomDefaults)
{
    // p_enemy.c:6660-6661: zero parameters take 4.0 and 0.5
    int m1, m2;
    compat::MushroomParams(0, 0, m1, m2);
    EXPECT_EQ(4 << 16, m1);
    EXPECT_EQ(1 << 15, m2);
    compat::MushroomParams(3 << 16, 1 << 14, m1, m2);
    EXPECT_EQ(3 << 16, m1);
    EXPECT_EQ(1 << 14, m2);
}

TEST(MbfActions, MushroomAimHeight)
{
    // P_AproxDistance(i,j) * misc1: (8,0) is 8 away, (8,8) is 8+8-4 = 12
    EXPECT_EQ(8 * (4 << 16), compat::MushroomAimZ(8, 0, 4 << 16));
    EXPECT_EQ(12 * (4 << 16), compat::MushroomAimZ(-8, 8, 4 << 16));
    EXPECT_EQ(0, compat::MushroomAimZ(0, 0, 4 << 16));
}

TEST(MbfActions, PlaySoundGlobalFlag)
{
    // p_enemy.c:6763: parm2 != 0 -> unattached sound
    EXPECT_FALSE(compat::PlaySoundIsGlobal(0));
    EXPECT_TRUE(compat::PlaySoundIsGlobal(1));
}

TEST(MbfActions, RandomJumpRoll)
{
    // p_enemy.c:6781: PP_Random < parm2
    EXPECT_TRUE(compat::RandomJumpTaken(0, 1));
    EXPECT_FALSE(compat::RandomJumpTaken(5, 5));
    EXPECT_FALSE(compat::RandomJumpTaken(255, 0));
    EXPECT_TRUE(compat::RandomJumpTaken(254, 255));
}

TEST(MbfActions, KeepChasingAndScratchGates)
{
    EXPECT_FALSE(compat::KeepChasingMoves(0));  // p_enemy.c:2644
    EXPECT_TRUE(compat::KeepChasingMoves(3));
    EXPECT_FALSE(compat::ScratchHits(false, true)); // p_enemy.c:6738-6746
    EXPECT_FALSE(compat::ScratchHits(true, false));
    EXPECT_TRUE(compat::ScratchHits(true, true));
}


// ---- MBF21 monster attacks (1x p_enemy.c:6916-7060, tables.h:136-175) --------------------

TEST(Mbf21MonsterAttacks, FixedDegreesToAngle)
{
    // FixedToAngle_EE: (a * (0x20000000/45)) >> 16
    EXPECT_EQ(0u, compat::FixedDegreesToAngle(0));
    EXPECT_EQ(0x20000000u / 45u, compat::FixedDegreesToAngle(1 << 16));
    // 90 degrees is within one unit of ANG90 (the EE constant truncates)
    unsigned a90 = compat::FixedDegreesToAngle(90 << 16);
    EXPECT_LE(0x40000000u - a90, 90u);
}

TEST(Mbf21MonsterAttacks, ProjectileAngleUsesPlainConversion)
{
    // p_enemy.c:6948: (angle_t)(((int64)a << 16) / 360); 90 degrees -> ANG90
    EXPECT_EQ(0x40000000u, compat::ProjectileAngle(90 << 16));
    EXPECT_EQ(0xC0000000u, compat::ProjectileAngle(-90 * 65536));
}

TEST(Mbf21MonsterAttacks, SlopeFromAngleIsClampedFinetangent)
{
    // slope(0) is the middle of finetangent, the ends are clamped for |angle| > 90 degrees
    int mid = compat::AngleToSlope(0);
    EXPECT_GT(mid, 0);
    EXPECT_LT(mid, 100);
    EXPECT_EQ(compat::AngleToSlope(0x50000000), compat::AngleToSlope(0x7FFFFFFF));
    EXPECT_EQ(compat::AngleToSlope(-0x50000000), compat::AngleToSlope(-0x7FFFFFFF));
    EXPECT_LT(compat::AngleToSlope(0x50000000), 0); // DSDA: positive angles go to finetangent[0]
    EXPECT_GT(compat::AngleToSlope(-0x50000000), 0);
    // opposite angles give opposite (about) slopes
    EXPECT_LT(compat::AngleToSlope(0x08000000), 0);
    EXPECT_GT(compat::AngleToSlope(-0x08000000), 0);
}

TEST(Mbf21MonsterAttacks, HitscanSpread)
{
    // p_pspr.c:1250-1256: |spread| in BAM times the signed random, divided by 255
    EXPECT_EQ(0, compat::HitscanSpreadAngle(0, 100));
    EXPECT_EQ(0, compat::HitscanSpreadAngle(5 << 16, 0));
    int full = compat::HitscanSpreadAngle(10 << 16, 255);
    EXPECT_EQ((int)compat::FixedDegreesToAngle(10 << 16), full);
    EXPECT_EQ(-full, compat::HitscanSpreadAngle(-(10 << 16), -255)); // sign of spread is ignored
    EXPECT_EQ(full, compat::HitscanSpreadAngle(-(10 << 16), 255));
}

TEST(Mbf21MonsterAttacks, DamageFormulaAndBadArgs)
{
    // p_enemy.c:7015, 7075: (random % mod + 1) * base
    EXPECT_EQ((7 % 5 + 1) * 3, compat::MonsterAttackDamage(3, 5, 7));
    EXPECT_EQ((20 % 8 + 1) * 2, compat::MonsterAttackDamage(2, 8, 20));
    // 1x guards bad arguments (not in DSDA): non-positive base/mod become 1
    EXPECT_EQ((9 % 1 + 1) * 1, compat::MonsterAttackDamage(0, -4, 9));
}

TEST(Mbf21MonsterAttacks, ArgDefaultsOnlyWhenUnset)
{
    // dehacked.c:1450-1458: an explicit 0 stays 0, an unset argument takes the default
    EXPECT_EQ(3, compat::ArgOrDefault(false, 0, 3));
    EXPECT_EQ(0, compat::ArgOrDefault(true, 0, 3));
    EXPECT_EQ(7, compat::ArgOrDefault(true, 7, 3));
}

// ---- Standard detection (1x BDTC_xxx, dehacked.c, w_wad.c, p_spec.c, p_setup.c) ---------

TEST(Detect, ActionMnemonicsNameTheirStandard)
{
    // dehacked.c bex_action_table: MBF, MBF21, Doom, Heretic, Hexen, Legacy actions
    EXPECT_EQ((unsigned)compat::DET_MBF, compat::ActionDetect("Mushroom"));
    EXPECT_EQ((unsigned)compat::DET_MBF, compat::ActionDetect("keepchasing")); // case insensitive
    EXPECT_EQ((unsigned)compat::DET_MBF21, compat::ActionDetect("MonsterProjectile"));
    EXPECT_EQ((unsigned)compat::DET_DOOM, compat::ActionDetect("Chase"));
    EXPECT_EQ((unsigned)compat::DET_HERETIC, compat::ActionDetect("ImpExplode"));
    EXPECT_EQ((unsigned)compat::DET_HEXEN, compat::ActionDetect("SerpentWalk"));
    EXPECT_EQ((unsigned)compat::DET_LEGACY, compat::ActionDetect("Panic"));
    // weapon actions also flag the "player weapon state change" bit
    EXPECT_EQ((unsigned)(compat::DET_MBF21 | compat::DET_ACP2), compat::ActionDetect("RefireTo"));
    EXPECT_EQ(0u, compat::ActionDetect("NoSuchAction"));
}

TEST(Detect, FlagNames)
{
    // dehacked.c BEX_flag_name_table: only names that belong to one standard
    EXPECT_EQ((unsigned)compat::DET_MBF, compat::FlagNameDetect("TOUCHY"));
    EXPECT_EQ((unsigned)compat::DET_MBF, compat::FlagNameDetect("friend"));
    EXPECT_EQ((unsigned)compat::DET_MBF21, compat::FlagNameDetect("LONGMELEE"));
    EXPECT_EQ((unsigned)compat::DET_HEXEN, compat::FlagNameDetect("DORMANT"));
    EXPECT_EQ((unsigned)compat::DET_HERETIC, compat::FlagNameDetect("WINDTHRUST"));
    EXPECT_EQ(0u, compat::FlagNameDetect("SOLID")); // plain Doom
}

TEST(Detect, LumpPrefixes)
{
    // infoext.c:974, the character after the prefix must be a digit
    EXPECT_EQ((unsigned)compat::DET_DEHEXTRA, compat::LumpNameDetect("SP42"));
    EXPECT_EQ((unsigned)compat::DET_DEHEXTRA, compat::LumpNameDetect("DSFRE12"));
    EXPECT_EQ((unsigned)compat::DET_LEGACY, compat::LumpNameDetect("dssfx3"));
    EXPECT_EQ(0u, compat::LumpNameDetect("SPOSA1")); // sprite lump, not SPnn
    EXPECT_EQ(0u, compat::LumpNameDetect("SP"));
}

TEST(Detect, LinedefTypes)
{
    EXPECT_EQ((unsigned)compat::DET_BOOM, compat::LinedefTypeDetect(242));
    EXPECT_EQ((unsigned)compat::DET_BOOM, compat::LinedefTypeDetect(260));
    EXPECT_EQ((unsigned)compat::DET_LEGACY, compat::LinedefTypeDetect(300));
    EXPECT_EQ((unsigned)compat::DET_LEGACY, compat::LinedefTypeDetect(280));
    EXPECT_EQ(0u, compat::LinedefTypeDetect(1));
    EXPECT_EQ(0u, compat::LinedefTypeDetect(0));
}

TEST(Detect, ReportLinesAndApply)
{
    std::vector<std::string> r =
        compat::DetectReport("DEH/BEX", compat::DET_MBF | compat::DET_MBF21);
    ASSERT_EQ(2u, r.size());
    EXPECT_EQ("DEH/BEX: MBF detected", r[0]);
    EXPECT_EQ("DEH/BEX: MBF21 detected", r[1]);
    // the weapon-state bit has no name and is not reported
    EXPECT_TRUE(compat::DetectReport("x", compat::DET_ACP2).empty());

    // MBF21 content switches the MBF21 enables on in Doom, not in Heretic
    compat::State doom;
    compat::AddDetect(doom, compat::DET_MBF21);
    compat::ApplyDetect(doom);
    EXPECT_EQ(1, doom.mbf21);
    EXPECT_EQ(1, doom.mbf21_action);

    compat::State heretic;
    heretic.heretic = 1;
    compat::AddDetect(heretic, compat::DET_MBF21);
    compat::ApplyDetect(heretic);
    EXPECT_EQ(0, heretic.mbf21);

    // other standards do not enable MBF21
    compat::State boom;
    compat::AddDetect(boom, compat::DET_BOOM | compat::DET_MBF);
    compat::ApplyDetect(boom);
    EXPECT_EQ(0, boom.mbf21);
}

// ---- MBF21 jump actions (1x p_enemy.c:7183-7350, p_sight.c:730) -------------------------

TEST(Mbf21Jumps, FieldOfViewHandlesWrap)
{
    const unsigned fov = 0x40000000u; // 90 degrees wide
    // facing 0: +-45 degrees around it, wrapping through 0
    EXPECT_TRUE(compat::InFieldOfView(0u, 0u, fov));
    EXPECT_TRUE(compat::InFieldOfView(0x10000000u, 0u, fov));
    EXPECT_TRUE(compat::InFieldOfView(0xF0000000u, 0u, fov)); // just below 360
    EXPECT_FALSE(compat::InFieldOfView(0x30000000u, 0u, fov));
    EXPECT_FALSE(compat::InFieldOfView(0x80000000u, 0u, fov));
    // facing east-ish, no wrap
    EXPECT_TRUE(compat::InFieldOfView(0x40000000u, 0x40000000u, fov));
    EXPECT_FALSE(compat::InFieldOfView(0x00000000u, 0x40000000u, fov));
}

TEST(Mbf21Jumps, HealthAndDistanceRules)
{
    EXPECT_TRUE(compat::JumpIfHealthBelow(99, 100));
    EXPECT_FALSE(compat::JumpIfHealthBelow(100, 100)); // strictly below
    EXPECT_TRUE(compat::JumpIfCloser(100 << 16, 99 << 16));
    EXPECT_FALSE(compat::JumpIfCloser(100 << 16, 100 << 16)); // strictly closer
}

TEST(Mbf21Jumps, ApproxDistanceIsTheOctagonalOne)
{
    EXPECT_EQ(100, compat::ApproxDistance(100, 0));
    EXPECT_EQ(100, compat::ApproxDistance(0, -100));
    EXPECT_EQ(100 + 100 - 50, compat::ApproxDistance(100, 100));
    EXPECT_EQ(30 + 40 - 15, compat::ApproxDistance(-30, 40));
}

TEST(Mbf21Jumps, FlagsSetNeedsEveryRequiredBit)
{
    EXPECT_TRUE(compat::AllFlagsSet(0x7, 0x3, 0x1, 0x5, 0x2, 0x1));
    EXPECT_FALSE(compat::AllFlagsSet(0x7, 0x3, 0x0, 0x5, 0x2, 0x1)); // flags3 missing
    EXPECT_FALSE(compat::AllFlagsSet(0x2, 0x3, 0x1, 0x5, 0x2, 0x1)); // flags missing
    EXPECT_TRUE(compat::AllFlagsSet(0, 0, 0, 0, 0, 0));                // nothing required
}

TEST(Mbf21Jumps, MbfArgumentFlagsSplitIntoLegacyWords)
{
    // MBF21 spec numbering: LOGRAV 0x1, SHORTMRANGE 0x2 ... LONGMELEE 0x100, BOSS 0x200,
    // MAP07BOSS1 0x400 ... E4M8BOSS 0x10000, RIP 0x20000, FULLVOLSOUNDS 0x40000
    compat::Mbf21ArgFlags a = compat::ConvertMbf21ArgFlags(0x1 | 0x200 | 0x20000);
    EXPECT_TRUE(a.lograv);
    EXPECT_TRUE(a.boss);
    EXPECT_TRUE(a.rip);
    EXPECT_EQ(0u, a.mf3);

    compat::Mbf21ArgFlags b = compat::ConvertMbf21ArgFlags(0x2);       // SHORTMRANGE
    EXPECT_EQ(0x1u, b.mf3);
    b = compat::ConvertMbf21ArgFlags(0x100);                           // LONGMELEE
    EXPECT_EQ(0x80u, b.mf3);
    b = compat::ConvertMbf21ArgFlags(0x400);                           // MAP07BOSS1
    EXPECT_EQ(0x100u, b.mf3);
    b = compat::ConvertMbf21ArgFlags(0x10000);                         // E4M8BOSS
    EXPECT_EQ(0x4000u, b.mf3);
    b = compat::ConvertMbf21ArgFlags(0x40000);                         // FULLVOLSOUNDS
    EXPECT_EQ(0x8000u, b.mf3);
    EXPECT_FALSE(b.lograv || b.boss || b.rip);
}

// ---- MBF21 groups (1x infoext.h:112, dehacked.c:1051, p_map.c:585, p_inter.c:2726) ---------

TEST(Mbf21Groups, DehGroupIdsStartAfterTheBuiltInGroups)
{
    bool ok;
    EXPECT_EQ(compat::IG_DEH_GROUP + 3, compat::DehGroupId(compat::IG_DEH_GROUP, 3, ok));
    EXPECT_TRUE(ok);
    EXPECT_EQ(compat::PG_DEH_GROUP, compat::DehGroupId(compat::PG_DEH_GROUP, 0, ok));
    EXPECT_TRUE(ok);
    compat::DehGroupId(compat::SG_DEH_GROUP, -1, ok);
    EXPECT_FALSE(ok); // negative groups are rejected
    // too large for a byte: folded modulo 251, not rejected
    EXPECT_EQ(1000 % 251 + compat::IG_DEH_GROUP, compat::DehGroupId(compat::IG_DEH_GROUP, 1000, ok));
    EXPECT_TRUE(ok);
}

TEST(Mbf21Groups, ProjectileImmunity)
{
    // default group: immune to the own type only
    EXPECT_TRUE(compat::ProjectileImmune(compat::PG_DEFAULT, compat::PG_DEFAULT, true, false));
    EXPECT_FALSE(compat::ProjectileImmune(compat::PG_DEFAULT, compat::PG_DEFAULT, false, false));
    // Baron/Knight: same group, different types
    EXPECT_TRUE(compat::ProjectileImmune(compat::PG_BARON, compat::PG_BARON, false, false));
    EXPECT_FALSE(compat::ProjectileImmune(compat::PG_BARON, compat::PG_DEFAULT, true, false));
    // no immunity: only the own projectiles are blocked
    EXPECT_FALSE(compat::ProjectileImmune(compat::PG_NO_IMMUNITY, compat::PG_NO_IMMUNITY, true, false));
    EXPECT_TRUE(compat::ProjectileImmune(compat::PG_NO_IMMUNITY, compat::PG_DEFAULT, true, true));
}

TEST(Mbf21Groups, InfightingAndSplashImmunityNeedANonDefaultGroup)
{
    EXPECT_FALSE(compat::InfightImmune(compat::IG_DEFAULT, compat::IG_DEFAULT));
    EXPECT_TRUE(compat::InfightImmune(compat::IG_DEH_GROUP, compat::IG_DEH_GROUP));
    EXPECT_FALSE(compat::InfightImmune(compat::IG_DEH_GROUP, compat::IG_DEH_GROUP + 1));
    EXPECT_FALSE(compat::SplashImmune(compat::SG_DEFAULT, compat::SG_DEFAULT));
    EXPECT_TRUE(compat::SplashImmune(compat::SG_DEH_GROUP + 2, compat::SG_DEH_GROUP + 2));
}

TEST(Mbf21Weapons, AmmoNeverGoesNegativeInMbf21)
{
    EXPECT_EQ(7, compat::AmmoAfterShot(true, 10, 3));
    EXPECT_EQ(0, compat::AmmoAfterShot(true, 1, 2)); // clamped (1x MBF21_subtract_ammo)
    EXPECT_EQ(-1, compat::AmmoAfterShot(false, 1, 2)); // vanilla does not clamp
}

// ---- DeHackEd remap (1x dehacked.c:781-1035, infoext.c:385-1040) -------------------------------

TEST(DehRemap, DoomSpritesAreIdentityAndMbfAddsTnt1AndDogs)
{
    // prboom_sprite_remap, dehacked.c:817
    EXPECT_EQ(DSK_DOOM, ClassifySprite(false, 0, 0).kind);
    EXPECT_EQ(137, ClassifySprite(false, 0, 137).index);
    EXPECT_EQ(DSK_TNT1, ClassifySprite(false, 0, 138).kind);
    EXPECT_EQ(DSK_DOGS, ClassifySprite(false, 0, 139).kind);
    EXPECT_EQ(DSK_NULL, ClassifySprite(false, 0, -1).kind);
}

TEST(DehRemap, ExtraSpritesGetDsdaAndDehextraNames)
{
    // dehacked.c:985 (DSDA 140-144), 998 (DEHEXTRA SP00..SP99)
    EXPECT_STREQ("", ClassifySprite(false, 0, 140).name);
    EXPECT_STREQ("PLS1", ClassifySprite(false, DET_DSDA, 140).name);
    EXPECT_STREQ("BLD2", ClassifySprite(false, DET_DSDA, 144).name);
    EXPECT_STREQ("SP00", ClassifySprite(false, DET_DEHEXTRA, 145).name);
    EXPECT_STREQ("SP99", ClassifySprite(false, DET_DEHEXTRA, 244).name);
    EXPECT_STREQ("", ClassifySprite(false, DET_DEHEXTRA, 245).name); // 1x builds "SP10" here
    EXPECT_STREQ("", ClassifySprite(false, 0, 150).name);
    EXPECT_EQ(DSK_EXTRA, ClassifySprite(false, DET_DEHEXTRA, 200).kind);
}

TEST(DehRemap, HereticSpritesFollowTheHereticTable)
{
    // heretic_sprite_remap, dehacked.c:808
    EXPECT_EQ(DSK_HERETIC, ClassifySprite(true, 0, 83).kind);
    EXPECT_EQ(DSK_HERETIC_BLOOD, ClassifySprite(true, 0, 84).kind);
    EXPECT_EQ(DSK_HERETIC_PLAYER, ClassifySprite(true, 0, 85).kind);
    EXPECT_EQ(DSK_HERETIC_FDTH, ClassifySprite(true, 0, 86).kind);
    EXPECT_EQ(39, ClassifySprite(true, 0, 125).index);
    EXPECT_EQ(DSK_EXTRA, ClassifySprite(true, 0, 126).kind);
}

TEST(DehRemap, DoomFramesAreVanillaTnt1DogsOrExtra)
{
    // prboom_frame_remap, dehacked.c:795
    EXPECT_EQ(DFK_NULL, ClassifyDoomFrame(0).kind);
    EXPECT_EQ(DFK_NULL, ClassifyDoomFrame(-5).kind);
    EXPECT_EQ(DFK_VANILLA, ClassifyDoomFrame(966).kind);
    EXPECT_EQ(DFK_TNT1, ClassifyDoomFrame(967).kind);
    EXPECT_EQ(DFK_EXTRA, ClassifyDoomFrame(968).kind); // grenade states
    EXPECT_EQ(DFK_DOGS, ClassifyDoomFrame(972).kind);
    EXPECT_EQ(0, ClassifyDoomFrame(972).index);
    EXPECT_EQ(26, ClassifyDoomFrame(998).index);
    EXPECT_EQ(DFK_EXTRA, ClassifyDoomFrame(999).kind);
    EXPECT_EQ(DFK_EXTRA, ClassifyDoomFrame(3999).kind);
}

TEST(DehRemap, LevelsSetTheFixedWindowAfterTheTables)
{
    // nomap_state_doom_adapt, infoext.c:811
    EXPECT_EQ(512, NoMapWindow(0, 512));
    EXPECT_EQ(128, NoMapWindow(1, 512));
    EXPECT_EQ(16, NoMapWindow(2, 512));
    EXPECT_EQ(64, NoMapWindow(3, 512));
    EXPECT_EQ(0, NoMapWindow(4, 512));
    EXPECT_EQ(0, NoMapWindow(5, 512));
    EXPECT_EQ(100, NoMapWindow(1, 100)); // never past the pool
    EXPECT_EQ(5, ClampRemapLevel(9));
    EXPECT_EQ(0, ClampRemapLevel(-2));
}

TEST(DehRemap, StateZeroDefaultsToDsdaForMbf21Dehextra)
{
    // zero_states, infoext.c:711
    EXPECT_FALSE(StateZeroDsda(0, DET_DSDA));
    EXPECT_TRUE(StateZeroDsda(1, 0));
    EXPECT_FALSE(StateZeroDsda(2, 0));
    EXPECT_FALSE(StateZeroDsda(2, DET_MBF));
    EXPECT_TRUE(StateZeroDsda(2, DET_MBF21));
    EXPECT_TRUE(StateZeroDsda(2, DET_DEHEXTRA));
    EXPECT_TRUE(StateZeroDsda(2, DET_DSDA));
}

TEST(DehRemap, SoundNumbersAreDoomDogsExtensionsOrNamed)
{
    // 1x remap_sound, sounds.c:826
    EXPECT_EQ(DSX_DOOM, ClassifySfx(0, 108).kind);
    EXPECT_EQ(DSX_DOG, ClassifySfx(0, 109).kind);
    EXPECT_EQ(4, ClassifySfx(0, 113).index);
    // 114-120 only with MBF21/DSDA
    EXPECT_STREQ("SFX114", ClassifySfx(0, 114).name);
    EXPECT_STREQ("SECRET", ClassifySfx(DET_MBF21, 114).name);
    EXPECT_EQ(60, ClassifySfx(DET_MBF21, 114).priority);
    EXPECT_STREQ("LAVSML", ClassifySfx(DET_DSDA, 120).name);
    EXPECT_STREQ("SFX121", ClassifySfx(DET_DSDA, 121).name);
    // DEHEXTRA FRE000..FRE199, "DSFRExxx"
    EXPECT_STREQ("FRE000", ClassifySfx(DET_DEHEXTRA, 500).name);
    EXPECT_STREQ("FRE199", ClassifySfx(DET_DEHEXTRA, 699).name);
    EXPECT_EQ(127, ClassifySfx(DET_DEHEXTRA, 600).priority);
    EXPECT_STREQ("SFX500", ClassifySfx(0, 500).name);
    EXPECT_EQ(DSX_NULL, ClassifySfx(0, -1).kind);
}

// ---- Demo file format (1x g_game.c:3688-3960, 4395-4530) -------------------------------------

TEST(DemoFormat, HeaderStartsWithTheDlMarkerAndRoundTrips)
{
    demofmt::DemoHeader h;
    h.recorder_version = 148;
    h.demo_version = 148;
    h.revision = 18;
    h.skill = 3;
    h.episode = 2;
    h.map = 7;
    h.consoleplayer = 1;
    h.player_in_game[0] = h.player_in_game[1] = true;
    h.options.zerotags = 1;
    h.options.distfriend = 0x1234;
    h.options.comp_tic = 0xA1B2C3D4u;
    h.options.voodoo_mode = 2;

    uint8_t buf[200];
    size_t n = demofmt::WriteHeader(buf, sizeof(buf), h);
    ASSERT_EQ(demofmt::HeaderSize(148), n);
    EXPECT_EQ(144, buf[0]); // g_game.c:3917
    EXPECT_EQ('D', buf[1]);
    EXPECT_EQ('L', buf[2]);
    EXPECT_EQ(1, buf[3]);
    EXPECT_EQ(3, buf[7]); // skill follows version, demoversion, revision

    demofmt::DemoHeader r;
    ASSERT_EQ(n, demofmt::ReadHeader(buf, n, r));
    EXPECT_EQ(7, r.map);
    EXPECT_TRUE(r.player_in_game[1]);
    EXPECT_FALSE(r.player_in_game[2]);
    EXPECT_EQ(1, r.options.zerotags);
    EXPECT_EQ(0x1234, r.options.distfriend); // big endian pair, g_game.c:3924
    EXPECT_EQ(0xA1B2C3D4u, r.options.comp_tic);
    EXPECT_EQ(2, r.options.voodoo_mode); // stored as 0x40 + mode
}

TEST(DemoFormat, OldHeadersHaveA32ByteOptionArea)
{
    // g_game.c:4505: demoversion < 147 reads 32 option bytes
    EXPECT_EQ(demofmt::HeaderSize(147) - 32, demofmt::HeaderSize(146));
    demofmt::DemoHeader h;
    h.demo_version = 146;
    h.options.comp_tic = 0xFFFFFFFFu; // bytes 30-33 of the area: only the first two fit in 32
    h.options.dropoff = 1;            // byte 14, fits
    uint8_t buf[200];
    size_t n = demofmt::WriteHeader(buf, sizeof(buf), h);
    ASSERT_EQ(demofmt::HeaderSize(146), n);
    demofmt::DemoHeader r;
    ASSERT_EQ(n, demofmt::ReadHeader(buf, n, r));
    EXPECT_EQ(1, r.options.dropoff);
    EXPECT_EQ(0xFFFF0000u, r.options.comp_tic);
}

TEST(DemoFormat, RejectsBadOrShortHeaders)
{
    uint8_t buf[200] = {0};
    demofmt::DemoHeader h;
    EXPECT_EQ(0u, demofmt::ReadHeader(buf, sizeof(buf), h)); // no marker
    h.demo_version = 148;
    size_t n = demofmt::WriteHeader(buf, sizeof(buf), h);
    EXPECT_EQ(0u, demofmt::ReadHeader(buf, n - 1, h)); // truncated
    EXPECT_EQ(0u, demofmt::WriteHeader(buf, 10, h));   // no room
}

TEST(DemoFormat, TicsOnlyStoreWhatChanged)
{
    // g_game.c:3762
    demofmt::DemoCmd old, cmd;
    uint8_t buf[16];
    EXPECT_EQ(1u, demofmt::WriteTic(buf, cmd, old)); // nothing changed: just the zip byte
    EXPECT_EQ(0, buf[0]);

    cmd.forward = 50;
    cmd.angle = -300;
    size_t n = demofmt::WriteTic(buf, cmd, old);
    EXPECT_EQ(1u + 1 + 2, n);
    EXPECT_EQ(demofmt::ZT_FWD | demofmt::ZT_ANGLE, buf[0]);
    EXPECT_EQ(50, buf[1]);
    EXPECT_EQ(uint8_t(-300 & 0xFF), buf[2]); // READ16/WRITE16 are little endian
    EXPECT_EQ(uint8_t((-300 >> 8) & 0xFF), buf[3]);
    EXPECT_EQ(cmd, old);
}

TEST(DemoFormat, TicsRoundTripThroughASequence)
{
    demofmt::DemoCmd w_old, r_old;
    uint8_t stream[256];
    size_t pos = 0;
    demofmt::DemoCmd seq[5];
    seq[1].forward = 25;
    seq[2].forward = 25; seq[2].side = -40; seq[2].buttons = 3;
    seq[3].forward = -50; seq[3].aiming = 1200; seq[3].angle = 32000;
    seq[4] = seq[3];
    for (const auto &c : seq)
        pos += demofmt::WriteTic(stream + pos, c, w_old);
    stream[pos++] = demofmt::DEMOMARKER;

    size_t rp = 0;
    for (const auto &c : seq)
    {
        int n = demofmt::ReadTic(stream + rp, pos - rp, r_old, 148);
        ASSERT_GT(n, 0);
        rp += n;
        EXPECT_EQ(c, r_old);
    }
    EXPECT_EQ(0, demofmt::ReadTic(stream + rp, pos - rp, r_old, 148)); // marker ends the demo
}

TEST(DemoFormat, OldVersionsUseNarrowAngleAndAiming)
{
    // g_game.c:3726, 3737: angle is a byte << 8 before 125, aiming a signed byte before 128
    uint8_t d[] = {demofmt::ZT_ANGLE | demofmt::ZT_AIMING, 0x12, 0xFE};
    demofmt::DemoCmd c;
    ASSERT_EQ(3, demofmt::ReadTic(d, sizeof(d), c, 120));
    EXPECT_EQ(0x1200, c.angle);
    EXPECT_EQ(-2, c.aiming);
}

TEST(DemoFormat, TruncatedTicsAreAnErrorNotAnOverrun)
{
    uint8_t d[] = {demofmt::ZT_FWD | demofmt::ZT_ANGLE, 5, 1};
    demofmt::DemoCmd c;
    EXPECT_EQ(-1, demofmt::ReadTic(d, sizeof(d), c, 148));
    EXPECT_EQ(-1, demofmt::ReadTic(d, 0, c, 148));
    uint8_t x[] = {demofmt::ZT_EXTRADATA};
    EXPECT_EQ(-1, demofmt::ReadTic(x, 1, c, 148));
}

TEST(DemoFormat, Format2CarriesTheHighButtonsAndItem)
{
    demofmt::DemoCmd w_old, r_old, c;
    c.buttons = 0x21;
    c.buttons_hi = 0x01;
    c.item = 4;
    uint8_t buf[16];
    size_t n = demofmt::WriteTic(buf, c, w_old, demofmt::DEMO_FORMAT_2X);
    EXPECT_EQ(demofmt::ZT_BUTTONS | demofmt::ZT_CHAT, buf[0]);
    ASSERT_EQ(int(n), demofmt::ReadTic(buf, n, r_old, 148, demofmt::DEMO_FORMAT_2X));
    EXPECT_EQ(c, r_old);
    // format 1 neither writes nor honours the extension (1x skips one byte for ZT_CHAT)
    demofmt::DemoCmd w1;
    EXPECT_EQ(2u, demofmt::WriteTic(buf, c, w1));
    EXPECT_EQ(0, w1.buttons_hi);
    uint8_t d[] = {demofmt::ZT_CHAT, 9};
    demofmt::DemoCmd r1;
    EXPECT_EQ(2, demofmt::ReadTic(d, 2, r1, 148));
}

TEST(DemoFormat, CompOptionsSurviveTheDemoHeaderBits)
{
    State a = DoomState();
    a.mbf_dropoff = 0;
    a.zerotags = 0;
    a.vile_revive_bug = 1;
    a.doorstuck = 0;
    unsigned char comp[COMP_TOTAL];
    CompVectorFromState(a, comp);
    unsigned bits = PackCompBits(comp);
    EXPECT_TRUE(bits & (1u << comp_dropoff));
    EXPECT_TRUE(bits & (1u << comp_vile));

    unsigned char back[COMP_TOTAL];
    UnpackCompBits(bits, back);
    State b = DoomState();
    ApplyCompVector(b, back, 148);
    EXPECT_EQ(0, b.mbf_dropoff);
    EXPECT_EQ(0, b.zerotags);
    EXPECT_EQ(1, b.vile_revive_bug);
    EXPECT_EQ(0, b.doorstuck);
}

// ---- Vanilla Doom demos (the IWAD DEMO1..DEMO4), 1x g_game.c:3698, 4042-4300 -----------------

TEST(VanillaDemo, HeaderIs13BytesWithFourPlayerFlags)
{
    const uint8_t d[] = {109, 2, 1, 5, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0xAA};
    demofmt::DemoHeader h;
    ASSERT_EQ(13u, demofmt::ReadVanillaHeader(d, sizeof(d), h));
    EXPECT_EQ(demofmt::DEMO_FORMAT_VANILLA, h.format);
    EXPECT_EQ(109, h.demo_version);
    EXPECT_EQ(2, h.skill);
    EXPECT_EQ(1, h.episode);
    EXPECT_EQ(5, h.map);
    EXPECT_TRUE(h.player_in_game[0]);
    EXPECT_FALSE(h.player_in_game[1]);
    EXPECT_FALSE(h.multiplayer);
}

TEST(VanillaDemo, RejectsOtherVersionsAndShortData)
{
    uint8_t d[13] = {144};
    demofmt::DemoHeader h;
    EXPECT_EQ(0u, demofmt::ReadVanillaHeader(d, sizeof(d), h)); // Legacy
    d[0] = 108;
    EXPECT_EQ(0u, demofmt::ReadVanillaHeader(d, sizeof(d), h));
    d[0] = 109;
    EXPECT_EQ(0u, demofmt::ReadVanillaHeader(d, 12, h));
    EXPECT_TRUE(demofmt::IsVanillaVersion(110));
    EXPECT_FALSE(demofmt::IsVanillaVersion(111));
}

TEST(VanillaDemo, TicsAreFourBytesWithTurnInTheHighByte)
{
    // g_game.c:3698-3712: forward, side, turn << 8, buttons
    const uint8_t t[] = {0x32, 0xD8, 0xFE, 0x05};
    demofmt::DemoCmd c;
    ASSERT_EQ(4, demofmt::ReadVanillaTic(t, sizeof(t), c));
    EXPECT_EQ(50, c.forward);
    EXPECT_EQ(-40, c.side);
    EXPECT_EQ(int16_t(0xFE00), c.angle);
    EXPECT_EQ(5, c.buttons);
    const uint8_t m[] = {0x80};
    EXPECT_EQ(0, demofmt::ReadVanillaTic(m, 1, c)); // DEMOMARKER
    EXPECT_EQ(-1, demofmt::ReadVanillaTic(t, 3, c));
}

TEST(VanillaDemo, WeaponNumbersFollowTheTwoXOrder)
{
    EXPECT_EQ(0, demofmt::VanillaWeaponTo2x(0)); // fist
    EXPECT_EQ(2, demofmt::VanillaWeaponTo2x(1)); // pistol
    EXPECT_EQ(1, demofmt::VanillaWeaponTo2x(7)); // chainsaw
    EXPECT_EQ(4, demofmt::VanillaWeaponTo2x(8)); // super shotgun
    EXPECT_EQ(0, demofmt::VanillaWeaponTo2x(99));
}

TEST(VanillaDemo, ButtonsMapOntoTheTwoXWord)
{
    EXPECT_EQ(1u, demofmt::VanillaButtonsTo2x(demofmt::VBT_ATTACK));
    EXPECT_EQ(3u, demofmt::VanillaButtonsTo2x(demofmt::VBT_ATTACK | demofmt::VBT_USE));
    // vanilla weapon 3 (chaingun) is 2x wp_chaingun (5): (5 + 1) << 4
    EXPECT_EQ(6u << 4, demofmt::VanillaButtonsTo2x(demofmt::VBT_CHANGE | (3 << 3)));
    // weapon bits without BT_CHANGE are ignored
    EXPECT_EQ(0u, demofmt::VanillaButtonsTo2x(3 << 3));
}


// ---------------------------------------------------------------------------
// Network file transfer rules.  1x: d_netfil.c (nameonly, file_searchpath, findfile
// net_secure, Send_RequestFile, Got_Filetxpak) and d_clisrv.h filetx_pak_t.
// ---------------------------------------------------------------------------
TEST(NetFile, NameOnlyStripsDirectories)
{
    EXPECT_EQ("a.wad", netfile::NameOnly("C:\\x\\a.wad"));
    EXPECT_EQ("a.wad", netfile::NameOnly("../../a.wad"));
    EXPECT_EQ("a.wad", netfile::NameOnly("d:a.wad"));
    EXPECT_EQ("a.wad", netfile::NameOnly("a.wad"));
    EXPECT_EQ("", netfile::NameOnly("dir/"));
}

TEST(NetFile, ClassifyPathMatchesFileSearchpath)
{
    using namespace netfile;
    EXPECT_EQ(PATH_SIMPLE, ClassifyPath("a.wad"));
    EXPECT_EQ(PATH_ABSOLUTE, ClassifyPath("/etc/a.wad"));
    EXPECT_EQ(PATH_ABSOLUTE, ClassifyPath("\\a.wad"));
    EXPECT_EQ(PATH_ABSOLUTE, ClassifyPath("c:a.wad"));
    EXPECT_EQ(PATH_RELATIVE_BLANK, ClassifyPath("..a.wad"));
    EXPECT_EQ(PATH_RELATIVE_DEFAULT, ClassifyPath("sub/a.wad"));
    EXPECT_EQ(PATH_RELATIVE_DEFAULT, ClassifyPath("~a.wad"));
    EXPECT_EQ(PATH_RELATIVE_DEFAULT, ClassifyPath("a..wad"));
}

TEST(NetFile, NetSecureOnlyServesSimpleDataFiles)
{
    using namespace netfile;
    EXPECT_TRUE(NetSecureAllowed("doom2.WAD"));
    EXPECT_TRUE(NetSecureAllowed("x.deh"));
    EXPECT_TRUE(NetSecureAllowed("x.bex"));
    EXPECT_TRUE(NetSecureAllowed("x.pk3"));
    EXPECT_FALSE(NetSecureAllowed("x.exe"));
    EXPECT_FALSE(NetSecureAllowed("../x.wad"));   // 1x FS_SECURITY (d_netfil.c:1292)
    EXPECT_FALSE(NetSecureAllowed("/etc/x.wad"));
    EXPECT_FALSE(NetSecureAllowed("xwad"));       // 1x would accept: last 3 chars only
    EXPECT_FALSE(NetSecureAllowed(".wad"));
    EXPECT_FALSE(NetSecureAllowed(""));
}

TEST(NetFile, StatusFromSearch)
{
    using namespace netfile;
    EXPECT_EQ(FS_NOTFOUND, StatusFromSearch(false, true, false));
    EXPECT_EQ(FS_MD5SUMBAD, StatusFromSearch(true, true, false));
    EXPECT_EQ(FS_FOUND, StatusFromSearch(true, true, true));
    EXPECT_EQ(FS_FOUND, StatusFromSearch(true, false, false));
}

TEST(NetFile, MissingFilesMessage)
{
    using namespace netfile;
    std::vector<std::string> n = {"a.wad", "b.wad", "c.wad", "d.wad"};
    std::vector<FileStatus> s = {FS_FOUND, FS_NOTFOUND, FS_MD5SUMBAD, FS_REQUESTED};
    std::vector<std::string> h = {"", "", "00ff", ""};
    EXPECT_EQ("  \"b.wad\" not found\n  \"c.wad\" has wrong md5sum, needs: 00ff\n"
              "  \"d.wad\" unknown reason\n",
              MissingFilesMessage(n, s, h));
    uint8_t m[16] = {0x01, 0xAB};
    EXPECT_EQ("01ab0000000000000000000000000000", Md5Hex(m));
}

TEST(NetFile, RequestRoundtripAndSanitising)
{
    using namespace netfile;
    std::vector<std::string> n = {"x.wad", "dir/y.wad", "z.wad"};
    std::vector<bool> w = {true, true, false};
    size_t next = 0;
    uint8_t buf[MAX_NETBYTE_LEN];
    size_t len = EncodeRequests(n, w, &next, buf, sizeof(buf));
    EXPECT_EQ(3u, next);
    EXPECT_EQ(REQUEST_END, buf[len - 1]);
    std::vector<Request> r;
    ASSERT_TRUE(DecodeRequests(buf, len, r));
    ASSERT_EQ(2u, r.size());
    EXPECT_EQ(0, r[0].fileid);
    EXPECT_EQ("x.wad", r[0].name);
    EXPECT_EQ(1, r[1].fileid);
    EXPECT_EQ("y.wad", r[1].name);          // path stripped (d_netfil.c:437)
}

TEST(NetFile, RequestDecodeIsBoundsChecked)
{
    using namespace netfile;
    std::vector<Request> r;
    uint8_t noterm[] = {0, 'a', 'b'};                 // no 0 terminator
    EXPECT_FALSE(DecodeRequests(noterm, sizeof(noterm), r));
    uint8_t noend[] = {0, 'a', 0};                    // no end marker
    EXPECT_FALSE(DecodeRequests(noend, sizeof(noend), r));
    uint8_t evil[] = {0, '.', '.', '/', 'a', 0, 0xFF};
    ASSERT_TRUE(DecodeRequests(evil, sizeof(evil), r));
    EXPECT_EQ("a", r[0].name);
    EXPECT_FALSE(DecodeRequests(evil, 0, r));
}

TEST(NetFile, RequestEncodeSplitsOnPacketLimit)
{
    using namespace netfile;
    std::vector<std::string> n;
    for (int i = 0; i < 20; i++)
        n.push_back(std::string(30, 'a' + i) + ".wad");  // 34+1 each
    std::vector<bool> w(20, true);
    size_t next = 0;
    int packets = 0;
    uint8_t buf[MAX_NETBYTE_LEN];
    size_t seen = 0;
    while (next < n.size())
    {
        size_t len = EncodeRequests(n, w, &next, buf, sizeof(buf));
        EXPECT_LE(len, (size_t)MAX_NETBYTE_LEN + 1);
        std::vector<Request> r;
        ASSERT_TRUE(DecodeRequests(buf, len, r));
        EXPECT_FALSE(r.empty());
        seen += r.size();
        packets++;
    }
    EXPECT_EQ(20u, seen);
    EXPECT_GT(packets, 1);
}

TEST(NetFile, FragmentRoundtrip)
{
    using namespace netfile;
    uint8_t data[5] = {1, 2, 3, 4, 5}, buf[64];
    size_t len = EncodeFragment(7, 1000, true, data, 5, buf, sizeof(buf));
    ASSERT_EQ(FRAGMENT_HEADER + 5u, len);
    EXPECT_EQ(0x80, buf[4] & 0x80);                    // end flag in position (d_netfil.c:876)
    Fragment f;
    ASSERT_TRUE(DecodeFragment(buf, len, f));
    EXPECT_EQ(7, f.fileid);
    EXPECT_EQ(1000u, f.position);
    EXPECT_TRUE(f.last);
    EXPECT_EQ(5, f.size);
    EXPECT_EQ(0, memcmp(f.data, data, 5));
    EXPECT_FALSE(DecodeFragment(buf, len - 1, f));     // size beyond packet
    EXPECT_FALSE(DecodeFragment(buf, 3, f));
    EXPECT_EQ(0u, EncodeFragment(1, 0x80000000u, false, data, 5, buf, sizeof(buf)));
    EXPECT_EQ(0u, EncodeFragment(1, 0, false, data, 5, buf, 8));
}

TEST(NetFile, ReceiverCompletesOnLastFragment)
{
    using namespace netfile;
    Receiver r;
    uint8_t d[10] = {};
    bool done;
    Fragment a = {0, 0, false, 10, d}, b = {0, 10, false, 10, d}, c = {0, 20, true, 5, d};
    ASSERT_TRUE(r.Add(a, &done));
    EXPECT_FALSE(done);
    ASSERT_TRUE(r.Add(c, &done));                      // end seen first: total known, 10 bytes missing
    EXPECT_FALSE(done);
    EXPECT_EQ(25u, r.totalsize);
    ASSERT_TRUE(r.Add(b, &done));
    EXPECT_TRUE(done);
}

TEST(NetFile, ReceiverRejectsOversizeAndContradiction)
{
    using namespace netfile;
    uint8_t d[10] = {};
    bool done;
    Receiver small(100);
    Fragment big = {0, 95, false, 10, d};
    EXPECT_FALSE(small.Add(big, &done));               // beyond the size limit
    Fragment wrap = {0, 0xFFFFFFF0u & ~FRAGMENT_END, false, 10, d};
    EXPECT_FALSE(Receiver().Add(wrap, &done));
    Receiver r;
    Fragment e = {0, 0, true, 10, d}, over = {0, 10, false, 10, d};
    ASSERT_TRUE(r.Add(e, &done));
    EXPECT_TRUE(done);
    EXPECT_FALSE(r.Add(over, &done));                  // past the declared end
    Fragment e2 = {0, 5, true, 10, d};
    EXPECT_FALSE(r.Add(e2, &done));                    // different total
}


TEST(NetFile, WholeFileThroughFragmentCodec)
{
    using namespace netfile;
    // what NetFile_ServerTick sends (1000 byte pieces, end flag on the last) and
    // what NetFile_ClientFragment accepts, with the pieces delivered in reverse order
    std::vector<uint8_t> file(4321), out(4321);
    for (size_t i = 0; i < file.size(); i++)
        file[i] = (uint8_t)(i * 7);
    std::vector<std::vector<uint8_t> > pkts;
    for (uint32_t pos = 0; pos < file.size(); pos += 1000)
    {
        uint16_t n = std::min<size_t>(1000, file.size() - pos);
        std::vector<uint8_t> b(FRAGMENT_HEADER + 1000);
        size_t len = EncodeFragment(3, pos, pos + n >= file.size(), &file[pos], n, &b[0], b.size());
        ASSERT_GT(len, 0u);
        b.resize(len);
        pkts.push_back(b);
    }
    Receiver r;
    bool done = false;
    for (size_t i = pkts.size(); i-- > 0;)
    {
        Fragment f;
        ASSERT_TRUE(DecodeFragment(&pkts[i][0], pkts[i].size(), f));
        EXPECT_EQ(3, f.fileid);
        ASSERT_TRUE(r.Add(f, &done));
        memcpy(&out[f.position], f.data, f.size);
    }
    EXPECT_TRUE(done);
    EXPECT_EQ(file, out);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
