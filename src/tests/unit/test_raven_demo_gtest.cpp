// Heretic and Hexen demos (the DEMO1..DEMO3 lumps of their IWADs).  The layout is the original
// engine's G_DoPlayDemo / G_ReadDemoTiccmd (heretic g_game.c, hexen g_game.c):
//   Heretic: skill, episode, map, 4 x playeringame
//   Hexen:   skill, episode, map, 8 x (playeringame, class)
//   tic:     forwardmove, sidemove, angleturn >> 8, buttons, lookfly, arti      (6 bytes)
//   end:     0x80
// The header bytes of the three Hexen demos below are the real ones; the tic stream of each demo
// is exactly 6 * n + 1 bytes long.
#include <gtest/gtest.h>

#include "demo_format.h"
#include "d_items.h"
#include "d_ticcmd.h"
#include "g_pawn.h"
#include "g_game.h"
#include "m_random.h"

TEST(RavenDemo, HexenHeaderHasEightPlayerFlagClassPairs)
{
    // DEMO2: skill 2, map 4, one player, a mage (class 2)
    uint8_t d[19 + 1] = {2, 1, 4, 1, 2};
    d[19] = 0x80;
    demofmt::DemoHeader h;
    ASSERT_EQ(19u, demofmt::ReadRavenHeader(d, sizeof(d), true, h));
    EXPECT_EQ(demofmt::DEMO_FORMAT_RAVEN, h.format);
    EXPECT_EQ(2, h.skill);
    EXPECT_EQ(1, h.episode);
    EXPECT_EQ(4, h.map);
    EXPECT_TRUE(h.player_in_game[0]);
    EXPECT_EQ(2, h.player_class[0]);
    EXPECT_FALSE(h.player_in_game[1]);
    EXPECT_FALSE(h.multiplayer);
}

TEST(RavenDemo, HexenDemoOneIsAFighterOnMapOne)
{
    uint8_t d[19] = {2, 1, 1, 1, 0}; // class 0 = fighter
    demofmt::DemoHeader h;
    ASSERT_EQ(19u, demofmt::ReadRavenHeader(d, sizeof(d), true, h));
    EXPECT_EQ(1, h.map);
    EXPECT_EQ(0, h.player_class[0]);
}

TEST(RavenDemo, HereticHeaderHasFourPlayerFlags)
{
    const uint8_t d[] = {1, 2, 3, 1, 0, 0, 0, 0xAA};
    demofmt::DemoHeader h;
    ASSERT_EQ(7u, demofmt::ReadRavenHeader(d, sizeof(d), false, h));
    EXPECT_EQ(1, h.skill);
    EXPECT_EQ(2, h.episode);
    EXPECT_EQ(3, h.map);
    EXPECT_TRUE(h.player_in_game[0]);
    EXPECT_FALSE(h.player_in_game[1]);
}

TEST(RavenDemo, RejectsShortAndNonsenseHeaders)
{
    uint8_t d[19] = {2, 1, 1, 1, 0};
    demofmt::DemoHeader h;
    EXPECT_EQ(0u, demofmt::ReadRavenHeader(d, 18, true, h));  // truncated
    EXPECT_EQ(0u, demofmt::ReadRavenHeader(d, 6, false, h));
    d[0] = 109;                                                // a Doom demo version, not a skill
    EXPECT_EQ(0u, demofmt::ReadRavenHeader(d, sizeof(d), true, h));
    d[0] = 144;                                                // a Doom Legacy demo
    EXPECT_EQ(0u, demofmt::ReadRavenHeader(d, sizeof(d), true, h));
    d[0] = 2;
    d[2] = 0;                                                  // there is no map 0
    EXPECT_EQ(0u, demofmt::ReadRavenHeader(d, sizeof(d), true, h));
}

