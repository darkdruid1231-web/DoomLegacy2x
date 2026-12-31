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
/// \brief Detection of the standards (Boom, MBF, MBF21, Heretic, ...) a WAD or DeHackEd patch uses.
///
/// Tables are taken from 1x: the BEX [CODEPTR] table (dehacked.c bex_action_table), the BEX flag
/// name table (BEX_flag_name_table), the lump prefix table (infoext.c:974) and the linedef
/// types detected in p_spec.c / p_setup.c.  See compat.h.

#include "compat.h"

#include <cstring>
#include <strings.h>
#include "safe/cstr.h"

namespace compat
{

struct DetectName_t
{
    unsigned bit;
    const char *name;
};

// 1x g_game.c BDTC_to_name
static const DetectName_t detect_names[] = {
    {DET_DOOM, "Doom"},         {DET_BOOM, "Boom"},       {DET_PRBOOM, "PrBoom"},
    {DET_MBF, "MBF"},           {DET_MBF21, "MBF21"},     {DET_HERETIC, "Heretic"},
    {DET_HEXEN, "Hexen"},       {DET_STRIFE, "Strife"},   {DET_LEGACY, "DoomLegacy"},
    {DET_EE, "EternityEngine"}, {DET_DEHEXTRA, "DEHEXTRA"}, {DET_DSDA, "DSDA"},
};

std::vector<std::string> DetectReport(const char *who, unsigned detect)
{
    std::vector<std::string> lines;
    for (size_t i = 0; i < sizeof(detect_names) / sizeof(detect_names[0]); i++)
        if (detect & detect_names[i].bit)
            lines.push_back(std::string(who) + ": " + detect_names[i].name + " detected");
    return lines;
}

struct NameBits
{
    const char *name;
    unsigned bits;
};

static unsigned LookupName(const NameBits *table, size_t n, const char *name)
{
    for (size_t i = 0; i < n; i++)
        if (!safe::strcasecmp(table[i].name, name))
            return table[i].bits;
    return 0;
}

// BEX [CODEPTR] mnemonic -> standards that use it.
static const NameBits action_table[] = {
    {"Lower", DET_DOOM|DET_ACP2},
    {"Raise", DET_DOOM|DET_ACP2},
    {"Punch", DET_DOOM|DET_ACP2},
    {"FirePistol", DET_DOOM|DET_ACP2},
    {"FireShotgun", DET_DOOM|DET_ACP2},
    {"FireShotgun2", DET_DOOM|DET_ACP2},
    {"CheckReload", DET_DOOM|DET_ACP2},
    {"OpenShotgun2", DET_DOOM|DET_ACP2},
    {"LoadShotgun2", DET_DOOM|DET_ACP2},
    {"CloseShotgun2", DET_DOOM|DET_ACP2},
    {"FireCGun", DET_DOOM|DET_ACP2},
    {"FireMissile", DET_DOOM|DET_ACP2},
    {"FirePlasma", DET_DOOM|DET_ACP2},
    {"BFGsound", DET_DOOM|DET_ACP2},
    {"FireBFG", DET_DOOM|DET_ACP2},
    {"Saw", DET_DOOM|DET_ACP2},
    {"ReFire", DET_DOOM|DET_ACP2},
    {"GunFlash", DET_DOOM|DET_ACP2},
    {"Light0", DET_DOOM|DET_ACP2},
    {"Light1", DET_DOOM|DET_ACP2},
    {"Light2", DET_DOOM|DET_ACP2},
    {"WeaponProjectile", DET_MBF21|DET_ACP2},
    {"WeaponBulletAttack", DET_MBF21|DET_ACP2},
    {"WeaponMeleeAttack", DET_MBF21|DET_ACP2},
    {"WeaponSound", DET_MBF21|DET_ACP2},
    {"WeaponAlert", DET_MBF21|DET_ACP2},
    {"WeaponJump", DET_MBF21|DET_ACP2},
    {"ConsumeAmmo", DET_MBF21|DET_ACP2},
    {"CheckAmmo", DET_MBF21|DET_ACP2},
    {"RefireTo", DET_MBF21|DET_ACP2},
    {"GunFlashTo", DET_MBF21|DET_ACP2},
    {"FaceTarget", DET_DOOM},
    {"Look", DET_DOOM},
    {"Chase", DET_DOOM},
    {"Pain", DET_DOOM},
    {"Fall", DET_DOOM},
    {"XScream", DET_DOOM},
    {"Scream", DET_DOOM},
    {"PlayerScream", DET_DOOM},
    {"BFGSpray", DET_DOOM},
    {"Explode", DET_DOOM},
    {"PosAttack", DET_DOOM},
    {"SPosAttack", DET_DOOM},
    {"VileChase", DET_DOOM},
    {"VileStart", DET_DOOM},
    {"VileTarget", DET_DOOM},
    {"VileAttack", DET_DOOM},
    {"StartFire", DET_DOOM},
    {"Fire", DET_DOOM},
    {"FireCrackle", DET_DOOM},
    {"Tracer", DET_DOOM},
    {"SkelWhoosh", DET_DOOM},
    {"SkelFist", DET_DOOM},
    {"SkelMissile", DET_DOOM},
    {"FatRaise", DET_DOOM},
    {"FatAttack1", DET_DOOM},
    {"FatAttack2", DET_DOOM},
    {"FatAttack3", DET_DOOM},
    {"BossDeath", DET_DOOM},
    {"CPosAttack", DET_DOOM},
    {"CPosRefire", DET_DOOM},
    {"TroopAttack", DET_DOOM},
    {"SargAttack", DET_DOOM},
    {"HeadAttack", DET_DOOM},
    {"BruisAttack", DET_DOOM},
    {"SkullAttack", DET_DOOM},
    {"Metal", DET_DOOM},
    {"SpidRefire", DET_DOOM},
    {"BabyMetal", DET_DOOM},
    {"BspiAttack", DET_DOOM},
    {"Hoof", DET_DOOM},
    {"CyberAttack", DET_DOOM},
    {"PainAttack", DET_DOOM},
    {"PainDie", DET_DOOM},
    {"KeenDie", DET_DOOM},
    {"BrainPain", DET_DOOM},
    {"BrainScream", DET_DOOM},
    {"BrainDie", DET_DOOM},
    {"BrainAwake", DET_DOOM},
    {"BrainSpit", DET_DOOM},
    {"SpawnSound", DET_DOOM},
    {"SpawnFly", DET_DOOM},
    {"BrainExplode", DET_DOOM},
    {"Detonate", DET_MBF},
    {"Mushroom", DET_MBF},
    {"Die", DET_MBF},
    {"Spawn", DET_MBF},
    {"Turn", DET_MBF},
    {"Face", DET_MBF},
    {"Scratch", DET_MBF},
    {"PlaySound", DET_MBF},
    {"RandomJump", DET_MBF},
    {"LineEffect", DET_MBF},
    {"KeepChasing", DET_MBF},
    {"SpawnObject", DET_MBF21},
    {"MonsterProjectile", DET_MBF21},
    {"MonsterBulletAttack", DET_MBF21},
    {"MonsterMeleeAttack", DET_MBF21},
    {"NoiseAlert", DET_MBF21},
    {"HealChase", DET_MBF21},
    {"SeekTracer", DET_MBF21},
    {"ClearTracer", DET_MBF21},
    {"FindTracer", DET_MBF21},
    {"RadiusDamage", DET_MBF21},
    {"JumpIfHealthBelow", DET_MBF21},
    {"JumpIfTargetInSight", DET_MBF21},
    {"JumpIfTargetCloser", DET_MBF21},
    {"JumpIfTracerInSight", DET_MBF21},
    {"JumpIfTracerCloser", DET_MBF21},
    {"JumpIfFlagsSet", DET_MBF21},
    {"AddFlags", DET_MBF21},
    {"RemoveFlags", DET_MBF21},
    {"HostageLook", DET_LEGACY},
    {"HostageFlee", DET_LEGACY},
    {"HostageFree", DET_LEGACY},
    {"Panic", DET_LEGACY},
    {"Follow", DET_LEGACY},
    {"Flee", DET_LEGACY},
    {"Bite", DET_LEGACY},
    {"Remove", DET_LEGACY},
    {"Fly", DET_LEGACY},
    {"Jumpup", DET_LEGACY},
    {"Climbwall", DET_LEGACY},
    {"robotidle", DET_LEGACY},
    {"lowcharge", DET_LEGACY},
    {"charge", DET_LEGACY},
    {"avoid", DET_LEGACY},
    {"RSWP_sweep", DET_LEGACY},
    {"RGRB_move", DET_LEGACY},
    {"RGRB_carry", DET_LEGACY},
    {"RSEC_chk", DET_LEGACY},
    {"RSEC_move", DET_LEGACY},
    {"RSEC_atk", DET_LEGACY},
    {"trashrecv", DET_LEGACY},
    {"boxgive", DET_LEGACY},
    {"boxrecv", DET_LEGACY},
    {"Nailbomb", DET_EE},
    {"StartScript", DET_EE},
    {"PlayerStartScript", DET_EE},
    {"SetFlags", DET_EE},
    {"UnSetFlags", DET_EE},
    {"BetaSkullAttack", DET_EE},
    {"GenRefire", DET_EE},
    {"FireGrenade", DET_EE},
    {"FireCustomBullets", DET_EE},
    {"FirePlayerMissile", DET_EE},
    {"CustomPlayerMelee", DET_EE},
    {"GenTracer", DET_EE},
    {"BFG11KHit", DET_EE},
    {"BouncingBFG", DET_EE},
    {"BFGBurst", DET_EE},
    {"FireOldBFG", DET_EE},
    {"Stop", DET_EE},
    {"PlayerThunk", DET_EE},
    {"MissileAttack", DET_EE},
    {"MissileSpread", DET_EE},
    {"BulletAttack", DET_EE},
    {"HealthJump", DET_EE},
    {"CounterJump", DET_EE},
    {"CounterSwitch", DET_EE},
    {"SetCounter", DET_EE},
    {"CopyCounter", DET_EE},
    {"CounterOp", DET_EE},
    {"SetTics", DET_EE},
    {"AproxDistance", DET_EE},
    {"ShowMessage", DET_EE},
    {"RandomWalk", DET_EE},
    {"TargetJump", DET_EE},
    {"ThingSummon", DET_EE},
    {"KillChildren", DET_EE},
    {"WeaponCtrJump", DET_EE},
    {"WeaponCtrSwitch", DET_EE},
    {"WeaponSetCtr", DET_EE},
    {"WeaponCopyCtr", DET_EE},
    {"WeaponCtrOp", DET_EE},
    {"AmbientThinker", DET_EE},
    {"SteamSpawn", DET_EE},
    {"EjectCasing", DET_EE},
    {"CasingThrust", DET_EE},
    {"JumpIfNoAmmo", DET_EE},
    {"CheckReloadEx", DET_EE},
    {"PainNukeSpec", DET_EE},
    {"SorcNukeSpec", DET_EE},
    {"SpawnGlitter", DET_HERETIC|DET_EE},
    {"AccelGlitter", DET_HERETIC|DET_EE},
    {"SpawnAbove", DET_HERETIC|DET_EE},
    {"HticDrop", DET_HERETIC|DET_EE},
    {"HticTracer", DET_HERETIC|DET_EE},
    {"HticExplode", DET_HERETIC|DET_EE},
    {"HticBossDeath", DET_HERETIC|DET_EE},
    {"MummyAttack", DET_HERETIC},
    {"MummyAttack2", DET_HERETIC},
    {"MummySoul", DET_HERETIC},
    {"ClinkAttack", DET_HERETIC},
    {"BlueSpark", DET_HERETIC},
    {"GenWizard", DET_HERETIC},
    {"WizardAtk1", DET_HERETIC},
    {"WizardAtk2", DET_HERETIC},
    {"WizardAtk3", DET_HERETIC},
    {"SorcererRise", DET_HERETIC},
    {"Srcr1Attack", DET_HERETIC},
    {"Srcr2Decide", DET_HERETIC},
    {"Srcr2Attack", DET_HERETIC},
    {"Sor1Chase", DET_HERETIC},
    {"Sor1Pain", DET_HERETIC},
    {"Sor2DthInit", DET_HERETIC},
    {"Sor2DthLoop", DET_HERETIC},
    {"PodPain", DET_HERETIC},
    {"RemovePod", DET_HERETIC},
    {"MakePod", DET_HERETIC},
    {"KnightAttack", DET_HERETIC},
    {"DripBlood", DET_HERETIC},
    {"BeastAttack", DET_HERETIC},
    {"BeastPuff", DET_HERETIC},
    {"SnakeAttack", DET_HERETIC},
    {"SnakeAttack2", DET_HERETIC},
    {"VolcanoBlast", DET_HERETIC},
    {"VolcBallImpact", DET_HERETIC},
    {"MinotaurDecide", DET_HERETIC},
    {"MinotaurAtk1", DET_HERETIC},
    {"MinotaurAtk2", DET_HERETIC},
    {"MinotaurAtk3", DET_HERETIC},
    {"MinotaurCharge", DET_HERETIC},
    {"MntrFloorFire", DET_HERETIC},
    {"LichFire", DET_HERETIC},
    {"LichWhirlwind", DET_HERETIC},
    {"LichAttack", DET_HERETIC},
    {"WhirlwindSeek", DET_HERETIC},
    {"LichIceImpact", DET_HERETIC},
    {"LichFireGrow", DET_HERETIC},
    {"ImpChargeAtk", DET_HERETIC},
    {"ImpMeleeAtk", DET_HERETIC},
    {"ImpMissileAtk", DET_HERETIC},
    {"ImpDeath", DET_HERETIC},
    {"ImpXDeath1", DET_HERETIC},
    {"ImpXDeath2", DET_HERETIC},
    {"ImpExplode", DET_HERETIC},
    {"PhoenixPuff", DET_HERETIC},
    {"PlayerSkull", DET_HERETIC},
    {"ClearSkin", DET_HERETIC},
    {"SetInvulnerable", DET_HEXEN},
    {"UnSetInvulnerable", DET_HEXEN},
    {"SetReflective", DET_HEXEN},
    {"UnSetReflective", DET_HEXEN},
    {"PigLook", DET_HEXEN},
    {"PigChase", DET_HEXEN},
    {"PigAttack", DET_HEXEN},
    {"PigPain", DET_HEXEN},
    {"HexenExplode", DET_HEXEN},
    {"SerpentUnHide", DET_HEXEN},
    {"SerpentHide", DET_HEXEN},
    {"SerpentChase", DET_HEXEN},
    {"RaiseFloorClip", DET_HEXEN},
    {"LowerFloorClip", DET_HEXEN},
    {"SerpentHumpDecide", DET_HEXEN},
    {"SerpentWalk", DET_HEXEN},
    {"SerpentCheckForAttack", DET_HEXEN},
    {"SerpentChooseAttack", DET_HEXEN},
    {"SerpentMeleeAttack", DET_HEXEN},
    {"SerpentMissileAttack", DET_HEXEN},
    {"SerpentSpawnGibs", DET_HEXEN},
    {"SubTics", DET_HEXEN},
    {"SerpentHeadCheck", DET_HEXEN},
    {"CentaurAttack", DET_HEXEN},
    {"CentaurAttack2", DET_HEXEN},
    {"DropEquipment", DET_HEXEN},
    {"CentaurDefend", DET_HEXEN},
    {"BishopAttack", DET_HEXEN},
    {"BishopAttack2", DET_HEXEN},
    {"BishopMissileWeave", DET_HEXEN},
    {"BishopDoBlur", DET_HEXEN},
    {"SpawnBlur", DET_HEXEN},
    {"BishopChase", DET_HEXEN},
    {"BishopPainBlur", DET_HEXEN},
    {"DragonInitFlight", DET_HEXEN},
    {"DragonFlight", DET_HEXEN},
    {"DragonFlap", DET_HEXEN},
    {"DragonFX2", DET_HEXEN},
    {"PainCounterBEQ", DET_HEXEN},
    {"DemonAttack1", DET_HEXEN},
    {"DemonAttack2", DET_HEXEN},
    {"DemonDeath", DET_HEXEN},
    {"Demon2Death", DET_HEXEN},
    {"WraithInit", DET_HEXEN},
    {"WraithRaiseInit", DET_HEXEN},
    {"WraithRaise", DET_HEXEN},
    {"WraithMelee", DET_HEXEN},
    {"WraithMissile", DET_HEXEN},
    {"WraithFX2", DET_HEXEN},
    {"WraithFX3", DET_HEXEN},
    {"WraithFX4", DET_HEXEN},
    {"WraithLook", DET_HEXEN},
    {"WraithChase", DET_HEXEN},
    {"EttinAttack", DET_HEXEN},
    {"DropMace", DET_HEXEN},
    {"AffritSpawnRock", DET_HEXEN},
    {"AffritRocks", DET_HEXEN},
    {"SmBounce", DET_HEXEN},
    {"AffritChase", DET_HEXEN},
    {"AffritSplotch", DET_HEXEN},
    {"IceGuyLook", DET_HEXEN},
    {"IceGuyChase", DET_HEXEN},
    {"IceGuyAttack", DET_HEXEN},
    {"IceGuyDie", DET_HEXEN},
    {"IceGuyMissileExplode", DET_HEXEN},
    {"CheckFloor", DET_HEXEN},
    {"FreezeDeath", DET_HEXEN},
    {"IceSetTics", DET_HEXEN},
    {"IceCheckHeadDone", DET_HEXEN},
    {"FreezeDeathChunks", DET_HEXEN},
};

unsigned ActionDetect(const char *mnemonic)
{
    return LookupName(action_table, sizeof(action_table) / sizeof(action_table[0]), mnemonic);
}

// BEX thing flag names that belong to one standard (names shared with plain Doom are absent).
static const NameBits flag_table[] = {
    {"TOUCHY", DET_MBF},
    {"BOUNCES", DET_MBF},
    {"FRIEND", DET_MBF},
    {"MF2CLEAR", DET_LEGACY},
    {"FLOORHUGGER", DET_LEGACY},
    {"LOWGRAVITY", DET_HERETIC},
    {"WINDTHRUST", DET_HERETIC},
    {"HERETICBOUNCE", DET_HERETIC},
    {"THRUGHOST", DET_HERETIC},
    {"FLOORCLIP", DET_HERETIC},
    {"SPAWNFLOAT", DET_HERETIC},
    {"NOTELEPORT", DET_HERETIC},
    {"RIPPER", DET_HERETIC},
    {"PUSHABLE", DET_HERETIC},
    {"SLIDE", DET_HERETIC},
    {"PASSMOBJ", DET_HERETIC},
    {"CANNOTPUSH", DET_HERETIC},
    {"BOSS", DET_HERETIC|DET_MBF21},
    {"FIREDAMAGE", DET_HERETIC},
    {"NODAMAGETHRUST", DET_HERETIC},
    {"TELESTOMP", DET_HERETIC},
    {"FLOATBOB", DET_HERETIC|DET_LEGACY},
    {"DONTDRAW", DET_HERETIC},
    {"FEETARECLIPPED", DET_HERETIC},
    {"FLY", DET_HERETIC},
    {"LOGRAV", DET_MBF21},
    {"RIP", DET_MBF21},
    {"SHORTMRANGE", DET_MBF21},
    {"DMGIGNORED", DET_MBF21},
    {"NORADIUSDMG", DET_MBF21},
    {"FORCERADIUSDMG", DET_MBF21},
    {"HIGHERMPROB", DET_MBF21},
    {"RANGEHALF", DET_MBF21},
    {"NOTHRESHOLD", DET_MBF21},
    {"LONGMELEE", DET_MBF21},
    {"MAP07BOSS1", DET_MBF21},
    {"MAP07BOSS2", DET_MBF21},
    {"E1M8BOSS", DET_MBF21},
    {"E2M8BOSS", DET_MBF21},
    {"E3M8BOSS", DET_MBF21},
    {"E4M6BOSS", DET_MBF21},
    {"E4M8BOSS", DET_MBF21},
    {"FULLVOLSOUNDS", DET_MBF21},
    {"HEXENBOUNCE", DET_HEXEN},
    {"DONTBLAST", DET_HEXEN},
    {"ACTIVATEIMPACT", DET_HEXEN},
    {"CANPUSHWALLS", DET_HEXEN},
    {"ACTIVATEMCROSS", DET_HEXEN},
    {"ACTIVATEPCROSS", DET_HEXEN},
    {"CANTLEAVEFLOORPIC", DET_HEXEN},
    {"NONSHOOTABLE", DET_HEXEN},
    {"INVULNERABLE", DET_HEXEN},
    {"DORMANT", DET_HEXEN},
    {"ICEDAMAGE", DET_HEXEN},
    {"SEEKERMISSILE", DET_HEXEN},
    {"REFLECTIVE", DET_HEXEN},
    {"SLIDESONWALLS", DET_LEGACY},
    {"QUICKTORETALIATE", DET_LEGACY},
    {"NOTARGET", DET_LEGACY},
    {"CEILINGHUGGER", DET_LEGACY},
};

unsigned FlagNameDetect(const char *name)
{
    return LookupName(flag_table, sizeof(flag_table) / sizeof(flag_table[0]), name);
}

// 1x infoext.c:974 prefix_detect_table; the character after the prefix must be a digit.
unsigned LumpNameDetect(const char *lumpname)
{
    struct Prefix
    {
        const char *prefix;
        unsigned bits;
    };
    static const Prefix prefixes[] = {
        {"SP", DET_DEHEXTRA},    // sprites
        {"DSFRE", DET_DEHEXTRA}, // sounds
        {"DSSFX", DET_LEGACY},
    };

    unsigned bits = 0;
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++)
    {
        size_t len = strlen(prefixes[i].prefix);
        if (safe::strncasecmp(lumpname, prefixes[i].prefix, len) == 0 && lumpname[len] >= '0' &&
            lumpname[len] <= '9')
            bits |= prefixes[i].bits;
    }
    return bits;
}

// 1x p_spec.c:3374-3575 and p_setup.c:1250-1397: linedef types that give a standard away.
unsigned LinedefTypeDetect(int t)
{
    switch (t)
    {
        case 213: // Boom floor lighting
        case 242: // Boom deep water
        case 260: // Boom transparency
        case 261: // Boom ceiling lighting
            return DET_BOOM;
        case 280: // Legacy water, 3D floors, colormap, fog, lights
        case 281:
        case 282:
        case 289:
        case 300:
        case 301:
        case 302:
        case 303:
        case 304:
        case 305:
        case 306:
            return DET_LEGACY;
        default:
            return 0;
    }
}

void AddDetect(State &s, unsigned bits)
{
    s.all_detect |= bits;
}

// 1x dehacked.c:4465-4470, g_game.c:3311: MBF21 content switches the MBF21 enables on (Doom only).
void ApplyDetect(State &s)
{
    if ((s.all_detect & DET_MBF21) && !s.heretic && !s.hexen && !s.strife)
    {
        s.mbf21 = 1;
        s.mbf21_action = 1;
    }
}

} // namespace compat
