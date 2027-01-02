// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_pawn.h 483 2007-07-21 19:31:43Z smite-meister $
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
/// \brief Pawn and PlayerPawn classes.

#ifndef g_pawn_h
#define g_pawn_h 1

#include <vector>

#include "d_items.h"
#include "g_actor.h" // Actor class
#include "g_decorate.h"
#include "p_pspr.h" // 1st person weapon sprites

using namespace std;

/// Player internal flags, for cheats and debug. Must fit into an int.
enum cheat_t
{
    CF_NOCLIP = 1,     // No clipping, walk through barriers.
    CF_GODMODE = 2,    // No damage, no health loss.
    CF_NOMOMENTUM = 4, // Not really a cheat, just a debug aid.
    CF_FLYAROUND = 8,  // Fly using jump key
};

/// Player class, from Hexen.
enum pclass_t
{
    PCLASS_NONE = 0,
    PCLASS_FIGHTER,
    PCLASS_CLERIC,
    PCLASS_MAGE,
    PCLASS_PIG,
    NUMCLASSES
};

/// Acceleration (units per tic) that a Hexen player gets from running, hexen p_user.c P_MovePlayer:
/// P_Thrust(cmd * 2048) with the class' MaxPlayerMove (fighter 60, cleric 50, mage 45) as the cmd.
float HexenRunThrust(int pclass);

/// Thrust of one axis: \p cmd (100 = the class' full run) or, when a demo gave the original value,
/// that \p raw value exactly (a cmd is a char, 100 per run cannot hold every original value).
/// Not on the ground (and not flying) only 1/256 is left of it, hexen P_MovePlayer.
float HexenThrust(int cmd, int pclass, int raw, bool onground = true);

/// \brief Pawn type definition. Each instant defines a DECORATE class.
/// \ingroup g_thing
/*!
  We need to inherit ActorInfo because sprite presentations require the state information.
 */
class PawnAI : public ActorInfo
{
  public:
    byte pclass;          ///< player class, a Hexen kludge
    weapontype_t bweapon; ///< beginning weapon (besides fist/staff)
    int bammo;            ///< ammo for bweapon

    int gruntsound;     ///< hitting ground at high speed
    int puzzfailsound;  ///< failing to solve a puzzle
    int burndeathsound; ///< fire death

  public:
    PawnAI(const ActorInfo &base, pclass_t cls, weapontype_t bw);
};

/// All known pawn types.
extern vector<PawnAI *> pawn_aid;

/// \c type if it is a valid index into pawn_aid, else the default pawn type of the game
int PawnTypeOrDefault(int type);

/// \brief An Actor that has active AI or human control.
/*!
  Currently this is an unnecessary layer between Actor and PlayerPawn, but in future
  we might want to use this to define monsters with complex AI.
 */
class Pawn : public Actor
{
    TNL_DECLARE_CLASS(Pawn);
    DECLARE_CLASS(Pawn)
  public:
    const class PawnAI *info; ///< Pawn type.

    class skin_t *skin; // TEMP

    byte pclass;     ///< Current player class, a Hexen kludge. Affects many things.
    int maxhealth;   ///< Maximum health value.
    float speed;     ///< Walking speed (units/tic), runspeed = 2*speed.
    float toughness; ///< Natural armor, depends on pclass.

    int attackphase; ///< Counter for the more complex weapons.
    Actor *attacker; ///< Who last damaged the Pawn? (NULL for floors/ceilings).

  public:
    Pawn(fixed_t x, fixed_t y, fixed_t z, int type);

    virtual void Detach();
    virtual void CheckPointers();

    bool GiveBody(int num);
    void AdjustPlayerAngle(Actor *t);
};

/// \brief A Pawn that represents a player avatar.
/// \ingroup g_central
/*!
  It takes orders from its player, which is represented by a PlayerInfo instance,
  or from a BotAI instance.
*/
class PlayerPawn : public Pawn
{
    TNL_DECLARE_CLASS(PlayerPawn);
    DECLARE_CLASS(PlayerPawn);

  public:
    /// Controlling player
    class PlayerInfo *player;

    /// \name Controls.
    /// True if the corresponding button was down last tic.
    //@{
    bool attackdown;
    bool usedown;
    bool jumpdown; ///< don't jump like a monkey!
    int jump_tics = 0; ///< Hexen: tics before another jump is allowed
    //@}

    int refire;     ///< Refired shots are less accurate. to Pawn?
    int morphTics;  ///< Nonzero while morphed. Positive: tics left. Negative: frozen (dead).
    weapontype_t premorph_weapon; ///< Weapon held before the morph. wp_none when not morphed.
    int fly_zspeed; ///< For smoothing the z motion while flying

    /// First person sprites (weapon and muzzle flash)
    pspdef_t psprites[NUMPSPRITES];

    /// Inventory
    vector<inventory_t> inventory;

    int keycards; ///< Bit field, see the definition of keycard_t

    /// \name Guns & Ammo, armor
    //@{
    weapontype_t readyweapon;     ///< Current weapon
    weapontype_t pendingweapon;   ///< Weapon we are changing to or wp_nochange
    bool weaponowned[NUMWEAPONS]; ///< owned weapons

    const weaponinfo_t *weaponinfo; ///< Changed when using level2 weapons (Heretic)

    int ammo[NUMAMMO];
    int maxammo[NUMAMMO];

    float armorfactor[NUMARMOR];
    int armorpoints[NUMARMOR];
    //@}

    /// Tic counters for power ups.
    int powers[NUMPOWERS];

    int poisoncount; ///< poisoning

    /// Bit flags, for cheats and debug.
    int cheats;

