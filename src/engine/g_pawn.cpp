// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_pawn.cpp 526 2008-01-22 23:28:24Z smite-meister $
//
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
/// \brief Pawn and PlayerPawn class implementations

#include "hexen_rules.h"
#include "g_pawn.h"
#include "fsmove.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_map.h"
#include "g_player.h"
#include "b_bot.h"

#include "command.h"
#include "cvars.h"

#include "d_ticcmd.h"

#include "p_enemy.h"
#include "compat.h"
#include "p_spec.h"

#include "dstrings.h"

#include "hud.h"
#include "tiredrun.h"
#include "sounds.h"
#include "tables.h"

#include "hardware/md3.h"
#include "r_sprite.h"

#include "m_random.h"

#define ANG5 (ANG90 / 18)

#define BLINKTHRESHOLD (4 * 32) // for powers
#define INVERSECOLORMAP 32      // special effects (INVUL inverse) colormap.

int ArmorIncrement[NUMCLASSES][NUMARMOR] = {
    {0, 0, 0, 0, 0}, {0, 25, 20, 15, 5}, {0, 10, 25, 5, 20}, {0, 5, 15, 10, 25}, {0, 0, 0, 0, 0}};

int MaxArmor[NUMCLASSES] = {200, 100, 90, 80, 5};

vector<PawnAI *> pawn_aid;

PawnAI::PawnAI(const ActorInfo &base, pclass_t cls, weapontype_t bw) : ActorInfo(base)
{
    pclass = cls;
    bweapon = bw;
    bammo = 50;

    gruntsound = sfx_grunt;
    puzzfailsound = sfx_grunt;
    burndeathsound = sfx_hedat1;
    /*
      // TODO, proper sounds
      SFX_PLAYER_FIGHTER_GRUNT
      SFX_PLAYER_CLERIC_GRUNT
      SFX_PLAYER_MAGE_GRUNT

      SFX_PUZZLE_FAIL_FIGHTER
      SFX_PUZZLE_FAIL_CLERIC
      SFX_PUZZLE_FAIL_MAGE

      SFX_PLAYER_FIGHTER_BURN_DEATH
      SFX_PLAYER_CLERIC_BURN_DEATH
      SFX_PLAYER_MAGE_BURN_DEATH
      sfx_hedat1 // Burn sound
    */
}

#warning TODO temp solution, we should use DECORATE instead.
// lists of mobjtypes that can be played by humans!
// TODO nproj should be replaced with a function pointer.
// Somebody should then write these shooting functions...
struct pawn_info_t
{
    mobjtype_t mt;
    pclass_t pclass;
    weapontype_t bweapon; // beginning weapon (besides fist/staff)
    int bammo;            // ammo for bweapon
    mobjtype_t nproj;     // natural projectile, if any
} pawndata[] = {{MT_PLAYER, PCLASS_NONE, wp_pistol, 50, MT_NONE}, // 0
                {MT_POSSESSED, PCLASS_NONE, wp_pistol, 20, MT_NONE},
                {MT_SHOTGUY, PCLASS_NONE, wp_shotgun, 8, MT_NONE},
                {MT_TROOP, PCLASS_NONE, wp_none, 0, MT_TROOPSHOT},
                {MT_SERGEANT, PCLASS_NONE, wp_none, 0, MT_NONE},
                {MT_SHADOWS, PCLASS_NONE, wp_none, 0, MT_NONE},
                {MT_SKULL, PCLASS_NONE, wp_none, 0, MT_NONE},
                {MT_HEAD, PCLASS_NONE, wp_none, 0, MT_HEADSHOT},
                {MT_BRUISER, PCLASS_NONE, wp_none, 0, MT_BRUISERSHOT},
                {MT_SPIDER, PCLASS_NONE, wp_chaingun, 100, MT_NONE},
                {MT_CYBORG, PCLASS_NONE, wp_missile, 20, MT_NONE}, // 10

                {MT_WOLFSS, PCLASS_NONE, wp_chaingun, 50, MT_NONE},
                {MT_CHAINGUY, PCLASS_NONE, wp_chaingun, 50, MT_NONE},
                {MT_KNIGHT, PCLASS_NONE, wp_none, 0, MT_BRUISERSHOT},
                {MT_BABY, PCLASS_NONE, wp_plasma, 50, MT_ARACHPLAZ},
                {MT_PAIN, PCLASS_NONE, wp_none, 0, MT_SKULL},
                {MT_UNDEAD, PCLASS_NONE, wp_none, 0, MT_TRACER},
                {MT_FATSO, PCLASS_NONE, wp_none, 0, MT_FATSHOT},
                {MT_VILE, PCLASS_NONE, wp_none, 0, MT_FIRE}, // 18

                {MT_HPLAYER, PCLASS_NONE, wp_goldwand, 50, MT_NONE},
                {MT_CHICKEN, PCLASS_NONE, wp_beak, 0, MT_NONE},
                {MT_MUMMY, PCLASS_NONE, wp_none, 0, MT_NONE},
                {MT_MUMMYLEADER, PCLASS_NONE, wp_none, 0, MT_MUMMYFX1},
                {MT_MUMMYGHOST, PCLASS_NONE, wp_none, 0, MT_NONE},
                {MT_MUMMYLEADERGHOST, PCLASS_NONE, wp_none, 0, MT_MUMMYFX1},
                {MT_BEAST, PCLASS_NONE, wp_none, 0, MT_BEASTBALL},
                {MT_SNAKE, PCLASS_NONE, wp_none, 0, MT_SNAKEPRO_A},
                {MT_HHEAD, PCLASS_NONE, wp_none, 0, MT_HEADFX1},
                {MT_CLINK, PCLASS_NONE, wp_none, 0, MT_NONE},
                {MT_WIZARD, PCLASS_NONE, wp_none, 0, MT_WIZFX1},
                {MT_IMP, PCLASS_NONE, wp_none, 0, MT_NONE},
                {MT_IMPLEADER, PCLASS_NONE, wp_none, 0, MT_IMPBALL},
                {MT_HKNIGHT, PCLASS_NONE, wp_none, 0, MT_KNIGHTAXE},
                {MT_KNIGHTGHOST, PCLASS_NONE, wp_none, 0, MT_REDAXE},
                {MT_SORCERER1, PCLASS_NONE, wp_none, 0, MT_SRCRFX1},
                {MT_SORCERER2, PCLASS_NONE, wp_none, 0, MT_SOR2FX1},
                {MT_MINOTAUR, PCLASS_NONE, wp_none, 0, MT_MNTRFX1}, // 36

                {MT_PLAYER_FIGHTER, PCLASS_FIGHTER, wp_fpunch, 0, MT_NONE},
                {MT_PLAYER_CLERIC, PCLASS_CLERIC, wp_cmace, 0, MT_NONE},
                {MT_PLAYER_MAGE, PCLASS_MAGE, wp_mwand, 0, MT_NONE},
                {MT_PIGPLAYER, PCLASS_PIG, wp_snout, 0, MT_NONE}, // 40

                // only for pictures in the menus
                {MT_ETTIN, PCLASS_NONE, wp_none, 0, MT_NONE},
                {MT_CENTAUR, PCLASS_NONE, wp_none, 0, MT_NONE}};

void MakePawnAIs()
{
    for (int i = 0; i <= 42; i++)
    {
        pawn_info_t *x = &pawndata[i];
        ActorInfo *ai = aid[x->mt];
        pawn_aid.push_back(new PawnAI(*ai, x->pclass, x->bweapon));
    }
}

//=====================================
//  Pawn and PlayerPawn classes
//=====================================

IMPLEMENT_CLASS(Pawn, Actor);
TNL_IMPLEMENT_NETOBJECT(Pawn);

IMPLEMENT_CLASS(PlayerPawn, Pawn);
TNL_IMPLEMENT_NETOBJECT(PlayerPawn);

Pawn::Pawn() : Actor()
{
    info = NULL;
    skin = GetSkin();

    pclass = PCLASS_NONE;
    maxhealth = 0;
    speed = 0;
    toughness = 0;

    attackphase = 0;
    attacker = NULL;
}

void P_PlayerSkullPop(PlayerPawn *p);
extern int doom_aimslope; // p_map.cpp: the fixed-point slope of the last aim

PlayerPawn::PlayerPawn() : Pawn()
{
    falltics = 0;
    player_thought = false;
    bob_momx = bob_momy = bob = 0;
    tired = drown = 0;
    // CONS_Printf("playerpawn trick-constr. called\n");
    //  FIXME NOW initialize more for ghosting?

    // NOTE! This constructor is used when Unserializing or Ghosting, so not everything is
    // initialized!
    player = NULL;
    weaponinfo = NULL;

    for (int i = 0; i < NUMPOWERS; i++)
        powers[i] = 0;

    cheats = refire = 0;
    morphTics = 0;
    premorph_weapon = wp_none;

    extralight = fixedcolormap = 0;
    pendingweapon = readyweapon = wp_none;
    // Die treats leftover bits as a damaging sector and then reads subsector.
    // The other constructor zeros this; the trick constructor must too.
    specialsector = 0;
    SetupPsprites();
}

//=====================================
// Pawn methods
//=====================================

void Pawn::Detach()
{
    attacker = NULL;
    Actor::Detach();
}

void Pawn::CheckPointers()
{
    if (owner && (owner->eflags & MFE_REMOVE))
        owner = NULL;

    if (target && (target->eflags & MFE_REMOVE))
        target = NULL;

    if (attacker && (attacker->eflags & MFE_REMOVE))
        attacker = NULL;

    // a bot that remembers what it has seen
    for (int i = 0; i < NUM_LOCALPLAYERS; i++)
        if (LocalPlayers[i].ai)
            LocalPlayers[i].ai->CheckPointers();
}

