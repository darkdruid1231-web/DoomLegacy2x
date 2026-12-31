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
/// \brief Boom / MBF / MBF21 compatibility state.  See compat.h.

#include "compat.h"

#include <cstring>
#include "safe/cstr.h"

namespace compat
{

State::State()
{
    safe::memset(this, 0, sizeof(*this));
}

State &Get()
{
    // Function-local so it is ready whenever static initialisers of other
    // translation units call into it.
    static State instance = [] {
        State s;
        SetGamemode(s, FAMILY_DOOM, false);
        return s;
    }();
    return instance;
}

static Family current_family = FAMILY_DOOM;

// 2x deviation from 1x (whose Hexen support was unfinished): Hexen keeps the Boom floor/ceiling
// rules (movers stop at the opposite surface), as 2x's Hexen maps rely on them.
static void FamilyExtras(State &s)
{
    if (s.hexen)
        s.boom_floor = 1;
}

void Reset()
{
    State fresh;
    SetGamemode(fresh, current_family, false);
    FamilyExtras(fresh);
    Get() = fresh;
}

void SetFamily(Family family)
{
    current_family = family;
    State &s = Get();
    SetGamemode(s, family, (s.all_detect & DET_MBF21) != 0);
    FamilyExtras(s);
    ApplyDetect(s);
}

// G_gamemode_EN_defaults (1x g_game.c:3235-3265): defaults for the current
// master enables.  Must not be called after a demo has set its own values.
static void GamemodeDefaults(State &s)
{
    // Fixes and bugs.  Heretic never fixed skull bounce, PrBoom did.
    s.skull_bounce_fix = 1;
    s.skull_bounce_floor = 1;
    s.catch_respawn_0 = 1;
    // Boom
    s.pushers = s.boom;
    s.doorlight = s.boom;
    s.invul_god = s.boom;
    s.boom_physics = s.boom;
    s.boom_floor = s.boom | s.heretic;
    s.blazing_double_sound = 0;
    s.vile_revive_bug = 0;
    s.sleeping_sarg_bug = 0;
    s.skull_limit = 0;
    s.old_pain_spawn = 0;
    s.doom_movestep_bug = 0;
    // MBF
    s.mbf_telefrag = s.mbf | s.heretic;
    // MBF21
    s.ledgeblock = s.boom | s.mbf21;
    s.friendlyspawn = s.mbf21;
    s.voodooscroller = !s.mbf21;
    s.reserved_line_flag = s.mbf21;
    s.mbf21_action = s.mbf21;
}

// G_set_gamemode (1x g_game.c:3274-3322)
void SetGamemode(State &s, Family family, bool mbf21_detected)
{
    // Legacy defaults.
    s.doom_etc = 1;
    s.boom = 1;
    s.mbf = 1;
    s.mbf21 = 0; // until detected
    s.heretic = s.hexen = s.strife = 0;
    s.heretic_hexen = 0;
    s.inventory = 0;

    switch (family)
    {
    case FAMILY_HERETIC:
        s.heretic = 1;
        break;
    case FAMILY_HEXEN:
        s.hexen = 1;
        break;
    case FAMILY_STRIFE:
        s.strife = 1;
        break;
    case FAMILY_DOOM:
    default:
        // Only Doom can be MBF21.
        if (mbf21_detected)
            s.mbf21 = 1;
        GamemodeDefaults(s);
        return;
    }

    // Not Doom.
    s.heretic_hexen = s.heretic || s.hexen;
    s.doom_etc = s.mbf = s.boom = 0;
    s.inventory = 1;
    GamemodeDefaults(s);
}

// 1x g_game.c:4139-4141
void SetFromLegacyDemoVersion(State &s, int demoversion)
{
    s.boom = (demoversion >= 129);
    s.mbf = (demoversion >= 147);
}

// 1x g_game.c:4147-4211 and 4435
BoomHeaderResult SetFromBoomDemoHeader(State &s, int demoversion, char signature_first,
                                       bool compatibility_mode)
{
    BoomHeaderResult r;
    r.compat_level = demoversion;

    if (demoversion == 203 && signature_first == 'B')
    {
        // LxDoom: Boom 2.00 behaviour, its compatibility flag is not honoured.
        compatibility_mode = false;
        r.compat_level = 200;
        s.boom = 1;
    }
    else
    {
        // MBF and PrBoom headers carry a compatibility flag.
        s.boom = !compatibility_mode;
    }

    if (compatibility_mode && demoversion <= 202)
        r.compat_level = 200;

    s.mbf = s.boom && (signature_first == 'M') && (r.compat_level >= 203);

    r.max_players = (r.compat_level < 200) ? 4 : 32;
    // A Boom demo recorded in compatibility mode plays as a Doom 2 demo.
    r.demoversion = compatibility_mode ? 110 : demoversion;
    return r;
}

// G_demo_defaults, the EN_ part (1x g_game.c:3351-3410)
void SetDemoDefaults(State &s, int demoversion)
{
    s.skull_bounce_fix = 0; // Vanilla and DoomLegacy < 1.47
    s.catch_respawn_0 = 0;

    // Boom
    s.rndsoundpitch = s.boom;
    s.pushers = s.boom;
    // introduced Boom 2.00 without a demo flag
    s.doom_movestep_bug = s.doom_etc && !s.boom;
    int boom_200 = s.boom && (demoversion >= 200);
    s.variable_friction = boom_200;
    s.boom_floor = boom_200;
    // introduced Boom 2.01 without a demo flag
    int boom_201 = s.boom && (demoversion >= 201);
    s.boom_physics = boom_201;
    s.doorlight = boom_201;
    s.invul_god = boom_201;
    s.invul_skymap = boom_201;
    s.zerotags = boom_201;
    int doom_etc_before_201 = s.doom_etc && !boom_201; // fixed in Boom 2.01
    s.blazing_double_sound = doom_etc_before_201;
    s.skull_limit = doom_etc_before_201;
    s.old_pain_spawn = doom_etc_before_201;
    s.vile_revive_bug = doom_etc_before_201;
    // introduced Boom 2.02
    s.doorstuck = s.boom && (demoversion >= 202);
    // fixed in Boom 2.04
    s.sleeping_sarg_bug = s.doom_etc && (demoversion < 204);

    // MBF
    s.mbf_dropoff = s.mbf;
    s.mbf_falloff = s.mbf;
    s.mbf_avoid_hazard = s.mbf;
    s.mbf_backing = s.mbf;
    s.mbf_pursuit = s.mbf;
    s.mbf_staylift = s.mbf;
    s.mbf_help_friend = s.mbf;
    s.mbf_monkeys = s.mbf;
    s.enable_friend = s.mbf;
    s.friend_enabled = s.mbf;
    s.mbf_dogs = s.mbf;
    s.mbf_dog_jumping = s.mbf;

    // MBF21
    s.ledgeblock = s.boom | s.mbf21; // DSDA does not enable this for Boom
    s.friendlyspawn = s.mbf21;
    s.voodooscroller = !s.mbf21;
    s.reserved_line_flag = s.mbf21;
    s.mbf21_action = s.mbf21;
}

// 1x g_game.c:4380-4410
void ApplyCompVector(State &s, const unsigned char comp[COMP_TOTAL], int demoversion)
{
    s.mbf_telefrag = !comp[comp_telefrag];
    s.mbf_dropoff = !comp[comp_dropoff];
    s.vile_revive_bug = comp[comp_vile]; // Vanilla
    s.skull_limit = comp[comp_pain];
    s.old_pain_spawn = comp[comp_skull];
    s.blazing_double_sound = comp[comp_blazing]; // Vanilla
    s.doorlight = !comp[comp_doorlight];
    s.boom_physics = !comp[comp_model];
    s.invul_god = !comp[comp_god];
    s.mbf_falloff = !comp[comp_falloff];
    s.boom_floor = !comp[comp_floors];
    // Deliberate fix: 1x reads comp[comp_pursuit] here (g_game.c:4396), a typo.
    // 1x never writes this vector, only MBF/PrBoom demos carry it.
    s.invul_skymap = !comp[comp_skymap];
    s.mbf_pursuit = !comp[comp_pursuit];
    s.doorstuck = comp[comp_doorstuck] ? 0 : 2; // Vanilla : MBF
    s.mbf_staylift = !comp[comp_staylift];
    s.catch_respawn_0 = !comp[comp_respawn];
    s.skull_bounce_fix = !comp[comp_soul];
    s.zerotags = !comp[comp_zerotags];
    s.doom_movestep_bug = comp[comp_moveblock]; // 1 = Vanilla

    if (demoversion >= 221)
    {
        s.ledgeblock = comp[comp_ledgeblock];
        s.friendlyspawn = comp[comp_friendlyspawn];
        s.voodooscroller = comp[comp_voodooscroller];
        s.reserved_line_flag = comp[comp_reservedlineflag];
    }
}

void CompVectorFromState(const State &s, unsigned char comp[COMP_TOTAL])
{
    for (int i = 0; i < COMP_TOTAL; i++)
        comp[i] = 0;
    comp[comp_telefrag] = !s.mbf_telefrag;
    comp[comp_dropoff] = !s.mbf_dropoff;
    comp[comp_vile] = s.vile_revive_bug != 0;
    comp[comp_pain] = s.skull_limit != 0;
    comp[comp_skull] = s.old_pain_spawn != 0;
    comp[comp_blazing] = s.blazing_double_sound != 0;
    comp[comp_doorlight] = !s.doorlight;
    comp[comp_model] = !s.boom_physics;
    comp[comp_god] = !s.invul_god;
    comp[comp_falloff] = !s.mbf_falloff;
    comp[comp_floors] = !s.boom_floor;
    comp[comp_skymap] = !s.invul_skymap;
    comp[comp_pursuit] = !s.mbf_pursuit;
    comp[comp_doorstuck] = s.doorstuck != 2;
    comp[comp_staylift] = !s.mbf_staylift;
    comp[comp_respawn] = !s.catch_respawn_0;
    comp[comp_soul] = !s.skull_bounce_fix;
    comp[comp_zerotags] = !s.zerotags;
    comp[comp_moveblock] = s.doom_movestep_bug != 0;
    comp[comp_ledgeblock] = s.ledgeblock != 0;
    comp[comp_friendlyspawn] = s.friendlyspawn != 0;
    comp[comp_voodooscroller] = s.voodooscroller != 0;
    comp[comp_reservedlineflag] = s.reserved_line_flag != 0;
}

unsigned PackCompBits(const unsigned char comp[COMP_TOTAL])
{
    unsigned bits = 0;
    for (int i = 0; i < COMP_TOTAL && i < 32; i++)
        if (comp[i])
            bits |= 1u << i;
    return bits;
}

void UnpackCompBits(unsigned bits, unsigned char comp[COMP_TOTAL])
{
    for (int i = 0; i < COMP_TOTAL; i++)
        comp[i] = (i < 32) ? ((bits >> i) & 1) : 0;
}

// 1x P_CheckTag whitelist (p_spec.c:1451-1517): specials that may run with
// tag 0.  The "case 105" in 1x is under #if 0 and deliberately absent.
bool ZeroTagAllowed(int special)
{
    switch (special)
    {
    case 1: // manual doors
    case 26:
    case 27:
    case 28:
    case 31:
    case 32:
    case 33:
    case 34:
    case 117:
    case 118:

    case 139: // lighting
    case 170:
    case 79:
    case 35:
    case 138:
    case 171:
    case 81:
    case 13:
    case 192:
    case 169:
    case 80:
    case 12:
    case 194:
    case 173:
    case 157:
    case 104:
    case 193:
    case 172:
    case 156:
    case 17:

    case 195: // thing teleporters
    case 174:
    case 97:
    case 39:
    case 126:
    case 125:
    case 210:
    case 209:
    case 208:
    case 207:

    case 11: // exits
    case 52:
    case 197:
    case 51:
    case 124:
    case 198:

    case 48: // scrolling walls
    case 85:

    case 272: // FraggleScript types
    case 273:
    case 274:
    case 275:
    case 276:
    case 277:
    case 278:
    case 279:
        return true;
    default:
        return false;
    }
}

bool CheckTag(int tag, int special)
{
    return tag != 0 || ZeroTagAllowed(special);
}

// Walkover: EN_boom && cv_zerotags > 0 (p_spec.c:1759).
// Shoot (p_spec.c:2611) and use (p_switch.c:520): EN_boom only.
bool ZeroTagCheckApplies(const State &s, ZeroTagContext ctx)
{
    if (!s.boom)
        return false;
    if (ctx == ZEROTAG_WALKOVER)
        return s.zerotags > 0;
    return true;
}

bool IsManualDoor(int doomspecial)
{
    return doomspecial == 1 || (doomspecial >= 26 && doomspecial <= 28) || (doomspecial >= 31 && doomspecial <= 34) ||
           doomspecial == 117 || doomspecial == 118;
}

bool ZeroTagBlocks(const State &s, ZeroTagContext ctx, int tag, int special)
{
    return ZeroTagCheckApplies(s, ctx) && !CheckTag(tag, special);
}

} // namespace compat
