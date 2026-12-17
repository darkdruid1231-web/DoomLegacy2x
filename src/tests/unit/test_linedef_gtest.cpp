//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by Doom Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Linedef conversion against Doom Legacy 1.48.18.
///
/// Every expectation is the behaviour of P_CrossSpecialLine, P_UseSpecialLine,
/// P_ShootSpecialLine and P_SpawnSpecials in that build. The XDOOM lump is the
/// real table from legacy.wad. ConvertLineDef is the function maps run.

#include "g_game.h"
#include "p_setup.h"
#include "p_spec.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <vector>

GameInfo::GameInfo()
{
}
GameInfo::~GameInfo()
{
}
GameInfo game;

xtable_t *linedef_xtable = NULL;
int linedef_xtable_size = 0;

namespace
{

int Spac(const line_t &ld)
{
    return GET_SPAC(ld.flags);
}

bool Repeat(const line_t &ld)
{
    return (ld.flags & ML_REPEAT_SPECIAL) != 0;
}

bool Monster(const line_t &ld)
{
    return (ld.flags & ML_MONSTERS_CAN_ACTIVATE) != 0;
}

line_t Convert(int special, int flags = 0)
{
    line_t ld = {};
    ld.special = static_cast<short>(special);
    ld.flags = static_cast<short>(flags);
    ConvertLineDef(&ld);
    return ld;
}

// Specials ExecuteLineSpecial or SpawnLineSpecials actually run, plus 0
// (the line does nothing) and the Legacy extension 150.
bool Handled(int special)
{
    switch (special)
    {
    case 0:
    case 10:
    case 11:
    case 12:
    case 13:
    case 20:
    case 21:
    case 22:
    case 23:
    case 24:
    case 25:
    case 28:
    case 35:
    case 44:
    case 60:
    case 61:
    case 62:
    case 70:
    case 74:
    case 100:
    case 101:
    case 112:
    case 150:
    case 200:
    case 201:
    case 202:
    case 205:
    case 210:
    case 211:
    case 217:
    case 218:
    case 219:
    case 220:
    case 222:
    case 223:
    case 224:
    case 225:
    case 227:
    case 228:
    case 230:
    case 231:
    case 232:
    case 233:
    case 234:
    case 245:
    case 246:
    case 247:
    case 250:
    case 1024:
    case 1025:
    case 1026:
        return true;
    default:
        return false;
    }
}

class Xdoom : public ::testing::Test
{
  protected:
    static void SetUpTestSuite()
    {
        FILE *f = std::fopen(XDOOM_LMP, "rb");
        ASSERT_NE(f, nullptr) << XDOOM_LMP;
        std::fseek(f, 0, SEEK_END);
        long n = std::ftell(f);
        std::rewind(f);
        ASSERT_EQ(n, 270 * 7);
        bytes.resize(static_cast<size_t>(n));
        ASSERT_EQ(std::fread(bytes.data(), 1, bytes.size(), f), bytes.size());
        std::fclose(f);
        linedef_xtable = reinterpret_cast<xtable_t *>(bytes.data());
        linedef_xtable_size = 270;
        game.mode = gm_doom2;
    }