/// A player who never went through the setup menu (a remote player on a server, a joined client)
/// has ptype -1, which must not be used to index pawn_aid.
int PawnTypeOrDefault(int type)
{
    if (type >= 0 && type < int(pawn_aid.size()))
        return type;

    if (game.mode == gm_hexen)
        return 37;
    else if (game.mode == gm_heretic)
        return 19;
    return 0;
}

// creates a pawn based on a Doom/Heretic mobj
Pawn::Pawn(fixed_t x, fixed_t y, fixed_t z, int type) : Actor(x, y, z)
{
    type = PawnTypeOrDefault(type);

    info = pawn_aid[type];
    pclass = info->pclass;

    skin = GetSkin();

    const float AutoArmorSave[] = {0.0, 0.15, 0.10, 0.05, 0.0};
    toughness = AutoArmorSave[pclass];

    mass = info->mass;
    radius = info->radius;
    height = info->height;
    maxhealth = health = info->spawnhealth;
    speed = info->speed;

    flags = info->flags;
    flags2 = info->flags2;
    flags3 = info->flags3;
    eflags = 0;

    reactiontime = info->reactiontime;
    attackphase = 0;
    attacker = NULL;

    // Try to load 3D model, fall back to sprites if not found
    if (!info->modelname.empty())
    {
        modelpres_t *model = new modelpres_t(info->modelname.c_str());
        if (model->IsModelLoaded())
            pres = model;
        else
        {
            // Model files not found, fall back to sprites
            delete model;
            pres = new spritepres_t(info, 0);
        }
    }
    else
        pres = new spritepres_t(info, 0);
}

//=====================================
// PlayerPawn methods
//=====================================

PlayerPawn::PlayerPawn(fixed_t nx, fixed_t ny, fixed_t nz, int type) : Pawn(nx, ny, nz, type)
{
    falltics = 0;
    player_thought = false;
    bob_momx = bob_momy = bob = 0;
    tired = drown = 0;
    // note! here Map *mp is not yet set! This means you can't call functions such as
    // SetPosition that have something to do with a map.
    flags |= (MF_PLAYER | MF_PICKUP | MF_SHOOTABLE | MF_DROPOFF);
    flags &= ~MF_COUNTKILL;
    flags2 |= (MF2_WINDTHRUST | MF2_SLIDE | MF2_TELESTOMP | MF2_PUSHWALL);

    player = NULL;

    morphTics = 0;
    premorph_weapon = wp_none;

    // inventory.resize(1, inventory_t(arti_none, 0)); // at least 1 empty slot

    usedown = attackdown = jumpdown = true; // don't do anything immediately
    refire = 0;

    cheats = 0;

    int i;
    for (i = 0; i < NUMPOWERS; i++)
        powers[i] = 0;

    keycards = 0;

    weaponinfo = wpnlev1info;

    for (i = 0; i < NUMAMMO; i++)
    {
        ammo[i] = 0;
        maxammo[i] = maxammo1[i];
    }

    for (i = 0; i < NUMWEAPONS; i++)
        weaponowned[i] = false;

    if (game.mode == gm_heretic)
        weaponowned[wp_staff] = true;
    else if (game.mode == gm_hexen)
    {
    }
    else
        weaponowned[wp_fist] = true;

    weapontype_t w = info->bweapon;
    readyweapon = pendingweapon = w;

    if (w != wp_none)
    {
        weaponowned[w] = true;
        ammotype_t a = wpnlev1info[w].ammo;
        if (a != am_noammo)
            ammo[a] = info->bammo;
    }

    // armor
    for (i = 0; i < NUMARMOR; i++)
    {
        armorpoints[i] = 0;
        armorfactor[i] = 0;
    }

    poisoncount = 0;
    specialsector = 0;
    extralight = fixedcolormap = 0;

    fly_zspeed = 0;
}

PlayerPawn::~PlayerPawn()
{
    if (player)
        player->pawn = NULL;
}

fixed_t PlayerPawn::GetViewZ() const
{
    if (player)
        return player->viewz;

    return Top();
}

// vanilla Heretic flame death states: FDTH1..18 last 81 tics, FDTH19 (35 tics) runs A_CheckBurnGone on entry,
// which goes to FDTH20 (8 tics, then S_NULL removes the mobj) once the player has pressed use.
void PlayerPawn::BurnScreamTick()
{
    // a falling splat (momz -39 or less) draws nothing
    if (scream_tics > 0 && --scream_tics == 0 && vel.z > -39)
        P_Random();
}

bool PlayerPawn::BurnCorpseTick()
{
    if (burn_phase == 0 || --burn_tics > 0)
        return false;
    if (burn_phase == 3)
    {
        burn_phase = 0;
        Remove();
        return true;
    }
    // entering FDTH19 (from FDTH18 or by looping)
    if (burn_reborn)
    {
        burn_phase = 3;
        burn_tics = 8;
    }
    else
    {
        burn_phase = 2;
        burn_tics = 35;
    }
    return false;
}

void PlayerPawn::Think()
{
    // an abandoned corpse, for example. Thinks just like an actor.
    if (!player)
    {
        Actor::Think();
        // vanilla keeps running the corpse's states: the skull still pops after the player has pressed use
        if (skullpop_tics > 0 && --skullpop_tics == 0)
            P_PlayerSkullPop(this);
        BurnScreamTick();
        if (BurnCorpseTick())
            return;
        // For remote players, update animation based on movement
        if (pres)
        {
            if (vel.x != 0 || vel.y != 0)
            {
                if (pres->GetAnim() <= presentation_t::LAST_LOOPING)
                    pres->SetAnim(presentation_t::Run);
            }
            else
            {
                if (pres->GetAnim() <= presentation_t::LAST_LOOPING)
                    pres->SetAnim(presentation_t::Idle);
            }
        }
        return;
    }

    if (!player_thought)
        PlayerThink();
    player_thought = false;

    // this is where the "actor part" of the thinking begins
    // we call Actor::Think(), because a playerpawn is an actor too
    Actor::Think();

    // vanilla P_MobjThinker: the state tic countdown (A_SkullPop) follows the movement
    if (skullpop_tics > 0 && --skullpop_tics == 0)
        P_PlayerSkullPop(this);
    BurnScreamTick();
    BurnCorpseTick();
}

