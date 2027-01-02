// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: p_pspr.cpp 531 2008-11-02 09:03:56Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2007 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Weapon sprite animation, weapon objects.
/// Action functions for weapons.

#include "command.h"
#include "cvars.h"
#include "d_event.h"
#include "doomdef.h"

#include "g_actor.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_input.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"

#include "g_damage.h"
#include "p_enemy.h"
#include "compat.h"
#include "dehacked.h"
#include "p_maputl.h"
#include "p_pspr.h"

#include "m_random.h"
#include "r_presentation.h"
#include "sounds.h"
#include "tables.h"

// TESTING: play any creature!
// changes: S_PLAY => info->spawnstate
// S_PLAY_ATK1 => info->missilestate
// S_PLAY_ATK2 => info->missilestate+1

// changes to the best owned weapon for which the player has ammo
void PlayerPawn::UseFavoriteWeapon()
{
    if (pendingweapon != wp_none)
        return; // already changing weapon

    int priority = -1;

    for (int i = 0; i < NUMWEAPONS; i++)
        if (weaponowned[i] && player->options.weaponpref[i] > priority)
        {
            int c;
            ammotype_t at = weaponinfo[i].ammo;
            if (at == am_manaboth) // damn!
                c = min(ammo[am_mana1], ammo[am_mana2]);
            else if (at == am_noammo)
                // Fist, chainsaw, staff, and the other weapons with no ammo type.
                // ammo[-1] is not a slot; 1.48.18 still selected these when owned
                // because their ammo-per-shot is 0 and the stray read was >= 0.
                c = weaponinfo[i].ammopershoot;
            else
                c = ammo[at];

            if (c >= weaponinfo[i].ammopershoot)
            {
                pendingweapon = weapontype_t(i);
                priority = player->options.weaponpref[i];
            }
        }

    if (pendingweapon == readyweapon)
        pendingweapon = wp_none;
}

//
// Called at start of level for each player.
//
void PlayerPawn::SetupPsprites()
{
    // remove all psprites
    for (int i = 0; i < NUMPSPRITES; i++)
    {
        psprites[i].state = NULL;
        psprites[i].tics = 0;
        psprites[i].sx = 0;
        psprites[i].sy = WEAPONBOTTOM;
    }

    // spawn the gun
    pendingweapon = readyweapon;
    BringUpWeapon();
}

void PlayerPawn::SetPsprite(int position, weaponstate_t *st, bool call)
{
    pspdef_t *psp = &psprites[position];

    do
    {
        if (st == &weaponstates[S_WNULL])
        {
            // object removed itself
            psp->state = NULL;
            break;
        }
#ifdef PARANOIA
        //      if(stnum>=NUMWEAPONSTATES)
        //	I_Error("P_SetPsprite : state %d unknown\n",stnum);
#endif
        psp->state = st;
        psp->tics = st->tics; // could be 0

        // Set coordinates.
        if (st->misc1)
            psp->sx = st->misc1;

        if (st->misc2)
            psp->sy = st->misc2;

        if (st->action && call)
        {
            // Call action routine.
            st->action(this, psp);
            if (!psp->state)
                break;
        }
        st = psp->state->nextstate;
    } while (!psp->tics); // An initial state of 0 could cycle through.
}

//
// Called every tic by player thinking routine.
//
void PlayerPawn::MovePsprites()
{
    int i;
    pspdef_t *psp = &psprites[0];
    //  state_t  *st;

    for (i = 0; i < NUMPSPRITES; i++, psp++)
    {
        // a null state means not active
        if (psp->state)
        {
            // drop tic count and possibly change state

            // a -1 tic count never changes
            if (psp->tics != -1)
            {
                psp->tics--;
                if (!psp->tics)
                    SetPsprite(i, psp->state->nextstate);
            }
        }
    }

    psprites[ps_flash].sx = psprites[ps_weapon].sx;
    psprites[ps_flash].sy = psprites[ps_weapon].sy;
}

//
// P_CalcSwing
//
/* BP: UNUSED

   fixed_t         swingx;
   fixed_t         swingy;

   void P_CalcSwing (PlayerPawn *p)
   {
   fixed_t     swing;
   int         angle;

   // OPTIMIZE: tablify this.
   // A LUT would allow for different modes,
   //  and add flexibility.

   swing = player->bob;

   angle = (FINEANGLES/70*cmap.leveltic)&FINEMASK;
   swingx = FixedMul ( swing, finesine[angle]);

   angle = (FINEANGLES/70*cmap.leveltic+FINEANGLES/2)&FINEMASK;
   swingy = -FixedMul ( swingx, finesine[angle]);
   }
*/

