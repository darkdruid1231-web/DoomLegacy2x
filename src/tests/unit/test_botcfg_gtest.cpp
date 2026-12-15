// Tests for botcfg: 1x b_game.c bot configuration rules.
#include <gtest/gtest.h>
#include <set>
#include "botcfg.h"

using namespace botcfg;

namespace
{
/// Scripted random sources, so that the generation can be followed exactly.
class Scripted : public Sources
{
  public:
    uint8_t idx = 0;
    int e = 0, sys = 0, b_calls = 0;
    uint8_t B() override { b_calls++; return uint8_t(++idx * 37); } // stand-in for the table
    int E() override { return e += 1013; }
    int Sys() override { return sys += 7; }
    uint8_t GetIndex() override { return idx; }
    void SetIndex(uint8_t i) override { idx = i; }
};
} // namespace

TEST(BotSkill, FixedValuesAreTheSkill)
{ // b_game.c:3109 default: 0..5
    for (int m = 0; m <= 5; m++)
        EXPECT_EQ(m, SkillFor(m, 2, 123));
}

TEST(BotSkill, GameMedIsGameSkillAndGameSkillOneHigher)
{ // b_game.c:3101-3108: "bot lower skill levels" / "bot upper skill levels"
    for (int g = 0; g <= 4; g++)
    {
        EXPECT_EQ(g, SkillFor(SKILL_GAMEMED, g, 0));
        EXPECT_EQ(g + 1, SkillFor(SKILL_GAMESKILL, g, 0));
    }
}

TEST(BotSkill, RandomRanges)
{ // b_game.c:3094-3100: randmed 0..gameskill-1, randgame 1..gameskill
    std::set<int> med, game;
    for (unsigned r = 0; r < 200; r++)
    {
        med.insert(SkillFor(SKILL_RANDMED, 3, r));
        game.insert(SkillFor(SKILL_RANDGAME, 3, r));
    }
    EXPECT_EQ((std::set<int>{0, 1, 2}), med);
    EXPECT_EQ((std::set<int>{1, 2, 3}), game);
}

TEST(BotSkill, RandomOnBabySkillDoesNotDivideByZero)
{ // 1x does E_Random() % gameskill with gameskill 0 (b_game.c:3096); 2x guards it
    EXPECT_EQ(0, SkillFor(SKILL_RANDMED, 0, 77));
    EXPECT_EQ(1, SkillFor(SKILL_RANDGAME, 0, 77));
}

TEST(BotSpeed, FixedAndGameRelated)
{ // b_game.c:148-168
    for (int m = 0; m <= 6; m++)
        EXPECT_EQ(m, SpeedIndex(m, 2));
    for (int g = 0; g <= 4; g++)
    {
        EXPECT_EQ(g + 1, SpeedIndex(SPEED_GAMESKILL, g));
        EXPECT_EQ(g, SpeedIndex(SPEED_GAMEMED, g)) << "one step slower, never below 0 (>=1 table)";
        EXPECT_EQ(g + 1, SpeedIndex(SPEED_BOTSKILL, g)) << "temporary value until per bot";
    }
}

TEST(BotSpeed, PerBotSkillSpeed)
{ // b_game.c:2897 bot_botskill_to_speed
    for (int s = 0; s <= 5; s++)
        EXPECT_EQ(s, SpeedIndexForSkill(s));
}

TEST(BotSpeed, Tables)
{ // b_game.c:141-142
    const int frac[7] = {70, 90, 102, 110, 115, 120, 128};
    for (int i = 0; i < 7; i++)
        EXPECT_EQ(frac[i], SpeedFrac(i));
    EXPECT_EQ(35 / 4, RunTics(0, 35));
    EXPECT_EQ(4 * 35, RunTics(1, 35));
    EXPECT_EQ(6 * 35, RunTics(2, 35));
    EXPECT_EQ(12 * 35, RunTics(3, 35));
    EXPECT_EQ(24 * 35, RunTics(4, 35));
    EXPECT_EQ(100 * 35, RunTics(5, 35));
    EXPECT_EQ(128 * 35, RunTics(6, 35));
}

