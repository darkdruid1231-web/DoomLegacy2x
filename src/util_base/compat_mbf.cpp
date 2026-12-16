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
/// \brief MBF behaviour switches (dropoff, staylift, pursuit, helpfriend).

#include "compat.h"
#include <cstdint>
#include "tables.h"

namespace compat
{

static const float kStep = 24.0f; // MAX_STEPMOVE, FIXINT(24)

// DemoAdapt_p_map (1x p_map.c:187-217)
DropoffSetup SetupDropoff(const State &s, int dropoff_cvar, int dogjump_cvar, int legacy_version)
{
    DropoffSetup d;
    d.mbf_dropoff = s.mbf && (dropoff_cvar >= 1);
    d.ledgeblock_dog_immune = (dropoff_cvar == 3);
    if (dropoff_cvar == 2) // Auto
    {
        // Not gated by mbf in 1x.
        if (legacy_version >= 148)
        {
            d.mbf_dropoff = 1;
            d.ledgeblock_dog_immune = 1;
        }
    }

    d.dog_step_max = 24.0f;     // Doom, extended
    d.dog_jumpdown_max = 24.0f; // Doom
    if (s.mbf)
    {
        d.dog_jumpdown_max = 128.0f;
        if (dogjump_cvar == 4 && legacy_version >= 148)
        {
            d.mbf_dropoff = 1; // forced
            d.dog_step_max = 48.0f;
        }
    }
    return d;
}

// P_TryMove, dropoff line found (1x p_map.c:2214-2321).
DropoffResult DecideDropoff(const State &s, const DropoffSetup &setup, const DropoffInput &in)
{
    DropoffResult r;
    r.felldown = false;

    // player, missile, shot, puff, flying monster...
    if (in.ignores_dropoff)
    {
        r.result = DROPOFF_RESULT_IGNORE;
        return r;
    }

    const float dropoff_height = in.floorz - in.dropoffz;

    // MBF21: when ledgeblock is off, monsters fall off ledges (Doom 2 map01).
    const bool ledgeblock = s.ledgeblock && in.kind != DROPOFF_DOG_JUMPDOWN &&
                            !(setup.ledgeblock_dog_immune && in.kind == DROPOFF_DOG_STEP) &&
                            !(s.mbf21 && in.scrolling);

    // MBF dropoff
    if (setup.mbf_dropoff && !ledgeblock)
    {
        const bool too_high =
            in.kind == DROPOFF_NONE ||
            (in.kind == DROPOFF_STEP && dropoff_height > kStep) ||
            (in.kind == DROPOFF_DOG_STEP && dropoff_height > setup.dog_step_max) ||
            (in.kind == DROPOFF_DOG_JUMPDOWN &&
             (dropoff_height > setup.dog_jumpdown_max || !in.has_target ||
              in.target_z > in.dropoffz)); // target above the dropoff

        if (too_high)
        {
            if (s.mbf && s.mbf_monkeys)
            {
                if (in.thing_floorz - in.floorz > kStep || in.thing_dropoffz - in.dropoffz > kStep)
                    r.result = DROPOFF_RESULT_BLOCK; // too high for monkeys
                else
                    r.result = DROPOFF_RESULT_IGNORE; // monkeys climb down
            }
            else if (dropoff_height > kStep)
                r.result = DROPOFF_RESULT_BLOCK; // Doom, Boom, normal dropoff test
            else
                r.result = DROPOFF_RESULT_IGNORE;
            return r;
        }

        // Dropoff allowed: did it fall more than 24?
        r.felldown = !in.no_gravity && (in.thing_z - in.floorz > kStep);
        r.result = DROPOFF_RESULT_ALLOW;
        return r;
    }

    // DoomLegacy: standing on something.
    if (in.standing_on_thing)
    {
        r.result = DROPOFF_RESULT_IGNORE;
        return r;
    }

    // Doom, Boom
    if (dropoff_height > kStep)
    {
        if (!s.boom || in.kind == DROPOFF_NONE || ledgeblock)
        {
            r.result = DROPOFF_RESULT_BLOCK;
            return r;
        }
        // Fix demosync bug in mbf compatibility mode.
        if (s.mbf && in.demoversion <= 210)
        {
            r.result = DROPOFF_RESULT_BLOCK;
            return r;
        }
        r.result = DROPOFF_RESULT_ALLOW;
        return r;
    }

    r.result = DROPOFF_RESULT_IGNORE;
    return r;
}

bool IsLiftSpecial(int sp)
{
    switch (sp)
    {
        case 10: case 14: case 15: case 20: case 21: case 22:
        case 47: case 53: case 62: case 66: case 67: case 68:
        case 87: case 88: case 95: case 120: case 121: case 122:
        case 123: case 143: case 162: case 163: case 181: case 182:
        case 144: case 148: case 149: case 211: case 227: case 228:
        case 231: case 232: case 235: case 236:
            return true;
    }
    return false;
}

bool StayOnLiftVeto(int roll)
{
    return roll < 230;
}

// P_SmartMove (1x p_enemy.c:1546)
bool StayOnLift(const State &s, bool has_target, int target_health, bool same_sector_tag,
                bool actor_on_lift)
{
    return s.mbf_staylift && has_target && target_health > 0 && same_sector_tag && actor_on_lift;
}

// p_enemy.c:2251
int PursuitThresholdOnPlayerTarget(const State &s)
{
    return s.mbf_pursuit ? 60 : -1;
}

// p_enemy.c:4324
int PursuitThresholdOnTarget(const State &s, bool actor_is_friend)
{
    if (actor_is_friend)
        return -1;
    return s.mbf_pursuit ? 60 : -1;
}

// p_enemy.c:2933
bool ReconsiderTarget(const State &s, bool multiplayer, bool has_target, bool target_alive,
                      bool target_is_ally, bool actor_is_friend, bool infighting, bool can_see)
{
    if (!has_target || !target_alive)
        return true;
    if (!(s.mbf_pursuit || multiplayer))
        return false;
    // Keep a visible target that is an enemy, or an ally a non-friend may infight.
    const bool keep = (!target_is_ally || (!actor_is_friend && infighting)) && can_see;
    return !keep;
}

bool MissileRangeAfterHit(bool actor_friend, int target_health, bool target_friend,
                          bool target_is_player, bool target_justhit, bool infighting, int roll)
{
    if (!actor_friend)
        return true;
    if (!(target_health > 0))
        return false;
    if (!target_friend)
        return true;
    if (target_is_player)
        return infighting || roll > 128;
    return !target_justhit && roll > 128;
}

bool MissileRangeBlockedByFriendship(bool actor_friend, bool target_friend)
{
    return BothFriend(actor_friend, target_friend);
}

bool FindTargetCandidate(bool actor_friend, bool mo_friend, int mo_health, bool mo_countkill,
                         bool mo_is_lostsoul)
{
    if (SameFriend(mo_friend, actor_friend))
        return false;
    if (!(mo_health > 0))
        return false;
    return mo_countkill || mo_is_lostsoul;
}

bool FindTargetSkipEngaged(bool mutual_targets, bool t2_same_friend_as_mo, int t2_health,
                           int t2_spawnhealth, int roll)
{
    if (!mutual_targets || !(roll > 100))
        return false;
    return !t2_same_friend_as_mo && t2_health * 2 >= t2_spawnhealth;
}

bool HelpFriendStopSearch(int friend_health, int friend_spawnhealth, int roll)
{
    return friend_health * 2 >= friend_spawnhealth && roll < 180;
}

bool HelpFriendSelfPreservation(int health, int spawnhealth)
{
    return health * 3 < spawnhealth;
}

DropoffKind MonsterDropoffKind(bool is_dog, int dogjump, bool has_target, bool target_same_friend,
                               float dist, int roll, float range)
{
    if (!is_dog)
        return DROPOFF_NONE;
    if (dogjump && has_target && target_same_friend && dist < range && roll < 235)
        return DROPOFF_DOG_JUMPDOWN;
    return DROPOFF_DOG_STEP;
}

bool TouchyKills(const TouchyTouch &t)
{
    if (!t.thing_touchy || !t.thing_alive)
        return false;
    if (!(t.thing_armed || t.thing_sentient))
        return false;
    if (!t.toucher_solid)
        return false;
    if (t.same_type && !t.players)
        return false;
    if (!(t.thing_top >= t.toucher_z && t.toucher_top >= t.thing_z))
        return false;
    return !t.pain_skull_pair;
}

float BouncerFloorMomz(float momz, bool nogravity, bool underwater, bool is_float, bool is_dropoff,
                       float mass, float gravity1, float underwater_gravity_add)
{
    momz = -momz; // bounce off the floor
    if (nogravity)
        return momz;
    if (underwater) // underwater, 1x applies gravity instead of the decay factor
        momz += underwater_gravity_add;
    else
        momz *= is_float ? 0.85f : is_dropoff ? 0.70f : 0.45f;
    const float rest = mass * (gravity1 * 4.0f / 256.0f);
    if ((momz < 0 ? -momz : momz) < rest)
        momz = 0;
    return momz;
}

int TeleMethod(int cvar_value, int roll)
{
    static const int auto_table[5][8] = {
        {7, 7, 8, 8, 10, 11, 11, 13},    // easy2
        {6, 7, 8, 9, 10, 11, 12, 13},    // easy1
        {6, 7, 9, 10, 11, 12, 14, 16},   // any
        {9, 0, 12, 13, 16, 15, 16, 17},  // hard1
        {13, 14, 15, 15, 16, 17, 18, 18} // hard2
    };
    if (cvar_value >= 1 && cvar_value <= 5)
        return auto_table[cvar_value - 1][roll & 7];
    return cvar_value;
}

TeleKind TeleKindOf(int method)
{
    if (method >= 16)
        return TELE_DUP;
    if (method >= 12)
        return TELE_SCATTER;
    if (method >= 9)
        return TELE_RATE;
    if (method >= 6)
        return TELE_STUN;
    return TELE_NORMAL;
}

int TeleDelayTics(int method, int ticrate)
{
    // seconds for methods 6..18
    static const int secs[13] = {2, 4, 6, 2, 4, 6, 3, 6, 5, 4, 5, 3, 2};
    if (method < 6 || method > 18)
        return 0;
    return ((secs[method - 6] * ticrate) / 4) << 2;
}

float TeleScatterDist(int method)
{
    static const int dist[7] = {90, 120, 190, 252, 120, 140, 160};
    if (method < 12 || method > 18)
        return 0;
    return dist[method - 12] * 2.0f;
}

int TeleDupThreshold(int method)
{
    static const int per[3] = {255 * 25 / 100, 255 * 40 / 100, 255 * 60 / 100};
    if (method < 16 || method > 18)
        return 0;
    return per[method - 16];
}

int WeaponRecoilValue(int doom_index)
{
    static const int recoil_values[] = {10, 10, 30, 10, 100, 20, 100, 0, 80};
    if (doom_index < 0 || doom_index > 8)
        return 0;
    return recoil_values[doom_index];
}

float GravityAdd(float gravity, bool underwater, bool swimming, bool momz_is_zero)
{
    float add = -gravity;
    if (underwater)
        return swimming ? 0.0f : add / 4;
    if (momz_is_zero)
        add *= 2;
    return add;
}

bool BouncesOffWall(bool mbf, bool bounces, bool variable_friction, bool hit_line, bool is_player,
                    bool z_at_or_below_floor, float friction, float normal_friction)
{
    if (!mbf)
        return false;
    if (bounces)
        return true;
    return variable_friction && hit_line && !is_player && z_at_or_below_floor &&
           friction > normal_friction;
}

void BounceOffWall(float dx, float dy, float &momx, float &momy, bool nogravity)
{
    const float tun = dx * dx + dy * dy;
    if (tun <= 0)
        return; // protection against degenerate walls
    const float mp = (dx * momx + dy * momy) / tun;
    const float mwx = mp * dx;
    const float mwy = mp * dy;
    momx = mwx * 2 - momx;
    momy = mwy * 2 - momy;
    if (!nogravity)
    {
        momx = (momx + mwx) / 2;
        momy = (momy + mwy) / 2;
    }
}

bool BouncerStepTooHigh(bool bounces, bool missile_or_nogravity, bool sentient, float rise)
{
    return bounces && !missile_or_nogravity && !sentient && rise > 16.0f;
}

DehMbfBits ConvertDehNumericMbfBits(unsigned bits)
{
    DehMbfBits r;
    r.touchy = (bits & 0x10000000u) != 0;
    r.bounces = (bits & 0x20000000u) != 0;
    r.friendly = (bits & 0x40000000u) != 0;
    r.translucent = r.floorhugger = false;
    if (bits & 0x80000000u)
    {
        // MF_NOBLOCKMAP, MF_MISSILE, MF_NOGRAVITY, MF_COUNTITEM, MF_SHADOW in the old numbering
        const unsigned hint = 0x10u | 0x10000u | 0x200u | 0x800000u | 0x40000u;
        if (bits & hint)
            r.translucent = true;
        else
            r.floorhugger = true;
    }
    return r;
}

bool JustHitAllowed(bool mbf, bool victim_has_target, bool victims_target_is_source,
                    bool both_friends)
{
    if (!mbf)
        return true;
    return !victim_has_target || victims_target_is_source || !both_friends;
}

// p_enemy.c:2917
bool HelpFriendEnabled(const State &s)
{
    return s.mbf_help_friend != 0;
}

unsigned DegreesToAngle(int degrees)
{
    // p_enemy.c:6724
    uint64_t v = static_cast<uint64_t>(static_cast<int64_t>(degrees));
    return static_cast<uint32_t>((v << 32) / 360);
}

void MushroomParams(int parm1, int parm2, int &misc1, int &misc2)
{
    misc1 = parm1 ? parm1 : (4 << 16);
    misc2 = parm2 ? parm2 : (1 << 15);
}

int MushroomAimZ(int i, int j, int misc1)
{
    int dx = i < 0 ? -i : i;
    int dy = j < 0 ? -j : j;
    int dist = dx + dy - ((dx < dy ? dx : dy) >> 1); // P_AproxDistance
    return dist * misc1;
}

bool PlaySoundIsGlobal(int parm2)
{
    return parm2 != 0;
}

bool RandomJumpTaken(int roll, int parm2)
{
    return roll < parm2;
}

bool KeepChasingMoves(int movecount)
{
    return movecount != 0;
}

bool ScratchHits(bool has_target, bool in_melee_range)
{
    return has_target && in_melee_range;
}

unsigned FixedDegreesToAngle(int a)
{
    const uint64_t ANG1_EE = 0x20000000 / 45;
    return static_cast<uint32_t>((static_cast<uint64_t>(static_cast<int64_t>(a)) * ANG1_EE) >> 16);
}

int AngleToSlope(int a)
{
    const int *tab = reinterpret_cast<const int *>(&finetangent[0]);
    const int ang90 = 0x40000000;
    if (a > ang90)
        return tab[0];
    if (a < -ang90)
        return tab[FINEANGLES / 2 - 1];
    return tab[(static_cast<unsigned>(ang90) - static_cast<unsigned>(a)) >> ANGLETOFINESHIFT];
}

bool InFieldOfView(unsigned angle, unsigned facing, unsigned fov)
{
    unsigned fov2 = fov / 2;
    unsigned minang = facing - fov2;
    unsigned maxang = facing + fov2;
    return (minang > maxang) ? (angle >= minang) || (angle <= maxang)
                             : (angle >= minang) && (angle <= maxang);
}

bool JumpIfHealthBelow(int health, int threshold)
{
    return health < threshold;
}

bool JumpIfCloser(int threshold, int distance)
{
    return threshold > distance;
}

int ApproxDistance(int dx, int dy)
{
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    return (dx < dy) ? dx + dy - (dx >> 1) : dx + dy - (dy >> 1);
}

bool AllFlagsSet(unsigned f1, unsigned f2, unsigned f3, unsigned r1, unsigned r2, unsigned r3)
{
    return (((~f1) & r1) | ((~f2) & r2) | ((~f3) & r3)) == 0;
}

Mbf21ArgFlags ConvertMbf21ArgFlags(unsigned bits)
{
    Mbf21ArgFlags r;
    r.lograv = (bits & 0x00001) != 0;
    r.boss = (bits & 0x00200) != 0;
    r.rip = (bits & 0x20000) != 0;
    // SHORTMRANGE..LONGMELEE, MAP07BOSS1..E4M8BOSS and FULLVOLSOUNDS keep their order
    r.mf3 = ((bits & 0x001FE) >> 1) | ((bits & 0x1FC00) >> 2) | ((bits & 0x40000) >> 3);
    return r;
}

unsigned ProjectileAngle(int a)
{
    return static_cast<uint32_t>((static_cast<int64_t>(a) * 65536) / 360);
}

int FixedDegreesToSlope(int a)
{
    int ang = a < 0 ? -static_cast<int>(FixedDegreesToAngle(-a)) : static_cast<int>(FixedDegreesToAngle(a));
    return AngleToSlope(ang);
}

int HitscanSpreadAngle(int spread, int signed_random)
{
    int spread_abs = spread < 0 ? -spread : spread;
    int64_t spread_bam = FixedDegreesToAngle(spread_abs);
    return static_cast<int>((spread_bam * signed_random) / 255);
}

int AmmoAfterShot(bool mbf21, int ammo, int used)
{
    ammo -= used;
    if (mbf21 && ammo < 0)
        ammo = 0;
    return ammo;
}

int DehGroupId(int deh_group0, int value, bool &ok)
{
    ok = value >= 0;
    if (!ok)
        return 0;
    if (value > 0xFF - deh_group0)
        value = int(unsigned(value) % 251u); // fold, 1x does not reject
    return value + deh_group0;
}

bool ProjectileImmune(int tar_group, int src_group, bool same_type, bool same_actor)
{
    if (tar_group == PG_DEFAULT)
        return same_type; // immune from the same type
    if (tar_group == PG_NO_IMMUNITY)
        return same_actor; // no immunity, not even from the own type
    return tar_group == src_group; // immune from the group
}

bool InfightImmune(int tar_group, int src_group)
{
    return tar_group != IG_DEFAULT && tar_group == src_group;
}

bool SplashImmune(int tar_group, int src_group)
{
    return tar_group != SG_DEFAULT && tar_group == src_group;
}

int MonsterAttackDamage(int base, int mod, int random)
{
    if (base <= 0)
        base = 1;
    if (mod <= 0)
        mod = 1;
    return (random % mod + 1) * base;
}

} // namespace compat