//
// Starts bringing the pending weapon up
// from the bottom of the screen.
// Uses player
//
void PlayerPawn::BringUpWeapon()
{
    if (pendingweapon == wp_none)
    {
        if (readyweapon == wp_none)
            return; // well, no weapon held
        else
            pendingweapon = readyweapon;
    }

#ifdef PARANOIA
    if (pendingweapon >= NUMWEAPONS)
    {
        I_Error("P_BringUpWeapon : pendingweapon %d\n", pendingweapon);
    }
#endif

    weaponstatenum_t newstate = weaponinfo[pendingweapon].upstate;

    switch (pendingweapon)
    {
        case wp_chainsaw:
            S_StartAttackSound(this, sfx_sawup);
            break;
        case wp_gauntlets:
            S_StartAttackSound(this, sfx_gntact);
            break;
        case wp_timons_axe:
            if (ammo[am_mana1])
                newstate = S_FAXEUP_G;
            break;
        default:
            break;
    }

    pendingweapon = wp_none;
    attackphase = 0;
    psprites[ps_weapon].sy = WEAPONBOTTOM;

    SetPsprite(ps_weapon, newstate);
}

bool PlayerPawn::HasAmmoFor(int w) const
{
    const weaponinfo_t &wi = weaponinfo[w];
    const int count = wi.ammopershoot; // varies
    switch (wi.ammo)
    {
        case am_noammo: // not a slot of ammo[]
            return true;
        case am_manaboth:
            return ammo[am_mana1] >= count && ammo[am_mana2] >= count;
        default:
            return ammo[wi.ammo] >= count;
    }
}

// Returns true if there is enough ammo to shoot.
// If not, selects the next weapon to use.
bool PlayerPawn::CheckAmmo()
{
    if (HasAmmoFor(readyweapon))
        return true;

    // Out of ammo, pick a weapon to change to.
    UseFavoriteWeapon();

    // Now set appropriate weapon overlay.
    SetPsprite(ps_weapon, weaponinfo[readyweapon].downstate);

    return false;
}

void PlayerPawn::FireWeapon()
{
    weaponstatenum_t newstate;

    if (!CheckAmmo())
        return;

    if (player)
    {
        player->shots++;
        player->feats.fired++;
    }

    // go to melee state (later move to shooting state if needed....)
    pres->SetAnim(presentation_t::Melee);
    //  P_SetMobjState(player->mo, PStateAttack[player->class]); // S_PLAY_ATK1);

    if (readyweapon == wp_timons_axe && ammo[am_mana1] > 0)
        newstate = S_FAXEATK_G1;
    else
    {
        newstate = refire ? weaponinfo[readyweapon].holdatkstate : weaponinfo[readyweapon].atkstate;

        // Play the sound for the initial gauntlet attack
        if (readyweapon == wp_gauntlets && !refire)
            S_StartSound(this, sfx_gntuse);
    }

    SetPsprite(ps_weapon, newstate);
    if (!(weaponinfo[readyweapon].flags & WPF_SILENT)) // MBF21 WPF_SILENT: do not wake monsters
        P_NoiseAlert(this, this);
}

//
// Player died, so put the weapon away.
//
void PlayerPawn::DropWeapon()
{
    SetPsprite(ps_weapon, weaponinfo[readyweapon].downstate);
}