    static std::vector<unsigned char> bytes;
};

std::vector<unsigned char> Xdoom::bytes;

TEST_F(Xdoom, EveryDoomNumberLandsOnAHandledSpecial)
{
    for (int s = 0; s <= 306; s++)
    {
        line_t ld = Convert(s);
        EXPECT_TRUE(Handled(ld.special)) << "doom " << s << " -> " << ld.special;
    }
    for (int s = 1024; s <= 1026; s++)
    {
        line_t ld = Convert(s);
        EXPECT_EQ(s, ld.special);
    }
}

TEST_F(Xdoom, NonZeroXdoomTargetsStayHandled)
{
    ASSERT_EQ(linedef_xtable_size, 270);
    for (int s = 0; s < 270; s++)
    {
        if (!linedef_xtable[s].type)
            continue;
        line_t ld = Convert(s);
        EXPECT_TRUE(Handled(ld.special)) << "doom " << s << " xdoom type "
                                         << int(linedef_xtable[s].type) << " -> " << ld.special;
    }
}

TEST_F(Xdoom, FraggleScript272To279)
{
    struct Row
    {
        int doom;
        int onesided;
        int spac;
        bool repeat;
    };
    const Row rows[] = {
        {272, 0, SPAC_CROSS, true},  {273, 1, SPAC_CROSS, true},
        {274, 0, SPAC_CROSS, false}, {275, 1, SPAC_CROSS, false},
        {276, 0, SPAC_USE, true},    {277, 0, SPAC_USE, false},
        {278, 0, SPAC_IMPACT, true}, {279, 0, SPAC_IMPACT, false},
    };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
    {
        line_t ld = Convert(rows[i].doom);
        EXPECT_EQ(LINE_LEGACY_EXT, ld.special) << rows[i].doom;
        EXPECT_EQ(LINE_LEGACY_FS, ld.args[0]) << rows[i].doom;
        EXPECT_EQ(rows[i].onesided, ld.args[1]) << rows[i].doom;
        EXPECT_EQ(rows[i].spac, Spac(ld)) << rows[i].doom;
        EXPECT_EQ(rows[i].repeat, Repeat(ld)) << rows[i].doom;
        EXPECT_FALSE(Monster(ld)) << rows[i].doom;
    }

    line_t all = Convert(272, ML_ALLTRIGGER);
    EXPECT_TRUE(Monster(all));
    EXPECT_EQ(SPAC_CROSS, Spac(all));
}

TEST_F(Xdoom, MbfSkyAndUnusedNumbersAreInert)
{
    // 1.48.18 has no sky-transfer case. 272 is a script trigger, handled above.
    // 270 and 296-299 are unused. 284-288 are translucency tables (the renderer
    // reads doomspecial). 292-295 are vertical wind and current, which the
    // thinker does not apply.
    const int inert[] = {270, 271, 284, 285, 286, 287, 288, 292, 293, 294, 295,
                          296, 297, 298, 299};
    for (size_t i = 0; i < sizeof(inert) / sizeof(inert[0]); i++)
    {
        line_t ld = Convert(inert[i]);
        EXPECT_EQ(0, ld.special) << inert[i];
        EXPECT_EQ(inert[i], ld.doomspecial) << inert[i];
    }
}

TEST_F(Xdoom, BoomLightsFrictionWindAndPush)
{
    EXPECT_EQ(210, Convert(213).special); // floor light
    EXPECT_EQ(211, Convert(261).special); // ceiling light
    EXPECT_EQ(219, Convert(223).special); // friction, not Scroll_Floor
    EXPECT_EQ(218, Convert(224).special); // wind, not Scroll_Ceiling
    EXPECT_EQ(220, Convert(225).special); // current, not texture offsets
    EXPECT_EQ(227, Convert(226).special); // point push
}

TEST_F(Xdoom, BoomScrollers)
{
    // control: 4 line vector, 5 displacement, 6 accelerative.
    // carry: 0 floor, 1 objects, 2 both.
    struct Row
    {
        int doom;
        int special;
        int a1;
        int a2;
    };
    const Row rows[] = {
        {250, 224, 4, 0}, {245, 224, 5, 0}, {214, 224, 6, 0}, {251, 223, 4, 0},
        {246, 223, 5, 0}, {215, 223, 6, 0}, {252, 223, 4, 1}, {247, 223, 5, 1},
        {216, 223, 6, 1}, {253, 223, 4, 2}, {248, 223, 5, 2}, {217, 223, 6, 2},
        {254, 222, 0, 0}, {249, 222, 1, 0}, {218, 222, 2, 0}, {255, 225, 0, 0},
    };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
    {
        line_t ld = Convert(rows[i].doom);
        EXPECT_EQ(rows[i].special, ld.special) << rows[i].doom;
        EXPECT_EQ(rows[i].a1, ld.args[1]) << rows[i].doom;
        EXPECT_EQ(rows[i].a2, ld.args[2]) << rows[i].doom;
    }

    line_t left = Convert(48);
    line_t right = Convert(85);
    EXPECT_EQ(100, left.special);
    EXPECT_EQ(101, right.special);
    EXPECT_EQ(64, left.args[0]);
    EXPECT_EQ(64, right.args[0]);
}

TEST_F(Xdoom, LegacyExtensionAndInstantMovers)
{
    EXPECT_EQ(LINE_LEGACY_EXT, Convert(242).special);
    EXPECT_EQ(LINE_LEGACY_EXOTIC_TEXTURE, Convert(242).args[0]);
    EXPECT_EQ(1, Convert(242).args[1]);
    EXPECT_EQ(2, Convert(260).args[1]);
    EXPECT_EQ(3, Convert(280).args[1]);
    EXPECT_EQ(4, Convert(282).args[1]);
    EXPECT_EQ(LINE_LEGACY_RENDERER, Convert(283).args[0]);

    const int floors[] = {281, 289, 300, 301, 302, 303, 304, 305, 306};
    for (size_t i = 0; i < sizeof(floors) / sizeof(floors[0]); i++)
    {
        line_t ld = Convert(floors[i]);
        EXPECT_EQ(LINE_LEGACY_EXT, ld.special) << floors[i];
        EXPECT_EQ(LINE_LEGACY_FAKEFLOOR, ld.args[0]) << floors[i];
        EXPECT_EQ(floors[i] - 281, ld.args[1]) << floors[i];
    }

    line_t down = Convert(290);
    line_t up = Convert(291);
    EXPECT_EQ(LINE_LEGACY_MISC, down.args[0]);
    EXPECT_EQ(0, down.args[1]);
    EXPECT_EQ(LINE_LEGACY_MISC, up.args[0]);
    EXPECT_EQ(1, up.args[1]);
}

TEST_F(Xdoom, MonsterActivationAndSpeeds)
{
    const int monsters[] = {1, 4, 10, 32, 33, 34, 39, 88, 97, 125, 126, 207, 208,
                            243, 244, 262, 263, 264, 265, 266, 267, 268, 269};
    for (size_t i = 0; i < sizeof(monsters) / sizeof(monsters[0]); i++)
        EXPECT_TRUE(Monster(Convert(monsters[i]))) << monsters[i];

    // Retriggerable lifts are PLATSPEED*4, blazing ones *8, raise-to-nearest /2.
    EXPECT_EQ(32, Convert(10).args[1]);
    EXPECT_EQ(32, Convert(88).args[1]);
    EXPECT_EQ(64, Convert(121).args[1]);
    EXPECT_EQ(4, Convert(22).args[1]);
    EXPECT_EQ(8, Convert(36).args[2]);
    EXPECT_EQ(8, Convert(98).args[2]);

    // Raise-by-value-and-change is also PLATSPEED/2. Height byte stays 3 or 4.
    EXPECT_EQ(230, Convert(14).special);
    EXPECT_EQ(4, Convert(14).args[1]);
    EXPECT_EQ(4, Convert(14).args[2]); // 32 units
    EXPECT_EQ(3, Convert(15).args[2]); // 24 units
    EXPECT_EQ(4, Convert(143).args[1]);

    // Fast crush is CEILSPEED*2, damage 10, and does not crawl when blocked.
    line_t fast = Convert(6);
    EXPECT_EQ(205, fast.special);
    EXPECT_EQ(16, fast.args[1]);
    EXPECT_EQ(16, fast.args[2]);
    EXPECT_EQ(2, fast.args[3]);
    EXPECT_EQ(10, fast.args[4]);
    EXPECT_EQ(10, Convert(25).args[4]);
    EXPECT_EQ(1, Convert(141).args[3]); // silent
    EXPECT_EQ(10, Convert(141).args[4]);

    // Turbo stairs: speed 4, step 16.
    line_t stair = Convert(100);
    EXPECT_EQ(217, stair.special);
    EXPECT_EQ(32, stair.args[1]);
    EXPECT_EQ(16, stair.args[2]);
    EXPECT_EQ(32, Convert(259).args[1]);
    EXPECT_EQ(16, Convert(259).args[2]);

    // Slow stairs stay at speed byte 2 (FLOORSPEED/4) and step 8.
    EXPECT_EQ(2, Convert(8).args[1]);
    EXPECT_EQ(8, Convert(8).args[2]);
}

TEST_F(Xdoom, TeleportPacking)
{
    // 39 is an ordinary thing teleport. 125 is monster-only. 243 is line-to-line.
    // 262 flips. 207 is the silent relative teleport.
    int type = 0, flags = 0;
    UnpackDoomTeleport(Convert(39).args[1], type, flags);
    EXPECT_EQ(TP_toThingInSector, type);
    EXPECT_EQ(0, flags);

    UnpackDoomTeleport(Convert(125).args[1], type, flags);
    EXPECT_EQ(TP_toThingInSector, type);
    EXPECT_EQ(TP_noplayer, flags);

    UnpackDoomTeleport(Convert(243).args[1], type, flags);
    EXPECT_EQ(TP_toLine, type);
    EXPECT_EQ(0, flags);

    UnpackDoomTeleport(Convert(262).args[1], type, flags);
    EXPECT_EQ(TP_toLine, type);
    EXPECT_EQ(TP_flip, flags);

    UnpackDoomTeleport(Convert(266).args[1], type, flags);
    EXPECT_EQ(TP_toLine, type);
    EXPECT_EQ(TP_noplayer, flags);

    UnpackDoomTeleport(Convert(207).args[1], type, flags);
    EXPECT_EQ(TP_toThingInSector, type);
    EXPECT_EQ(TP_silent | TP_reldir, flags);

    UnpackDoomTeleport(Convert(268).args[1], type, flags);
    EXPECT_EQ(TP_toThingInSector, type);
    EXPECT_NE(0, flags & TP_noplayer);
}

TEST_F(Xdoom, HereticDoesNotRewriteDoomBoomNumbers)
{
    game.mode = gm_heretic;
    // The zero XDOOM slot stays 223. Doom mode turns that into friction.
    EXPECT_EQ(223, Convert(223).special);
    EXPECT_EQ(272, Convert(272).special);
    game.mode = gm_doom2;
    EXPECT_EQ(219, Convert(223).special);
    EXPECT_EQ(LINE_LEGACY_EXT, Convert(272).special);
}

TEST(TeleportUnpack, BitLayout)
{
    int type = -1, flags = -1;
    UnpackDoomTeleport(38, type, flags); // monster-only reversed line teleport
    EXPECT_EQ(TP_toLine, type);
    EXPECT_EQ(TP_noplayer | TP_flip, flags);
}

} // namespace

int main(int argc, char **argv)
{
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
