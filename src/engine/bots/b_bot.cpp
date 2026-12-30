// Emacs style mode select -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: b_bot.cpp 533 2009-06-11 08:31:10Z smite-meister $
//
// Copyright (C) 2004-2008 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Client-side bots

#include "command.h"
#include "doomdef.h"

#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_player.h"

#include "acbot.h"
#include "b_path.h"

#include "m_random.h"
#include "b_bot.h"
#include "n_interface.h"
#include "botcfg.h"
#include "cvars.h"
#include <stdlib.h>

//=============================================================================
// Bot cvars, 1x b_game.c:78-135 and m_menu.c:1334.
//=============================================================================

void Command_AddBot_f();
static void CV_botrandom_OnChange();
static void CV_botspeed_OnChange();

// Persistent random number, changes after each use.  Only used to initialise.
consvar_t cv_bot_random = {"botrandom", "1333", CV_NETVAR | CV_SAVE, CV_Unsigned};
// User set random seed.  Only used to initialise.
consvar_t cv_bot_randseed = {"botrandseed", "0", CV_NETVAR | CV_SAVE | CV_CALL, CV_Unsigned,
                             CV_botrandom_OnChange};

static CV_PossibleValue_t botgen_cons_t[] = {{0, "Plain"},       {1, "Seed"},       {2, "Seed Random"},
                                             {3, "Cfg Random"}, {4, "Sys Random"}, {0, NULL}};
consvar_t cv_bot_gen = {"botgen", "0", CV_NETVAR | CV_SAVE | CV_CALL, botgen_cons_t,
                        CV_botrandom_OnChange};

static CV_PossibleValue_t botskin_cons_t[] = {{0, "Color"}, {1, "Skin"}, {0, NULL}};
consvar_t cv_bot_skin = {"botskin", "0", CV_NETVAR | CV_SAVE, botskin_cons_t};

static CV_PossibleValue_t botrespawn_cons_t[] = {{5, "MIN"}, {255, "MAX"}, {0, NULL}};
consvar_t cv_bot_respawn_time = {"botrespawntime", "8", CV_NETVAR | CV_SAVE, botrespawn_cons_t};

static CV_PossibleValue_t botskill_cons_t[] = {
    {0, "crippled"}, {1, "baby"},     {2, "easy"},     {3, "medium"},   {4, "hard"},
    {5, "nightmare"}, {6, "randmed"}, {7, "randgame"}, {8, "gamemed"},  {9, "gameskill"},
    {0, NULL}};
consvar_t cv_bot_skill = {"botskill", "gamemed", CV_NETVAR | CV_SAVE, botskill_cons_t};

static CV_PossibleValue_t botspeed_cons_t[] = {
    {0, "walk"},   {1, "trainer"}, {2, "slow"},       {3, "medium"},     {4, "fast"},
    {5, "run"},    {6, "manic"},   {8, "gamemed"},    {9, "gameskill"},  {10, "botskill"},
    {0, NULL}};
consvar_t cv_bot_speed = {"botspeed", "botskill", CV_NETVAR | CV_SAVE | CV_CALL, botspeed_cons_t,
                          CV_botspeed_OnChange};

static CV_PossibleValue_t botgrab_cons_t[] = {
    {0, "low"},      // cannot call it min
    {1, "moderate"},
    {2, "friend"},   // friend rules
    {3, "grabby"},   // previous non-deathmatch, no friends
    {4, "selfish"},  // previous behavior for comp
    {0, NULL}};
consvar_t cv_bot_grab = {"botgrab", "moderate", CV_NETVAR | CV_SAVE, botgrab_cons_t};

// The bots use player slots, so their number is limited to the number of players.
static CV_PossibleValue_t bots_cons_t[] = {{0, "MIN"}, {32, "MAX"}, {0, NULL}};
consvar_t cv_bots = {"bots", "0", CV_SAVE, bots_cons_t};

//=============================================================================