//
// The player can fire the weapon
// or change to another weapon at this time.
// Follows after getting weapon up,
// or after previous attack/fire sequence.
//
void A_WeaponReady(PlayerPawn *p, pspdef_t *psp)
{
    // get out of attack state
    int anim = p->pres->GetAnim();
    if (anim == presentation_t::Shoot || anim == presentation_t::Melee)
        p->pres->SetAnim(presentation_t::Idle);

    if (p->readyweapon == wp_chainsaw && psp->state == &weaponstates[S_SAW])
    {
        S_StartAttackSound(p, sfx_sawidl);
    }
    // Check for staff PL2 active sound
    if ((p->readyweapon == wp_staff) && (psp->state == &weaponstates[S_STAFFREADY2_1]) &&
        P_Random() < 128)
    {
        S_StartAttackSound(p, sfx_stfcrk);
    }

    // check for change
    //  if player is dead, put the weapon away
    if (p->pendingweapon != wp_none || (p->flags & MF_CORPSE))
    {
        // change weapon
        //  (pending weapon should allready be validated)
        p->SetPsprite(ps_weapon, p->weaponinfo[p->readyweapon].downstate);
        return;
    }

    // check for fire
    //  1x p_pspr.c:628: weapons with WPF_NO_AUTOFIRE (missile launcher, bfg) do not auto fire
    if (p->player->cmd.buttons & ticcmd_t::BT_ATTACK)
    {
        if (!p->attackdown || !(p->weaponinfo[p->readyweapon].flags & WPF_NO_AUTOFIRE))
        {
            p->attackdown = true;
            p->FireWeapon();
            return; // 1x p_pspr.c:650 and Heretic/Hexen A_WeaponReady: firing skips the weapon bob
        }
    }
    else
        p->attackdown = false;

    if (!((game.mode == gm_heretic || game.mode == gm_hexen) && p->morphTics))
    {
        // 1x p_pspr.c:655: bob the weapon based on movement speed, in a half arc. The sy decides
        // when the weapon has been lowered, so this is part of the game state.
        unsigned angf = (128 * p->mp->maptic) & FINEMASK;
        auto fm = [](int a, fixed_t b) { return (int)(((long long)a * b.value()) >> 16); };
        psp->sx = fixed_t(65536 + fm(p->bob, finecosine[angf]), true);
        angf &= (FINEANGLES / 2) - 1;
        psp->sy = fixed_t((WEAPONTOP << 16) + fm(p->bob, finesine[angf]), true);
    }
}

//
// A_ReFire
// The player can re-fire the weapon
// without lowering it entirely.
//
void A_ReFire(PlayerPawn *p, pspdef_t *psp)
{

    // check for fire
    //  (if a weaponchange is pending, let it go through instead)
    if ((p->player->cmd.buttons & ticcmd_t::BT_ATTACK) && p->pendingweapon == wp_none && p->health)
    {
        p->refire++;
        p->FireWeapon();
    }
    else
    {
        p->refire = 0;
        p->CheckAmmo();
    }
}

void A_CheckReload(PlayerPawn *p, pspdef_t *psp)
{
    p->CheckAmmo();
#if 0
  if (p->ammo[am_shell] < 2)
    p->SetPsprite(ps_weapon, S_DSNR1);
#endif
}

//
// A_Lower
// Lowers current weapon,
//  and changes weapon at bottom.
//
void A_Lower(PlayerPawn *p, pspdef_t *psp)
{
    if (p->morphTics)
        psp->sy = WEAPONBOTTOM;
    else
        psp->sy += LOWERSPEED;

    // Not yet down.
    if (psp->sy < WEAPONBOTTOM)
        return;

    if (p->flags & MF_CORPSE)
    {
        // Pawn is dead, so keep the weapon off screen.
        psp->sy = WEAPONBOTTOM;
        p->SetPsprite(ps_weapon, S_WNULL);
        return;
    }

    // The old weapon has been lowered off the screen,
    // so change the weapon and start raising it
    p->readyweapon = p->pendingweapon;
    p->BringUpWeapon();
}

//
// A_Raise
//
void A_Raise(PlayerPawn *p, pspdef_t *psp)
{
    psp->sy -= RAISESPEED;

    if (psp->sy > WEAPONTOP)
        return;

    psp->sy = WEAPONTOP;

    // The weapon has been raised all the way,
    //  so change to the ready state.
    if (p->readyweapon == wp_timons_axe && p->ammo[am_mana1])
        p->SetPsprite(ps_weapon, S_FAXEREADY_G);
    else
        p->SetPsprite(ps_weapon, p->weaponinfo[p->readyweapon].readystate);
}

/// 1x weapon order index for recoil_values (p_pspr.c:789), -1 for non-Doom weapons.
static int RecoilIndex(weapontype_t w)
{
    switch (w)
    {
    case wp_fist:
        return 0;
    case wp_pistol:
        return 1;
    case wp_shotgun:
        return 2;
    case wp_chaingun:
        return 3;
    case wp_missile:
        return 4;
    case wp_plasma:
        return 5;
    case wp_bfg:
        return 6;
    case wp_chainsaw:
        return 7;
    case wp_supershotgun:
        return 8;
    default:
        return -1;
    }
}