// 1x P_PlayerThink: 1x runs it for every player before the thinker list (p_tick.c:478)
void PlayerPawn::PlayerThink()
{
    if (!player)
        return;
    player_thought = true;

    ticcmd_t *cmd = &player->cmd;

    // Turn on required cheats
    if (cheats & CF_NOCLIP)
        flags |= (MF_NOCLIPLINE | MF_NOCLIPTHING);
    else
        flags &= ~(MF_NOCLIPLINE | MF_NOCLIPTHING);

    // chain saw run forward
    if (eflags & MFE_JUSTATTACKED)
    {
        cmd->forward = 100;
        cmd->side = 0;
        // vanilla also drops that tic's turn
        if (game.mode == gm_heretic || VanillaDoomDemo())
        {
            player->demo_raw_turn = 0;
            // vanilla 0xc800 / 512 = 100 raw units (a 2x cmd is a signed char of doubled units)
            if (demoplayback)
            {
                player->demo_raw_forward = 100;
                player->demo_raw_side = 0;
            }
        }
        eflags &= ~MFE_JUSTATTACKED;
    }

    if (flags & MF_CORPSE)
    {
        DeathThink();
        if (falltics > 0 && --falltics == 0 && game.demoversion >= 131) // before 131 A_Fall does not touch the health
        {
            // 1x A_Fall (p_enemy.c:4231): a corpse not yet gibbed keeps some of the damage
            if (health >= 0)
                health = -1;
            if (health > -100)
                health = (health - 100) / 2;
        }
        return;
    }

    // morphed state?
    if (morphTics)
        MorphThink();

    // CheckWater is also called at Actor::Think later...
    CheckWater();

    // 1x p_user.c:1189 drown: the effect is to be tired and a darkening view
    if (cv_drown.value)
    {
        drown = tiredrun::DrownStep(drown, is_drowning, &tired);
    }

    if (player->cmd.ticflags & ticcmd_t::TC_BRAKE)
    {
        vel.x.setvalue(vel.x.value() >> 3);
        vel.y.setvalue(vel.y.value() >> 3);
    }

    // Move around.
    // Reactiontime is used to prevent movement
    //  for a bit after a teleport.
    if (reactiontime > 0)
        reactiontime--;
    else
        Move();

    CalcBob();

    // check special sectors : damage & secrets
    PlayerInSpecialSector();

    // old water splashes
    /*
    if (specialsector >= 887 && specialsector <= 888)
      {
        if ((px > (2*FRACUNIT) || px < (-2*FRACUNIT) ||
         py > (2*FRACUNIT) || py < (-2*FRACUNIT) ||
         pz >  (2*FRACUNIT)) &&  // jump out of water
        !(game.tic % (32 * NEWTICRATERATIO)))
          {
        //
        // make sure we disturb the surface of water (we touch it)
        //
        int waterz;
        if (specialsector == 887)
          //FLAT TEXTURE 'FWATER'
          waterz = subsector->sector->floorheight + (FRACUNIT/4);
        else
          //FIXME: no hacks! faB's current water hack using negative sector tags
          waterz = - (subsector->sector->tag << FRACBITS);

        // half in the water
        if (eflags & MFE_TOUCHWATER)
              {
            if (z <= floorz) // onground
                  {
            fixed_t whater_height = waterz-subsector->sector->floorheight;

            if (whater_height < (height >> 2))
              S_StartSound(this, sfx_enterwater);
            else
              S_StartSound(this, sfx_exitwater);
                  }
            else
          S_StartSound(this, sfx_exitwater);
              }
          }
      }
    */

    int w;

    // Check for weapon change. A morphed player keeps the beak or the snout.
    if (!morphTics && (w = (cmd->buttons & ticcmd_t::WEAPONMASK)))
    {
        // The actual changing of the weapon is done
        //  when the weapon psprite can do it
        //  (read: not in the middle of an attack).

        w = (w >> ticcmd_t::WEAPONSHIFT) - 1;
        // vanilla Heretic P_PlayerThink: the staff key selects the gauntlets when they are owned. Vanilla ignores
        // a request for the weapon in hand (Doom Legacy would lower and raise it)
        if (game.mode == gm_heretic && w == wp_staff && weaponowned[wp_gauntlets] && readyweapon != wp_gauntlets)
            w = wp_gauntlets;
        const bool left_out = (w == wp_skullrod || w == wp_phoenixrod || w == wp_mace) && G_HereticShareware();
        const bool in_hand = (game.mode >= gm_heretic || VanillaDoomDemo()) && w == readyweapon;
        if (w < NUMWEAPONS && weaponowned[w] && !left_out && !in_hand)
            pendingweapon = weapontype_t(w);
    }

    // check for use
    if (cmd->buttons & ticcmd_t::BT_USE)
    {
        if (!usedown)
        {
            UseLines();
            usedown = true;
        }
    }
    else
        usedown = false;

    // artifacts
    if (cmd->item)
        UseArtifact(artitype_t(cmd->item - 1));

    // morph counter. Negative morphTics is a corpse: still morphed, timer frozen.
    if (morphTics > 0)
    {
        // Chicken attack counter. The saved weapon is premorph_weapon, not this.
        if (attackphase > 0)
            attackphase -= 3;
        // Attempt to undo the chicken
        if (--morphTics == 0)
            UndoMorph();
    }

    // cycle psprites
    MovePsprites();

    // Update player sprite animation
    if (pres)
        pres->Update(1);

    // Counters, time dependend power ups.
    // Strength counts up to diminish fade.
    if (powers[pw_strength])
        powers[pw_strength]++;

    if (powers[pw_invulnerability])
        powers[pw_invulnerability]--;

    // the MF_SHADOW activates the tr_transhi translucency while it is set
    // (it doesnt use a preset value through FF_TRANSMASK)
    if (powers[pw_invisibility])
        if (--powers[pw_invisibility] == 0)
            flags &= ~MF_SHADOW;

    if (powers[pw_infrared])
        powers[pw_infrared]--;

    if (powers[pw_ironfeet])
        powers[pw_ironfeet]--;

    if (powers[pw_flight])
    {
        if (--powers[pw_flight] == 0)
        {
            eflags &= ~MFE_FLY;
            flags &= ~MF_NOGRAVITY;
        }
    }

    if (powers[pw_weaponlevel2])
    {
        if (--powers[pw_weaponlevel2] == 0)
        {
            weaponinfo = wpnlev1info;
            // end of weaponlevel2 power
            if (readyweapon == wp_phoenixrod &&
                (psprites[ps_weapon].state != &weaponstates[S_PHOENIXREADY]) &&
                (psprites[ps_weapon].state != &weaponstates[S_PHOENIXUP]))
            {
                SetPsprite(ps_weapon, S_PHOENIXREADY);
                ammo[am_phoenixrod] -= wpnlev2info[wp_phoenixrod].ammopershoot;
                refire = 0;
            }
            else if ((readyweapon == wp_gauntlets) || (readyweapon == wp_staff))
                pendingweapon = readyweapon;
        }
    }

    // damage and bonus counts are now HUD properties and are ticked there

    // Handling colormaps.
    if (powers[pw_invulnerability])
    {
        if (powers[pw_invulnerability] > BLINKTHRESHOLD || (powers[pw_invulnerability] & 8))
            fixedcolormap = INVERSECOLORMAP;
        else
            fixedcolormap = 0;
    }
    else if (powers[pw_infrared])
    {
        if (powers[pw_infrared] > BLINKTHRESHOLD || (powers[pw_infrared] & 8))
        {
            // almost full bright
            fixedcolormap = 1;
        }
        else
            fixedcolormap = 0;
    }
    else
        fixedcolormap = 0;

    // handle poisonings
    if (poisoncount && !(mp->maptic & 15))
    {
        poisoncount -= 5;
        if (poisoncount < 0)
            poisoncount = 0;

        if (game.mode == gm_hexen)
            PoisonDamage(attacker, 1); // it has its own pain state rule
        else
            Damage(attacker, attacker, 1, dt_poison);

        if (game.mode != gm_hexen && !(mp->maptic & 63))
        {
            // TODO painsound and anim...
            // pres->SetAnim(presentation_t::Pain);
        }
    }

    // For remote players, update animation based on movement
    if (!player && pres)
    {
        if (vel.x != 0 || vel.y != 0)
        {
            if (pres->GetAnim() <= presentation_t::LAST_LOOPING)
                pres->SetAnim(presentation_t::Run);
        }
        else
        {
            if (pres->GetAnim() <= presentation_t::LAST_LOOPING)
                pres->SetAnim(presentation_t::Idle);
        }
    }
}

// Fall on your face when dying.
// Decrease POV height to floor height.
void PlayerPawn::DeathThink()
{
    MovePsprites();

    // Update player sprite animation
    if (pres)
        pres->Update(1);

    // fall to the ground
    if (player->viewheight > 6)
        player->viewheight -= 1;

    if (player->viewheight < 6)
        player->viewheight = 6;

    player->deltaviewheight = 0;

    // watch my killer (if there is one)
    if (attacker != NULL && attacker != this)
    {
        angle_t ang = R_PointToAngle2(pos.x, pos.y, attacker->pos.x, attacker->pos.y);
        angle_t delta = ang - yaw;

        if (delta < ANG5 || delta > (unsigned)-ANG5)
        {
            // Looking at killer,
            //  so fade damage flash down.
            yaw = ang;
        }
        else if (delta < ANG180)
            yaw += ANG5;
        else
            yaw -= ANG5;

        // change aiming to look up or down at the attacker (DOESNT WORK)
        // FIXME : the aiming returned seems to be too up or down...
        // fixed_t dist = P_AproxDistance(attacker->x - x, attacker->y - y);
        // if (dist)
        //  pitch = FixedMul ((160<<FRACBITS), FixedDiv (attacker->z + (attacker->height>>1), dist))
        //  >>FRACBITS;
        // else pitch = 0;
        pitch = (attacker->pos.z - pos.z).value() >> 17;
    }

    if ((player->cmd.buttons & ticcmd_t::BT_USE) && mp->MayComeBack(player))
    {
        // vanilla Heretic P_DeathThink: tell the mobj the player is reborn, some mobj states (a burnt corpse's
        // A_CheckBurnGone) remove themselves only then
        if (game.mode == gm_heretic)
            burn_reborn = true;
        mp->RebornPlayer(player);
    }
}

void PlayerPawn::MorphThink()
{
    if (game.mode == gm_heretic)
    {
        if (health > 0)
            // Handle beak movement
            psprites[ps_weapon].sy = WEAPONTOP + fixed_t(attackphase) >> 1;

        if (morphTics & 15)
            return;

        if ((vel.x == 0 && vel.y == 0) && P_Random() < 160)
        { // Twitch view angle
            yaw += P_SignedRandom() << 19;
        }
        if ((pos.z <= floorz) && (P_Random() < 32))
        { // Jump and noise
            vel.z += 1;
            pres->SetAnim(presentation_t::Pain);
            return;
        }
        if (P_Random() < 48)
        { // Just noise
            S_StartScreamSound(this, sfx_chicact);
        }
    }
    else if (game.mode == gm_hexen)
    {
        if (morphTics & 15)
            return;

        if ((vel.x == 0 && vel.y == 0) && P_Random() < 64)
        { // Snout sniff
            SetPsprite(ps_weapon, S_SNOUTATK2, false);
            S_StartSound(this, SFX_PIG_ACTIVE1); // snort
            return;
        }
        if (P_Random() < 48)
        {
            if (P_Random() < 128)
                S_StartSound(this, SFX_PIG_ACTIVE1);
            else
                S_StartSound(this, SFX_PIG_ACTIVE2);
        }
    }
}

//=================================================
//    Movement
//=================================================

float HexenRunThrust(int pclass)
{
    // MaxPlayerMove of Hexen (g_game.c); no class is Heretic, which runs at 50 like Doom
    static const int max_move[NUMCLASSES] = {50, 60, 50, 45, 49};
    if (pclass < 0 || pclass >= NUMCLASSES)
        pclass = PCLASS_NONE;
    return max_move[pclass] * 2048 / 65536.0f;
}

float HexenThrust(int cmd, int pclass, int raw, bool onground)
{
    if (!onground)
        return 1 / 256.0f; // FRACUNIT >> 8
    if (raw)
        return raw * 2048 / 65536.0f;
    return HexenRunThrust(pclass) * cmd / 100.0f;
}

