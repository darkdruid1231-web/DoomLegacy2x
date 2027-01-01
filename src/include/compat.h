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

#include <cstddef>
#include <string>
#include <vector>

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
    int doom_etc = 0;
    int boom = 0;
    int mbf = 0;
    int mbf21 = 0;
    int heretic = 0;
    int hexen = 0;
    int strife = 0;
    int heretic_hexen = 0;
    int inventory = 0;

    // Boom
    int variable_friction = 0;
    int pushers = 0;
    int skull_bounce_fix = 0;
    int skull_bounce_floor = 0;
    int catch_respawn_0 = 0;
    int boom_physics = 0;
    int blazing_double_sound = 0;
    int vile_revive_bug = 0;
    int sleeping_sarg_bug = 0;
    int skull_limit = 0;
    int old_pain_spawn = 0;
    int doorlight = 0;
    int invul_god = 0;
    int invul_skymap = 0;
    int boom_floor = 0;
    int doom_movestep_bug = 0;
    int zerotags = 0;
    int rndsoundpitch = 0;
    int doorstuck = 0; ///< 0 = vanilla, 1 = Boom, 2 = MBF

    // MBF
    int mbf_telefrag = 0;
    int mbf_dropoff = 0;
    int mbf_falloff = 0;
    int mbf_avoid_hazard = 0;
    int mbf_backing = 0;
    int mbf_pursuit = 0;
    int mbf_staylift = 0;
    int mbf_help_friend = 0;
    int mbf_monkeys = 0;
    int mbf_dogs = 0;
    int mbf_dog_jumping = 0;
    int enable_friend = 0;
    int friend_enabled = 0; ///< 1x EN_friend

    // MBF21
    int ledgeblock = 0;
    int friendlyspawn = 0;
    int voodooscroller = 0;
    int reserved_line_flag = 0;
    int mbf21_action = 0;

    // Detected standards (DET_xxx bits), 1x all_detect / deh_detect
    unsigned all_detect = 0;
    unsigned deh_detect = 0;

    State();
};

/// The engine-wide compatibility state.  Replaces the old `int boomsupport`.
/// Starts as plain Doom defaults (Boom on), which is what the engine ran with
/// for every game before this existed.  Not thread safe; the game loop is
/// single threaded.
State &Get();

/// Put the engine-wide state back to the plain Doom defaults.
void Reset();

/// Make \p family the game family: sets the master enables (1x SetGamemode) on the current
/// state and on every state Reset() builds later (a demo reset must not turn Heretic into Doom).
/// MBF21 content found by the WAD scan (all_detect) is applied for Doom.
void SetFamily(Family family);