/// 1x A_fire_flash_recoil (p_pspr.c:804): start the muzzle flash and, with weaponrecoil on, push
/// the player backwards. The recoil is in step with the flash, not with the trigger (the BFG delay).
static void A_FireFlashRecoil(PlayerPawn *p, int flash_state_offset)
{
    p->SetPsprite(ps_flash,
                  weaponstatenum_t(p->weaponinfo[p->readyweapon].flashstate + flash_state_offset));

    // killough 3/27/98: prevent recoil in no-clipping mode
    if (cv_weapon_recoil.value && !(p->cheats & CF_NOCLIP))
        p->Thrust(p->yaw + ANG180, compat::WeaponRecoilThrust(RecoilIndex(p->readyweapon)));
}

/// 1x MBF21_subtract_ammo (p_pspr.c:460): ammo use of the Doom weapons.  \p used is the vanilla
/// amount, above 0xFFF0 it means the weapon's ammo per shot.  With MBF21 content "Ammo per shot"
/// overrides it and the ammo never goes below zero.
static void SubtractAmmo(PlayerPawn *p, unsigned used)
{
    const weaponinfo_t &wi = p->weaponinfo[p->readyweapon];
    if (used > 0xFFF0)
        used = wi.ammopershoot;

    if (wi.ammo == am_noammo)
        return;

    bool mbf21 = compat::Get().mbf21;
    if (mbf21)
    {
        if (wi.eflags & WEF_MBF21_PER_SHOT)
            used = wi.ammopershoot;
    }
    p->ammo[wi.ammo] = compat::AmmoAfterShot(mbf21, p->ammo[wi.ammo], int(used));
}

//
// A_GunFlash
//
void A_GunFlash(PlayerPawn *p, pspdef_t *psp)
{
    p->pres->SetAnim(presentation_t::Shoot);
    A_FireFlashRecoil(p, 0);
}

//
// WEAPON ATTACKS
//

//
// A_Punch
//
void A_Punch(PlayerPawn *p, pspdef_t *psp)
{
    int damage = (P_Random() % 10 + 1) << 1;

    if (p->powers[pw_strength])
        damage *= 10;

    angle_t angle = p->yaw;
    angle += P_SignedRandom() << 18;

    float sine;
    // 1x p_pspr.c:852: MBF autoaim prefers enemies over friends
    Actor *aimed = p->AimLineAttack(angle, MELEERANGE, sine, true);
    if (P_MbfAI() && !aimed)
        p->AimLineAttack(angle, MELEERANGE, sine, false);
    PuffType = MT_NONE;
    Actor *targ = p->LineAttack(angle, MELEERANGE, sine, damage);

    // turn to face target
    if (targ)
    {
        S_StartAttackSound(p, sfx_punch);
        p->yaw = R_PointToAngle2(p->pos, targ->pos);
    }
    /*
    else if (p->info->nproj != MT_NONE)
      {
        // this way e.g. revenants can both hit and shoot...
        p->SpawnPlayerMissile(p->info->nproj);
      }
    */
}

//
// A_Saw
//
void A_Saw(PlayerPawn *p, pspdef_t *psp)
{
    int damage = 2 * (P_Random() % 10 + 1);
    angle_t angle = p->yaw + (P_SignedRandom() << 18);

    // use meleerange + 1 se the puff doesn't skip the flash
    float sine;
    p->AimLineAttack(angle, MELEERANGE, sine);
    PuffType = MT_PUFF;
    Actor *targ = p->LineAttack(angle, MELEERANGE, sine, damage, dt_cutting | dt_norecoil);

    if (!targ)
    {
        S_StartAttackSound(p, sfx_sawful);
        return;
    }

    S_StartAttackSound(p, sfx_sawhit);

    // turn to face target
    angle = R_PointToAngle2(p->pos, targ->pos);
    // cppcheck-suppress oppositeInnerCondition -- unsigned angle arithmetic: wrapping is intentional
    if (angle - p->yaw > ANG180)
    {
        // Legacy divides an unsigned angle here, so it always turns a full step; vanilla Doom compares signed
        const bool well_past = VanillaDoomDemo() ? signed(angle - p->yaw) < -signed(ANG90 / 20)
                                                 : angle - p->yaw < -ANG90 / 20;
        if (well_past)
            p->yaw = angle + ANG90 / 21;
        else
            p->yaw -= ANG90 / 20;
    }
    else
    {
        if (angle - p->yaw > ANG90 / 20)
            p->yaw = angle - ANG90 / 21;
        else
            p->yaw += ANG90 / 20;
    }
    p->eflags |= MFE_JUSTATTACKED;
}