void PlayerPawn::Move()
{
    ticcmd_t *cmd = &player->cmd;

    if (demoplayback && player->demo_raw_turn_valid) // keep the low bits, as vanilla Hexen
        yaw += (angle_t)((int)player->demo_raw_turn << 16);
    else
        yaw = cmd->yaw << 16;
    pitch = cmd->pitch << 16;

    // 1x p_user.c:569: "come here" (dogs and bots), lasts 3 seconds
    if (cmd->ticflags & ticcmd_t::TC_COMEHERE)
    {
        mp->come_here = 3 * TICRATE;
        mp->come_here_pnum = player->number;
        CONS_Printf("Come here\n");
    }

    fixed_t movepushforward = 0, movepushside = 0;

    // CONS_Printf("p = (%d, %d), v = %f / tic\n", px, py, sqrt(px*px+py*py)/FRACUNIT);

    float mf = GetMoveFactor();

#define F_NORM 0.90625f

    // mf_ice = (1-f)/(1-n)
    // mf_mud = (f-2*n+1)/(1-n)

    // NOTE: limit speed depends on in which order thrust and friction are applied.
    // Currently thrust is first, hence limit speed is
    // v' = f*(v+t) = v  <=>  v = f/(1-f) * t
    // On a normal surface, the max limit speed should be equal to 2*PlayerPawn::speed.
    // Hence t_max = 2 * (1-f_norm)/f_norm * s
    float magic = (2 * (1 - F_NORM) / F_NORM) * speed * mf;
    int tired_before = tired;

    if (cv_tired_run.value)
    {
        // 1x p_user.c:403 ENABLE_TIRED_RUN.  1x run speed is 50, 2x uses 100.
        magic = magic * tiredrun::Factor(tired, cv_tired_run.value) / 1024.0f; // the bob follows
        tired_before = tired;
        tired = tiredrun::Add(tired, cmd->forward / 2, cmd->side / 2);
    }

    // lim v on ice:  v = f/n * 2*s
    // lim v on mud:  v = f/n * (f-xxx)/(1-f) * 2*s
    // a on ice = (1-f)*(f/n * 2*s - v)
    // a on mud = -(1-f)*v + f/n * (f-2*n+1) * 2*s

    // If friction is applied first: TODO this is more natural...
    // v' = f*v + t = v  <=>  v = 1/(1-f) * t
    // t_max = 2 * (1-f_norm) * s
    // float magic = 2*(1-F_NORM) * speed * mf;

    // lim v on ice:  v = 2*s
    // lim v on mud:  v = (f-xxx)/(1-f) * 2*s
    // a on ice = (1-f) * (2*s - v)
    // a on mud = -(1-f)*v + (f-2*n+1)* 2*s

    if (game.mode != gm_heretic && game.mode != gm_hexen)
    {
        // 1x p_user.c:428-466 P_MovePlayer + P_Thrust_Bob: Doom-family thrust in fixed point.
        // 2x commands are twice the 1x values; 1x movefactor is 2048 on normal ground.
        int movefactor = int(2048.0f * mf);
        if (cv_tired_run.value)
            movefactor = (movefactor * tiredrun::Factor(tired_before, cv_tired_run.value)) >> 10;
        movefactor += fsmove().extramovefactor; // FraggleScript playerproperty(0), 1x p_user.c:430
        // 1x p_user.c:340-362 bobfactor: depends on the effort on sludge, constant on ice;
        // a quarter in the air, half under water
        const bool og = (pos.z <= floorz) || (flags3 & MF3_BOUNCES) ||
                        (eflags & (MFE_ONMOBJ | MFE_FLY)) || (cheats & CF_FLYAROUND);
        int bobfactor = 2048;
        if (og && mf < 1.0f)
            bobfactor = int(2048.0f * mf);
        if (cv_tired_run.value)
            bobfactor = (bobfactor * tiredrun::Factor(tired_before, cv_tired_run.value)) >> 10;
        if (!og)
            bobfactor >>= 2;
        else if (eflags & MFE_UNDERWATER)
            bobfactor >>= 1;
        // 1x p_user.c:299 EN_move_doom: only in an old demo does nobody steer in the air. Otherwise
        // there is a little control there, see GetMoveFactor.
        const bool move_doom = game.demoversion < 128;
        auto thrust = [&](int cmdval, angle_t ang)
        {
            int push = (cmdval * movefactor) / 2; // cmd1x * movefactor
            int bpush = (cmdval * bobfactor) / 2;
            unsigned angf = ang >> ANGLETOFINESHIFT;
            int c = int(finecosine[angf].value()), sn = int(finesine[angf].value());
            vel.x += fixed_t((int)(((long long)push * c) >> 16), true);
            vel.y += fixed_t((int)(((long long)push * sn) >> 16), true);
            bob_momx += (int)(((long long)bpush * c) >> 16);
            bob_momy += (int)(((long long)bpush * sn) >> 16);
            return fixed_t(push, true);
        };
        // after a hit with the chain saw vanilla pushes more than a cmd can hold
        const int forward = VanillaDoomDemo() && player->demo_raw_forward ? 2 * player->demo_raw_forward : cmd->forward;
        if (forward && (og || !move_doom))
            movepushforward = thrust(forward, yaw);
        if (cmd->side && (og || !move_doom))
            movepushside = thrust(cmd->side, yaw - ANG90);
    }
    else
    {
        // hexen thrusts cmd * 2048 for every class and both axes (p_user.c P_MovePlayer): a full cmd
        // is the class' run, not something that depends on the actor's speed
        const float tf = cv_tired_run.value ? tiredrun::Factor(tired_before, cv_tired_run.value) / 1024.0f : 1.0f;
        const int raw_f = demoplayback ? player->demo_raw_forward : 0;
        const int raw_s = demoplayback ? player->demo_raw_side : 0;
        // hexen and heretic P_MovePlayer: full thrust only on the ground (or flying)
        const bool og = (pos.z <= floorz) || (eflags & (MFE_ONMOBJ | MFE_FLY)) || (cheats & CF_FLYAROUND) ||
                        h_onmobj || // vanilla Heretic: MF2_ONMOBJ is never cleared
                        // deep water is Legacy's own: arms and legs push there, as in the Doom games
                        ((eflags & MFE_UNDERWATER) && game.demoversion >= LEGACY_VERSION);
        const bool hexen = (game.mode == gm_hexen);
        // vanilla P_Thrust looks the direction up in the fine tables (angle >> 19), which quantises it
        auto fine_thrust = [&](angle_t a, fixed_t m)
        {
            unsigned f = a >> ANGLETOFINESHIFT;
            vel.x += m * finecosine[f];
            vel.y += m * finesine[f];
        };
        // vanilla Heretic P_Thrust: a quarter of the push in a Friction_Low (special 15) sector
        const bool hlowfric = (game.mode == gm_heretic) && subsector && (subsector->sector->special & SS_friction);
        if (cmd->forward || raw_f)
        {
            if (og)
            {
                movepushforward = HexenThrust(cmd->forward, pclass, raw_f) * mf * tf;
                if (hlowfric)
                    movepushforward = fixed_t(movepushforward.value() >> 2, true);
                fine_thrust(yaw, movepushforward);
            }
            else if (hexen) // heretic gives nothing at all
                fine_thrust(yaw, HexenThrust(cmd->forward, pclass, raw_f, false));
        }

        if (cmd->side || raw_s)
        {
            if (og)
            {
                movepushside = HexenThrust(cmd->side, pclass, raw_s) * mf * tf;
                if (hlowfric)
                    movepushside = fixed_t(movepushside.value() >> 2, true);
                fine_thrust(yaw - ANG90, movepushside);
            }
            else if (hexen) // hexen's quirk: the small push is along the facing, not sideways
                fine_thrust(yaw, HexenThrust(cmd->side, pclass, raw_s, false));
        }
    }

    if (mp->AssaultHolds(this))
        vel.x = vel.y = 0;

    if (tired) // 1x p_user.c:562
        tired--;

    // mouselook swim when waist underwater
    eflags &= ~MFE_SWIMMING;
    if (eflags & MFE_UNDERWATER)
    {
        // swim up/down full move when forward full speed
        fixed_t a = (movepushforward * finesine[pitch >> ANGLETOFINESHIFT] * 50) >> 5;

        if (a != 0)
        {
            eflags |= MFE_SWIMMING;
            vel.z += a;
        }
    }

    bool onground =
        (pos.z <= floorz) || (eflags & (MFE_ONMOBJ | MFE_FLY)) || (cheats & CF_FLYAROUND);

    // Hexen p_user.c: a jump needs jumpTics to have run out; it is not tied to the button coming up
    if (game.mode == gm_hexen && jump_tics > 0)
        jump_tics--;

    // jumping
    if (cmd->buttons & ticcmd_t::BT_JUMP)
    {
        if (eflags & MFE_FLY)
            fly_zspeed = 10;
        else if (eflags & MFE_UNDERWATER)
            // TODO: goub gloub when push up in water
            vel.z = game.demoversion >= LEGACY_VERSION && subsector->sector->ffloors ? 5.0f : 0.5f;
        else if (onground && (game.mode == gm_hexen ? jump_tics == 0 : !jumpdown) &&
                 cv_jumpspeed.value) // can't jump while in air or while jumping
        {
            if (game.mode == gm_hexen)
            {
                jump_tics = 18;
                eflags &= ~MFE_ONMOBJ;
            }
            // FraggleScript playerproperty(1) replaces the speed (1x jumpgravity), Doom family only
            vel.z = (fsmove().jump_set && game.mode < gm_heretic) ? fsmove().jumpgravity
                                                                  : cv_jumpspeed.Get();
            if (!(cheats & CF_FLYAROUND))
            {
                S_StartScreamSound(this, sfx_jump);
                // keep jumping ok if FLY mode.
                jumpdown = true;
            }
        }
    }
    else
        jumpdown = false;

    if (cmd->forward || cmd->side)
    {
        // set the running state if nothing more important is going on
        if (pres->GetAnim() <= presentation_t::LAST_LOOPING)
            pres->SetAnim((cmd->forward >= 0) ? presentation_t::Run : presentation_t::Back);
    }

    if (eflags & MFE_FLY)
    {
        if (cmd->buttons & ticcmd_t::BT_FLYDOWN)
            fly_zspeed = -10;

        vel.z = fly_zspeed;
        if (fly_zspeed)
            fly_zspeed /= 2;
    }
}