/// Result of reading a Boom/MBF/PrBoom demo header.
struct BoomHeaderResult
{
    int compat_level = 0; ///< boom_compatibility_level
    int demoversion = 0; ///< demoversion after the header (110 when imitating Doom 2)
    int max_players = 0; ///< 4 before level 200, else 32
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

/// The inverse of ApplyCompVector: the comp[] vector that gives these settings (what the demo
/// header's 32 compatibility bits hold; bit i = comp[i]).
void CompVectorFromState(const State &s, unsigned char comp[COMP_TOTAL]);
unsigned PackCompBits(const unsigned char comp[COMP_TOTAL]);
void UnpackCompBits(unsigned bits, unsigned char comp[COMP_TOTAL]);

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
/// The doors of Doom that open at the line itself.
bool IsManualDoor(int doomspecial);
bool ZeroTagBlocks(const State &s, ZeroTagContext ctx, int tag, int special);

// ---------------------------------------------------------------------------
// MBF behaviour switches.  1x: p_map.c (dropoff), p_enemy.c (the rest).
// Heights are in map units (1x fixed_t FIXINT(n) == n).
// ---------------------------------------------------------------------------

/// 1x dropoff_e: what kind of ledge move the caller allows.
enum DropoffKind
{
    DROPOFF_NONE = 0,
    DROPOFF_ALWAYS = 1,
    DROPOFF_DOG_JUMPDOWN = 2, ///< dogs jumping down towards a target
    DROPOFF_DOG_STEP = 3,
    DROPOFF_STEP = 4 ///< the normal 24 unit step
};

/// Values derived from the dropoff and dogjump cvars (1x DemoAdapt_p_map).
struct DropoffSetup
{
    int mbf_dropoff = 0;
    int ledgeblock_dog_immune = 0;
    float dog_step_max = 0;
    float dog_jumpdown_max = 0;
};

/// \p dropoff_cvar: 0 Off, 1 On, 2 Auto, 3 (set by demos: dogs immune to
/// ledgeblock).  \p dogjump_cvar: 0 Off, 1 On, 4 Extra.  \p legacy_version is
/// the Doom Legacy version that recorded the demo, or the current version.
DropoffSetup SetupDropoff(const State &s, int dropoff_cvar, int dogjump_cvar, int legacy_version);

/// Facts about a move that crosses a dropoff line.
struct DropoffInput
{
    DropoffKind kind = DROPOFF_NONE;
    float floorz = 0; ///< tmr_floorz: floor at the destination
    float dropoffz = 0; ///< tmr_dropoffz: lowest point at the destination
    float thing_z = 0;
    float thing_floorz = 0; ///< the mover's current floorz
    float thing_dropoffz = 0; ///< the mover's current dropoffz
    bool has_target = false;
    float target_z = 0;
    bool ignores_dropoff = false; ///< mover has MF_DROPOFF or MF_FLOAT
    bool no_gravity = false; ///< MF_NOGRAVITY
    bool standing_on_thing = false;
    bool scrolling = false; ///< MFE_SCROLLING
    int demoversion = 0;
};

enum DropoffOutcome
{
    DROPOFF_RESULT_IGNORE, ///< the ledge does not matter, move on
    DROPOFF_RESULT_BLOCK,  ///< refuse the move
    DROPOFF_RESULT_ALLOW   ///< the move goes ahead and the dropoff line is reported
};

struct DropoffResult
{
    DropoffOutcome result = DROPOFF_RESULT_IGNORE;
    bool felldown = false; ///< 1x tmr_felldown
};

/// The decision in P_TryMove once a dropoff line has been found.
DropoffResult DecideDropoff(const State &s, const DropoffSetup &setup, const DropoffInput &in);

/// P_SmartMove: stay on a lift if the (live) target is on one with the same tag.
/// P_IsOnLift's list of linedef specials (Doom numbering) that can start a lift.
bool IsLiftSpecial(int doomspecial);

/// After a move, a monster that was on a lift is kept in place when the roll
/// (P_Random 0..255) is below 230.
bool StayOnLiftVeto(int roll);

bool StayOnLift(const State &s, bool has_target, int target_health, bool same_sector_tag,
                bool actor_on_lift);

/// Threshold to set when a player target is found (p_enemy.c:2251): 60 with
/// pursuit on, else -1 meaning "leave the threshold alone".
int PursuitThresholdOnPlayerTarget(const State &s);

/// Threshold to set when any target is found (p_enemy.c:4324).  Friends never
/// get one.
int PursuitThresholdOnTarget(const State &s, bool actor_is_friend);

/// p_enemy.c:2933: when the pursuit counter expires, should the monster look for
/// a new target?  \p target_is_ally is SAME_FRIEND(target, actor).
bool ReconsiderTarget(const State &s, bool multiplayer, bool has_target, bool target_alive,
                      bool target_is_ally, bool actor_is_friend, bool infighting, bool can_see);

/// 1x SAME_FRIEND / BOTH_FRIEND on the MF_FRIEND bit of two things.
inline bool SameFriend(bool a_friend, bool b_friend) { return a_friend == b_friend; }
inline bool BothFriend(bool a_friend, bool b_friend) { return a_friend && b_friend; }

/// 1x P_CheckMissileRange, the MF_JUSTHIT branch (p_enemy.c:898-905, demoversion >= 147).
/// \p roll is P_Random(), only consulted when 1x consults it.
bool MissileRangeAfterHit(bool actor_friend, int target_health, bool target_friend,
                          bool target_is_player, bool target_justhit, bool infighting, int roll);

/// 1x P_CheckMissileRange: "friendly monsters don't attack other friendly monsters or players".
bool MissileRangeBlockedByFriendship(bool actor_friend, bool target_friend);

/// 1x PIT_FindTarget first test (p_enemy.c:2065): is \p mo a candidate for \p actor?
bool FindTargetCandidate(bool actor_friend, bool mo_friend, int mo_health, bool mo_countkill,
                         bool mo_is_lostsoul);

/// 1x PIT_FindTarget: one-on-one fights with a healthy friend are skipped about 60% of the time.
/// \p roll is P_Random(), consulted only when both monsters target each other.
bool FindTargetSkipEngaged(bool mutual_targets, bool t2_same_friend_as_mo, int t2_health,
                           int t2_spawnhealth, int roll);

/// 1x P_HelpFriend, test of each friend: returns true when the loop should stop
/// ("break") because the friend is healthy enough and the roll is below 180.
bool HelpFriendStopSearch(int friend_health, int friend_spawnhealth, int roll);

/// 1x P_HelpFriend: below a third of its own health a monster looks after itself.
bool HelpFriendSelfPreservation(int health, int spawnhealth);

/// 1x P_DamageMobj (p_inter.c:3598): does the victim remember its current target as lastenemy
/// when a new attacker angers it? MBF: unless it already targets the attacker and its last enemy
/// is on the other side; vanilla: unless the last enemy is a player.
inline bool RemembersLastEnemy(bool mbf, bool has_last, int last_health, bool last_is_player,
                               bool target_is_not_source, bool same_friend_target_last)
{
    return !has_last || last_health <= 0 ||
           (mbf ? (target_is_not_source && same_friend_target_last) : !last_is_player);
}

/// 1x P_LookForPlayers (p_enemy.c:2187): Boom (not MBF) monsters that remember look at every
/// player, otherwise at two.
inline int PlayerSearchLimit(bool mbf, bool boom, bool remember, int players)
{
    return (!mbf && boom && remember) ? players : 2;
}

/// 1x P_LookForPlayers done_looking (p_enemy.c:2264): no player found, Boom (not MBF) with
/// monster_remember goes back to its last enemy if alive.
inline bool LastEnemyAfterPlayers(bool mbf, bool boom, bool remember, bool has_last, int last_health)
{
    return !mbf && boom && remember && has_last && last_health > 0;
}

/// 1x P_LookForMonsters (p_enemy.c:2308): Boom/MBF monsters that remember return to a living last
/// enemy who is not a friend.
inline bool LastEnemyInMonsterSearch(bool boom, bool remember, bool has_last, int last_health,
                                     bool both_friend)
{
    return boom && remember && has_last && last_health > 0 && !both_friend;
}

/// 1x P_DamageMobj (p_inter.c:3589): a victim goes after its attacker if monsters infight, or
/// else when (MBF) attacker and victim are not on the same side.
inline bool InfightingAllowsRetaliation(bool infighting, bool mbf, bool same_friend)
{
    return infighting || !(mbf && same_friend);
}

/// DoomLegacy "telecontrol" (1x p_telept.c:166-340, ENABLE_TELE_CONTROL): changes what happens to
/// monsters that use a teleporter. cvar values: 0 Norm, 1-5 auto (random mix of the methods below,
/// easy2 easy1 any hard1 hard2), 6-8 stun (monster stands still after teleporting for 2/4/6 s),
/// 9-11 rate (teleport at most every 2/4/6 s), 12-15 scatter (arrive near the exit, 4 spread
/// sizes), 16-18 dup (scatter, and leave a copy behind 25/40/60% of the time).
enum TeleKind
{
    TELE_NORMAL,       ///< teleport as usual
    TELE_STUN,         ///< 6-8: reaction time after teleporting
    TELE_RATE,         ///< 9-11: teleports only when no other monster teleported recently
    TELE_SCATTER,      ///< 12-15
    TELE_DUP           ///< 16-18: scatter plus duplicate
};

/// The method (0, or 6..18) used for one teleport: for the auto settings 1-5 the 1x table row
/// indexed by the low 3 bits of \p roll, otherwise the cvar value itself.
int TeleMethod(int cvar_value, int roll);
TeleKind TeleKindOf(int method);

/// Seconds-based delay, in tics: 1x stores (seconds * TICRATE / 4) in a byte and multiplies by 4.
int TeleDelayTics(int method, int ticrate);

/// Scatter spread: the 1x table value times 2, in map units (scatter and dup methods only).
float TeleScatterDist(int method);

/// Dup chance as 1x compares it with a random byte: the monster is duplicated when roll < this.
int TeleDupThreshold(int method);

/// Boom weapon recoil (1x p_pspr.c:789-813, from PrBoom): the thrust a firing Doom weapon gives
/// the player. \p doom_index is the 1x weapon order: fist, pistol, shotgun, chaingun, missile,
/// plasma, bfg, chainsaw, supershotgun; other values give 0.
int WeaponRecoilValue(int doom_index);

/// The recoil push in map units per tic: 1x P_Thrust(player, ANG180 + angle, 2048 * value) with
/// 16.16 fixed point.
inline float WeaponRecoilThrust(int doom_index)
{
    return WeaponRecoilValue(doom_index) * 2048.0f / 65536.0f;
}

/// 1x SENTIENT(mo): alive and able to see (has a see state).
inline bool Sentient(int health, bool has_seestate) { return health > 0 && has_seestate; }

/// 1x PIT_CheckThing (p_map.c:740-765), MBF TOUCHY: a solid object touching an armed or sentient
/// touchy thing kills it. The two must differ in type (or both be players), overlap vertically,
/// and not be a Pain Elemental / Lost Soul pair.
struct TouchyTouch
{
    bool thing_touchy = false, thing_alive = false, thing_armed = false, thing_sentient = false;
    bool toucher_solid = false;
    bool same_type = false; ///< thing->type == toucher->type
    bool players = false; ///< the type is MT_PLAYER
    bool pain_skull_pair = false; ///< PE touching skull or the other way round
    float thing_top = 0, thing_z = 0, toucher_top = 0, toucher_z = 0;
};
bool TouchyKills(const TouchyTouch &t);

/// 1x P_ZMovement / P_Move crush: a touchy thing that is armed or sentient dies when crushed.
inline bool TouchyDiesWhenCrushed(bool touchy, bool armed, bool sentient)
{
    return touchy && (armed || sentient);
}

/// 1x "arm a mine which has come to rest" (p_mobj.c:2560).
inline bool ArmsAtRest(float momx, float momy, bool sentient)
{
    return momx == 0 && momy == 0 && !sentient;
}

/// 1x P_ZMovement bouncer floor hit (p_mobj.c:1707-1750): momz after a floor bounce.
/// Gravity-free things keep their (reversed) speed. Under gravity the speed decays by a factor
/// depending on the thing (floaters keep more, dropoff things a little less, others 0.45), and
/// speeds below the rest threshold (mass * 4/256 gravity units) stop.
/// Underwater, 1x calls apply_gravity() after the reversal; the caller passes that gravity step
/// (see GravityAdd) as \p underwater_gravity_add, which is added before the rest threshold test.
float BouncerFloorMomz(float momz, bool nogravity, bool underwater, bool is_float, bool is_dropoff,
                       float mass, float gravity1, float underwater_gravity_add = 0);

/// 1x apply_gravity() (p_mobj.c:1299): the momz change for one tic. \p gravity is the positive
/// gravity value. Underwater it is quartered, swimmers feel none; a thing at rest on nothing
/// (momz == 0) gets a double push.
float GravityAdd(float gravity, bool underwater, bool swimming, bool momz_is_zero);

/// 1x P_XYMovement (p_mobj.c:993-1006): which blocked things bounce off the wall instead of
/// stopping. Needs MBF; MF_BOUNCES always, otherwise (variable friction on) a non-player thing
/// standing on the floor that hits a solid wall while on ice (friction above normal).
bool BouncesOffWall(bool mbf, bool bounces, bool variable_friction, bool hit_line, bool is_player,
                    bool z_at_or_below_floor, float friction, float normal_friction);

/// 1x P_XYFriction (p_mobj.c:1092): a bouncer above the lowest point it touches is "hanging"
/// over a dropoff and keeps sliding like a corpse does.
inline bool HangingBouncer(bool bounces, float z, float dropoffz) { return bounces && z > dropoffz; }

/// 1x P_XYMovement bouncer wall hit (p_mobj.c:1014-1040): reflect the momentum off the wall with
/// direction (dx, dy); under gravity the normal component is halved.
void BounceOffWall(float dx, float dy, float &momx, float &momy, bool nogravity);

/// 1x P_TryMove (p_map.c:2343): bouncers under gravity cannot step up more than 16.
bool BouncerStepTooHigh(bool bounces, bool missile_or_nogravity, bool sentient, float floorz_minus_z);

/// MBF/Boom flag bits in an old-style numeric DeHackEd "Bits" value (1x dehacked.c:1680-1712).
/// Bit 0x80000000 was MF_FLOORHUGGER in Legacy but is Boom's MF_TRANSLUCENT; like 1x we guess
/// translucent when the thing also sets one of the flags that translucent things have.
struct DehMbfBits
{
    bool touchy = false; ///< 0x10000000
    bool bounces = false; ///< 0x20000000
    bool friendly = false; ///< 0x40000000
    bool translucent = false; ///< 0x80000000, guessed
    bool floorhugger = false; ///< 0x80000000, guessed the other way
};
DehMbfBits ConvertDehNumericMbfBits(unsigned bits);

/// 1x P_SmartMove (p_enemy.c:1563-1580): the dropoff kind a monster moves with.
/// Dogs may step down small ledges, and with dogjump on, jump down big ones when the
/// friendly target is near (\p dist < 144) and the roll (P_Random) is below 235.
/// \p roll is only consulted when 1x consults it.
/// \p range: the jump distance, 144 (250 while a "come here" is active, 1x p_enemy.c:1572).
DropoffKind MonsterDropoffKind(bool is_dog, int dogjump, bool has_target, bool target_same_friend,
                               float dist, int roll, float range = 144.0f);

/// 1x P_DamageMobj (p_inter.c:3625): under MBF the "fight back" flag is only given when the
/// victim is not a friend fighting another friend ("don't attack a friend unless hit by it").
bool JustHitAllowed(bool mbf, bool victim_has_target, bool victims_target_is_source,
                    bool victim_and_its_target_both_friends);

/// p_enemy.c:2917: monsters may help a friend in need.
bool HelpFriendEnabled(const State &s);

/// 1x A_Turn_MBF / A_Face_MBF (p_enemy.c:6720-6733): parm1 degrees -> binary angle,
/// (uint32)(((uint64)parm1 << 32) / 360), with parm1 sign-extended like the C cast.
unsigned DegreesToAngle(int degrees);

/// 1x MBF21_subtract_ammo (p_pspr.c:460): ammo left after a shot using \p used.  MBF21 content never
/// goes below zero; vanilla can.
int AmmoAfterShot(bool mbf21, int ammo, int used);

/// MBF21 group ids (1x infoext.h:112-130). DeHackEd assigned groups start after the built-in ones.
enum : unsigned char
{
    IG_DEFAULT = 0,
    IG_DEH_GROUP = 1,
    PG_DEFAULT = 0,
    PG_BARON = 1, ///< Barons and Knights, the vanilla "same species" pair
    PG_DEH_GROUP = 2,
    PG_NO_IMMUNITY = 255,
    SG_DEFAULT = 0,
    SG_DEH_GROUP = 1
};

/// 1x get_mbf21_group_id (dehacked.c:1051): a DeHackEd group number -> stored group id.
/// Negative numbers are rejected (\p ok false); numbers too large for a byte are folded (1x).
int DehGroupId(int deh_group0, int value, bool &ok);

/// 1x mbf21_projectile_immune (p_map.c:585): is the target (projectile group \p tar_group) immune to
/// the projectiles of a source in \p src_group?  \p same_type: source and target are the same type,
/// \p same_actor: they are the same actor.
bool ProjectileImmune(int tar_group, int src_group, bool same_type, bool same_actor);

/// 1x P_infighting_immune (p_inter.c:2726): same non default infighting group.
bool InfightImmune(int tar_group, int src_group);

/// 1x group_splash_immune (p_map.c:4063): same non default splash group.
bool SplashImmune(int tar_group, int src_group);

/// 1x A_Mushroom_MBF (p_enemy.c:6653-6668): zero parameters take the defaults
/// misc1 = 4.0 (fixed), misc2 = 0.5 (fixed).
void MushroomParams(int parm1, int parm2, int &misc1, int &misc2);

/// 1x A_Mushroom_MBF: height aim offset for the fireball launched at grid offset (i,j):
/// P_AproxDistance(i,j) * misc1 (integer distance times a fixed-point multiplier).
int MushroomAimZ(int i, int j, int misc1);

/// 1x A_PlaySound_MBF (p_enemy.c:6761): parm2 != 0 plays the sound unattached to the object.
bool PlaySoundIsGlobal(int parm2);

/// 1x A_RandomJump_MBF (p_enemy.c:6771-6785): the roll (0..255) must be below parm2.
bool RandomJumpTaken(int roll, int parm2);

/// 1x A_KeepChasing_MBF (p_enemy.c:2632): the monster only moves while movecount is non-zero.
bool KeepChasingMoves(int movecount);

/// 1x A_Scratch_MBF (p_enemy.c:6736-6757): the melee attack needs a target and it in melee range.
bool ScratchHits(bool has_target, bool in_melee_range);

/// MBF21 (1x tables.h FixedToAngle_EE): fixed-point degrees -> binary angle,
/// (uint32)(((uint64)a * ANG1_EE) >> 16) with ANG1_EE = 0x20000000/45.
unsigned FixedDegreesToAngle(int fixed_degrees);

/// MBF21 (1x tables.h MBF21_angle_to_slope, DSDA AngleToSlope): clamped angle -> slope as a raw
/// 16.16 value, looked up in finetangent.  Angles beyond +-90 degrees give the table ends.
/// NOTE: 1x's "#if 1" branch has the two limits swapped relative to DSDA; this follows DSDA.
int AngleToSlope(int signed_angle);

/// MBF21 (1x p_pspr.c:1250 MBF21_P_Random_hitscan_angle): random angle in (-spread, spread),
/// spread in fixed-point degrees, \p signed_random is P_SignedRandom() (-255..255 ish).
int HitscanSpreadAngle(int spread_fixed_degrees, int signed_random);

/// MBF21 (1x p_enemy.c:7015, 7075): (random % mod + 1) * base, with 1x's guard that
/// non-positive base/mod become 1 (not in DSDA).
int MonsterAttackDamage(int base, int mod, int random);

//==========================================================================
//  Standard detection (1x dehacked.c BDTC_xxx, w_wad.c W_name_prefix_detect, ...)
//==========================================================================

/// The standards a WAD or patch can use.  Values match 1x BDTC_game_detection_e.
enum DetectBit
{
    DET_DOOM = 0x01,
    DET_BOOM = 0x02,
    DET_PRBOOM = 0x04,
    DET_MBF = 0x08,
    DET_MBF21 = 0x10,
    DET_HERETIC = 0x20,
    DET_HEXEN = 0x40,
    DET_STRIFE = 0x80,
    DET_LEGACY = 0x100, ///< Doom Legacy extensions
    DET_EE = 0x200,     ///< Eternity Engine
    DET_DEHEXTRA = 0x400,
    DET_DSDA = 0x800,
    DET_ACP2 = 0x8000 ///< player weapon state changes; has a flag but is not reported
};

/// "who: Name detected" for every standard in \p detect (1x report_detect).
std::vector<std::string> DetectReport(const char *who, unsigned detect);

/// Standards using a BEX [CODEPTR] mnemonic (case insensitive); 0 when unknown.
unsigned ActionDetect(const char *mnemonic);

/// Standards using a BEX thing flag name; 0 for names plain Doom already has.
unsigned FlagNameDetect(const char *name);

/// Standards given away by a lump name (DEHEXTRA sprite and sound lumps, Legacy sounds).
unsigned LumpNameDetect(const char *lumpname);

/// Standards given away by an original linedef type (Boom and Legacy specials).
unsigned LinedefTypeDetect(int doom_special);

/// all_detect |= bits
void AddDetect(State &s, unsigned bits);

/// MBF21 content enables MBF21 (and its actions) outside the non-Doom families.
void ApplyDetect(State &s);

//==========================================================================
//  DeHackEd sprite / frame / state-zero rules
//  (1x dehacked.c:781-1035 remap tables, infoext.c:385-1040 remap levels, zero_states)
//==========================================================================

/// What a DeHackEd "Sprite number" means.  The engine turns this into its own sprite enum.
enum DehSpriteKind
{
    DSK_NULL,           ///< zero/negative: ignore
    DSK_DOOM,           ///< vanilla Doom sprite, index = deh number (0 = TROO ... 137 = TLP2)
    DSK_TNT1,           ///< MBF/prboom 138
    DSK_DOGS,           ///< MBF/prboom 139
    DSK_HERETIC,        ///< Heretic sprite, index 0..83 in Heretic order
    DSK_HERETIC_BLOOD,  ///< Heretic 84 (BLOD), shares the Doom BLUD sprite
    DSK_HERETIC_PLAYER, ///< Heretic 85 (PLAY), shares the Doom PLAY sprite
    DSK_HERETIC_FDTH,   ///< Heretic 86..125, index 0..39 (the FDTH player death sprites)
    DSK_EXTRA           ///< anything else: needs a remapped free sprite slot (index = deh number)
};

struct DehSprite
{
    DehSpriteKind kind = DSK_NULL;
    int index = 0;
    char name[5] = {}; ///< lump name to give an extra sprite, "" when it keeps no name
};

/// 1x DEH_sprite_remapping (dehacked.c:936).  \p heretic selects the Heretic table.
/// Deliberate difference: 1x treats 0 as "null sprite" (it copied the frame test), which would
/// make the Imp sprite TROO unsettable; here 0 is the first Doom sprite and only negatives are null.
DehSprite ClassifySprite(bool heretic, unsigned all_detect, int deh_value);

/// What a Doom-numbered DeHackEd frame means (1x prboom_frame_remap, dehacked.c:795).
enum DehFrameKind
{
    DFK_NULL,    ///< zero/negative -> S_NULL
    DFK_VANILLA, ///< 1..966, the normal Doom table
    DFK_TNT1,    ///< 967
    DFK_DOGS,    ///< 972..998, index 0..26
    DFK_EXTRA    ///< everything else: remapped to a free state
};
struct DehFrame
{
    DehFrameKind kind = DFK_NULL;
    int index = 0;
};
DehFrame ClassifyDoomFrame(int deh_frame);

/// First DeHackEd frame number past the vanilla table; 1x STS_TNT1.
enum { DEH_FIRST_EXTRA_FRAME = 967, DEH_FIRST_EXTRA_SPRITE = 138 };

/// What a DeHackEd sound number means (1x remap_sound, sounds.c:826).
enum DehSfxKind
{
    DSX_NULL, ///< negative: no sound
    DSX_DOOM, ///< 0..108, the vanilla Doom sounds (index = number)
    DSX_DOG,  ///< 109..113, the MBF dog sounds (index 0..4: sight, attack, active, death, pain)
    DSX_NEW   ///< needs a free slot with lump DS<name>
};
struct DehSfx
{
    DehSfxKind kind = DSX_NULL;
    int index = 0;
    char name[9] = {}; ///< lump name without the DS prefix (DSX_NEW)
    int priority = 0;
};

/// Sound numbers 114..120 (sfx_dgpain+1 ..) are the DSDA/MBF21 extension sounds, 500..699 are
/// DEHEXTRA's FRE000..FRE199.  Anything else beyond 113 is named SFXnnn.
/// Deliberate difference: 1x gives the whole 115..120 block the one name "splash" (it passes one
/// reference entry for the block); each sound gets its own name from the 1x table here.
DehSfx ClassifySfx(unsigned all_detect, int deh_value);

/// Clamp a "-remap" style level to 0..5 (1x infoext.c:1019).
int ClampRemapLevel(int level);

/// Numbers right after the predefined table that keep a fixed slot (1x nomap_*_doom_adapt,
/// infoext.c:459, 811): level 0 everything, 1 = 128, 2 = 16, 3 = 64, 4/5 = none.
int NoMapWindow(int level, int pool_size);

/// 1x zero_states default (infoext.c:711): is the DSDA default (TNT1, next = self, tics -1) used
/// for blank states?  \p level is -state_zero: 0 off, 1 on, 2 automatic (MBF21/DEHEXTRA/DSDA).
bool StateZeroDsda(int level, unsigned all_detect);

/// 1x P_Check_FOV (p_sight.c:730): is the direction \p angle_to_target within \p fov (binary
/// angle, total width) centred on \p facing?  Handles the wrap around 0.
bool InFieldOfView(unsigned angle_to_target, unsigned facing, unsigned fov);

/// 1x A_JumpIfHealthBelow_MBF21 (p_enemy.c:7183): the jump happens when health < threshold.
bool JumpIfHealthBelow(int health, int threshold);

/// 1x A_JumpIfTargetCloser_MBF21 / A_JumpIfTracerCloser_MBF21 (p_enemy.c:7245, 7300): the jump
/// happens when the (fixed point) threshold is greater than the distance.
bool JumpIfCloser(int threshold, int distance);

/// 1x P_AproxDistance_mobj (p_maputl.c:88): the Doom octagonal distance approximation of the
/// x and y distances (raw fixed point or plain integers).
int ApproxDistance(int dx, int dy);

/// 1x A_JumpIfFlagsSet_MBF21 (p_enemy.c:7335): all required bits are set in all three words.
bool AllFlagsSet(unsigned flags, unsigned flags2, unsigned flags3, unsigned req1, unsigned req2,
                 unsigned req3);

/// MBF21 "mbf21 flags" as used by action arguments (MBF21 spec / DSDA numbering), split into the
/// Legacy words: three go to flags2, the rest are flags3 in the same order as the spec.
struct Mbf21ArgFlags
{
    bool lograv = false; ///< 0x00001 -> MF2_LOGRAV
    bool boss = false; ///< 0x00200 -> MF2_BOSS
    bool rip = false; ///< 0x20000 -> MF2_RIP
    unsigned mf3 = 0; ///< everything else, as MF3_xxx bits
};
Mbf21ArgFlags ConvertMbf21ArgFlags(unsigned bits);

/// 1x A_MonsterProjectile_MBF21 (p_enemy.c:6948): angle argument, fixed-point degrees ->
/// binary angle, (angle_t)(((int64)a << 16) / 360).
unsigned ProjectileAngle(int fixed_degrees);

/// 1x MBF21_fixed_deg_to_slope (tables.h:169): fixed-point degrees -> raw 16.16 slope.
int FixedDegreesToSlope(int fixed_degrees);

/// MBF21: parameter defaulting; 1x only defaults an argument that was not set by DeHackEd
/// (dehacked.c:1450-1458).
inline int ArgOrDefault(bool was_set, int value, int def) { return was_set ? value : def; }

// Default member initializers must not change the layout these values are copied and compared as.
static_assert(sizeof(State) == 192, "compat::State layout");
static_assert(offsetof(State, doom_etc) == 0 && offsetof(State, deh_detect) == 188, "compat::State layout");
static_assert(sizeof(BoomHeaderResult) == 12 && offsetof(BoomHeaderResult, max_players) == 8, "BoomHeaderResult layout");
static_assert(sizeof(DropoffSetup) == 16 && offsetof(DropoffSetup, dog_jumpdown_max) == 12, "DropoffSetup layout");
static_assert(sizeof(DropoffInput) == 40 && offsetof(DropoffInput, demoversion) == 36, "DropoffInput layout");
static_assert(sizeof(DropoffResult) == 8 && offsetof(DropoffResult, felldown) == 4, "DropoffResult layout");
static_assert(sizeof(TouchyTouch) == 24 && offsetof(TouchyTouch, toucher_z) == 20, "TouchyTouch layout");
static_assert(sizeof(DehMbfBits) == 5, "DehMbfBits layout");
static_assert(sizeof(DehSprite) == 16 && offsetof(DehSprite, name) == 8, "DehSprite layout");
static_assert(sizeof(DehFrame) == 8, "DehFrame layout");
static_assert(sizeof(DehSfx) == 24 && offsetof(DehSfx, priority) == 20, "DehSfx layout");
static_assert(sizeof(Mbf21ArgFlags) == 8 && offsetof(Mbf21ArgFlags, mf3) == 4, "Mbf21ArgFlags layout");

} // namespace compat

#endif // COMPAT_H