//
// A_FireMissile : rocket launcher fires a rocket
//
void A_FireMissile(PlayerPawn *p, pspdef_t *psp)
{
    SubtractAmmo(p, 0xFFFF);
    p->SpawnPlayerMissile(MT_ROCKET);
}

//
// A_FireBFG
//
void A_FireBFG(PlayerPawn *p, pspdef_t *psp)
{
    SubtractAmmo(p, 0xFFFF);
    p->SpawnPlayerMissile(MT_BFG);
}

//
// A_FirePlasma
//
void A_FirePlasma(PlayerPawn *p, pspdef_t *psp)
{
    SubtractAmmo(p, 0xFFFF);
    A_FireFlashRecoil(p, P_Random() & 1);
    p->SpawnPlayerMissile(MT_PLASMA);
}

//
// P_BulletSlope
// Sets a slope so a near miss is at aproximately
// the height of the intended target
//

// added:16-02-98: Fab comments: autoaim for the bullet-type weapons
float P_BulletSlope(PlayerPawn *p)
{
    angle_t an = p->yaw;
    float sine;
    Actor *targ;
    // added:18-02-98: if AUTOAIM, try to aim at something
    if (!p->player->options.autoaim || !cv_allowautoaim.value)
        goto notargetfound;

    // see which target is to be aimed at
    targ = p->AimLineAttack(an, AIMRANGE, sine);
    if (targ)
        return sine;

    an += 1 << 26;
    targ = p->AimLineAttack(an, AIMRANGE, sine);
    if (targ)
        return sine;

    an -= 2 << 26;
    targ = p->AimLineAttack(an, AIMRANGE, sine);
    if (targ)
        return sine;

notargetfound:
    if (game.mode == gm_heretic)
    {
        // vanilla Heretic P_BulletSlope: slope = lookdir / 173 (exactly 0 when level; the sine
        // table's first entry is not 0). LineAttack takes a sine, so convert the slope.
        const double unit = 0.3 * (double(ANG45) / 45.0);
        int lookdir = int(floor(double(int32_t(p->pitch)) / unit + 0.5));
        double slope = double((lookdir * 65536) / 173) / 65536.0;
        return float(slope / sqrt(1.0 + slope * slope));
    }
    return Sin(p->pitch).Float();
}

//
// P_GunShot
//
// added:16-02-98: used only for player (pistol,shotgun,chaingun)
//                supershotgun use p_lineattack directely
static float bulletsine;

static void P_GunShot(PlayerPawn *p, bool accurate)
{
    int damage = 5 * (P_Random() % 3 + 1);
    angle_t angle = p->yaw;
    float sine = bulletsine;

    if (!accurate)
    {
        angle += P_SignedRandom() << 18;
        if (game.demoversion >= 129) // 1x has no vertical scatter, so old demos must not have it
            sine += RandomGauss() / 16; // TEST vertical scatter
    }

    PuffType = MT_PUFF;
    p->LineAttack(angle, MISSILERANGE, sine, damage);
}

//
// A_FirePistol
//
void A_FirePistol(PlayerPawn *p, pspdef_t *psp)
{
    S_StartAttackSound(p, sfx_pistol);
    p->pres->SetAnim(presentation_t::Shoot);

    SubtractAmmo(p, 1);
    A_FireFlashRecoil(p, 0);

    bulletsine = P_BulletSlope(p);
    P_GunShot(p, !p->refire);
}

//
// A_FireShotgun
//
void A_FireShotgun(PlayerPawn *p, pspdef_t *psp)
{
    S_StartAttackSound(p, sfx_shotgn);
    p->pres->SetAnim(presentation_t::Shoot);

    SubtractAmmo(p, 1);
    A_FireFlashRecoil(p, 0);

    bulletsine = P_BulletSlope(p);
    for (int i = 0; i < 7; i++)
        P_GunShot(p, false);
}