TEST(RavenDemo, TicsAreSixBytesWithTurnInTheHighByte)
{
    // fighter running, turning, attacking, jumping (arti 0x80)
    const uint8_t t[] = {0x3c, 0xE5, 0x02, 0x01, 0x21, 0x8A};
    demofmt::DemoCmd c;
    ASSERT_EQ(6, demofmt::ReadRavenTic(t, sizeof(t), c));
    EXPECT_EQ(60, c.forward);
    EXPECT_EQ(-27, c.side);
    EXPECT_EQ(int16_t(0x0200), c.angle);
    EXPECT_EQ(1, c.buttons);
    EXPECT_EQ(0x21, c.lookfly);
    EXPECT_EQ(0x8A, c.arti);
    const uint8_t m[] = {0x80};
    EXPECT_EQ(0, demofmt::ReadRavenTic(m, 1, c));        // DEMOMARKER
    EXPECT_EQ(-1, demofmt::ReadRavenTic(t, 5, c));       // truncated
}

TEST(RavenDemo, LookAndFlyAreSignedNibbles)
{
    EXPECT_EQ(0, demofmt::RavenLook(0x00));
    EXPECT_EQ(3, demofmt::RavenLook(0x03));
    EXPECT_EQ(-1, demofmt::RavenLook(0x0F));
    EXPECT_EQ(-2, demofmt::RavenLook(0x0E));
    EXPECT_EQ(-8, demofmt::RavenLook(0x08)); // TOCENTER
    EXPECT_EQ(1, demofmt::RavenFly(0x10));
    EXPECT_EQ(-1, demofmt::RavenFly(0xF0));
    EXPECT_EQ(-8, demofmt::RavenFly(0x80));  // stop flying
    EXPECT_EQ(0, demofmt::RavenFly(0x0F));   // the look nibble does not leak
}

//==========================================================================
//  demo cmd -> 2x ticcmd
//==========================================================================

namespace
{
demofmt::DemoCmd Cmd(int fwd, int side = 0, int buttons = 0, int lookfly = 0, int arti = 0)
{
    demofmt::DemoCmd c;
    c.forward = fwd;
    c.side = side;
    c.buttons = buttons;
    c.lookfly = lookfly;
    c.arti = arti;
    return c;
}
} // namespace

TEST(RavenDemo, RunningIsFullSpeedForEveryHexenClass)
{
    // the demo gives the original engine's forwardmove: fighter 60, cleric 50, mage 45 run
    RavenDemoState st;
    ticcmd_t c;
    RavenDemoToTiccmd(Cmd(60), gm_hexen, 0, st, 0, c);
    EXPECT_EQ(100, c.forward);
    RavenDemoToTiccmd(Cmd(50), gm_hexen, 1, st, 0, c);
    EXPECT_EQ(100, c.forward);
    RavenDemoToTiccmd(Cmd(45), gm_hexen, 2, st, 0, c);
    EXPECT_EQ(100, c.forward);
    RavenDemoToTiccmd(Cmd(-45), gm_hexen, 2, st, 0, c);
    EXPECT_EQ(-100, c.forward);
    RavenDemoToTiccmd(Cmd(30), gm_hexen, 0, st, 0, c); // half of a fighter's run
    EXPECT_EQ(50, c.forward);
}

TEST(RavenDemo, SideStepsScaleByClass)
{
    RavenDemoState st;
    ticcmd_t c;
    // hexen P_MovePlayer thrusts sidemove * 2048 like forwardmove, so a side step is scaled by the
    // same run value as walking forward (60 / 50 / 45), not by its own.  The strafe-run values the
    // IWAD demos use are fighter 59, cleric 40, mage 37.
    RavenDemoToTiccmd(Cmd(0, 59), gm_hexen, 0, st, 0, c);
    EXPECT_EQ(98, c.side); // 59 / 60
    RavenDemoToTiccmd(Cmd(0, -40), gm_hexen, 1, st, 0, c);
    EXPECT_EQ(-80, c.side); // 40 / 50
    RavenDemoToTiccmd(Cmd(0, -37), gm_hexen, 2, st, 0, c);
    EXPECT_EQ(-82, c.side); // 37 / 45
}