/// The random sources of the bot generation (1x B_Random, E_Random, rand).
class EngineSources : public botcfg::Sources
{
  public:
    uint8_t B() { return B_Random(); }
    int E() { return E_Random(); }
    int Sys() { return rand(); }
    uint8_t GetIndex() { return B_GetRandIndex(); }
    void SetIndex(uint8_t i) { B_SetRandIndex(i); }
};

static const int MAX_BOTINFO = 32;
static botcfg::Info botinfo[MAX_BOTINFO]; ///< prospective bots, by number
static bool bot_init_done = false;

static void InitNames()
{
    EngineSources src;
    // 1x B_Init_Names: add a prime to the persistent random, so the next game gets other bots
    cv_bot_random.Set(int(unsigned(cv_bot_random.value) + 7237u));
    botcfg::InitNames(botinfo, MAX_BOTINFO, cv_bot_gen.value, src, unsigned(cv_bot_randseed.value),
                      unsigned(cv_bot_random.value));
}

// 1x CV_botrandom_OnChange (b_game.c:357)
static void CV_botrandom_OnChange()
{
    // only the server decides; the names go to the clients with the player info
    if (!game.server)
        return;

    // a modified seed restarts the bot generator
    B_SetRandIndex(uint8_t(cv_bot_randseed.value));

    // only change names after the initial loading of the config
    if (bot_init_done)
        InitNames();
}

static int bot_speed_index = 3; ///< 1x bot_speed_frac / bot_run_tics, from botspeed + game skill

// 1x CV_botspeed_OnChange (b_game.c:148): a function of gameskill and botspeed.
static void CV_botspeed_OnChange()
{
    bot_speed_index = botcfg::SpeedIndex(cv_bot_speed.value, int(game.skill));
}

int B_SpeedFrac(int bot_skill)
{
    // 1x b_game.c:2895: botspeed "botskill" lets each bot use the speed of its own skill
    if (cv_bot_speed.value == botcfg::SPEED_BOTSKILL)
        return botcfg::SpeedFrac(botcfg::SpeedIndexForSkill(bot_skill));
    return botcfg::SpeedFrac(bot_speed_index);
}

int B_RunTics(int bot_skill)
{
    // 1x b_game.c:141 bot_run_tics: the walking time before a bot gets tired of running
    if (cv_bot_speed.value == botcfg::SPEED_BOTSKILL)
        return botcfg::RunTics(botcfg::SpeedIndexForSkill(bot_skill), TICRATE);
    return botcfg::RunTics(bot_speed_index, TICRATE);
}

int B_RespawnTics()
{
    return cv_bot_respawn_time.value * TICRATE; // b_game.c:3003
}

bool B_Selfish()
{
    // 1x selfish = "previous behavior for comp": take everything.  The 2x ACBot has no
    // friend rules, so the lower grab levels all mean its old non-deathmatch behaviour.
    return cv_bot_grab.value >= 4;
}

/// The generated names exist before the first bot is made, however the module is started.
static void EnsureInit()
{
    if (bot_init_done)
        return;
    CV_botspeed_OnChange();
    InitNames();
    bot_init_done = true;
}

void B_Register()
{
    cv_bots.Reg();
    cv_bot_skill.Reg();
    cv_bot_speed.Reg();
    cv_bot_skin.Reg();
    cv_bot_respawn_time.Reg();
    cv_bot_random.Reg();
    cv_bot_randseed.Reg();
    cv_bot_gen.Reg();
    cv_bot_grab.Reg();

    EnsureInit();
    COM.AddCommand("addbot", Command_AddBot_f);
}

unsigned num_bots = 0; // TEMP

BotAI::BotAI()
{
    subject = NULL;
    pawn = NULL;
    mp = NULL;
    cmd = NULL;
};

void B_DestroyBot(LocalPlayerInfo *lp)
{
    delete lp->ai;
    lp->ai = NULL;
}