//
// A_FireShotgun2 (SuperShotgun)
//
void A_FireShotgun2(PlayerPawn *p, pspdef_t *psp)
{
    S_StartAttackSound(p, sfx_dshtgn);
    p->pres->SetAnim(presentation_t::Shoot);

    SubtractAmmo(p, 2);

    A_FireFlashRecoil(p, 0);

    bulletsine = P_BulletSlope(p);
    PuffType = MT_PUFF;

    // 1x A_FireShotgun2 adds a P_SignedRandom slope to bulletslope. RandomS()
    // skipped those two play rolls per pellet and desynced registered demos.
    float aim_c = sqrtf(1.0f - bulletsine * bulletsine);
    if (aim_c < 1.0e-4f)
        aim_c = 1.0e-4f;
    float aimslope = bulletsine / aim_c;
    int aimslope_fx = int(lrintf(aimslope * 65536.0f));
    if (game.mode < gm_heretic && bulletsine != 0.0f)
        aimslope_fx = doom_aimslope;
    else if (game.mode < gm_heretic)
        aimslope_fx = 0;

    for (int i = 0; i < 20; i++)
    {
        int damage;
        angle_t angle;
        int slope_spread;
        // 1x p_pspr.c: demoversion 115..143 draws slope, damage, then angle.
        if (game.demoversion > 114 && game.demoversion < 144)
        {
            slope_spread = P_SignedRandom();
            damage = 5 * (P_Random() % 3 + 1);
            angle = p->yaw + (P_SignedRandom() << 19);
        }
        else
        {
            // Boom / vanilla / current: damage, angle, slope
            damage = 5 * (P_Random() % 3 + 1);
            angle = p->yaw + (P_SignedRandom() << 19);
            slope_spread = P_SignedRandom();
        }
        const int slope_fx = aimslope_fx + (slope_spread << 5);
        const float slope = float(slope_fx) / 65536.0f;
        const float sine = slope / sqrtf(1.0f + slope * slope);
        p->LineAttack(angle, MISSILERANGE, sine, damage);
    }
}

void A_OpenShotgun2(PlayerPawn *p, pspdef_t *psp)
{
    S_StartAttackSound(p, sfx_dbopn);
}

void A_LoadShotgun2(PlayerPawn *p, pspdef_t *psp)
{
    S_StartAttackSound(p, sfx_dbload);
}

void A_CloseShotgun2(PlayerPawn *p, pspdef_t *psp)
{
    S_StartAttackSound(p, sfx_dbcls);
    A_ReFire(p, psp);
}

//
// A_FireCGun
//
void A_FireCGun(PlayerPawn *p, pspdef_t *psp)
{
    S_StartAttackSound(p, sfx_chgun);

    if (!p->ammo[p->weaponinfo[p->readyweapon].ammo])
        return;

    p->pres->SetAnim(presentation_t::Shoot);
    SubtractAmmo(p, 1);

    A_FireFlashRecoil(p, psp->state - &weaponstates[S_CHAIN1]);
    bulletsine = P_BulletSlope(p);
    P_GunShot(p, !p->refire);
}

//
// Flash light when fire gun
//
void A_Light0(PlayerPawn *p, pspdef_t *psp)
{
    p->extralight = 0;
}

void A_Light1(PlayerPawn *p, pspdef_t *psp)
{
    p->extralight = 1;
}

void A_Light2(PlayerPawn *p, pspdef_t *psp)
{
    p->extralight = 2;
}

//
// A_BFGSpray
// Spawn a BFG explosion on every monster in view
//
void A_BFGSpray(DActor *mo)
{
    // offset angles from its attack angle
    for (int i = 0; i < 40; i++)
    {
        angle_t an = mo->yaw - ANG90 / 2 + ANG90 / 40 * i;

        // mo->owner is the originator (player) of the missile
        float dummy;
        Actor *targ = mo->owner->AimLineAttack(an, 16 * 64, dummy);

        if (!targ)
            continue;

        DActor *extrabfg = mo->mp->SpawnDActor(
            targ->pos.x, targ->pos.y, targ->pos.z + (targ->height >> 2), MT_EXTRABFG);
        extrabfg->owner = mo->owner;

        int damage = 0;
        for (int j = 0; j < 15; j++)
            damage += (P_Random() & 7) + 1;

        // to get correct recoil, we must use either the player or the BFG ball as the inflictor
        // (matter of taste)
        targ->Damage(mo, mo->owner, damage);
    }
}

//
// A_BFGsound
//
void A_BFGsound(PlayerPawn *p, pspdef_t *psp)
{
    S_StartAttackSound(p, sfx_bfg);
}