TEST(RavenDemo, HexenRunThrustIsTwentyFourtyEightPerCmdUnit)
{
    // hexen P_MovePlayer: P_Thrust(forwardmove * 2048); a full run is the class' MaxPlayerMove
    EXPECT_FLOAT_EQ(60 * 2048 / 65536.0f, HexenRunThrust(PCLASS_FIGHTER)); // 1.875
    EXPECT_FLOAT_EQ(50 * 2048 / 65536.0f, HexenRunThrust(PCLASS_CLERIC));
    EXPECT_FLOAT_EQ(45 * 2048 / 65536.0f, HexenRunThrust(PCLASS_MAGE));
    EXPECT_FLOAT_EQ(49 * 2048 / 65536.0f, HexenRunThrust(PCLASS_PIG));
    // Heretic has no class: its run is 50, like Doom's
    EXPECT_FLOAT_EQ(50 * 2048 / 65536.0f, HexenRunThrust(PCLASS_NONE));
}

TEST(RavenDemo, DemoThrustIsExactNotRoundedToACmdUnit)
{
    // a mage strafing at 37 is 82.2 cmd units: rounded to 82 it would be 0.27% short of vanilla's 37*2048
    EXPECT_FLOAT_EQ(37 / 32.0f, HexenThrust(82, PCLASS_MAGE, 37));
    EXPECT_FLOAT_EQ(-37 / 32.0f, HexenThrust(-82, PCLASS_MAGE, -37));
    // without a recorded value the cmd decides, 100 being the class' full run
    EXPECT_FLOAT_EQ(1.875f, HexenThrust(100, PCLASS_FIGHTER, 0));
    EXPECT_FLOAT_EQ(0.9375f, HexenThrust(50, PCLASS_FIGHTER, 0));
}

TEST(RavenDemo, HexenAirborneThrustIsOneTwoFiftySixth)
{
    // hexen P_MovePlayer: off the ground a move key only gives FRACUNIT >> 8, whatever its size or sign
    EXPECT_FLOAT_EQ(1 / 256.0f, HexenThrust(100, PCLASS_FIGHTER, 0, false));
    EXPECT_FLOAT_EQ(1 / 256.0f, HexenThrust(-82, PCLASS_MAGE, -37, false));
    EXPECT_FLOAT_EQ(1.875f, HexenThrust(100, PCLASS_FIGHTER, 0, true));
}

TEST(RavenDemo, HereticMovesLikeDoom)
{
    // heretic forwardmove 0x32 (50) is a run, 2x wants twice the 1x units like for Doom
    RavenDemoState st;
    ticcmd_t c;
    RavenDemoToTiccmd(Cmd(50), gm_heretic, 0, st, 0, c);
    EXPECT_EQ(100, c.forward);
}

TEST(RavenDemo, TurnIsADeltaOnTheFacing)
{
    RavenDemoState st;
    ticcmd_t c;
    demofmt::DemoCmd d = Cmd(0);
    d.angle = 0x0200;
    RavenDemoToTiccmd(d, gm_hexen, 0, st, 0x1000, c);
    EXPECT_EQ(0x1200, c.yaw);
}

TEST(RavenDemo, AttackUseAndJump)
{
    RavenDemoState st;
    ticcmd_t c;
    RavenDemoToTiccmd(Cmd(0, 0, 1), gm_hexen, 0, st, 0, c);
    EXPECT_TRUE(c.buttons & ticcmd_t::BT_ATTACK);
    EXPECT_FALSE(c.buttons & ticcmd_t::BT_USE);
    RavenDemoToTiccmd(Cmd(0, 0, 2), gm_hexen, 0, st, 0, c);
    EXPECT_TRUE(c.buttons & ticcmd_t::BT_USE);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 0x80), gm_hexen, 0, st, 0, c); // AFLAG_JUMP
    EXPECT_TRUE(c.buttons & ticcmd_t::BT_JUMP);
    EXPECT_EQ(0, c.item);
}