TEST(BotGen, EachModeUsesItsSource)
{ // b_game.c:280-302
    {
        Scripted s;
        EXPECT_EQ(uint32_t(uint8_t(37)), GenRandom(GEN_PLAIN, s, 1000, 5000));
    }
    {
        Scripted s;
        EXPECT_EQ(37u + 1000u, GenRandom(GEN_SEED, s, 1000, 5000));
    }
    {
        Scripted s;
        EXPECT_EQ(1013u + 1000u, GenRandom(GEN_SEED_RANDOM, s, 1000, 5000));
    }
    {
        Scripted s;
        EXPECT_EQ(1013u + 5000u, GenRandom(GEN_CFG_RANDOM, s, 1000, 5000));
    }
    {
        Scripted s;
        EXPECT_EQ(7u, GenRandom(GEN_SYS_RANDOM, s, 1000, 5000));
    }
}

TEST(BotNames, NamesAreUnique)
{ // b_game.c:316-326
    Scripted s;
    Info info[32];
    InitNames(info, 32, GEN_SEED_RANDOM, s, 0, 0);
    std::set<int> seen;
    for (int i = 0; i < 32; i++)
    {
        EXPECT_GE(info[i].name_index, 0);
        EXPECT_LT(info[i].name_index, NUM_NAMES);
        EXPECT_TRUE(seen.insert(info[i].name_index).second) << "duplicate at " << i;
    }
}

TEST(BotNames, ColoursAreUniqueUntilAllUsed)
{ // b_game.c:329-341
    Scripted s;
    Info info[32];
    InitNames(info, 32, GEN_SEED_RANDOM, s, 0, 0);
    for (int block = 0; block + NUM_COLOURS <= 32; block += NUM_COLOURS)
    {
        std::set<int> seen;
        for (int i = block; i < block + NUM_COLOURS; i++)
        {
            EXPECT_GE(info[i].colour, 0);
            EXPECT_LT(info[i].colour, NUM_COLOURS);
            seen.insert(info[i].colour);
        }
        EXPECT_EQ(size_t(NUM_COLOURS), seen.size()) << "block at " << block;
    }
}

namespace
{
/// Every colour draw returns 4, so only the "already used" rule can spread the colours.
class SameColour : public Scripted
{
  public:
    int c = 0;
    int E() override
    {
        int k = c++ % 3;
        return k == 0 ? c / 3 : (k == 1 ? 4 : 0);
    }
};
} // namespace

TEST(BotNames, ColourCollisionMovesToTheNextFreeColour)
{ // b_game.c:333-338: br++ while the colour is taken, reset when all are used
    SameColour s;
    Info info[24];
    InitNames(info, 24, GEN_SEED_RANDOM, s, 0, 0);
    for (int i = 0; i < 11; i++)
        EXPECT_EQ((4 + i) % NUM_COLOURS, info[i].colour) << i;
    // after the 12th check the used set is cleared, and 1x has already stepped past colour 4
    // (b_game.c:337 "br++" happens before "--j < 0"): the second round starts one colour on
    EXPECT_EQ(5, info[11].colour);
    EXPECT_EQ(4, info[12].colour) << "colour 4 is free again after the clear";
    std::set<int> round2;
    for (int i = 11; i < 22; i++)
        round2.insert(info[i].colour);
    EXPECT_EQ(size_t(NUM_COLOURS), round2.size());
}

TEST(BotNames, PlainAndSeedModesAreReproducible)
{ // b_game.c:346: the generator index is restored, so repeated calls give the same bots
    Scripted s;
    Info a[8], b[8];
    InitNames(a, 8, GEN_PLAIN, s, 0, 0);
    InitNames(b, 8, GEN_PLAIN, s, 0, 0);
    for (int i = 0; i < 8; i++)
    {
        EXPECT_EQ(a[i].name_index, b[i].name_index);
        EXPECT_EQ(a[i].colour, b[i].colour);
        EXPECT_EQ(a[i].skinrand, b[i].skinrand);
    }
}

TEST(BotNames, RandomModesDoNotRestoreTheIndex)
{ // mode >= 2 keeps the sources moving: a second call gives other bots
    Scripted s;
    Info a[8], b[8];
    InitNames(a, 8, GEN_SEED_RANDOM, s, 0, 0);
    InitNames(b, 8, GEN_SEED_RANDOM, s, 0, 0);
    bool differs = false;
    for (int i = 0; i < 8; i++)
        differs |= a[i].name_index != b[i].name_index;
    EXPECT_TRUE(differs);
}