// Server: add one bot (1x Command_AddBot, b_game.c:601).
void Command_AddBot_f()
{
    if (!game.server)
    {
        CONS_Message("Only the server can add a bot\n");
        return;
    }
    // 1x only checks `server`.  A level must be running, but a demo plays one too, and the
    // server regulates the bots there just the same: game.Playing() is false for a demo.
    if (game.state <= GameInfo::GS_INTRO)
    {
        CONS_Message("There is no game to add a bot to.\n");
        return;
    }

    EnsureInit();

    int slot;
    for (slot = 0; slot < NUM_LOCALBOTS; slot++)
        if (!LocalPlayers[NUM_LOCALHUMANS + slot].info)
            break;
    if (slot == NUM_LOCALBOTS)
    {
        CONS_Message("You can have only %d bots.\n", NUM_LOCALBOTS);
        return;
    }

    // the bot's name and colour come from the generated table, by bot slot (1x: by player number)
    const botcfg::Info &bi = botinfo[slot];
    LocalPlayerInfo *lp = &LocalPlayers[NUM_LOCALHUMANS + slot];
    lp->name = botcfg::names[bi.name_index];
    lp->color = bi.colour;
    // 2x has no list of skins yet: the marine is the only one (1x bot_skinname)
    lp->skin = botcfg::SkinIndex(bi.skinrand, cv_bot_skin.value != 0, 1);

    PlayerInfo *np = new PlayerInfo(lp);
    PlayerInfo *p = game.AddPlayer(np);
    if (!p)
    {
        delete np; // AddPlayer does not take a player it refuses
        CONS_Message("You can only have %d players.\n", game.maxplayers);
        return;
    }

    p->bot = true;
    // 1x bots never get a weapon preference (no favoritweapon[], no GF_original_weapon): they do not
    // switch to a picked-up weapon, and pick the first usable weapon when the ammo runs out.
    p->options.originalweaponswitch = false;
    for (int i = 0; i < NUMWEAPONS; i++)
        p->options.weaponpref[i] = 0;
    lp->info = p;
    lp->pnumber = p->number;
    B_DestroyBot(lp);
    // 1x B_SpawnBot (b_game.c:3094): the bot's skill is chosen when it is created
    int bot_skill = botcfg::SkillFor(cv_bot_skill.value, int(game.skill), unsigned(E_Random()));
    lp->ai = new ACBot(bot_skill);
    CONS_Message("%s joined the game (skill %d).\n", lp->name.c_str(), bot_skill);
    if (game.server && game.net && game.netgame)
        game.net->SV_SendRoster(); // the clients learn about the bot
}

void B_AdoptBots()
{
    for (GameInfo::player_iter_t i = game.Players.begin(); i != game.Players.end(); i++)
    {
        PlayerInfo *p = i->second;
        if (!p || !p->bot || p->playerstate == PST_REMOVE)
            continue;
        int slot;
        for (slot = 0; slot < NUM_LOCALBOTS; slot++)
            if (!LocalPlayers[NUM_LOCALHUMANS + slot].info)
                break;
        if (slot == NUM_LOCALBOTS)
            break;
        EnsureInit();
        LocalPlayerInfo *lp = &LocalPlayers[NUM_LOCALHUMANS + slot];
        lp->name = p->name;
        lp->info = p;
        lp->pnumber = p->number;
        B_DestroyBot(lp);
        // what the old host's bot was thinking is lost; its skill is chosen afresh
        lp->ai = new ACBot(botcfg::SkillFor(cv_bot_skill.value, int(game.skill), unsigned(E_Random())));
    }
}

void B_RegulateBots(int req)
{
    int existing = 0;
    for (int i = 0; i < NUM_LOCALBOTS; i++)
        if (LocalPlayers[NUM_LOCALHUMANS + i].info)
            existing++;

    int n = botcfg::RegulateCount(req, existing, game.maxplayers, int(game.Players.size()));
    while (n-- > 0)
        Command_AddBot_f();
}