void PlayerPawn::ZMovement()
{
    if (player)
    {
        // corpses etc. do not do this
        // check for smooth step up
        if (pos.z < floorz)
        {
            player->viewheight -= floorz - pos.z;
            player->deltaviewheight = (cv_viewheight.value - player->viewheight) >> 3;
        }
    }

    Actor::ZMovement();
}

/// 1x P_CalcHeight (p_user.c:181): the weapon bob from the bob momentum
void PlayerPawn::CalcBob()
{
    const int MAXBOB = 0x100000;
    auto fm = [](int a, int b) { return (int)(((long long)a * b) >> 16); };
    if (game.mode == gm_heretic || game.mode == gm_hexen || VanillaDoomDemo())
    {
        // vanilla p_user.c P_CalcHeight bobs from the real momentum. The weapon bob it
        // drives moves the weapon's sy, which decides when a weapon change completes.
        bob = (fm(vel.x.value(), vel.x.value()) + fm(vel.y.value(), vel.y.value())) >> 2;
    }
    else
        bob = (fm(bob_momx, bob_momx) + fm(bob_momy, bob_momy)) >> 2;
    if (bob > MAXBOB)
        bob = MAXBOB;
    if ((eflags & MFE_FLY) && pos.z > floorz)
        bob = 0x8000; // 1x heretic fly bob, FRACUNIT/2
}

void PlayerPawn::XYFriction(fixed_t oldx, fixed_t oldy)
{
    // slow down
    if (cheats & CF_NOMOMENTUM)
    {
        // debug option for no sliding at all
        vel.x = vel.y = 0;
        return;
    }
    else if (cheats & CF_FLYAROUND)
    {
        // no friction when airborne
        if (pos.z > floorz)
            return;
    }

    const fixed_t STOPSPEED = 0.0625f;

    // vanilla Heretic P_XYMovement: a falling thing has no friction, and is not stopped either
    if (game.mode == gm_heretic && pos.z > floorz && !(eflags & (MFE_FLY | MFE_ONMOBJ)) && !h_onmobj)
        return;

    if (player && game.mode != gm_heretic && game.mode != gm_hexen)
    {
        // 1x p_mobj.c:594-635: the bob momentum has its own friction, and stops sooner
        if (bob_momx > -STOPSPEED.value() && bob_momx < STOPSPEED.value() && bob_momy > -STOPSPEED.value() &&
            bob_momy < STOPSPEED.value() && player->cmd.forward == 0 && player->cmd.side == 0)
            bob_momx = bob_momy = 0;
        else
        {
            const int friction_bob = game.demoversion < 145 ? 0xe800 : 0xe800 * 15 / 16; // 1x p_mobj.c:621
            bob_momx = (int)(((long long)bob_momx * friction_bob) >> 16);
            bob_momy = (int)(((long long)bob_momy * friction_bob) >> 16);
        }
    }

    if (player && vel.x > -STOPSPEED && vel.x < STOPSPEED && vel.y > -STOPSPEED &&
        vel.y < STOPSPEED && (player->cmd.forward == 0 && player->cmd.side == 0) &&
        !(demoplayback && (player->demo_raw_forward || player->demo_raw_side))) // vanilla tests the unscaled cmd
    {
        // if in a walking frame, stop moving
        if (pres->GetAnim() <= presentation_t::LAST_LOOPING)
            pres->SetAnim(presentation_t::Idle);

        vel.x = 0;
        vel.y = 0;
    }
    else
        Actor::XYFriction(oldx, oldy);
}

bool PlayerPawn::Teleport(const vec_t<fixed_t> &p, angle_t nangle, bool silent)
{
    bool ret = Actor::Teleport(p, nangle, silent);

    // don't move for a bit
    if (!silent && !powers[pw_weaponlevel2])
        reactiontime = 18;

    // FIXME code below is useless, right?
    // Adjust player's view, in case there has been a height change

    // Save the current deltaviewheight, used in stepping
    //  fixed_t deltaviewheight = player->deltaviewheight;
    // Clear deltaviewheight, since we don't want any changes
    //  player->deltaviewheight = 0;
    // Set player's view according to the newly set parameters
    //  CalcHeight(player);
    // Reset the delta to have the same dynamics as before
    // player->deltaviewheight = deltaviewheight;

    return ret;
}

//=================================================
//   Other stuff
//=================================================

//  Called when a player exits a map.
//  Throws away extra items, removes powers, keys, curses
void PlayerPawn::Reset()
{
    int i, n = inventory.size();
    for (i = 0; i < n; i++)
        if (inventory[i].count > 1)
            inventory[i].count = 1; // why? not fair

    /*
    if (!cv_deathmatch.value)
      for(i = 0; i < MAXARTECONT; i++)
        UseArtifact(arti_fly);
    */

    keycards = 0;
    memset(powers, 0, sizeof(powers));
    weaponinfo = wpnlev1info; // cancel power weapons
    flags &= ~MF_SHADOW;      // cancel invisibility
    extralight = 0;           // cancel gun flashes
    fixedcolormap = 0;        // cancel ir goggles

    if (morphTics || premorph_weapon != wp_none)
        EndMorph(health > 0, false);
}

// returns the next owned weapon in group g
weapontype_t PlayerPawn::FindWeapon(int g)
{
    if (readyweapon != wp_none && g == weapongroup[readyweapon].group)
    {
        weapontype_t n = weapongroup[readyweapon].next;
        while (n != readyweapon)
        {
            if (n == wp_none || weaponowned[n])
                return n;

            n = weapongroup[n].next;
        }
    }
    else
        for (int i = 0; i < NUMWEAPONS; i++)
            if (g == weapongroup[i].group && weaponowned[i])
                return weapontype_t(i);

    return wp_none;
}

/// The slope of an aim that P_BulletSlope or AimLineAttack gave as a sine.
float P_SlopeOfSine(float sine)
{
    float c2 = 1.f - sine * sine;
    if (c2 < 1.0e-6f)
        c2 = 1.0e-6f;
    return sine / sqrtf(c2);
}

// Tries to aim at a nearby monster
/// The autoaim target of the last SPMAngle (1x lar_linetarget), NULL when nothing was aimed at.
Actor *P_SPMAutoaimTarget = NULL;

DActor *PlayerPawn::SPMAngle(mobjtype_t type, angle_t ang)
{
    float sine = 0;
    P_SPMAutoaimTarget = NULL;

    if (player->options.autoaim && cv_allowautoaim.value)
    {
        // see which target is to be aimed at
        // 1x: try first with MBF friend protection, then again without it
        const angle_t ang0 = ang;
        Actor *targ = NULL;
        for (bool protect = compat::Get().friend_enabled && P_MbfAI();; protect = false)
        {
            ang = ang0;
            targ = AimLineAttack(ang, AIMRANGE, sine, protect);
            if (!targ)
            {
                ang += 1 << 26;
                targ = AimLineAttack(ang, AIMRANGE, sine, protect);
                if (!targ)
                {
                    ang -= 2 << 26;
                    targ = AimLineAttack(ang, AIMRANGE, sine, protect);
                }
            }
            if (targ || !protect)
                break;
        }

        P_SPMAutoaimTarget = targ;
        if (!targ)
        {
            ang = ang0;
            sine = Sin(pitch).Float();
        }
    }
    else
        sine = Sin(pitch).Float();

    // if not autoaim, or if the autoaim didnt aim something, use the mouseaiming

    fixed_t mz = pos.z - floorclip + 32;

    // Hexen p_mobj.c P_SpawnPlayerMissile works in the original look units (110 of them are 33
    // degrees): the missile starts lookdir/173 higher, travels at the full horizontal speed and
    // its vertical speed is the aim slope (or lookdir/173) times that speed.
    const bool hexen_aim = (game.mode >= gm_heretic); // Heretic P_SpawnPlayerMissile has the same look slope
    int lookdir = 0;
    if (hexen_aim)
    {
        const double unit = 0.3 * (double(ANG45) / 45.0);
        lookdir = int(floor(double(int32_t(pitch)) / unit + 0.5));
        mz += fixed_t((lookdir * 65536) / 173, true);
    }

    DActor *th = mp->SpawnDActor(pos.x, pos.y, mz, type);

    if (th->info->seesound)
        S_StartSound(th, th->info->seesound);

    th->owner = this;

    th->yaw = ang;

    // 1x p_mobj.c:3941 P_SPMAngle. AimLineAttack returns the sine of the aim
    // slope so hitscans can use it. A missile wants the slope itself: full
    // horizontal speed and momz = slope * speed. From v1.28 the horizontal
    // speed is also scaled by the cosine of the player's look angle.
    float slope = P_SlopeOfSine(sine);
    if (hexen_aim && !P_SPMAutoaimTarget)
        slope = float(double((lookdir * 65536) / 173) / 65536.0);
    fixed_t xyspeed = th->info->speed;
    if (game.demoversion >= 128 && !hexen_aim)
        xyspeed = fixed_t(xyspeed.Float() * Cos(pitch).Float());
    th->Thrust(ang, xyspeed);

    if (th->flags2 & (MF2_CEILINGHUGGER | MF2_FLOORHUGGER))
        slope = 0;

    th->vel.z = slope * th->info->speed;

    if (game.mode == gm_heretic)
    {
        // Heretic p_mobj.c P_SPMAngle: momentum is the fixed-point table value of the speed, and the slope
        // is a fixed point number (truncated) before it multiplies the speed.
        const int64_t spd = fixed_t(th->info->speed).value();
        const int an = ang >> ANGLETOFINESHIFT;
        th->vel.x = fixed_t(int((spd * finecosine[an].value()) >> 16), true);
        th->vel.y = fixed_t(int((spd * finesine[an].value()) >> 16), true);
        if (!(th->flags2 & (MF2_CEILINGHUGGER | MF2_FLOORHUGGER)))
            th->vel.z = fixed_t(int((spd * int64_t(int(slope * 65536.0f))) >> 16), true);
    }

    // vanilla Hexen P_SpawnPlayerMissile: momz = FixedMul(speed, aimslope) in integers, not through a float
    if (game.mode == gm_hexen && P_SPMAutoaimTarget && !(th->flags2 & (MF2_CEILINGHUGGER | MF2_FLOORHUGGER)))
        th->vel.z = fixed_t(int((int64_t(fixed_t(th->info->speed).value()) * doom_aimslope) >> 16), true);

    // vanilla A_CHolyAttack2 gives the wraithverge spirits whatever the cast was aimed at. Note it on the
    // missile now: cast point blank it blows up, and releases them, inside CheckMissileSpawn.
    if (type == MT_HOLY_MISSILE)
        th->target = P_SPMAutoaimTarget;

    return (th->CheckMissileSpawn()) ? th : NULL;
}