TEST(BotNames, SeedChangesTheBots)
{ // botrandseed is the user's way to get other bots (b_game.c:80)
    Scripted s1, s2;
    Info a[8], b[8];
    InitNames(a, 8, GEN_SEED, s1, 0, 0);
    InitNames(b, 8, GEN_SEED, s2, 13, 0);
    bool differs = false;
    for (int i = 0; i < 8; i++)
        differs |= a[i].name_index != b[i].name_index;
    EXPECT_TRUE(differs);
}

TEST(BotSkin, MarineUnlessBotskinAndSkinsExist)
{ // b_game.c:266
    EXPECT_EQ(0, SkinIndex(12345, false, 5));
    EXPECT_EQ(0, SkinIndex(12345, true, 1));
    for (int r = 0; r < 100; r++)
    {
        int k = SkinIndex(r, true, 5);
        EXPECT_GE(k, 1);
        EXPECT_LE(k, 4) << "never past the last skin";
    }
}

TEST(BotRegulate, AddsUpToTheRequestWithinTheFreeSlots)
{ // b_game.c:632-648
    EXPECT_EQ(3, RegulateCount(3, 0, 32, 1));
    EXPECT_EQ(1, RegulateCount(3, 2, 32, 1)) << "bots that are there already count";
    EXPECT_EQ(0, RegulateCount(2, 5, 32, 1));
    EXPECT_EQ(4, RegulateCount(10, 0, 8, 4)) << "the bots use player slots";
    EXPECT_EQ(0, RegulateCount(5, 0, 4, 4));
}

TEST(BotNamesList, ListIsComplete)
{ // b_game.c:187
    for (int i = 0; i < NUM_NAMES; i++)
        EXPECT_TRUE(names[i] && *names[i]) << i;
    EXPECT_STREQ("Alfredoom", names[0]);
    EXPECT_STREQ("TonyD-bot", names[NUM_NAMES - 1]);
}

TEST(BotRespawn, NoPawnSpawnsAtOnce)
{ // the first spawn does not wait for botrespawntime
    Respawn r;
    EXPECT_TRUE(r.Step(false, false, 280));
    EXPECT_TRUE(r.Step(false, false, 280));
}

TEST(BotRespawn, AliveNeverPressesUse)
{
    Respawn r;
    for (int i = 0; i < 100; i++)
        EXPECT_FALSE(r.Step(true, false, 280));
}

TEST(BotRespawn, CorpseWaitsTheConfiguredTime)
{ // b_game.c:3003 and 3016: the wait starts at death, then the bot presses use
    Respawn r;
    bool died = false;
    EXPECT_FALSE(r.Step(true, true, 5, &died));
    EXPECT_TRUE(died) << "the caller must forget the bot's path on the first dead tic";
    int waited = 1;
    while (!r.Step(true, true, 5, &died))
    {
        EXPECT_FALSE(died);
        ASSERT_LT(++waited, 100);
    }
    EXPECT_EQ(6, waited) << "the tic that notices the death, 5 tics of waiting, then use";
    EXPECT_TRUE(r.Step(true, true, 5)) << "and it keeps pressing until it is respawned";
}

TEST(BotRespawn, TheWaitRestartsAtTheNextDeath)
{
    Respawn r;
    bool died;
    for (int i = 0; i < 20; i++)
        r.Step(true, true, 5, &died);
    EXPECT_FALSE(r.Step(true, false, 5)) << "respawned and alive";
    EXPECT_FALSE(r.Step(true, true, 5, &died));
    EXPECT_TRUE(died);
}

TEST(BotRespawn, TimeIsTheCvarSecondsTimesTicrate)
{ // botrespawntime is in seconds (5..255), the timer in tics
    Respawn r;
    int n = 0;
    while (!r.Step(true, true, 8 * 35))
        ASSERT_LT(++n, 1000);
    EXPECT_EQ(8 * 35 + 1, n) << "the tic that notices the death, 280 tics of waiting, then use";
}

TEST(BotMove, ScaledByTheSpeedFraction)
{ // b_game.c:141: 128 is full speed, the slowest speed is 70/128
    EXPECT_EQ(50, ScaleMove(50, 128));
    EXPECT_EQ(27, ScaleMove(50, SpeedFrac(0)));
    EXPECT_EQ(-27, ScaleMove(-50, SpeedFrac(0)));
    EXPECT_EQ(0, ScaleMove(0, 70));
    for (int i = 0; i < 6; i++)
        EXPECT_LE(ScaleMove(50, SpeedFrac(i)), ScaleMove(50, SpeedFrac(i + 1)))
            << "a higher speed index is never slower";
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
