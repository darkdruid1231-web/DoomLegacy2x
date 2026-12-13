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
/// \brief Bot configuration rules (pure, no engine state), after Doom Legacy 1.48.18
/// legacy_one/trunk/src/b_game.c: cvars (78-135), speed tables (139-168), name, colour and
/// skin generation (190-376), regulation of the bot count (632), skill choice (3094).

#ifndef BOTCFG_H
#define BOTCFG_H

#include <stdint.h>

namespace botcfg
{

constexpr int NUM_NAMES = 40;   ///< b_game.c:187 NUM_BOT_NAMES
constexpr int NUM_COLOURS = 11; ///< NUM_SKINCOLORS
extern const char *const names[NUM_NAMES];

/// botskill cvar values (b_game.c:97)
enum SkillMode
{
    SKILL_CRIPPLED = 0, ///< 0..5 are fixed bot skills
    SKILL_NIGHTMARE = 5,
    SKILL_RANDMED = 6,   ///< random 0..gameskill-1
    SKILL_RANDGAME = 7,  ///< random 1..gameskill
    SKILL_GAMEMED = 8,   ///< gameskill
    SKILL_GAMESKILL = 9, ///< gameskill + 1
};

/// botspeed cvar values (b_game.c:113)
enum SpeedMode
{
    SPEED_WALK = 0, ///< 0..6 are fixed speeds
    SPEED_MANIC = 6,
    SPEED_GAMEMED = 8,
    SPEED_GAMESKILL = 9,
    SPEED_BOTSKILL = 10, ///< each bot uses the speed of its own skill
};

/// botgen cvar values (b_game.c:85)
enum GenMode
{
    GEN_PLAIN = 0,
    GEN_SEED,
    GEN_SEED_RANDOM,
    GEN_CFG_RANDOM,
    GEN_SYS_RANDOM,
};

/// botskill cvar -> the bot's skill 0..5 (b_game.c:3094).  `rnd` is E_Random().  1x divides by
/// gameskill, which is 0 on "I'm too young to die"; there the random modes give 0 (and 1).
int SkillFor(int mode, int gameskill, unsigned rnd);

/// botspeed cvar -> speed table index 0..6 (b_game.c:148, not for SPEED_BOTSKILL per bot).
int SpeedIndex(int mode, int gameskill);
/// The speed index of a bot of this skill, when botspeed is SPEED_BOTSKILL (b_game.c:2897).
int SpeedIndexForSkill(int bot_skill);
/// Fraction of full speed, 70..128 where 128 is full (b_game.c:141).
int SpeedFrac(int index);
/// Tics a bot walks before it starts to run (b_game.c:142).
int RunTics(int index, int ticrate);

/// Random number sources used to generate bots (b_game.c:280).
class Sources
{
  public:
    virtual ~Sources() {}
    virtual uint8_t B() = 0;       ///< B_Random, bot's own table index
    virtual int E() = 0;           ///< E_Random, long period
    virtual int Sys() = 0;         ///< rand()
    virtual uint8_t GetIndex() = 0; ///< B_Rand_GetIndex
    virtual void SetIndex(uint8_t) = 0;
};

/// B_Gen_Random (b_game.c:280).  randseed: botrandseed, randcfg: botrandom.
uint32_t GenRandom(int mode, Sources &src, uint32_t randseed, uint32_t randcfg);

struct Info
{
    int name_index;
    int colour;
    int skinrand;
};

/// B_Init_Names (b_game.c:305): unique names for `count` prospective bots, colours unique
/// until all are used.  The caller adds 7237 to botrandom first (1x does that on entry).
void InitNames(Info *out, int count, int mode, Sources &src, uint32_t randseed, uint32_t randcfg);

/// bot_skinname's index (b_game.c:266): 0 (the marine) unless botskin is on and skins exist.
int SkinIndex(int skinrand, bool botskin, int num_skins);

/// How many bots to add to reach `req` (b_game.c:632).
int RegulateCount(int req, int existing_bots, int max_players, int num_game_players);

/// How a bot gets back into the game (b_game.c:2990-3020).  A bot without a pawn presses
/// "use" at once (first spawn); a corpse waits `wait_tics` after it was first seen dead.
class Respawn
{
  public:
    Respawn() : dead_seen_(false), timer_(0) {}
    /// One tic.  Returns true if the bot presses "use" now.  `just_died` is set on the tic
    /// the corpse was first noticed (the caller forgets its path and targets then).
    bool Step(bool has_pawn, bool corpse, int wait_tics, bool *just_died = 0);

  private:
    bool dead_seen_;
    int timer_;
};

/// A move command (-127..127) at `frac`/128 of full speed (b_game.c:141 bot_speed_frac).
int ScaleMove(int move, int frac);

} // namespace botcfg

#endif