// The locks of ZDoom, for the maps of Doom games that are in the Hexen format.
static bool CheckZDoomLock(PlayerPawn *p, int lock)
{
    const unsigned red = it_redcard | it_redskull, blue = it_bluecard | it_blueskull,
                   yellow = it_yellowcard | it_yellowskull, all = red | blue | yellow;
    const unsigned have = p->keycards & all;
    bool open = false;
    int message = TXT_PD_ANY;
    switch (lock)
    {
        case 1:
            open = have & it_redcard;
            message = TXT_PD_REDC;
            break;
        case 2:
            open = have & it_bluecard;
            message = TXT_PD_BLUEC;
            break;
        case 3:
            open = have & it_yellowcard;
            message = TXT_PD_YELLOWC;
            break;
        case 4:
            open = have & it_redskull;
            message = TXT_PD_REDS;
            break;
        case 5:
            open = have & it_blueskull;
            message = TXT_PD_BLUES;
            break;
        case 6:
            open = have & it_yellowskull;
            message = TXT_PD_YELLOWS;
            break;
        case 100: // any key
            open = have;
            break;
        case 101: // all six
            open = have == all;
            message = TXT_PD_ALL6;
            break;
        case 129: // 128 + n: the card or the skull
        case 132:
            open = have & red;
            message = TXT_PD_REDK;
            break;
        case 130:
        case 133:
            open = have & blue;
            message = TXT_PD_BLUEK;
            break;
        case 131:
        case 134:
            open = have & yellow;
            message = TXT_PD_YELLOWK;
            break;
        case 229: // one of each colour
            open = (have & red) && (have & blue) && (have & yellow);
            message = TXT_PD_ALL3;
            break;
        default:
            return false;
    }
    if (!open)
    {
        if (p->player)
            p->player->SetMessage(text[message]);
        S_StartScreamSound(p, sfx_usefail);
    }
    return open;
}

// checks if the player has the correct key for 'lock'
bool P_CheckKeys(Actor *mo, int lock)
{
    if (!mo)
        return false;

    PlayerPawn *p = mo->Inherits<PlayerPawn>();

    if (!p)
        return false;

    if (!lock)
        return true;

    if (p->mp->hexen_format && game.mode <= gm_doom2)
        return CheckZDoomLock(p, lock);

    if (lock > NUMKEYS)
        return false;

    if (!(p->keycards & (1 << (lock - 1))))
    {
        static char buf[80];
        if (lock <= 11)
        {
            sprintf(buf, "You need the %s\n", text[TXT_KEY_STEEL + lock - 1]);
            p->player->SetMessage(buf);
            S_StartSound(mo, SFX_DOOR_LOCKED);
        }
        else
        {
            // skulls and cards are equivalent
            if (p->keycards & (1 << (lock + 2)))
                return true;

            p->player->SetMessage(text[TXT_PD_BLUEK + lock - 12]);
            S_StartScreamSound(p, sfx_usefail);
        }

        return false; // no ticket!
    }
    return true;
}

// Passed a generalized locked door linedef and a player, returns whether
// the player has the keys necessary to unlock that door.
//
// Note: The linedef passed MUST be a generalized locked door type
//       or results are undefined.
bool PlayerPawn::CanUnlockGenDoor(line_t *line)
{
    // does this line special distinguish between skulls and keys?
    bool skulliscard = (line->special & LockedNKeys) >> LockedNKeysShift;
    bool ok = true;

    // determine for each case of lock type if player's keys are adequate
    switch ((line->special & LockedKey) >> LockedKeyShift)
    {
        case AnyKey_:
            if (!(keycards & it_redcard) && !(keycards & it_redskull) &&
                !(keycards & it_bluecard) && !(keycards & it_blueskull) &&
                !(keycards & it_yellowcard) && !(keycards & it_yellowskull))
            {
                player->SetMessage(PD_ANY);
                ok = false;
            }
            break;
        case RCard:
            if (!(keycards & it_redcard) && (!skulliscard || !(keycards & it_redskull)))
            {
                player->SetMessage(skulliscard ? PD_REDK : PD_REDC);
                ok = false;
            }
            break;
        case BCard:
            if (!(keycards & it_bluecard) && (!skulliscard || !(keycards & it_blueskull)))
            {
                player->SetMessage(skulliscard ? PD_BLUEK : PD_BLUEC);
                ok = false;
            }
            break;
        case YCard:
            if (!(keycards & it_yellowcard) && (!skulliscard || !(keycards & it_yellowskull)))
            {
                player->SetMessage(skulliscard ? PD_YELLOWK : PD_YELLOWC);
                ok = false;
            }
            break;
        case RSkull:
            if (!(keycards & it_redskull) && (!skulliscard || !(keycards & it_redcard)))
            {
                player->SetMessage(skulliscard ? PD_REDK : PD_REDS);
                ok = false;
            }
            break;
        case BSkull:
            if (!(keycards & it_blueskull) && (!skulliscard || !(keycards & it_bluecard)))
            {
                player->SetMessage(skulliscard ? PD_BLUEK : PD_BLUES);
                ok = false;
            }
            break;
        case YSkull:
            if (!(keycards & it_yellowskull) && (!skulliscard || !(keycards & it_yellowcard)))
            {
                player->SetMessage(skulliscard ? PD_YELLOWK : PD_YELLOWS);
                ok = false;
            }
            break;
        case AllKeys:
            if (!skulliscard && (!(keycards & it_redcard) || !(keycards & it_redskull) ||
                                 !(keycards & it_bluecard) || !(keycards & it_blueskull) ||
                                 !(keycards & it_yellowcard) || !(keycards & it_yellowskull)))
            {
                player->SetMessage(PD_ALL6);
                ok = false;
            }
            if (skulliscard && ((!(keycards & it_redcard) && !(keycards & it_redskull)) ||
                                (!(keycards & it_bluecard) && !(keycards & it_blueskull)) ||
                                (!(keycards & it_yellowcard) && !(keycards & it_yellowskull))))
            {
                player->SetMessage(PD_ALL3);
                ok = false;
            }
            break;
    }
    if (ok == false)
        S_StartScreamSound(this, sfx_usefail);

    return ok;
}

// Function that actually applies the sector special to the player.
void PlayerPawn::ProcessSpecialSector(sector_t *sector)
{
    if (sector->damage)
    {
        int damage = sector->damage & dt_DAMAGEMASK;
        int dtype = sector->damage & dt_TYPEMASK;

        if ((sector->special & SS_SPECIALMASK) == SS_EndLevelHurt)
        {
            // EXIT SUPER DAMAGE! (for E1M8 finale)
            cheats &= ~CF_GODMODE;
            Damage(NULL, NULL, 20);
            if (health <= 10 && cv_allowexitlevel.value) // 1x p_spec.c:2998
            {
                mp->ExitMap(this, 0);
                return;
            }
        }
        else if (!powers[pw_ironfeet] || (damage >= 20 && P_Random() < 5))
            Damage(NULL, NULL, damage, dtype);

        // Enhancement: smoke eats RNG rolls vanilla Hexen never rolls, so keep it out of demos there
        if (game.mode != gm_hexen || !(demoplayback || demorecording))
            mp->SpawnSmoke(pos);
    }
}

