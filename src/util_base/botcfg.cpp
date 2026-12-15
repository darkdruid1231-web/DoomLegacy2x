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
/// \brief Bot configuration rules, see botcfg.h.

#include "botcfg.h"

namespace botcfg
{

const char *const names[NUM_NAMES] = {
    "Alfredoom", "Breaker",   "Crimper",  "Thresher",   "Reptile",  "Archer",    "Freak",
    "Reeker",    "Dranger",   "Enrage",   "Franciot",   "Grimknot", "Fodder",    "Rumble",
    "Crusher",   "Crash",     "Krunch",   "Wreaker",    "Punisher", "Quaker",    "Reaper",
    "Slasher",   "Tormenot",  "Drat",     "Labrat",     "Nestor",   "Akira",     "Meikot",
    "Aliciot",   "Leonardot", "Ralphat",  "Xoleras",    "Zetat",    "Carmack",   "Romero",
    "Hurdlerbot", "Meisterbot", "Borisbot", "Tailsbot", "TonyD-bot"};

// b_game.c:139-145
static const uint8_t botskill_to_speed[6] = {0, 1, 2, 3, 4, 5};
static const uint8_t gameskill_to_speed[5] = {1, 2, 3, 4, 5}; // lowest must be >= 1 (gamemed)
static const uint8_t speed_frac_table[7] = {70, 90, 102, 110, 115, 120, 128};
static const int run_tics_quarters[7] = {-1, 4, 6, 12, 24, 100, 128}; // seconds, but [0] is TICRATE/4

static int ClampGameSkill(int gameskill)
{
    return gameskill < 0 ? 0 : (gameskill > 4 ? 4 : gameskill);
}

int SkillFor(int mode, int gameskill, unsigned rnd)
{
    gameskill = ClampGameSkill(gameskill);
    switch (mode)
    {
        case SKILL_RANDMED:
            return gameskill > 0 ? int(rnd % unsigned(gameskill)) : 0;
        case SKILL_RANDGAME:
            return gameskill > 0 ? int(rnd % unsigned(gameskill)) + 1 : 1;
        case SKILL_GAMEMED:
            return gameskill;
        case SKILL_GAMESKILL:
            return gameskill + 1;
        default:
            return mode < 0 ? 0 : (mode > 5 ? 5 : mode);
    }
}

int SpeedIndex(int mode, int gameskill)
{
    gameskill = ClampGameSkill(gameskill);
    switch (mode)
    {
        case SPEED_GAMEMED: // one step slower than gameskill
            return gameskill_to_speed[gameskill] - 1;
        case SPEED_BOTSKILL: // deferred: per bot, until then as gameskill
        case SPEED_GAMESKILL:
            return gameskill_to_speed[gameskill];
        default:
            return mode < 0 ? 0 : (mode > 6 ? 6 : mode);
    }
}

int SpeedIndexForSkill(int bot_skill)
{
    return botskill_to_speed[bot_skill < 0 ? 0 : (bot_skill > 5 ? 5 : bot_skill)];
}

int SpeedFrac(int index)
{
    return speed_frac_table[index < 0 ? 0 : (index > 6 ? 6 : index)];
}

int RunTics(int index, int ticrate)
{
    index = index < 0 ? 0 : (index > 6 ? 6 : index);
    if (index == 0)
        return ticrate / 4;
    return run_tics_quarters[index] * ticrate;
}

uint32_t GenRandom(int mode, Sources &src, uint32_t randseed, uint32_t randcfg)
{
    switch (mode)
    {
        case GEN_PLAIN:
            return src.B();
        case GEN_SEED_RANDOM:
            return uint32_t(src.E()) + randseed;
        case GEN_CFG_RANDOM:
            return uint32_t(src.E()) + randcfg;
        case GEN_SYS_RANDOM:
            return uint32_t(src.Sys());
        case GEN_SEED:
        default:
            return src.B() + randseed;
    }
}

void InitNames(Info *out, int count, int mode, Sources &src, uint32_t randseed, uint32_t randcfg)
{
    uint8_t botindex = src.GetIndex();
    uint16_t color_used = 0;

    for (int i = 0; i < count; i++)
    {
        int br, j;
        // a unique name for each prospective bot
        do
        {
            br = int(GenRandom(mode, src, randseed, randcfg) % NUM_NAMES);
            for (j = 0; j < i; j++)
                if (out[j].name_index == br)
                    break;
        } while (j < i); // j == i: no duplicate found
        out[i].name_index = br;

        // a unique colour until all have been used
        j = NUM_COLOURS;
        br = int(GenRandom(mode, src, randseed, randcfg));
        for (;;)
        {
            br = br % NUM_COLOURS;
            if (((1 << br) & color_used) == 0)
                break;
            br++;
            if (--j < 0)
                color_used = 0;
        }
        out[i].colour = br;
        color_used |= (1 << br);

        out[i].skinrand = int(GenRandom(mode, src, randseed, randcfg));
    }

    // keep the generation reproducible in spite of repeated calls (b_game.c:346)
    if (mode < GEN_SEED_RANDOM)
        src.SetIndex(botindex);
}

int SkinIndex(int skinrand, bool botskin, int num_skins)
{
    if (botskin && num_skins > 1)
        return (skinrand % (num_skins - 1)) + 1;
    return 0;
}

int RegulateCount(int req, int existing_bots, int max_players, int num_game_players)
{
    req -= existing_bots;
    if (req > max_players - num_game_players)
        req = max_players - num_game_players;
    return req > 0 ? req : 0;
}

bool Respawn::Step(bool has_pawn, bool corpse, int wait_tics, bool *just_died)
{
    if (just_died)
        *just_died = false;
    if (!has_pawn)
        return true; // not spawned yet
    if (!corpse)
    {
        dead_seen_ = false;
        return false;
    }

    if (!dead_seen_)
    {
        dead_seen_ = true;
        timer_ = wait_tics;
        if (just_died)
            *just_died = true;
        return false; // 1x b_game.c:3011: the tic that notices the death only sets the timer
    }
    if (timer_ > 0)
    {
        timer_--;
        return false;
    }
    return true;
}

int ScaleMove(int move, int frac)
{
    return move * frac / 128;
}

} // namespace botcfg