//==========================================================================
//  MBF21 weapon actions (1x p_pspr.c:1270-1600, after DSDA-Doom).
//  Arguments are the "Args1-8" of the calling weapon state.
//==========================================================================

static inline bool WArgSet(const weaponstate_t *st, int i)
{
    return (st->args_set >> i) & 1;
}

/// Index of the psprite layer that \p psp is (SetPsprite takes the layer).
static inline int PspIndex(PlayerPawn *p, pspdef_t *psp)
{
    return int(psp - &p->psprites[0]);
}

/// A_WeaponProjectile: fire a missile with adjustable angle, pitch and spawn offsets. No ammo.
///   args[0] thing type (DeHackEd number), [1] angle, [2] pitch (fixed degrees),
///   [3] x/y spawn offset, [4] z spawn offset.
void A_WeaponProjectile(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state)
        return;

    const weaponstate_t *st = psp->state;
    if (st->args[0] <= 0)
        return; // 1x: p_type < 0

    mobjtype_t type = mobjtype_t(DEH_ThingToType(st->args[0]));

    DActor *mo = p->SpawnPlayerMissile(type);
    if (!mo)
        return;

    // adjust angle
    mo->yaw += compat::ProjectileAngle(st->args[1]);
    fixed_t speed = mo->info->speed;
    mo->vel.x = speed * Cos(mo->yaw);
    mo->vel.y = speed * Sin(mo->yaw);

    // adjust pitch, approximated using the finetangent table like autoaim
    mo->vel.z = speed * fixed_t(compat::FixedDegreesToSlope(st->args[2]), true);

    // adjust the position to not be exactly on the player
    angle_t pan = p->yaw - ANG90;
    fixed_t ofs_xy(st->args[3], true);
    mo->pos.x += ofs_xy * Cos(pan);
    mo->pos.y += ofs_xy * Sin(pan);
    mo->pos.z += fixed_t(st->args[4], true);

    // set the tracer to the autoaim target, so a seeker missile prefers that monster
    mo->tracer = P_SPMAutoaimTarget;
}

/// A_WeaponBulletAttack: args[0] horizontal spread, [1] vertical spread (fixed degrees),
/// [2] bullets (1), [3] damage base (5), [4] damage modulus (3). No ammo.
void A_WeaponBulletAttack(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state)
        return;

    const weaponstate_t *st = psp->state;
    int hspread = st->args[0];
    int vspread = st->args[1];
    int numbullets = compat::ArgOrDefault(WArgSet(st, 2), st->args[2], 1);
    int damagebase = compat::ArgOrDefault(WArgSet(st, 3), st->args[3], 5);
    int damagemod = compat::ArgOrDefault(WArgSet(st, 4), st->args[4], 3);
    if (damagemod == 0)
        damagemod = 3; // 1x: otherwise it would fault

    // 2x aims with the sine of the pitch, MBF21 adds slopes
    float sine = P_BulletSlope(p);
    float aimslope = sine / sqrtf(1.0f - sine * sine);

    for (int i = 0; i < numbullets; i++)
    {
        int damage = (P_Random() % damagemod + 1) * damagebase;
        angle_t angle = p->yaw + compat::HitscanSpreadAngle(hspread, P_SignedRandom());
        float slope =
            aimslope +
            compat::AngleToSlope(compat::HitscanSpreadAngle(vspread, P_SignedRandom())) / 65536.0f;
        PuffType = MT_PUFF;
        p->LineAttack(angle, MISSILERANGE, slope / sqrtf(1.0f + slope * slope), damage);
    }
}