    /// Current sector special (lava/slime/water...)
    int specialsector;
    int die_damage = 0;    ///< Heretic: the damage that killed the pawn (the flame death test)
    int die_health = 0;    ///< health the killing damage left, before a fourth weapon forces the gory death
    int scream_tics = 0;   ///< Hexen: tics to the scream of a burning death (S_PLAY_FDTH4), when it draws a number
    bool lava_hit = false; ///< Heretic: the damage being dealt is from a lava sector (the flame thrower roll)

    /// Gun flashes light up nearby areas.
    int extralight;

    /// Colormap to replace the lightlevel-based colormap in rendering.
    /// Used for invulnerability, IR goggles etc.
    int fixedcolormap;

  public:
    // in g_pawn.cpp
    PlayerPawn(fixed_t x, fixed_t y, fixed_t z, int type);
    ~PlayerPawn();

    /// If this actor is used as a pov, at which height are the eyes?
    virtual fixed_t GetViewZ() const;

    virtual void Think();
    void PlayerThink();     ///< the 1x P_PlayerThink part, run for all players before the thinker list
    bool player_thought;    ///< PlayerThink already ran this tic
    void DeathThink();
    /// 1x A_Fall on the Doom player's death states: tics left until the corpse health rule applies
    /// (saved in savegames).
    int falltics;
    /// Heretic extreme death: tics until the (vanilla A_SkullPop) head pops off, 0 if none.
    int skullpop_tics = 0;
    /// Heretic flame death (vanilla S_PLAY_FDTH1..20): 0 none, 1 the burn animation, 2 waiting in FDTH19,
    /// 3 FDTH20 before the corpse is removed. burn_tics counts the current state. burn_reborn is the
    /// P_DeathThink special2 = 666 flag that A_CheckBurnGone looks for.
    int reborn_tic = -1; ///< map tic in which the player was dissociated from this corpse (RebornPlayer)
    int burn_phase = 0;
    int burn_tics = 0;
    bool burn_reborn = false;
    bool BurnCorpseTick();
    void BurnScreamTick(); ///< runs the burn states, true if the corpse was removed
    /// the popped head (vanilla attaches the player's view to it; used by the headless dump only)
    class DActor *skull = nullptr;
    /// 1x p_user.c ENABLE_TIRED_RUN: exhaustion from running (cvar tiredrun) and time spent under
    /// deep water (cvar drown), both in tics and saved in savegames.
    int tired, drown;
    /// 1x player->bob_momx/y and bob (MBF player bob momentum, raw fixed_t): the weapon bob that
    /// drives the psprite sy, which in turn times weapon lowering. Doom family only.
    int bob_momx, bob_momy, bob;
    void CalcBob();
    void MorphThink();

    void Move();
    virtual void ZMovement();
    virtual void XYFriction(fixed_t oldx, fixed_t oldy);
    virtual bool Teleport(const vec_t<fixed_t> &p, angle_t nangle, bool silent = false);
    virtual void LandOnThing(Actor *a);
    virtual void LandOnFloor(bool floor);

    void Reset();
    weapontype_t FindWeapon(int g);

    inline DActor *SpawnPlayerMissile(mobjtype_t type)
    {
        return SPMAngle(type, yaw);
    }
    DActor *SPMAngle(mobjtype_t type, angle_t ang);

    bool CanUnlockGenDoor(struct line_t *line);
    void ProcessSpecialSector(struct sector_t *sector);
    void PlayerInSpecialSector();

    bool GivePower(int power);
    bool GiveAmmo(ammotype_t at, int count);
    bool GiveWeapon(weapontype_t wt, int ammocontent, bool dropped = false);
    bool GiveArmor(armortype_t type, float factor, int points);
    bool GiveKey(keycard_t k);
    bool GiveArtifact(artitype_t arti, DActor *from);

    // in p_user.cpp
    virtual bool Morph(mobjtype_t form);
    bool UndoMorph();
    /// Drop the morph and restore the original body. No space check: the caller already decided.
    void EndMorph(bool fill_health, bool raise_weapon);

    void UseArtifact(artitype_t arti);

    // in p_map.cpp
    void UseLines();
    bool UsePuzzleItem(int type);

    // in p_inter.cpp
    void TouchSpecialThing(DActor *special);
    virtual bool Touch(Actor *a);
    virtual void Die(Actor *inflictor, Actor *source, int dtype);
    virtual void Killed(PlayerPawn *victim, Actor *inflictor);
    virtual bool Damage(Actor *inflictor, Actor *source, int damage, int dtype = dt_normal);
    /// Vanilla Hexen P_PoisonDamage: a poisoned player loses health with no thrust, armor or pain roll
    void PoisonDamage(Actor *poisoner, int damage);
    virtual bool FallingDamage(float v);
    void Poison(Actor *culprit, int poison);

    // in p_pspr.cpp
    void MovePsprites();
    void UseFavoriteWeapon();
    void SetupPsprites();
    void SetPsprite(int position, weaponstate_t *st, bool call = true);
    inline void SetPsprite(int position, weaponstatenum_t stnum, bool call = true)
    {
        SetPsprite(position, &weaponstates[stnum], call);
    }

    void DropWeapon();
    void LeaveWeapon(); ///< for others to take, in assault.cpp beside the table of weapons
    void FireWeapon();
    /// Whether there is ammo for one shot of weapon w.
    bool HasAmmoFor(int w) const;
    bool CheckAmmo();
    void BringUpWeapon();

    // in p_hpspr.cpp
    void ActivateMorphWeapon();
    void PostMorphWeapon(weapontype_t weapon);
};

#endif
