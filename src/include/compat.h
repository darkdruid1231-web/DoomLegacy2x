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
/// \brief Boom / MBF / MBF21 compatibility state.
///
/// Port of the EN_xxx enables and comp[] handling from Doom Legacy 1.48.18
/// (legacy_one/trunk/src/g_game.c).  This header has no engine dependencies
/// so it can be unit tested on its own (tests/unit/test_compat_gtest.cpp).
///
/// Differences from 1x that are deliberate:
///  - the ~40 loose globals live in one State value;
///  - values are plain ints, not bytes, so State is trivially copyable and
///    memcmp-comparable.
///
/// A flag means "this behaviour is active".  The quirk flags (vile_revive_bug,
/// skull_limit, ...) mean "emulate the old vanilla bug", exactly as in 1x.

#ifndef COMPAT_H
#define COMPAT_H

namespace compat
{

/// PrBoom/MBF demo option positions.  The numeric values are part of the demo
/// format (they index the 32-byte comp[] vector) and must never be reordered.
enum CompIndex
{
    comp_telefrag,
    comp_dropoff,
    comp_vile,
    comp_pain,
    comp_skull,
    comp_blazing,
    comp_doorlight,
    comp_model,
    comp_god,
    comp_falloff,
    comp_floors,
    comp_skymap,
    comp_pursuit,
    comp_doorstuck,
    comp_staylift,
    comp_zombie,
    comp_stairs,
    comp_infcheat,
    comp_zerotags,
    comp_moveblock,
    comp_respawn,
    comp_sound,
    comp_666,
    comp_soul,
    comp_maskedanim,

    comp_ouchface,
    comp_maxhealth,
    comp_translucency,

    // MBF21
    comp_ledgeblock,
    comp_friendlyspawn,
    comp_voodooscroller,
    comp_reservedlineflag,

    COMP_NUM,
    COMP_TOTAL = 32
};

/// Game families that matter for compatibility defaults.
enum Family
{
    FAMILY_DOOM, ///< Doom, Doom II, Chex Quest and Doom-like IWADs
    FAMILY_HERETIC,
    FAMILY_HEXEN,
    FAMILY_STRIFE
};

/// All the compatibility enables.  Names match 1x's EN_xxx / cv_xxx.EV.
struct State
{
    // Master enables (EN_doom_etc, EN_boom, EN_mbf, EN_mbf21 ...)
    int doom_etc;
    int boom;
    int mbf;
    int mbf21;
    int heretic;
    int hexen;
    int strife;
    int heretic_hexen;
    int inventory;

    // Boom
    int variable_friction;
    int pushers;
    int skull_bounce_fix;
    int skull_bounce_floor;
    int catch_respawn_0;
    int boom_physics;
    int blazing_double_sound;
    int vile_revive_bug;
    int sleeping_sarg_bug;
    int skull_limit;
    int old_pain_spawn;
    int doorlight;
    int invul_god;
    int invul_skymap;
    int boom_floor;
    int doom_movestep_bug;
    int zerotags;
    int rndsoundpitch;
    int doorstuck; ///< 0 = vanilla, 1 = Boom, 2 = MBF

    // MBF
    int mbf_telefrag;
    int mbf_dropoff;
    int mbf_falloff;
    int mbf_avoid_hazard;
    int mbf_backing;
    int mbf_pursuit;
    int mbf_staylift;
    int mbf_help_friend;
    int mbf_monkeys;
    int mbf_dogs;
    int mbf_dog_jumping;
    int enable_friend;
    int friend_enabled; ///< 1x EN_friend

    // MBF21
    int ledgeblock;
    int friendlyspawn;
    int voodooscroller;
    int reserved_line_flag;
    int mbf21_action;

    State();
};

/// Result of reading a Boom/MBF/PrBoom demo header.
struct BoomHeaderResult
{
    int compat_level; ///< boom_compatibility_level
    int demoversion;  ///< demoversion after the header (110 when imitating Doom 2)
    int max_players;  ///< 4 before level 200, else 32
};

/// G_set_gamemode + G_gamemode_EN_defaults: master enables from the game
/// family, then the per-gamemode defaults.  \p mbf21_detected is the result of
/// scanning the loaded WADs for MBF21 content; it is ignored outside Doom.
void SetGamemode(State &s, Family family, bool mbf21_detected);

/// EN_boom / EN_mbf from a Doom Legacy demo version (111..144 and DL header).
void SetFromLegacyDemoVersion(State &s, int demoversion);

/// EN_boom / EN_mbf from a Boom, MBF or PrBoom demo header.
/// \p signature_first is the first letter of the signature ('B' or 'M').
BoomHeaderResult SetFromBoomDemoHeader(State &s, int demoversion, char signature_first,
                                       bool compatibility_mode);

/// G_demo_defaults: derive the secondary enables from the master enables and
/// the demo version.  Does not touch mbf_telefrag or skull_bounce_floor.
void SetDemoDefaults(State &s, int demoversion);

/// Apply the 32-byte PrBoom/MBF comp[] vector (1 = emulate old behaviour).
/// MBF21 entries only apply when demoversion >= 221.
void ApplyCompVector(State &s, const unsigned char comp[COMP_TOTAL], int demoversion);

/// Where a linedef special was triggered.  1x checks zero tags differently
/// for each (p_spec.c:1759 walkover, p_spec.c:2611 shoot, p_switch.c:520 use).
enum ZeroTagContext
{
    ZEROTAG_WALKOVER,
    ZEROTAG_SHOOT,
    ZEROTAG_USE
};

/// True if Doom/Boom linedef \p special may run with tag 0 (1x's whitelist:
/// manual doors, lighting, thing teleporters, exits, scrolling walls and the
/// FraggleScript types).  \p special is the original Doom special number.
bool ZeroTagAllowed(int special);

/// 1x P_CheckTag: a non-zero tag always passes, otherwise the whitelist decides.
bool CheckTag(int tag, int special);

/// Whether the zero-tag check is made at all in this context.
bool ZeroTagCheckApplies(const State &s, ZeroTagContext ctx);

/// True when the line must be ignored: the check applies and CheckTag fails.
bool ZeroTagBlocks(const State &s, ZeroTagContext ctx, int tag, int special);

} // namespace compat

#endif // COMPAT_H