//
// Called every tic frame
//  that the player origin is in a special sector
//
void PlayerPawn::PlayerInSpecialSector()
{
    sector_t *sec;

    if ((game.mode == gm_hexen || game.mode == gm_heretic) && !mp->hexen_push.empty() && pos.z == subsector->sector->FloorAt(pos.x, pos.y))
    {
        // Hexen p_spec.c P_PlayerInSpecialSector: Scroll_xxx sectors push a player standing on the floor
        auto it = mp->hexen_push.find(int(subsector->sector - mp->sectors));
        if (it != mp->hexen_push.end())
        {
            angle_t a = it->second.first >> ANGLETOFINESHIFT;
            fixed_t move = it->second.second;
            if (subsector->sector->floortype == FLOOR_ICE)
                move >>= 1; // P_Thrust on ice
            vel.x += move * finecosine[a];
            vel.y += move * finesine[a];
        }
    }

    if (game.mode == gm_heretic)
    {
        // Vanilla Heretic P_PlayerInSpecialSector looks only at the sector the player's centre is in, and only
        // while it stands on the floor: sludge every 32 tics, lava every 16 (hit by the lava inflictor, then
        // P_HitFloor). No touching-sector scan, no instant landing damage, no Hexen lava floor rule.
        sec = subsector->sector;
        if (pos.z == sec->FloorAt(pos.x, pos.y))
        {
            const int kind = sec->special & SS_DAMAGEMASK;
            if (kind == SS_damage_32 && !(mp->maptic & 31))
                Damage(NULL, NULL, sec->damage & dt_DAMAGEMASK, sec->damage & dt_TYPEMASK);
            else if (kind == SS_damage_16 && !(mp->maptic & 15))
            {
                lava_hit = true;
                Damage(NULL, NULL, sec->damage & dt_DAMAGEMASK, dt_heat);
                lava_hit = false;
                HitFloor();
            }
        }
        if (sec->special & SS_secret)
        {
            player->secrets++;
            player->SetMessage("\a\2You found a secret area!\n");
            sec->special &= ~SS_secret;
        }
        return;
    }

    // 1x p_spec.c:2957: landing in slime does instant damage only from v1.25,
    // and only on odd tics (leveltime % 2), so a jump is penalized less often.
    // Vanilla Heretic and Hexen have no such thing.
    bool instantdamage = game.mode < gm_heretic && game.demoversion >= 125 && (eflags & MFE_JUSTHITFLOOR) &&
                         (mp->maptic & 1);

    // vanilla Hexen P_PlayerOnSpecialFlat: lava burns a player resting on the floor when the flat of the sector
    // under it is lava (P_GetThingFloorType)
    if (game.mode == gm_hexen && pos.z == floorz && (floor_pic ? sector_t::FlatFloorType(floor_pic) : subsector->sector->floortype) == FLOOR_LAVA &&
        !(mp->maptic & 31))
    {
        Damage(NULL, NULL, 10, dt_heat);
        S_StartSound(this, SFX_LAVA_SIZZLE);
        // Enhancement: vanilla Hexen spawns no smoke here and the smoke eats RNG rolls,
        // so keep it off while a demo plays or records (vanilla parity), on in normal play.
        if (!(demoplayback || demorecording))
            mp->SpawnSmoke(pos);
    }

    // More realistic damage: check all sectors we touch!
    msecnode_t *node = touching_sectorlist;
    while (node)
    {
        sec = node->m_sector;

        specialsector =
            sec->special; // Fab: keep track of what sector type the player's currently in
        bool onground = (Feet() <= sec->FloorAt(pos.x, pos.y));

        if (specialsector &&
            ((sec->heightsec != -1 && Feet() <= mp->sectors[sec->heightsec].floorheight) ||
             onground))
        {
            // SoM: 3/17/2000: Damage if in slimey water!

            int temp = specialsector & SS_DAMAGEMASK;
            if ((temp == SS_damage_32 && !(mp->maptic & 31)) ||
                (temp == SS_damage_16 && !(mp->maptic & 15)) || instantdamage)
            {
                ProcessSpecialSector(sec);
                break; // just one damage effect per round
            }
        }

        if (game.mode != gm_hexen && sec->floortype == FLOOR_LAVA && onground)
        {
            if (instantdamage || !(mp->maptic & 31))
            {
                Damage(NULL, NULL, 10, dt_heat);
                S_StartSound(this, SFX_LAVA_SIZZLE);
                mp->SpawnSmoke(pos);
                break;
            }
        }

        ffloor_t *rover = sec->ffloors;
        sec = NULL;
        // Check if a player is standing on or is inside a 3D floor (water)
        for (; rover; rover = rover->next)
        {
            // each floor has its own control sector and thus own effect
            specialsector = rover->master->frontsector->special;

            if (!specialsector)
                continue;

            // Check the 3D floor's type...
            if (rover->flags & FF_SOLID)
            {
                // Player must be on top of the floor to be affected...
                if (Feet() != *rover->topheight)
                    continue;
            }
            else
            {
                // Water and DEATH FOG!!! heh
                if (Feet() > *rover->topheight || Top() < *rover->bottomheight)
                    continue;
            }

            int temp = specialsector & SS_DAMAGEMASK;
            if ((temp == SS_damage_32 && !(mp->maptic & 31)) ||
                (temp == SS_damage_16 && !(mp->maptic & 15)) || instantdamage)
            {
                sec = rover->master->frontsector;
                break; // just one damage effect per round
            }
        }

        if (sec)
        {
            // do the damage
            ProcessSpecialSector(sec);
            break; // just one damage effect per round
        }

        node = node->m_tnext;
    }

    // finally check secret, but only if we are _in_ the sector
    sec = subsector->sector;
    if (sec->special & SS_secret)
    {
        // SECRET SECTOR
        player->secrets++;
        player->SetMessage("\a\2You found a secret area!\n");
        sec->special &= ~SS_secret;
    }
}

//===========================================================
//   Giving playerpawns stuff
//===========================================================

extern int p_sound;   // pickupsound
extern bool p_remove; // should the stuff be removed?

// Returns false if the health isn't needed at all
bool Pawn::GiveBody(int num)
{
    if (health >= maxhealth)
        return false;

    health += num;
    if (health > maxhealth)
        health = maxhealth;

    return true;
}

bool PlayerPawn::GivePower(int power)
{
    switch (power)
    {
        case pw_invulnerability:
            // Already have it?
            if (powers[power] > BLINKTHRESHOLD)
                return false;
            powers[power] = INVULNTICS;
            flags2 |= MF2_INVULNERABLE;
            if (pclass == PCLASS_MAGE)
                flags2 |= MF2_REFLECTIVE; // Hexen mage
            break;

        case pw_weaponlevel2:
            if (powers[power] > BLINKTHRESHOLD)
                return false;
            powers[power] = WPNLEV2TICS;
            weaponinfo = wpnlev2info;
            break;

        case pw_invisibility:
            if (powers[power] > BLINKTHRESHOLD)
                return false;
            powers[power] = INVISTICS;
            flags |= MF_SHADOW;
            break;

        case pw_flight:
            if (powers[power] > BLINKTHRESHOLD)
                return false;
            powers[power] = FLIGHTTICS;
            eflags |= MFE_FLY;
            flags |= MF_NOGRAVITY;
            if (pos.z <= floorz)
                fly_zspeed = 10; // thrust the player in the air a bit
            break;

        case pw_infrared:
            if (powers[power] > BLINKTHRESHOLD)
                return false;
            powers[power] = INFRATICS;
            break;

        case pw_ironfeet:
            powers[power] = IRONTICS;
            break;

        case pw_strength:
            GiveBody(100);
            powers[power] = 1;
            break;

        case pw_speed:
            if (powers[power] > BLINKTHRESHOLD)
                return false;
            powers[power] = SPEEDTICS;
            break;

        case pw_minotaur:
            powers[power] = MAULATORTICS;
            break;

        default:
            if (powers[power] != 0)
                return false;
            powers[power] = 1;
    }

    p_sound = sfx_powerup;

    return true;
}

// Num is the number of clip loads,
// not the individual count (0= 1/2 clip).
// Returns false if the ammo can't be picked up at all

bool PlayerPawn::GiveAmmo(ammotype_t at, int count)
{
    static const weapontype_t GetAmmoChange[] = {wp_chaingun,
                                                 wp_shotgun,
                                                 wp_plasma,
                                                 wp_missile,
                                                 wp_goldwand,
                                                 wp_crossbow,
                                                 wp_blaster,
                                                 wp_skullrod,
                                                 wp_phoenixrod,
                                                 wp_mace};

    if (at == am_noammo)
        return false;

    if (at == am_manaboth)
    {
        bool ret = GiveAmmo(am_mana1, count) || GiveAmmo(am_mana2, count);
        return ret;
    }

    if (at < 0 || at >= NUMAMMO)
    {
        CONS_Printf("\2P_GiveAmmo: bad type %i", at);
        return false;
    }

    if (ammo[at] >= maxammo[at])
        return false;

    if (game.skill == sk_baby || game.skill == sk_nightmare)
    {
        if (game.mode == gm_heretic || game.mode == gm_hexen)
            count += count >> 1;
        else
            // give double ammo in trainer mode,
            // you'll need it in nightmare
            count <<= 1;
    }
    int oldammo = ammo[at];
    ammo[at] += count;

    if (ammo[at] > maxammo[at])
        ammo[at] = maxammo[at];

    if (ammo[at] > oldammo && player)
    {
        // 1x p_inter.c:463 ammo pickup screen indication
        if (at == wpnlev1info[readyweapon].ammo)
            player->ammo_pickup = PICKUP_FLASH_TICS; // ammo for current weapon
        else
        {
            player->ammo_pickup += PICKUP_FLASH_TICS / 2; // some other ammo
            if (player->ammo_pickup > 35)
                player->ammo_pickup = 35;
        }
    }

    if (compat::Get().mbf21)
    {
        // 1x P_GiveAmmo_autoswitch (p_inter.c:370, after DSDA-Doom): the weapon flags decide
        const weaponinfo_t &cur = weaponinfo[readyweapon];
        if ((cur.flags & WPF_AUTOSWITCH_FROM) && cur.ammo != at)
        {
            // 1x tests the weapons from the highest 1x weapon number down to the one after the
            // current; 2x numbers them differently, so walk them in the 1x order.
            static const weapontype_t order1x[] = {wp_fist,    wp_pistol, wp_shotgun,
                                                   wp_chaingun, wp_missile, wp_plasma,
                                                   wp_bfg,      wp_chainsaw, wp_supershotgun};
            const int n = sizeof(order1x) / sizeof(order1x[0]);
            int curpos = -1;
            for (int i = 0; i < n; i++)
                if (order1x[i] == readyweapon)
                    curpos = i;
            for (int i = n - 1; i > curpos; --i)
            {
                weapontype_t w = order1x[i];
                const weaponinfo_t &wi = weaponinfo[w];
                if (weaponowned[w] && !(wi.flags & WPF_NO_AUTOSWITCH_TO) && wi.ammo == at &&
                    oldammo < wi.ammopershoot && wi.ammopershoot <= ammo[at])
                {
                    pendingweapon = w;
                    break;
                }
            }
        }
        return true;
    }

    // If non zero ammo,
    // don't change up weapons,
    // player was lower on purpose.
    if (oldammo)
        return true;

    // We were down to zero,
    // so select a new weapon.
    // Preferences are not user selectable.

    // Boris hack for preferred weapons order...
    if (!player->options.originalweaponswitch)
    {
        if (!HasAmmoFor(readyweapon))
            UseFavoriteWeapon();
        return true;
    }
    else if (game.mode == gm_heretic)
    {
        if ((readyweapon == wp_staff || readyweapon == wp_gauntlets) &&
            weaponowned[GetAmmoChange[at]])
            pendingweapon = GetAmmoChange[at];
    }
    else
        switch (at)
        {
            case am_clip:
                if (readyweapon == wp_fist)
                {
                    if (weaponowned[wp_chaingun])
                        pendingweapon = wp_chaingun;
                    else
                        pendingweapon = wp_pistol;
                }
                break;

            case am_shell:
                if (readyweapon == wp_fist || readyweapon == wp_pistol)
                {
                    if (weaponowned[wp_shotgun])
                        pendingweapon = wp_shotgun;
                }
                break;

            case am_cell:
                if (readyweapon == wp_fist || readyweapon == wp_pistol)
                {
                    if (weaponowned[wp_plasma])
                        pendingweapon = wp_plasma;
                }
                break;

            case am_misl:
                if (readyweapon == wp_fist)
                {
                    if (weaponowned[wp_missile])
                        pendingweapon = wp_missile;
                }
            default:
                break;
        }

    return true;
}