TEST(RavenDemo, FlyUpAndDown)
{
    RavenDemoState st;
    ticcmd_t c;
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0x30), gm_hexen, 0, st, 0, c);
    EXPECT_TRUE(c.buttons & ticcmd_t::BT_JUMP);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0xE0), gm_hexen, 0, st, 0, c);
    EXPECT_TRUE(c.buttons & ticcmd_t::BT_FLYDOWN);
}

TEST(RavenDemo, HexenArtifactsMapToTwoXItems)
    // ticcmd item is the artifact type + 1: PlayerPawn::Think uses UseArtifact(item - 1)
{
    // the three artifacts the IWAD demos use, and the puzzle range
    RavenDemoState st;
    ticcmd_t c;
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 10), gm_hexen, 0, st, 0, c);
    EXPECT_EQ(arti_poisonbag + 1, c.item);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 2), gm_hexen, 2, st, 0, c);
    EXPECT_EQ(arti_health + 1, c.item);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 9), gm_hexen, 1, st, 0, c);
    EXPECT_EQ(arti_blastradius + 1, c.item);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 15), gm_hexen, 1, st, 0, c);
    EXPECT_EQ(arti_teleport + 1, c.item);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 16), gm_hexen, 1, st, 0, c);
    EXPECT_EQ(arti_puzzskull + 1, c.item);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 32), gm_hexen, 1, st, 0, c);
    EXPECT_EQ(arti_puzzgear4 + 1, c.item);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 0x40 | 10), gm_hexen, 0, st, 0, c); // AFLAG_SUICIDE is not an item
    EXPECT_EQ(0, c.item);
}

TEST(RavenDemo, HereticArtifactsKeepTheirOrder)
{
    RavenDemoState st;
    ticcmd_t c;
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 3), gm_heretic, 0, st, 0, c);
    EXPECT_EQ(arti_health + 1, c.item);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0, 10), gm_heretic, 0, st, 0, c);
    EXPECT_EQ(arti_teleport + 1, c.item);
}

TEST(RavenDemo, HexenWeaponSlotsFollowTheClass)
{
    // BT_CHANGE | slot << 3; a 2x weapon change is (weapon + 1) << 4
    RavenDemoState st;
    ticcmd_t c;
    RavenDemoToTiccmd(Cmd(0, 0, 4 | (2 << 3)), gm_hexen, 0, st, 0, c);
    EXPECT_EQ((wp_hammer_of_retribution + 1) << ticcmd_t::WEAPONSHIFT, c.buttons & ticcmd_t::WEAPONMASK);
    RavenDemoToTiccmd(Cmd(0, 0, 4 | (1 << 3)), gm_hexen, 1, st, 0, c);
    EXPECT_EQ((wp_serpent_staff + 1) << ticcmd_t::WEAPONSHIFT, c.buttons & ticcmd_t::WEAPONMASK);
    RavenDemoToTiccmd(Cmd(0, 0, 4 | (3 << 3)), gm_hexen, 2, st, 0, c);
    EXPECT_EQ((wp_bloodscourge + 1) << ticcmd_t::WEAPONSHIFT, c.buttons & ticcmd_t::WEAPONMASK);
    RavenDemoToTiccmd(Cmd(0, 0, 4 | (0 << 3)), gm_hexen, 0, st, 0, c);
    EXPECT_EQ((wp_fpunch + 1) << ticcmd_t::WEAPONSHIFT, c.buttons & ticcmd_t::WEAPONMASK);
    RavenDemoToTiccmd(Cmd(0, 0, 1), gm_hexen, 0, st, 0, c); // no BT_CHANGE: no change
    EXPECT_EQ(0, c.buttons & ticcmd_t::WEAPONMASK);
}