/// A_WeaponMeleeAttack: args[0] damage base (2), [1] modulus (10), [2] berserk multiplier
/// (fixed point), [3] hit sound, [4] range (fixed point, default the player's melee range).
void A_WeaponMeleeAttack(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state)
        return;

    const weaponstate_t *st = psp->state;
    int damagebase = compat::ArgOrDefault(WArgSet(st, 0), st->args[0], 2);
    int damagemod = compat::ArgOrDefault(WArgSet(st, 1), st->args[1], 10);
    if (damagemod == 0)
        damagemod = 10; // 1x: otherwise it would fault
    int bzkmult = st->args[2];
    int hitsound = st->args[3];

    float range = st->args[4] ? fixed_t(st->args[4], true).Float()
                              : (p->info->meleerange > 0 ? p->info->meleerange : float(MELEERANGE));

    int damage = (P_Random() % damagemod + 1) * damagebase;
    if (bzkmult && p->powers[pw_strength])
        damage = (fixed_t(damage) * fixed_t(bzkmult, true)).floor(); // 1x FIXED_TO_INT(damage*bzkmult)

    // slight randomization
    angle_t angle = p->yaw + (P_SignedRandom() << 18);

    // make autoaim prefer enemies
    float sine;
    Actor *aimed = p->AimLineAttack(angle, range, sine, true); // friend protection
    if (!aimed)
        aimed = p->AimLineAttack(angle, range, sine, false);

    PuffType = MT_NONE;
    p->LineAttack(angle, range, sine, damage);

    // missed
    if (!aimed)
        return;

    // hit sound
    if (hitsound)
        S_StartSound(p, DEH_SoundToSfx(hitsound));

    // turn to face the target
    p->yaw = R_PointToAngle2(p->pos, aimed->pos);
}

/// A_WeaponSound: args[0] sound, [1] nonzero for full volume.  Needs explicit args.
void A_WeaponSound(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state || !psp->state->args_set)
        return;

    int sfx = DEH_SoundToSfx(psp->state->args[0]);
    if (psp->state->args[1])
        S_StartLocalAmbSound(sfx); // no origin: centered, full volume
    else
        S_StartSound(p, sfx);
}

/// A_WeaponAlert: alert monsters to the player's presence (with WPF_SILENT weapons).
void A_WeaponAlert(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state)
        return;
    P_NoiseAlert(p, p);
}

/// A_WeaponJump: args[0] state, [1] chance out of 255.  Needs explicit args.
void A_WeaponJump(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state || !psp->state->args_set)
        return;

    const weaponstate_t *st = psp->state;
    if (P_Random() < st->args[1])
        p->SetPsprite(PspIndex(p, psp), const_cast<weaponstate_t *>(DEH_FrameToWeaponState(st->args[0])));
}

/// A_ConsumeAmmo: args[0] ammo to consume, 0 = the weapon's ammo per shot.
void A_ConsumeAmmo(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state)
        return;

    ammotype_t at = p->weaponinfo[p->readyweapon].ammo;
    if (at == am_noammo)
        return;

    int used = psp->state->args[0];
    if (used == 0)
        used = p->weaponinfo[p->readyweapon].ammopershoot;

    // subtract ammo, but don't let it get below zero
    int cur = p->ammo[at] - used;
    p->ammo[at] = (cur < 0) ? 0 : cur;
}

/// A_CheckAmmo: args[0] state to jump to, [1] ammo needed to NOT jump (0 = ammo per shot).
void A_CheckAmmo(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state || !psp->state->args_set)
        return;

    ammotype_t at = p->weaponinfo[p->readyweapon].ammo;
    if (at == am_noammo)
        return;

    const weaponstate_t *st = psp->state;
    int req = st->args[1];
    if (req == 0)
        req = p->weaponinfo[p->readyweapon].ammopershoot;

    if (p->ammo[at] < req)
        p->SetPsprite(PspIndex(p, psp), const_cast<weaponstate_t *>(DEH_FrameToWeaponState(st->args[0])));
}

/// A_RefireTo: args[0] state to jump to, [1] nonzero to skip the ammo check.
void A_RefireTo(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state || !psp->state->args_set)
        return;

    const weaponstate_t *st = psp->state;
    if ((st->args[1] || p->CheckAmmo()) && (p->player->cmd.buttons & ticcmd_t::BT_ATTACK) &&
        p->pendingweapon == wp_none && p->health)
        p->SetPsprite(PspIndex(p, psp), const_cast<weaponstate_t *>(DEH_FrameToWeaponState(st->args[0])));
}

/// A_GunFlashTo: args[0] state for the flash layer, [1] nonzero to leave the player's own state.
void A_GunFlashTo(PlayerPawn *p, pspdef_t *psp)
{
    if (!compat::Get().mbf21_action || !psp->state || !psp->state->args_set)
        return;

    const weaponstate_t *st = psp->state;
    if (!st->args[1]) // 1x: P_SetMobjState(S_PLAY_ATK2)
        p->pres->SetAnim(presentation_t::Shoot);

    p->SetPsprite(ps_flash, const_cast<weaponstate_t *>(DEH_FrameToWeaponState(st->args[0])));
}