bool PlayerPawn::GiveWeapon(weapontype_t wt, int ammocontent, bool dropped)
{
    ammotype_t at = wpnlev1info[wt].ammo;

    // vanilla Heretic P_GiveWeapon: only a cooperative netgame leaves the weapon; deathmatch uses the single-player rules
    const bool leave_weapon = (game.mode >= gm_heretic) ? (game.multiplayer && !cv_deathmatch.value)
                                                        : (game.multiplayer && (cv_deathmatch.value != 2) && !dropped);
    if (leave_weapon)
    {
        // leave placed weapons forever on net games
        if (weaponowned[wt])
            return false;

        weaponowned[wt] = true;
        player->weapon_pickup = PICKUP_FLASH_TICS; // 1x p_inter.c:605

        if (cv_deathmatch.value == 1 && game.mode < gm_heretic)
            ammocontent = int(ammocontent * 5 / 2);

        GiveAmmo(at, ammocontent);

        // Boris hack preferred weapons order...
        if (game.mode >= gm_heretic || player->options.originalweaponswitch ||
            player->options.weaponpref[wt] > player->options.weaponpref[readyweapon])
            pendingweapon = wt; // do like Doom2 original

        S_StartAmbSound(player, sfx_weaponup);
        return false;
    }

    bool gaveammo = false;
    bool gaveweapon = false;

    if (at != am_noammo)
        gaveammo = GiveAmmo(at, ammocontent);

    if (!weaponowned[wt])
    {
        gaveweapon = true;
        weaponowned[wt] = true;
        player->weapon_pickup = PICKUP_FLASH_TICS; // 1x p_inter.c:648
        if (game.mode == gm_heretic)
        {
            // vanilla Heretic P_GiveWeapon: only switch to a more powerful weapon
            // indexed by 2x's weapontype_t order: staff, gauntlets, goldwand, crossbow, blaster, phoenixrod, skullrod, mace, beak
            static const int value[9] = {1, 2, 3, 4, 5, 7, 6, 8, 0};
            if (value[wt - wp_staff] > value[readyweapon - wp_staff])
                pendingweapon = wt;
        }
        else if (player->options.originalweaponswitch ||
            player->options.weaponpref[wt] > player->options.weaponpref[readyweapon])
            pendingweapon = wt; // Doom2 original stuff
    }

    p_sound = sfx_weaponup;
    return (gaveweapon || gaveammo);
}

// Returns false if the armor is worse
// than the current armor.
bool PlayerPawn::GiveArmor(armortype_t type, float factor, int points)
{
    // Kludgy mess. The correct way would be making each pickup-item a separate class
    // with a Give method... same thing with weapons and artifacts
    if (factor > 0)
    {
        // new piece of armor
        if (points < 0) // means use standard Hexen armor increments
            points = ArmorIncrement[pclass][type];

        if (armorpoints[type] >= points)
            return false; // don't pick up

        armorfactor[type] = factor;
        armorpoints[type] = points;
        player->armor_pickup = PICKUP_FLASH_TICS; // 1x p_inter.c:710
    }
    else
    {
        // negative factor means bonus to current armor
        int i, total = int(100 * toughness);
        for (i = 0; i < NUMARMOR; i++)
            total += armorpoints[i];

        if (total >= MaxArmor[pclass])
            return false;

        if (armorfactor[type] < -factor)
            armorfactor[type] = -factor;
        armorpoints[type] += points;
        if (points > 0 && player->armor_pickup < 35) // 1x p_inter.c:1095
            player->armor_pickup += PICKUP_FLASH_TICS / 2;
    }

    return true;
}

bool PlayerPawn::GiveKey(keycard_t k)
{
    if (keycards & k)
        return false;

    keycards |= k;
    player->key_pickup = PICKUP_FLASH_TICS; // 1x p_inter.c:728

    int i, j = k;
    for (i = -1; j; i++)
        j >>= 1; // count the key number

    player->SetMessage(text[TXT_KEY_STEEL + i]);

    p_sound = sfx_keyup;
    if (game.multiplayer) // Only remove keys in single player game
        p_remove = false;

    return true;
}

void P_SetDormantArtifact(DActor *arti);

bool PlayerPawn::GiveArtifact(artitype_t arti, DActor *from)
{
    if (arti >= NUMARTIFACTS || arti <= arti_none)
        return false;

    vector<inventory_t>::iterator i = inventory.begin();

    // find the right slot
    while (i < inventory.end() && i->type != arti)
        i++;

    if (i != inventory.end())
    {
        // player already has some of these
        if (i->count >= MAXARTECONT)
            return false;
    }

    p_remove = false; // TODO we could just as well remove the artifacts (they will respawn in dm!)

    if (arti < arti_fsword1)
    {
        // artifact or puzzle artifact
        int j = TXT_ARTIINVULNERABILITY - arti_invulnerability + arti;

        player->SetMessage(text[j], false);
        p_sound = sfx_artiup;

        if (arti >= arti_firstpuzzitem && game.mode == gm_hexen)
        {
            // Hexen puzzle items are meant for the whole group: in single player and
            // deathmatch the pickup is removed, in cooperative netplay it stays for the others
            if (!game.multiplayer || cv_deathmatch.value)
                p_remove = true;
        }
        else if (from) // not from a cheat
            P_SetDormantArtifact(from);
    }
    else
    {
        // weapon piece: vanilla TryPickupWeaponPiece
        p_remove = true;
        const int wclass = 1 + ((arti - arti_fsword1) / 3);
        const int piece = (arti - arti_fsword1) % 3;
        const artitype_t first = artitype_t(arti_fsword1 + 3 * (wclass - 1));
        const bool coop = game.multiplayer && !cv_deathmatch.value;
        const bool have = i != inventory.end();
        const bool right_class = pclass == wclass;

        if (!right_class && coop)
            return false; // you can't steal other players' weapons
        if (right_class && coop && have)
            return false;

        // both manas are offered, whether or not the first one was needed
        const bool gave1 = GiveAmmo(am_mana1, 20);
        const bool gave2 = GiveAmmo(am_mana2, 20);

        if (!right_class || have)
        {
            if (!gave1 && !gave2)
                return false;
            player->SetMessage(text[wclass - 1 + TXT_QUIETUS_PIECE], false);
            p_sound = sfx_weaponup;
            return true;
        }

        if (coop)
            p_remove = false; // the piece stays for the others

        // the pieces are kept as artifacts; TODO if you die outside coop they are lost
        const int gained = hexen::PiecesGained(piece, coop);
        int held = 0;
        for (int k = 0; k < 3; k++)
        {
            bool owned = false;
            for (const inventory_t &item : inventory)
                if (item.type == first + k)
                    owned = true;
            if (!owned && (gained & (1 << k)))
            {
                inventory.push_back(inventory_t(artitype_t(first + k), 1));
                owned = true;
            }
            if (owned)
                held |= 1 << k;
        }

        if (hexen::WeaponBuilt(held))
        {
            const weapontype_t fourth = weapontype_t(wp_quietus + wclass - 1);
            weaponowned[fourth] = true;
            pendingweapon = fourth;
            player->SetMessage(text[TXT_WEAPON_F4 + 3 * (wclass - 1)], false);
            p_sound = sfx_None;
            S_StartAmbSound(NULL, SFX_WEAPON_BUILD); // every player hears it
        }
        else
        {
            player->SetMessage(text[wclass - 1 + TXT_QUIETUS_PIECE], false);
            p_sound = sfx_weaponup;
        }
        return true;
    }

    if (i == inventory.end())
    {
        // give one artifact
        inventory.push_back(inventory_t(arti, 1));
    }
    else
    {
        // player already has some of these
        if (i->count >= MAXARTECONT)
            // Player already has 16 of this item
            return false;

        i->count++; // one more
    }

    return true;
}