TEST(RavenDemo, HereticWeaponNumbers)
{
    RavenDemoState st;
    ticcmd_t c;
    // heretic: staff, goldwand, crossbow, blaster, skullrod, phoenixrod, mace, gauntlets, beak
    RavenDemoToTiccmd(Cmd(0, 0, 4 | (3 << 3)), gm_heretic, 0, st, 0, c);
    EXPECT_EQ((wp_blaster + 1) << ticcmd_t::WEAPONSHIFT, c.buttons & ticcmd_t::WEAPONMASK);
    RavenDemoToTiccmd(Cmd(0, 0, 4 | (4 << 3)), gm_heretic, 0, st, 0, c);
    EXPECT_EQ((wp_skullrod + 1) << ticcmd_t::WEAPONSHIFT, c.buttons & ticcmd_t::WEAPONMASK);
    RavenDemoToTiccmd(Cmd(0, 0, 4 | (7 << 3)), gm_heretic, 0, st, 0, c);
    EXPECT_EQ((wp_gauntlets + 1) << ticcmd_t::WEAPONSHIFT, c.buttons & ticcmd_t::WEAPONMASK);
}

TEST(RavenDemo, LookAccumulatesAndCentres)
{
    // hexen P_PlayerThink: lookdir += 5 * look, refused past +90 and -110; TOCENTER (-8) centres the view
    RavenDemoState st;
    ticcmd_t c;
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0x02), gm_hexen, 0, st, 0, c);
    EXPECT_EQ(10, st.lookdir);
    EXPECT_GT(c.pitch, 0);                    // looking up
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0x0F), gm_hexen, 0, st, 0, c);
    EXPECT_EQ(5, st.lookdir);
    for (int i = 0; i < 40; i++)
        RavenDemoToTiccmd(Cmd(0, 0, 0, 0x07), gm_hexen, 0, st, 0, c);
    EXPECT_EQ(75, st.lookdir) << "a step that would pass +90 is not taken (it does not stop at the limit)";
    for (int i = 0; i < 10; i++)
        RavenDemoToTiccmd(Cmd(0, 0, 0, 0x01), gm_hexen, 0, st, 0, c);
    EXPECT_EQ(90, st.lookdir);
    for (int i = 0; i < 40; i++)
        RavenDemoToTiccmd(Cmd(0, 0, 0, 0x09), gm_hexen, 0, st, 0, c); // -7
    EXPECT_EQ(-85, st.lookdir);
    for (int i = 0; i < 10; i++)
        RavenDemoToTiccmd(Cmd(0, 0, 0, 0x0F), gm_hexen, 0, st, 0, c); // -1
    EXPECT_EQ(-110, st.lookdir);
    RavenDemoToTiccmd(Cmd(0, 0, 0, 0x08), gm_hexen, 0, st, 0, c);
    for (int i = 0; i < 30 && st.lookdir; i++)
        RavenDemoToTiccmd(Cmd(0), gm_hexen, 0, st, 0, c); // the centring goes on without a look nibble
    EXPECT_EQ(0, st.lookdir);
    EXPECT_EQ(0, c.pitch);
}

// Hexen has its own random table (hexen/m_random.c); its demos only stay in step with it
TEST(HexenRandom, UsesTheHexenTable)
{
    M_UseHexenRandomTable();
    P_SetRandIndex(0);
    EXPECT_EQ(1, P_Random());   // rndtable[1]
    EXPECT_EQ(243, P_Random()); // rndtable[2]
    P_SetRandIndex(90);
    EXPECT_EQ(4, P_Random());   // the first animation roll of MAP01 in demo2
    EXPECT_EQ(236, P_Random());
}

TEST(HexenRandom, UnitsHelpersMatchTheFixedPointShifts)
{
    M_UseHexenRandomTable();
    P_SetRandIndex(0);
    // rndtable[1]=1, [2]=243, [3]=19 : (1 - 128) << 12 is -127/16 map units
    EXPECT_FLOAT_EQ(-127.0f / 16.0f, P_RandomUnits(128, 12));
    // 243 << 11 is 243/32
    EXPECT_FLOAT_EQ(243.0f / 32.0f, P_RandomUnits(0, 11));
    P_SetRandIndex(0);
    byte a = P_Random(), b = P_Random(); // rolls 1 and 2
    P_SetRandIndex(0);
    EXPECT_FLOAT_EQ(float((a - b) * 4096) / 65536.0f, P_SubRandomUnits(12));
    EXPECT_EQ(2, P_GetRandIndex()); // exactly two rolls
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
