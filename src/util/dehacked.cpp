// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: dehacked.cpp 704 2010-07-12 20:09:32Z smite-meister $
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
/// \brief DeHackEd and BEX support

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dehacked.h"
#include "compat.h"
#include "mnemonics.h"
#include "monsterinfight.h"
#include "dehthing.h"
#include "parser.h"
#include "m_argv.h"
#include <map>

#include "g_actor.h"
#include "g_game.h"
#include "g_pawn.h"
#include "p_enemy.h"

#include "d_items.h"

// using namespace TNL;  // Removed to avoid std conflicts
#include "dstrings.h"
#include "info.h"
#include "sounds.h"

#include "a_functions.h" // action function prototypes
#include "w_wad.h"
#include "z_zone.h"

#include "command.h"
#include "cvars.h"
#include "d_main.h"
#include "g_decorate.h"
#include "g_level.h"
#include "g_mapinfo.h"
#include "m_menu.h"

dehacked_t DEH; // one global instance

extern char orig_sprnames[NUMSPRITES][5];
static char save_sprnames[NUMSPRITES][5];
static actionf_p1 *d_actions;
static actionf_p2 *w_actions;

weapon_mnemonic_t BEX_WeaponMnemonics[] = {
#define WEAPON(x) {#x, A_##x},
#define DACTOR(x)
#include "a_functions.h"
    {"NULL", NULL}, {NULL, NULL}};

dactor_mnemonic_t BEX_DActorMnemonics[] = {
#define WEAPON(x)
#define DACTOR(x) {#x, A_##x},
#include "a_functions.h"
    {"NULL", NULL}, {NULL, NULL}};

//========================================================================
//  Mappings for various tables
//========================================================================

enum
{
    NUM_DOOM_STATES = 967, // all states in Doom (with null)
    NUM_LEGACY_STATES = 10,
    NUM_HERETIC_STATES = 1205, // with null
    NUM_HEXEN_STATES = 2846,   // with null

    NUM_DOOM_THINGS = 137,
    NUM_LEGACY_THINGS = 12,
    NUM_HERETIC_THINGS = 160,
    NUM_HEXEN_THINGS = 398,

    // Offsets for both things and states. These must remain in order (D < H < X)
    OFS_HERETIC = 10000,
    OFS_HEXEN = 20000,
};

// reads an index like H232 and converts it into a number (for internal use only)
static int ReadTableIndex(const char *p)
{
    if (isdigit(p[0]))
        return atoi(p);
    else
        switch (p[0])
        {
            case 'H':
                return OFS_HERETIC + atoi(p + 1);

            case 'X':
                return OFS_HEXEN + atoi(p + 1);

            default:
                return atoi(p + 1);
        }
}

// Our mobj tables have no gaps!
static int ThingMap(const char *thref)
{
    int num = ReadTableIndex(thref) - 1; // stupid DEH thing numbering starts with 1 and not 0

    if (num < 0)
        goto err;

    if (num < OFS_HERETIC)
    {
        if (num < NUM_DOOM_THINGS)
            return MT_DOOM + num;
    }
    else if (num < OFS_HEXEN)
    {
        if (num - OFS_HERETIC < NUM_HERETIC_THINGS)
            return MT_HERETIC + num - OFS_HERETIC;
    }
    else if (num - OFS_HEXEN < NUM_HEXEN_THINGS)
        return MT_HEXEN + num - OFS_HEXEN;

err:
    DEH.error("Thing %d doesn't exist\n", num + 1);
    return MT_DEFAULT_THING;
}

//========================================================================
//  Remapping of DeHackEd sprites and frames beyond the Doom tables
//  (1x dehacked.c:857 DEH_frame_to_state, :936 DEH_sprite_remapping, infoext.c:385-1040)
//========================================================================

namespace
{
/// 1x EN_state_remap, EN_sprite_remap, EN_sfx_remap, EN_state_zero (infoext.c:385).
struct deh_remap_t
{
    bool init = false;
    int state_level = 5, sprite_level = 5, sfx_level = 5, state_zero = 2;
    std::map<int, int> states;  ///< deh frame -> state index in the free pool
    std::map<int, int> sprites; ///< deh sprite -> sprite index in the free pool
    std::map<int, int> sounds;  ///< deh sound -> sfx id in the free pool
    int dyn_states = 0, dyn_sprites = 0, dyn_sounds = 0; ///< entries handed out past the fixed window
} remap;

constexpr int NUM_FREE_STATES = S_DEH_LAST - S_DEH_FIRST + 1;
constexpr int NUM_FREE_SPRITES = SPR_DEH_LAST - SPR_DEH_FIRST + 1;
constexpr int NUM_FREE_SFX = SFX_DEH_LAST - SFX_DEH_FIRST + 1;

// 1x infoext.c:989 init_tables_deh: the command line levels.
void DEH_InitRemap()
{
    if (remap.init)
        return;
    remap.init = true;

    // -remap sets all three, then each can be given separately
    auto arg = [](const char *name, int &dest)
    {
        int p = M_CheckParm(name);
        if (p)
        {
            const char *v = M_GetNextParm();
            if (v)
                dest = atoi(v);
        }
    };
    int all = remap.state_level;
    arg("-remap", all);
    remap.state_level = remap.sprite_level = remap.sfx_level = all;
    arg("-sprite_remap", remap.sprite_level);
    arg("-state_remap", remap.state_level);
    arg("-sfx_remap", remap.sfx_level);
    remap.state_level = compat::ClampRemapLevel(remap.state_level);
    remap.sprite_level = compat::ClampRemapLevel(remap.sprite_level);
    remap.sfx_level = compat::ClampRemapLevel(remap.sfx_level);
    arg("-state_zero", remap.state_zero);
    if (remap.state_zero > 2)
        remap.state_zero = 2;
}

unsigned DehDetect()
{
    return compat::Get().all_detect | compat::Get().deh_detect;
}

// 1x zero_states (infoext.c:706) with the dsda_zero_state refinement.
// Deliberate difference: 1x always sets sprite TNT1 and nextstate = self, even for
// -state_zero 0, which its own documentation says gives "nextstate=0 (destroy)".
void ZeroState(int idx)
{
    state_t *st = &states[idx];
    memset(st, 0, sizeof(*st));
    if (compat::StateZeroDsda(remap.state_zero, DehDetect()))
    {
        st->sprite = SPR_TNT1;
        st->tics = -1;
        st->nextstate = st; // stay put
    }
    else
    {
        st->sprite = SPR_NONE;
        st->nextstate = &states[S_NULL];
    }
}

// 1x remap_state (infoext.c:900).  Returns the state index, or S_DEFAULT_STATE when full.
int DEH_ExtraState(int deh_frame)
{
    DEH_InitRemap();
    auto it = remap.states.find(deh_frame);
    if (it != remap.states.end())
        return it->second;

    int window = compat::NoMapWindow(remap.state_level, NUM_FREE_STATES);
    int slot = deh_frame - compat::DEH_FIRST_EXTRA_FRAME;
    if (slot < 0 || slot >= window)
    {
        slot = window + remap.dyn_states;
        if (slot >= NUM_FREE_STATES)
        {
            DEH.error("Frame %d: remapping exceeds the %d free states\n", deh_frame, NUM_FREE_STATES);
            return S_DEFAULT_STATE;
        }
        remap.dyn_states++;
    }
    int idx = S_DEH_FIRST + slot;
    ZeroState(idx);
    remap.states[deh_frame] = idx;
    return idx;
}

// 1x remap_sound (sounds.c:826).
int DEH_ExtraSound(const compat::DehSfx &sx, int deh_value)
{
    DEH_InitRemap();
    auto it = remap.sounds.find(deh_value);
    if (it != remap.sounds.end())
        return it->second;

    int window = compat::NoMapWindow(remap.sfx_level, NUM_FREE_SFX);
    int slot = deh_value - 114;
    if (slot < 0 || slot >= window)
    {
        slot = window + remap.dyn_sounds;
        if (slot >= NUM_FREE_SFX)
        {
            DEH.error("Sound %d: remapping exceeds the %d free sounds\n", deh_value, NUM_FREE_SFX);
            return sfx_None;
        }
        remap.dyn_sounds++;
    }
    int id = SFX_DEH_FIRST + slot;
    S_AddDehSound(id, sx.name, sx.priority);
    remap.sounds[deh_value] = id;
    return id;
}

// 1x DEH_sprite_remapping.
spritenum_t DEH_SpriteToEnum(int value)
{
    DEH_InitRemap();
    compat::DehSprite sp = compat::ClassifySprite(false, DehDetect(), value);
    switch (sp.kind)
    {
        case compat::DSK_DOOM:
            return spritenum_t(SPR_TROO + sp.index);
        case compat::DSK_TNT1:
            return SPR_TNT1;
        case compat::DSK_DOGS:
            return SPR_DOGS;
        case compat::DSK_EXTRA:
        {
            auto it = remap.sprites.find(value);
            int idx;
            if (it != remap.sprites.end())
                idx = it->second;
            else
            {
                int window = compat::NoMapWindow(remap.sprite_level, NUM_FREE_SPRITES);
                int slot = value - compat::DEH_FIRST_EXTRA_SPRITE;
                if (slot < 0 || slot >= window)
                {
                    slot = window + remap.dyn_sprites;
                    if (slot >= NUM_FREE_SPRITES)
                    {
                        DEH.error("Sprite %d: remapping exceeds the %d free sprites\n", value,
                                  NUM_FREE_SPRITES);
                        return SPR_NONE;
                    }
                    remap.dyn_sprites++;
                }
                idx = SPR_DEH_FIRST + slot;
                remap.sprites[value] = idx;
            }
            if (sp.name[0])
                strncpy(orig_sprnames[idx], sp.name, 4);
            return spritenum_t(idx);
        }
        default:
            return SPR_NONE;
    }
}
} // namespace

// Our state tables have lots of gaps due to the mobj/weaponstate separation:(
// State number remapping: weapon states get negated numbers.
static int StateMap(const char *stref)
{
    if (!stref)
    {
        DEH.error("Missing state reference\n");
        return 0;
    }

    int num = ReadTableIndex(stref);

    /// Describes one gap in our state table.
    struct stategap_t
    {
        statenum_t gap_start;          // gap begins after this state
        weaponstatenum_t first_wstate; // the first weaponstate constituting the gap
    };

    int n;
    stategap_t *gap;

    if (num < 0)
        goto err;
    else if (num < OFS_HERETIC)
    {
        if (num >= NUM_DOOM_STATES)
        {
            // MBF / MBF21 / DEHEXTRA frames (1x prboom_frame_remap)
            compat::DehFrame f = compat::ClassifyDoomFrame(num);
            if (f.kind == compat::DFK_TNT1)
                return S_TNT1;
            if (f.kind == compat::DFK_DOGS)
                return S_DOGS_STND + f.index;
            return DEH_ExtraState(num);
        }
        else
        {
            static stategap_t Doom_gaps[] = {
                {S_NULL, S_LIGHTDONE},
                {S_DOOM_END, S_HLIGHTDONE},
                {S_DOOM_END, S_HLIGHTDONE} // the last row must be duplicated...
            };
            // Doom:
            // 0 null state
            // 1-89 doom weapons
            // 90-966 doom things
            // (967-976 legacy additions) (cannot be accessed using DeHackEd)

            n = sizeof(Doom_gaps) / sizeof(stategap_t) - 1;
            gap = Doom_gaps;
        }
    }
    else if (num < OFS_HEXEN)
    {
        if (num - OFS_HERETIC < NUM_HERETIC_STATES)
        {
            num += S_HERETIC - OFS_HERETIC;

            // Heretic: 9 separate groups of weapon states
            static stategap_t Heretic_gaps[] = {
                {S_HTFOG13, S_HLIGHTDONE},
                {S_STAFFPUFF2_6, S_BEAKREADY},
                {S_WGNT, S_GAUNTLETREADY},
                {S_BLSR, S_BLASTERREADY},
                {S_WMCE, S_MACEREADY},
                {S_WSKL, S_HORNRODREADY},
                {S_RAINAIRXPLR4_3, S_GOLDWANDREADY},
                {S_WPHX, S_PHOENIXREADY},
                {S_WBOW, S_CRBOW1},
                {S_HERETIC_END, S_XLIGHTDONE},
                {S_HERETIC_END, S_XLIGHTDONE},
            };

            n = sizeof(Heretic_gaps) / sizeof(stategap_t) - 1;
            gap = Heretic_gaps;
        }
        else
            goto err;
    }
    else if (num - OFS_HEXEN < NUM_HEXEN_STATES)
    {
        num += S_HEXEN - OFS_HEXEN;

        // Hexen: 13 separate groups of weapon states
        static stategap_t Hexen_gaps[] = {
            {S_TELESMOKE26, S_XLIGHTDONE},
            {S_AXE, S_FAXEREADY},
            {S_HAMM, S_FHAMMERREADY},
            {S_HAMMERPUFF5, S_FSWORDREADY},
            {S_FSWORD_FLAME10, S_CMACEREADY},
            {S_CSTAFF, S_CSTAFFREADY},
            {S_CFLAME8, S_CFLAMEREADY1},
            {S_CFLAME_MISSILE_X, S_CHOLYREADY},
            {S_HOLY_MISSILE_P5, S_MWANDREADY},
            {S_MW_LIGHTNING8, S_MLIGHTNINGREADY},
            {S_LIGHTNING_ZAP_X8, S_MSTAFFREADY},
            {S_MSTAFF3, S_SNOUTREADY},
            {S_COS3, S_CONEREADY},
            {S_HEXEN_END, NUMWEAPONSTATES},
            {S_HEXEN_END, NUMWEAPONSTATES},
        };

        n = sizeof(Hexen_gaps) / sizeof(stategap_t) - 1;
        gap = Hexen_gaps;
    }
    else
        goto err;

    for (int i = 0; i < n; i++)
    {
        int len = gap[i + 1].first_wstate - gap[i].first_wstate; // gap lenght
        if (num <= gap[i].gap_start)
            return num;
        else if (num <= gap[i].gap_start + len)
            return -(gap[i].first_wstate + num - gap[i].gap_start - 1);
        num -= len;
    }

    I_Error("DEH: should never arrive here!\n");

err:
    DEH.error("Frame %d doesn't exist!\n", num);
    return S_DEFAULT_STATE;
}

// Mapping for Doom sound id's.
static int SoundMap(int id)
{
    // The original sound id enum from Doom, used as a mapping.
    // Not quite perfect, since we have splitted some sounds
    // (and this table only covers one of them).
    static int doom_sounds[] = {
        sfx_None,        sfx_pistol, sfx_shotgn, sfx_sgcock, sfx_dshtgn, sfx_dbopn,  sfx_dbcls,
        sfx_dbload,      sfx_plasma, sfx_bfg,    sfx_sawup,  sfx_sawidl, sfx_sawful, sfx_sawhit,
        sfx_rlaunc,      sfx_rxplod, sfx_firsht, sfx_firxpl,
        sfx_platstart, // sfx_pstart,
        sfx_platstop,  // sfx_pstop,
        sfx_doropn,      sfx_dorcls,
        sfx_floormove, // sfx_stnmov,
        sfx_switchon,  // sfx_swtchn,
        sfx_switchoff, // sfx_swtchx,
        sfx_plpain,      sfx_dmpain, sfx_popain, sfx_vipain, sfx_mnpain, sfx_pepain,
        sfx_gib, // sfx_slop,
        sfx_itemup,
        sfx_weaponup, // sfx_wpnup,
        sfx_grunt,    // sfx_oof,
        sfx_teleport, // sfx_telept,
        sfx_posit1,      sfx_posit2, sfx_posit3, sfx_bgsit1, sfx_bgsit2, sfx_sgtsit, sfx_cacsit,
        sfx_brssit,      sfx_cybsit, sfx_spisit, sfx_bspsit, sfx_kntsit, sfx_vilsit, sfx_mansit,
        sfx_pesit,       sfx_sklatk, sfx_sgtatk, sfx_skepch, sfx_vilatk, sfx_claw,   sfx_skeswg,
        sfx_pldeth,      sfx_pdiehi, sfx_podth1, sfx_podth2, sfx_podth3, sfx_bgdth1, sfx_bgdth2,
        sfx_sgtdth,      sfx_cacdth,
        sfx_usefail, // sfx_skldth,
        sfx_brsdth,      sfx_cybdth, sfx_spidth, sfx_bspdth, sfx_vildth, sfx_kntdth, sfx_pedth,
        sfx_skedth,      sfx_posact, sfx_bgact,  sfx_dmact,  sfx_bspact, sfx_bspwlk, sfx_vilact,
        sfx_usefail, // sfx_noway,
        sfx_barexp,      sfx_punch,  sfx_hoof,   sfx_metal,  sfx_chgun,
        sfx_message, // sfx_tink,
        sfx_bdopn,       sfx_bdcls,
        sfx_itemrespawn, // sfx_itmbk,
        sfx_flame,       sfx_flamst,
        sfx_powerup, // sfx_getpow,
        sfx_bospit,      sfx_boscub, sfx_bossit, sfx_bospn,  sfx_bosdth, sfx_manatk, sfx_mandth,
        sfx_sssit,       sfx_ssdth,  sfx_keenpn, sfx_keendt, sfx_skeact, sfx_skesit, sfx_skeatk,
        sfx_message, // sfx_radio
    };

    compat::DehSfx sx = compat::ClassifySfx(DehDetect(), id);
    switch (sx.kind)
    {
        case compat::DSX_DOOM:
            return doom_sounds[sx.index];
        case compat::DSX_DOG:
            return SFX_DOG_SIGHT + sx.index;
        case compat::DSX_NEW:
            return DEH_ExtraSound(sx, id);
        default:
            DEH.error("Sound id %d doesn't exist.\n", id);
            return sfx_None;
    }
}

// Runtime lookups for the MBF actions, whose state parameters are DeHackEd numbers.

void DEH_ConvertActionFlags(unsigned std_bits, unsigned mbf21_bits, unsigned &flags,
                            unsigned &flags2, unsigned &flags3)
{
    flags = flags2 = flags3 = 0;

    // standard bits, same translation as the numeric thing "Bits" (ReadFlags)
    for (int i = 0; i < 26; i++)
        if (std_bits & OriginalFlags[i].old_flag)
            flags |= OriginalFlags[i].new_flag;

    compat::DehMbfBits mb = compat::ConvertDehNumericMbfBits(std_bits);
    if (mb.touchy)
        flags3 |= MF3_TOUCHY;
    if (mb.bounces)
        flags3 |= MF3_BOUNCES;
    if (mb.friendly)
        flags3 |= MF3_FRIEND;
    if (mb.translucent)
        flags3 |= MF3_TRANSLUCENT;
    if (mb.floorhugger)
        flags2 |= MF2_FLOORHUGGER;

    // MBF21 bits
    compat::Mbf21ArgFlags m = compat::ConvertMbf21ArgFlags(mbf21_bits);
    if (m.lograv)
        flags2 |= MF2_LOGRAV;
    if (m.boss)
        flags2 |= MF2_BOSS;
    if (m.rip)
        flags2 |= MF2_RIP;
    flags3 |= m.mf3;
}

const weaponstate_t *DEH_FrameToWeaponState(int frame)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", frame);
    int s = StateMap(buf);
    return (s < 0) ? &weaponstates[-s] : &weaponstates[S_WNULL];
}

const state_t *DEH_FrameToState(int frame)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", frame);
    int s = StateMap(buf);
    return (s > 0) ? &states[s] : &states[S_NULL];
}

int DEH_ThingToType(int deh_thing)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", deh_thing);
    return ThingMap(buf);
}

int DEH_SoundToSfx(int deh_sound)
{
    return SoundMap(deh_sound);
}

//========================================================================
//  The DeHackEd class
//========================================================================

dehacked_t::dehacked_t()
{
    loaded = false;
    num_errors = 0;

    idfa_armor = 200;
    idfa_armorfactor = 0.5;
    idkfa_armor = 200;
    idkfa_armorfactor = 0.5;
    god_health = 100;

    // TODO these are not yet used...
    max_health = 200;
    max_soul_health = 200;
    initial_bullets = 50;

    memset(deh_pars, 0, sizeof(deh_pars));
    memset(deh_cpars, 0, sizeof(deh_cpars));
    has_pars = false;
    helper_MT = -1;
}

void dehacked_t::error(const char *first, ...)
{
#define BUF_SIZE 1024
    char buffer[BUF_SIZE];
    va_list ap;

    va_start(ap, first);
    vsnprintf(buffer, BUF_SIZE, first, ap);
    va_end(ap);

    CONS_Printf("DEH: %s", buffer);
    num_errors++;
}

// A small hack for retrieving values following a '=' sign.
// Does not change the parser state.
int dehacked_t::FindValue()
{
    char *temp = p.Pointer(); // save the current location

    // find the first occurrence of str
    char *res = strstr(temp, "=");
    if (res)
        p.SetPointer(++res); // pass the = sign
    else
    {
        error("Missing equality sign!\n");
        return 0;
    }

    int value;
    if (!p.MustGetInt(&value))
    {
        error("No value found\n");
        value = 0;
    }

    p.SetPointer(temp); // and go back
    return value;
}

// Bigger HACK for retrieving special state numbers and mapping them.
// Does not change the parser state.
int dehacked_t::FindState()
{
    char *temp = p.Pointer(); // save the current location

    // find the first occurrence of "="
    char *res = strstr(temp, "=");
    if (res)
        p.SetPointer(++res); // pass the = sign
    else
    {
        error("Missing equality sign!\n");
        return 0;
    }

    res = p.GetToken(" \t");
    p.SetPointer(temp); // restore parser

    return StateMap(res);
}

// Standards found in the patch being read (1x deh_key_detect / deh_thing_detect).
static unsigned deh_key_detect = 0;
static unsigned deh_thing_detect = 0;

bool dehacked_t::ReadFlags(mobjinfo_t *m)
{
    m->flags = 0;
    m->flags2 = 0;

    char *word = p.GetToken("=+| \t");

    // we allow bitwise-ORed combinations of BEX mnemonics and numeric values
    while (word)
    {
        if (isdigit(word[0]))
        {
            // old-style numeric entry, just do the conversion
            unsigned long utemp = strtoul(word, NULL, 10); // MBF/Boom bits use the top of the word
            int temp = int(utemp & 0x7fffffffu);
            {
                compat::DehMbfBits mb = compat::ConvertDehNumericMbfBits(unsigned(utemp));
                if (mb.touchy)
                    m->flags3 |= MF3_TOUCHY;
                if (mb.bounces)
                    m->flags3 |= MF3_BOUNCES;
                if (mb.friendly)
                    m->flags3 |= MF3_FRIEND;
                if (mb.translucent)
                    m->flags3 |= MF3_TRANSLUCENT;
                if (mb.floorhugger)
                    m->flags2 |= MF2_FLOORHUGGER;
            }
            for (int i = 0; i < 26; i++)
                if (temp & OriginalFlags[i].old_flag)
                {
                    int f = OriginalFlags[i].new_flag;
                    if (f == 0)
                        error("NOTE: Flag %d has no in-game effect.\n", OriginalFlags[i].old_flag);
                    m->flags |= f;
                }

            word = p.GetToken("+| \t"); // next token
            continue;
        }

        // must be a mnemonic
        flag_mnemonic_t *b = BEX_FlagMnemonics;

        // 1x dehacked.c:1700-1735: BEX flag names that give a standard away
        deh_thing_detect |= compat::FlagNameDetect(word);

        for (; b->name; b++)
            if (!strcasecmp(word, b->name))
            {
                switch (b->flagword)
                {
                    case 1:
                        m->flags |= b->flag;
                        break;

                    case 3:
                        m->flags3 |= b->flag;
                        break;

                    case 2:
                    default:
                        m->flags2 |= b->flag;
                        break;
                }

                break;
            }

        if (!b->name)
        {
            error("Unknown bit mnemonic '%s'\n", word);
        }

        word = p.GetToken("+| \t"); // next token
    }

    return true;
}

void DetectReport(const char *who, unsigned bits, bool from_deh)
{
    bits &= ~unsigned(compat::DET_ACP2); // has a flag, but is not reported
    std::vector<std::string> lines = compat::DetectReport(who, bits);
    for (size_t i = 0; i < lines.size(); i++)
        CONS_Printf("%s\n", lines[i].c_str());

    compat::State &s = compat::Get();
    compat::AddDetect(s, bits);
    if (from_deh)
        s.deh_detect |= bits;
    compat::ApplyDetect(s);
}

// Utility for setting codepointers / action functions.
// Accepts both numeric and BEX mnemonic references.
// The 'to' state must already be mapped.
static void SetAction(int to, const char *mnemonic)
{
    if (!mnemonic || !mnemonic[0])
    {
        DEH.error("Missing codepointer\n");
        return;
    }
    if (isdigit(mnemonic[0]) ||
        isdigit(mnemonic[1])) // no mnemonic has a digit as the first or second char
    {
        // this must also handle strings like H111
        int from = StateMap(mnemonic);
        if (to > 0)
            if (from > 0)
                states[to].action = d_actions[from];
            else
                DEH.error("Tried to use a weapon codepointer '%s' in a thing frame!\n", mnemonic);
        else if (from < 0)
            weaponstates[-to].action = w_actions[-from];
        else
            DEH.error("Tried to use a thing codepointer '%s' in a weapon frame!\n", mnemonic);

        return;
    }

    // 1x dehacked.c:3429: the standards using this BEX mnemonic
    deh_key_detect |= compat::ActionDetect(mnemonic);

    if (to > 0)
    {
        dactor_mnemonic_t *m;
        for (m = BEX_DActorMnemonics; m->name && strcasecmp(mnemonic, m->name); m++)
            ;
        if (!m->name)
        {
            // guard: never store the table terminator's pointer (1x keeps unknown codes inert)
            DEH.error("[CODEPTR]: Unknown mnemonic '%s'\n", mnemonic);
            return;
        }
        states[to].action = m->ptr;
    }
    else
    {
        weapon_mnemonic_t *w;
        for (w = BEX_WeaponMnemonics; w->name && strcasecmp(mnemonic, w->name); w++)
            ;
        if (!w->name)
        {
            DEH.error("[CODEPTR]: Unknown mnemonic '%s'\n", mnemonic);
            return;
        }
        weaponstates[-to].action = w->ptr;
    }
}

//========================================================================
// Load a dehacked file format 6. I (BP) don't know other format
//========================================================================

/*
  Thing sample:
Thing 1 (Player)
ID # = 3232              -1,             // doomednum
Initial frame = 32       S_PLAY,         // spawnstate
Hit points = 3232        100,            // spawnhealth
First moving frame = 32  S_PLAY_RUN1,    // seestate
Alert sound = 32         sfx_None,       // seesound
Reaction time = 3232     0,              // reactiontime
Attack sound = 32        sfx_None,       // attacksound
Injury frame = 32        S_PLAY_PAIN,    // painstate
Pain chance = 3232       255,            // painchance
Pain sound = 32          sfx_plpain,     // painsound
Close attack frame = 32  S_NULL,         // meleestate
Far attack frame = 32    S_PLAY_ATK1,    // missilestate
Death frame = 32         S_PLAY_DIE1,    // deathstate
Exploding frame = 32     S_PLAY_XDIE1,   // xdeathstate
Death sound = 32         sfx_pldeth,     // deathsound
Speed = 3232             0,           // speed   These three are given in 16.16 fixed point
Width = 211812352        16,          // radius    *
Height = 211812352       56,          // height    *
Mass = 3232              100,            // mass
Missile damage = 3232    0,              // damage
Action sound = 32        sfx_None,       // activesound
Bits = 3232              MF_SOLID|MF_SHOOTABLE|MF_DROPOFF|MF_PICKUP|MF_NOTDMATCH,
Respawn frame = 32       S_NULL          // raisestate
*/

/// 1x -dehthingcode (dehacked.c:1193): the port the patches' thing numbers are for.
static dehthing::Code DehThingCode()
{
    static int code = -1;
    if (code < 0)
    {
        code = dehthing::TTC_UNK;
        if (M_CheckParm("-dehthingcode") && M_IsNextParm())
        {
            static const char *names[] = {"legacy", "boom", "prboom", "ee", "mbf", "heretic"};
            const char *arg = M_GetNextParm();
            for (int i = 0; i < 6; i++)
                if (!strcasecmp(names[i], arg))
                {
                    code = dehthing::TTC_LEGACY + i;
                    // 1x all_detect |= ttc_name_to_bdtc[]
                    static const unsigned bits[] = {compat::DET_LEGACY, compat::DET_BOOM, compat::DET_PRBOOM,
                                                    compat::DET_EE,     compat::DET_MBF,  compat::DET_HERETIC};
                    deh_key_detect |= bits[i];
                    break;
                }
        }
    }
    return dehthing::Code(code);
}

void dehacked_t::Read_Thing(const char *str, const char *desc)
{
    int t = -1;
    if (str && isdigit((unsigned char)str[0]))
    {
        // 1x lookup_thing_type: the number is translated for the port the patch was written for
        const unsigned det = compat::Get().all_detect | compat::Get().deh_detect | deh_key_detect;
        bool dog = false, leg = false;
        int mt = dehthing::Lookup(DehThingCode(), (det & compat::DET_LEGACY) != 0,
                                  (det & compat::DET_BOOM) != 0, atoi(str), desc, &dog, &leg);
        if (dog)
            deh_key_detect |= compat::DET_MBF;
        if (leg)
            deh_key_detect |= compat::DET_LEGACY;
        if (mt >= 0)
            t = mt;
    }
    if (t < 0)
        t = ThingMap(str);

    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record

        char *word = p.GetToken(" \t"); // get first word

        // special handling for mnemonics
        if (!strcasecmp(word, "Bits"))
        {
            ReadFlags(&mobjinfo[t]);
            continue;
        }

        if (!strcasecmp(word, "MBF21"))
        {
            // "MBF21 Bits" (1x dehacked.c:1633): names add flags, a number is assigned
            // according to the MBF21 spec and replaces the MBF21 flags.
            deh_key_detect |= compat::DET_MBF21;
            mobjinfo_t *m = &mobjinfo[t];
            for (char *w = p.GetToken("=+| \t"); w; w = p.GetToken("+| \t"))
            {
                if (!strcasecmp(w, "Bits"))
                    continue;
                if (isdigit((unsigned char)w[0]) || w[0] == '-')
                {
                    unsigned f1, f2, f3;
                    DEH_ConvertActionFlags(0, unsigned(strtoul(w, NULL, 10)), f1, f2, f3);
                    m->flags2 &= ~(MF2_LOGRAV | MF2_BOSS | MF2_RIP);
                    m->flags3 &= ~0xFFFFu;
                    m->flags2 |= f2;
                    m->flags3 |= f3;
                    break;
                }
                flag_mnemonic_t *b = BEX_FlagMnemonics;
                for (; b->name && strcasecmp(w, b->name); b++)
                    ;
                if (!b->name)
                    error("Thing %s : Bits name unknown: %s\n", str, w);
                else if (b->flagword == 3)
                    m->flags3 |= b->flag;
                else if (b->flagword == 2)
                    m->flags2 |= b->flag;
                else
                    m->flags |= b->flag;
            }
            continue;
        }

        int value = FindValue();

        // set the value in appropriate field
        if (!strcasecmp(word, "ID"))
            mobjinfo[t].doomednum = value;
        else if (!strcasecmp(word, "Hit"))
            mobjinfo[t].spawnhealth = value;
        else if (!strcasecmp(word, "Alert"))
            mobjinfo[t].seesound = SoundMap(value);
        else if (!strcasecmp(word, "Reaction"))
            mobjinfo[t].reactiontime = value;
        else if (!strcasecmp(word, "Attack"))
            mobjinfo[t].attacksound = SoundMap(value);
        else if (!strcasecmp(word, "Pain"))
        {
            word = p.GetToken(" \t");
            if (!strcasecmp(word, "chance"))
                mobjinfo[t].painchance = value;
            else if (!strcasecmp(word, "sound"))
                mobjinfo[t].painsound = SoundMap(value);
        }
        else if (!strcasecmp(word, "Death"))
        {
            word = p.GetToken(" \t");
            if (!strcasecmp(word, "frame"))
            {
                value = FindState();
                if (value < 0)
                {
                    error("Thing %s : Weapon states must not be used with Things!\n", str);
                    continue;
                }
                mobjinfo[t].deathstate = &states[value];
            }
            else if (!strcasecmp(word, "sound"))
                mobjinfo[t].deathsound = SoundMap(value);
        }
        else if (!strcasecmp(word, "Speed"))
            mobjinfo[t].speed = float(value) / int(fixed_t::UNIT);
        else if (!strcasecmp(word, "Width"))
            mobjinfo[t].radius = float(value) / int(fixed_t::UNIT);
        else if (!strcasecmp(word, "Height"))
            mobjinfo[t].height = float(value) / int(fixed_t::UNIT);
        else if (!strcasecmp(word, "Mass"))
            mobjinfo[t].mass = value;
        else if (!strcasecmp(word, "Missile"))
            mobjinfo[t].damage = value;
        else if (!strcasecmp(word, "Action"))
            mobjinfo[t].activesound = SoundMap(value);
        else if (!strcasecmp(word, "Melee")) // MBF21 "Melee range" (1x dehacked.c:1933)
        {
            mobjinfo[t].meleerange = float(value) / int(fixed_t::UNIT);
            deh_key_detect |= compat::DET_MBF21;
        }
        // MBF21 / DEHEXTRA thing keys (1x dehacked.c:1881-1941)
        else if (!strcasecmp(word, "Infighting"))
        {
            deh_key_detect |= compat::DET_MBF21;
            bool ok;
            int g = compat::DehGroupId(compat::IG_DEH_GROUP, value, ok);
            if (!ok)
                error("Thing %s : infighting group invalid '%d'\n", str, value);
            else
                mobjinfo[t].infight_group = g;
        }
        else if (!strcasecmp(word, "Projectile"))
        {
            deh_key_detect |= compat::DET_MBF21;
            bool ok;
            if (value < 0) // a negative group means no immunity to any projectile
                mobjinfo[t].projectile_group = compat::PG_NO_IMMUNITY;
            else
                mobjinfo[t].projectile_group = compat::DehGroupId(compat::PG_DEH_GROUP, value, ok);
        }
        else if (!strcasecmp(word, "Splash"))
        {
            deh_key_detect |= compat::DET_MBF21;
            bool ok;
            int g = compat::DehGroupId(compat::SG_DEH_GROUP, value, ok);
            if (!ok)
                error("Thing %s : splash group invalid '%d'\n", str, value);
            else
                mobjinfo[t].splash_group = g;
        }
        else if (!strcasecmp(word, "Rip"))
        {
            deh_key_detect |= compat::DET_MBF21;
            mobjinfo[t].ripsound = SoundMap(value);
        }
        else if (!strcasecmp(word, "Fast"))
        {
            // "Fast speed": the speed with fastmonsters on, the current speed is the normal one
            deh_key_detect |= compat::DET_MBF21;
            P_SetAltSpeed(t, mobjinfo[t].speed, float(value) / int(fixed_t::UNIT));
        }
        else if (!strcasecmp(word, "Dropped"))
        {
            // DEHEXTRA "Dropped item", a DeHackEd thing number; 0 drops nothing.
            // (1x stores the raw number as a type, which is off by one.)
            deh_key_detect |= compat::DET_DEHEXTRA;
            mobjinfo[t].dropitem = (value > 0) ? DEH_ThingToType(value) + 1 : -1;
        }
        else
        {
            value = FindState();
            if (value < 0)
            {
                error("Thing %s : Weapon states must not be used with Things!\n", str);
                continue;
            }

            if (!strcasecmp(word, "Initial"))
                mobjinfo[t].spawnstate = &states[value];
            else if (!strcasecmp(word, "First"))
                mobjinfo[t].seestate = &states[value];
            else if (!strcasecmp(word, "Injury"))
                mobjinfo[t].painstate = &states[value];
            else if (!strcasecmp(word, "Close"))
                mobjinfo[t].meleestate = &states[value];
            else if (!strcasecmp(word, "Far"))
                mobjinfo[t].missilestate = &states[value];
            else if (!strcasecmp(word, "Exploding"))
                mobjinfo[t].xdeathstate = &states[value];
            else if (!strcasecmp(word, "Respawn"))
                mobjinfo[t].raisestate = &states[value];
            else
                error("Thing %s : Unknown field '%s'\n", str, word);
        }
    }
}

/*
  Frame sample:
Sprite number = 10
Sprite subnumber = 32968
Duration = 200
Next frame = 200
Codep = 111 // Legacy addition
*/

void dehacked_t::Read_Frame(const char *str)
{
    int s = StateMap(str);

    if (s == 0)
    {
        DEH.error("You must not modify frame 0.\n");
        return;
    }

    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record

        int value = FindValue();

        // set the value in appropriate field
        char *word = p.GetToken(" \t");
        if (!word)
        {
            error("Frame %s : empty field\n", str ? str : "?");
            continue;
        }

        if (s > 0)
        {
            state_t *state = &states[s];
            if (!strcasecmp(word, "Sprite"))
            {
                word = p.GetToken(" \t");
                if (!word)
                    error("Frame %s : Sprite field is incomplete\n", str);
                else if (!strcasecmp(word, "number"))
                    state->sprite = DEH_SpriteToEnum(value);
                else if (!strcasecmp(word, "subnumber"))
                    state->frame = value;
                else
                    error("Frame %s : unknown Sprite field '%s'\n", str, word);
            }
            else if (!strcasecmp(word, "Duration"))
                state->tics = value;
            else if (!strcasecmp(word, "Next"))
            {
                value = FindState();
                if (value < 0)
                {
                    error("Frame %s: A mobj frame cannot be followed by a weapon frame!\n", str);
                    continue;
                }

                state->nextstate = &states[value];
            }
            else if (!strncasecmp(word, "Args", 4) && strlen(word) == 5 && word[4] >= '1' &&
                     word[4] <= '8')
            {
                // MBF21 action parameters (1x dehacked.c:2052-2072)
                int ai = word[4] - '1';
                state->args[ai] = value;
                state->args_set |= 1 << ai;
                deh_key_detect |= compat::DET_MBF21;
            }
            else if (!strcasecmp(word, "MBF21"))
            {
                // "MBF21 Bits": the frame flags (1x dehacked.c:2073), SKILL5FAST = 1
                deh_key_detect |= compat::DET_MBF21;
                unsigned fr = 0;
                for (char *w = p.GetToken("=+| \t"); w; w = p.GetToken("+| \t"))
                {
                    if (!strcasecmp(w, "Bits"))
                        continue;
                    if (isdigit((unsigned char)w[0]) || w[0] == '-')
                    {
                        fr = (strtoul(w, NULL, 10) & 1) ? SFF_SKILL5_FAST : 0; // numeric assign
                        break;
                    }
                    if (!strcasecmp(w, "SKILL5FAST"))
                        fr |= SFF_SKILL5_FAST;
                    else
                        error("Frame %s : Frame Bits name unknown: %s\n", str, w);
                }
                state->frflags = (state->frflags & ~SFF_SKILL5_FAST) | Uint8(fr);
            }
            else if (!strcasecmp(word, "Unknown"))
            {
                // 1x dehacked.c:2037-2048: MBF parameters misc1/misc2 (parm1/parm2)
                word = p.GetToken(" \t");
                if (word && word[0] == '1')
                    state->parm1 = value;
                else if (word && word[0] == '2')
                    state->parm2 = value;
                else
                    error("Frame %s : Bad 'Unknown' field\n", str);
            }
            else if (!strcasecmp(word, "Codep"))
            {
                word = p.GetToken(" \t=");
                SetAction(s, word);
            }
            else
                error("Frame %s : Unknown field '%s'\n", str, word);
        }
        else
        {
            weaponstate_t *wstate = &weaponstates[-s];
            if (!strcasecmp(word, "Sprite"))
            {
                word = p.GetToken(" \t");
                if (!strcasecmp(word, "number"))
                    wstate->sprite = DEH_SpriteToEnum(value);
                else if (!strcasecmp(word, "subnumber"))
                    wstate->frame = value;
            }
            else if (!strcasecmp(word, "Duration"))
                wstate->tics = value;
            else if (!strcasecmp(word, "Next"))
            {
                value = FindState();
                if (value > 0)
                {
                    error("Weaponframe %s: A weapon frame cannot be followed by a mobj frame!\n",
                          str);
                    continue;
                }

                wstate->nextstate = &weaponstates[-value];
            }
            else if (!strncasecmp(word, "Args", 4) && strlen(word) == 5 && word[4] >= '1' &&
                     word[4] <= '8')
            {
                // MBF21 action parameters (1x dehacked.c:2052-2072)
                int ai = word[4] - '1';
                wstate->args[ai] = value;
                wstate->args_set |= 1 << ai;
                deh_key_detect |= compat::DET_MBF21;
            }
            else if (!strcasecmp(word, "Unknown"))
            {
                // 1x dehacked.c:2037-2048: misc1/misc2 (weapon sprite coordinates)
                word = p.GetToken(" \t");
                if (word && word[0] == '1')
                    wstate->misc1 = value;
                else if (word && word[0] == '2')
                    wstate->misc2 = value;
                else
                    error("Weaponframe %s : Bad 'Unknown' field\n", str);
            }
            else if (!strcasecmp(word, "Codep"))
            {
                word = p.GetToken(" \t=");
                SetAction(s, word);
            }
            else
                error("Weaponframe %s : Unknown field '%s'\n", str, word);
        }
    }
}

// deprecated
void dehacked_t::Read_Sound(int num)
{
    error("Sound command has been deprecated. Use SNDINFO.\n");
    return;

    if (num >= NUMSFX || num < 0)
    {
        error("Sound %d doesn't exist\n", num);
        return;
    }

    while (p.NewLine(false))
    {
        // TODO dehacked sound commands
        /*

        p.PassWS();
        if (!p.LineLen())
      break; // a whitespace-only line ends the record

        int value = FindValue();
        char *word = p.GetToken(" ");

      if (!strcasecmp(word,"Offset"))
        {
          value -= 150360;
          if (value<=64)
            value/=8;
          else if (value<=260)
            value=(value+4)/8;
          else value=(value+8)/8;

          if (value>=-1 && value < NUMSFX-1)
            strcpy(S_sfx[num].lumpname, savesfxnames[value+1]);
          else
            error("Sound %d : offset out of bound\n",num);
        }
      else if (!strcasecmp(word,"Zero/One"))
        S_sfx[num].multiplicity = value;
      else if (!strcasecmp(word,"Value"))
        S_sfx[num].priority   =value;
      else
        error("Sound %d : unknown word '%s'\n",num,word);
        */
    }
}

// this part of dehacked really sucks, but it still partly supported
void dehacked_t::Read_Text(int len1, int len2)
{
    char s[2001];
    int i;

    // dehacked text
    // It is hard to change all the text in Doom.
    // Here we implement only the vital, easy things.
    // Yes, "text" can change some tables like music, sound and sprite names
    if (len1 + len2 > 2000)
    {
        error("Text too long\n");
        return;
    }

    if (p.ReadChars(s, len1 + len2) != len1 + len2)
    {
        error("Text reading failed\n");
        return;
    }

    // sound table (not supported anymore)
    /*
      for (i=0;i<NUMSFX;i++)
        if (!strncmp(savesfxname[i],s,len1))
        {
          strncpy(S_sfx[i].lumpname,&(s[len1]),len2);
          S_sfx[i].lumpname[len2]='\0';
          return;
        }
    */

    // sprite table
    if (len1 == 4 && len2 == 4)
    {
        for (i = 0; i < NUMSPRITES; i++)
            if (!strncmp(save_sprnames[i], s, 4))
            {
                strncpy(orig_sprnames[i], &s[len1], 4);
                return;
            }
    }

    // music table
    extern char *MusicNames[NUMMUSIC];
    for (i = 1; i < NUMMUSIC; i++)
        if (MusicNames[i] && !strncmp(MusicNames[i], s, len1))
        {
            strncpy(MusicNames[i], &(s[len1]), len2);
            MusicNames[i][len2] = '\0';
            return;
        }

    // text table
    for (i = 0; i < NUMTEXT; i++)
    {
        int temp = strlen(text[i]);
        if (temp == len1 && !strncmp(text[i], s, len1))
        {
            // FIXME odd. If I remove this comment, DEH crashes with a segfault.
            // can't you write to static tables??
            // if (temp < len2)  // increase size of the text
            {
                text[i] = (char *)malloc(len2 + 1);
                if (!text[i])
                    I_Error("Read_Text : Out of memory");
            }

            // FIXME, JussiP: we should not change these strings, as
            // they are constants and new C standards specifically
            // prohibit it, but Dehacked needs to patch the binary on
            // the fly. Yes, it sucks and may break at any time in the
            // future.
            strncpy(const_cast<char *>(text[i]), s + len1, len2);
            const_cast<char *>(text[i])[len2] = '\0';
            return;
        }
    }

    s[len1] = '\0';
    error("Text not changed :%s\n", s);
}

/*
  Weapon sample:
Ammo type = 2
TODO ammopershoot
Deselect frame = 11
Select frame = 12
Bobbing frame = 13
Shooting frame = 17
Firing frame = 10
*/
void dehacked_t::Read_Weapon(int num)
{
    if (num >= NUMWEAPONS || num < 0)
    {
        error("Weapon %d doesn't exist\n", num);
        return;
    }

    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record

        int value = FindValue();
        char *word = p.GetToken(" \t");

        if (!strcasecmp(word, "Ammo"))
        {
            word = p.GetToken(" \t");
            if (word && !strcasecmp(word, "per"))
            {
                // "Ammo per shot", MBF21: also selects the MBF21 ammo rules (1x dehacked.c:3597)
                deh_key_detect |= compat::DET_MBF21;
                wpnlev1info[num].ammopershoot = value;
                wpnlev1info[num].eflags |= WEF_MBF21_PER_SHOT;
            }
            else
                wpnlev1info[num].ammo = ammotype_t(value);
        }
        else if (!strcasecmp(word, "MBF21"))
        {
            // "MBF21 Bits" (1x dehacked.c:3612): replaces the weapon flags
            deh_key_detect |= compat::DET_MBF21;
            static const struct
            {
                const char *name;
                int flag;
            } wpf_names[] = {{"NOTHRUST", WPF_NO_THRUST},
                             {"SILENT", WPF_SILENT},
                             {"NOAUTOFIRE", WPF_NO_AUTOFIRE},
                             {"FLEEMELEE", WPF_FLEE_MELEE},
                             {"AUTOSWITCHFROM", WPF_AUTOSWITCH_FROM},
                             {"NOAUTOSWITCHTO", WPF_NO_AUTOSWITCH_TO}};
            unsigned wflags = 0;
            for (char *w = p.GetToken("=+| \t"); w; w = p.GetToken("+| \t"))
            {
                if (!strcasecmp(w, "Bits"))
                    continue;
                if (isdigit((unsigned char)w[0]) || w[0] == '-')
                {
                    wflags = unsigned(strtoul(w, NULL, 10)); // numeric assign
                    break;
                }
                size_t i;
                for (i = 0; i < sizeof(wpf_names) / sizeof(wpf_names[0]); i++)
                    if (!strcasecmp(w, wpf_names[i].name))
                    {
                        wflags |= wpf_names[i].flag;
                        break;
                    }
                if (i == sizeof(wpf_names) / sizeof(wpf_names[0]))
                    error("Weapon %d : Bits name unknown: %s\n", num, w);
            }
            wpnlev1info[num].flags = Uint8(wflags);
        }
        else
        {
            value = -FindState();
            if (value < 0)
            {
                error("Weapon %d : Thing states must not be used with weapons!\n", num);
                continue;
            }

            if (!strcasecmp(word, "Deselect"))
                wpnlev1info[num].upstate = weaponstatenum_t(value);
            else if (!strcasecmp(word, "Select"))
                wpnlev1info[num].downstate = weaponstatenum_t(value);
            else if (!strcasecmp(word, "Bobbing"))
                wpnlev1info[num].readystate = weaponstatenum_t(value);
            else if (!strcasecmp(word, "Shooting"))
                wpnlev1info[num].atkstate = wpnlev1info[num].holdatkstate = weaponstatenum_t(value);
            else if (!strcasecmp(word, "Firing"))
                wpnlev1info[num].flashstate = weaponstatenum_t(value);
            else
                error("Weapon %d : unknown word '%s'\n", num, word);
        }
    }
}

/*
  Ammo sample:
Max ammo = 400
Per ammo = 40
*/
void dehacked_t::Read_Ammo(int num)
{
    if (num >= NUMAMMO || num < 0)
    {
        error("Ammo %d doesn't exist\n", num);
        return;
    }

    // support only Doom ammo with this command
    const mobjtype_t clips[4][4] = {{MT_CLIP, MT_SHELL, MT_CELL, MT_ROCKETAMMO},
                                    {MT_AMMOBOX, MT_SHELLBOX, MT_CELLPACK, MT_ROCKETBOX},
                                    {MT_CHAINGUN, MT_SHOTGUN, MT_PLASMA, MT_ROCKETLAUNCH},
                                    {MT_NONE, MT_SUPERSHOTGUN, MT_BFG, MT_NONE}};

    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record

        int value = FindValue();
        char *word = p.GetToken(" \t");

        if (!strcasecmp(word, "Max"))
            maxammo1[num] = value;
        else if (!strcasecmp(word, "Per"))
        {
            mobjinfo[clips[0][num]].spawnhealth = value;
            mobjinfo[clips[1][num]].spawnhealth = 5 * value;
        }
        else if (!strcasecmp(word, "Perweapon"))
        {
            mobjinfo[clips[2][num]].spawnhealth = value;
            if (clips[3][num] > MT_NONE)
                mobjinfo[clips[3][num]].spawnhealth = value;
        }
        else
            error("Ammo %d : unknown word '%s'\n", num, word);
    }
}

// miscellaneous one-liners
void dehacked_t::Read_Misc()
{
    extern int MaxArmor[];
    const double ac = 1.0 / 6;

    char *word1, *word2;
    int value;

    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record

        value = FindValue();
        word1 = p.GetToken(" \t");
        word2 = p.GetToken(" \t");

        if (!strcasecmp(word1, "Initial"))
        {
            if (!strcasecmp(word2, "Health"))
                mobjinfo[MT_PLAYER].spawnhealth = value;
            else if (!strcasecmp(word2, "Bullets"))
                initial_bullets = value;
        }
        else if (!strcasecmp(word1, "Max"))
        {
            if (!strcasecmp(word2, "Health"))
                max_health = value;
            else if (!strcasecmp(word2, "Armor"))
                MaxArmor[0] = value;
            else if (!strcasecmp(word2, "Soulsphere"))
                max_soul_health = value;
        }
        else if (!strcasecmp(word1, "Green"))
        {
            mobjinfo[MT_GREENARMOR].spawnhealth = value * 100;
            mobjinfo[MT_GREENARMOR].speed = ac * (value + 1);
        }
        else if (!strcasecmp(word1, "Blue"))
        {
            mobjinfo[MT_BLUEARMOR].spawnhealth = value * 100;
            mobjinfo[MT_BLUEARMOR].speed = ac * (value + 1);
        }
        else if (!strcasecmp(word1, "Soulsphere"))
            mobjinfo[MT_SOULSPHERE].spawnhealth = value;
        else if (!strcasecmp(word1, "Megasphere"))
            mobjinfo[MT_MEGA].spawnhealth = value;
        else if (!strcasecmp(word1, "God"))
            god_health = value;
        else if (!strcasecmp(word1, "IDFA"))
        {
            word2 = p.GetToken(" \t");
            if (!strcasecmp(word2, "="))
                idfa_armor = value;
            else if (!strcasecmp(word2, "Class"))
                idfa_armorfactor = ac * (value + 1);
        }
        else if (!strcasecmp(word1, "IDKFA"))
        {
            word2 = p.GetToken(" \t");
            if (!strcasecmp(word2, "="))
                idkfa_armor = value;
            else if (!strcasecmp(word2, "Class"))
                idkfa_armorfactor = ac * (value + 1);
        }
        else if (!strcasecmp(word1, "BFG"))
            wpnlev1info[wp_bfg].ammopershoot = value;
        else if (!strcasecmp(word1, "Monsters"))
        {
            // 1x dehacked.c:3810-3832.  Boom/PrBoom/MBF values: 0 and 1 on, 3 coop, 221 full
            // infight (prboom), anything else (202) off.
            switch (value)
            {
                case 0:
                case 1: monster_infight_deh = monsterinfight::INFT_infight; break;
                case 3: monster_infight_deh = monsterinfight::INFT_coop; break;
                case 221: monster_infight_deh = monsterinfight::INFT_full_infight; break;
                default: monster_infight_deh = monsterinfight::INFT_none & monsterinfight::INFT_force; break;
            }
            MonBehavior_OnChange();
        }
        else
            error("Misc : unknown command '%s'\n", word1);
    }
}

extern byte cheat_mus_seq[];
extern byte cheat_choppers_seq[];
extern byte cheat_god_seq[];
extern byte cheat_ammo_seq[];
extern byte cheat_ammonokey_seq[];
extern byte cheat_noclip_seq[];
extern byte cheat_commercial_noclip_seq[];
extern byte cheat_clev_seq[];
extern byte cheat_mypos_seq[];
extern byte cheat_amap_seq[];

// Lengths of the arrays in m_cheat.cpp. A replacement that does not fit is refused.
enum
{
    CHEAT_MUS_CAP = 32,
    CHEAT_CHOPPERS_CAP = 32,
    CHEAT_GOD_CAP = 32,
    CHEAT_AMMO_CAP = 32,
    CHEAT_AMMONOKEY_CAP = 32,
    CHEAT_NOCLIP_CAP = 32,
    CHEAT_COMMERCIAL_NOCLIP_CAP = 32,
    CHEAT_CLEV_CAP = 32,
    CHEAT_MYPOS_CAP = 32,
    CHEAT_AMAP_CAP = 32
};

// 1.x dehacked.c change_cheat_code. `cap` is the array size so a longer code is
// refused instead of writing past the terminator into the next global.
static void change_cheat_code(byte *old, int cap, byte *n)
{
    if (!old || !n || cap < 2)
    {
        DEH.error("Cheat : missing code\n");
        return;
    }
    int need = 0;
    while (n[need] && n[need] != 0xff)
        need++;
    if (need <= 0 || need >= cap)
    {
        DEH.error("Cheat too long\n");
        return;
    }
    // A '1' marker is a parameter slot that must survive. The old 0xff is only
    // the current end, so a longer code may write past it inside `cap`.
    for (int i = 0; i < need; i++)
    {
        if (old[i] == 1)
        {
            DEH.error("Cheat too long\n");
            return;
        }
    }
    for (int i = 0; i < need; i++)
        old[i] = n[i];

    int w = need;
    for (int i = need; i < cap; i++)
    {
        if (old[i] == 1)
        {
            if (w + 3 >= cap)
            {
                DEH.error("Cheat too long\n");
                return;
            }
            old[w++] = 1;
            old[w++] = 0;
            old[w++] = 0;
            break;
        }
        if (old[i] == 0xff)
            break;
    }
    old[w] = 0xff;
}

// 1.x read_cheat: "<words> = <value>". The value is everything after '='.
// The name is tokenised from the left side, which is what Freedoom's
// "No Clipping 1 = idclip" needs. A missing token is a warning, not a crash.
void dehacked_t::Read_Cheat()
{
    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen() || !p.Peek())
            break;

        char *line = p.Pointer();
        char *eq = strchr(line, '=');
        if (!eq)
        {
            error("Cheat : missing '='\n");
            continue;
        }
        *eq = '\0';
        char *valuestr = eq + 1;
        while (*valuestr == ' ' || *valuestr == '\t')
            valuestr++;
        char *vend = valuestr;
        while (*vend && *vend != '\n' && *vend != '\r')
            vend++;
        *vend = '\0';
        while (vend > valuestr && (vend[-1] == ' ' || vend[-1] == '\t'))
            *--vend = '\0';
        if (!valuestr[0])
        {
            error("Cheat : missing value\n");
            continue;
        }

        char *word = line;
        while (*word == ' ' || *word == '\t')
            word++;
        if (!word[0])
        {
            error("Cheat : missing name\n");
            continue;
        }
        char *rest = word;
        while (*rest && *rest != ' ' && *rest != '\t')
            rest++;
        if (*rest)
        {
            *rest++ = '\0';
            while (*rest == ' ' || *rest == '\t')
                rest++;
        }
        else
            rest = NULL;

        byte *value = (byte *)valuestr;
        if (!strcasecmp(word, "Change"))
            change_cheat_code(cheat_mus_seq, CHEAT_MUS_CAP, value);
        else if (!strcasecmp(word, "Chainsaw"))
            change_cheat_code(cheat_choppers_seq, CHEAT_CHOPPERS_CAP, value);
        else if (!strcasecmp(word, "God"))
            change_cheat_code(cheat_god_seq, CHEAT_GOD_CAP, value);
        else if (!strcasecmp(word, "Ammo"))
        {
            // "Ammo & Keys" is idkfa; "Ammo" alone is idfa (1.x read_cheat).
            if (rest && rest[0] == '&')
                change_cheat_code(cheat_ammo_seq, CHEAT_AMMO_CAP, value);
            else
                change_cheat_code(cheat_ammonokey_seq, CHEAT_AMMONOKEY_CAP, value);
        }
        else if (!strcasecmp(word, "No"))
        {
            // "No Clipping 1" -> the third word selects the Doom 1 slot (1.x read_cheat).
            char *third = NULL;
            if (rest)
            {
                third = rest;
                while (*third && *third != ' ' && *third != '\t')
                    third++;
                if (*third)
                {
                    third++;
                    while (*third == ' ' || *third == '\t')
                        third++;
                    char *tend = third;
                    while (*tend && *tend != ' ' && *tend != '\t')
                        tend++;
                    *tend = '\0';
                }
                else
                    third = NULL;
            }
            if (third && third[0] && !strcmp(third, "1"))
                change_cheat_code(cheat_noclip_seq, CHEAT_NOCLIP_CAP, value);
            else
                change_cheat_code(cheat_commercial_noclip_seq, CHEAT_COMMERCIAL_NOCLIP_CAP, value);
        }
        else if (!strcasecmp(word, "Level"))
            change_cheat_code(cheat_clev_seq, CHEAT_CLEV_CAP, value);
        else if (!strcasecmp(word, "Player"))
            change_cheat_code(cheat_mypos_seq, CHEAT_MYPOS_CAP, value);
        else if (!strcasecmp(word, "Map"))
            change_cheat_code(cheat_amap_seq, CHEAT_AMAP_CAP, value);
        else
            error("Cheat : unknown word '%s'\n", word);
    }
}

// Parses the BEX [CODEPTR] section
void dehacked_t::Read_CODEPTR()
{
    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record

        char *word = p.GetToken(" \t");
        if (!word)
        {
            error("[CODEPTR]: empty line\n");
            continue;
        }
        if (strcasecmp(word, "Frame"))
        {
            error("[CODEPTR]: Unknown command '%s'\n", word);
            continue;
        }

        // the "to" state number
        int s = StateMap(p.GetToken(" \t="));

        if (s == 0)
        {
            DEH.error("You must not modify frame 0.\n");
            continue;
        }

        SetAction(s, p.GetToken(" \t="));
    }
}

// BEX HUSTR_E1M1 / HUSTR_12 / PHUSTR_n / THUSTR_n -> map lump + which name set.
static bool BexLevelLump(const char *key, char *lump, int lumpsz, char *series)
{
    if (!key || !series)
        return false;
    const char *r = NULL;
    if (!strncasecmp(key, "HUSTR_", 6))
    {
        *series = 'H';
        r = key + 6;
    }
    else if (!strncasecmp(key, "PHUSTR_", 7))
    {
        *series = 'P';
        r = key + 7;
    }
    else if (!strncasecmp(key, "THUSTR_", 7))
    {
        *series = 'T';
        r = key + 7;
    }
    else
        return false;
    if (*series == 'H' && (r[0] == 'E' || r[0] == 'e') && isdigit((unsigned char)r[1]) &&
        (r[2] == 'M' || r[2] == 'm') && isdigit((unsigned char)r[3]) && r[4] == '\0')
    {
        snprintf(lump, lumpsz, "E%cM%c", r[1], r[3]);
        return true;
    }
    if (!isdigit((unsigned char)r[0]))
        return false;
    char *end = NULL;
    long n = strtol(r, &end, 10);
    if (!end || *end || n < 1 || n > 32)
        return false;
    snprintf(lump, lumpsz, "MAP%02ld", n);
    return true;
}

static const int DEH_MAPNAMES = 200;
static struct
{
    char lump[8];
    char name[96];
    char series;
} deh_mapnames[DEH_MAPNAMES];
static int deh_nmapnames = 0;

static const int DEH_KEYED = 64;
static struct
{
    char key[16];
    char *text;
} deh_keyed[DEH_KEYED];
static int deh_nkeyed = 0;
static int deh_quiet = 0;

void dehacked_t::StoreMapName(const char *lump, const char *name, char series)
{
    if (!lump || !lump[0] || !name)
        return;
    for (int i = 0; i < deh_nmapnames; i++)
        if (deh_mapnames[i].series == series && !strcasecmp(deh_mapnames[i].lump, lump))
        {
            snprintf(deh_mapnames[i].name, sizeof deh_mapnames[i].name, "%s", name);
            return;
        }
    if (deh_nmapnames >= DEH_MAPNAMES)
    {
        error("BEX level-name table is full, skipping %s\n", lump);
        return;
    }
    snprintf(deh_mapnames[deh_nmapnames].lump, sizeof deh_mapnames[deh_nmapnames].lump, "%s", lump);
    snprintf(deh_mapnames[deh_nmapnames].name, sizeof deh_mapnames[deh_nmapnames].name, "%s", name);
    deh_mapnames[deh_nmapnames].series = series;
    deh_nmapnames++;
}

const char *dehacked_t::StoredMapName(const char *lump) const
{
    return StoredMapName(lump, 'H');
}

const char *dehacked_t::StoredMapName(const char *lump, char series) const
{
    if (!lump)
        return NULL;
    for (int i = 0; i < deh_nmapnames; i++)
        if (deh_mapnames[i].series == series && !strcasecmp(deh_mapnames[i].lump, lump))
            return deh_mapnames[i].name;
    return NULL;
}

static void StoreKeyed(const char *key, const char *value)
{
    if (!key || !key[0])
        return;
    for (int i = 0; i < deh_nkeyed; i++)
        if (!strcasecmp(deh_keyed[i].key, key))
        {
            Z_Free(deh_keyed[i].text);
            deh_keyed[i].text = Z_StrDup(value ? value : "");
            return;
        }
    if (deh_nkeyed >= DEH_KEYED)
        return;
    snprintf(deh_keyed[deh_nkeyed].key, sizeof deh_keyed[deh_nkeyed].key, "%s", key);
    deh_keyed[deh_nkeyed].text = Z_StrDup(value ? value : "");
    deh_nkeyed++;
}

const char *dehacked_t::StoredKeyed(const char *key) const
{
    if (!key)
        return NULL;
    for (int i = 0; i < deh_nkeyed; i++)
        if (!strcasecmp(deh_keyed[i].key, key))
            return deh_keyed[i].text;
    return NULL;
}

int dehacked_t::QuietCount() const
{
    return deh_quiet;
}

// Names Boom defines that this engine has no screen, menu or actor for.
static bool BexKnownUnused(const char *key)
{
    if (!key)
        return false;
    if (!strncasecmp(key, "STARTUP", 7))
        return true;
    if (!strncasecmp(key, "TAG_", 4))
        return true;
    if (!strncasecmp(key, "HUSTR_PLR", 9))
        return true;
    if (!strncasecmp(key, "OB_STEALTH", 10))
        return true;
    if (!strcasecmp(key, "OB_RAILGUN") || !strcasecmp(key, "OB_MPBFG_MBF"))
        return true;
    if (!strncasecmp(key, "QUITMSG", 7) && key[7] && atoi(key + 7) >= 8)
        return true;
    return false;
}

// Boom %o = victim, %k = killer, %g = he/she. 2.x printf gets the names in that order.
static void BexObituaryFormats(const char *in, char *out, int cap, bool killer_arg)
{
    int n = 0;
    for (const char *r = in; *r && n < cap - 1; r++)
    {
        if (r[0] == '%' && r[1])
        {
            char c = r[1];
            if (c == 'o' || c == 'O')
            {
                out[n++] = '%';
                if (n < cap - 1)
                    out[n++] = 's';
                r++;
                continue;
            }
            if (c == 'k' || c == 'K')
            {
                if (killer_arg)
                {
                    out[n++] = '%';
                    if (n < cap - 1)
                        out[n++] = 's';
                }
                r++;
                continue;
            }
            if (c == 'g' || c == 'G')
            {
                const char *they = "they";
                for (int i = 0; they[i] && n < cap - 1; i++)
                    out[n++] = they[i];
                r++;
                continue;
            }
        }
        out[n++] = *r;
    }
    out[n] = 0;
}

static int PlayerObituarySlot(const char *key)
{
    struct row
    {
        const char *key;
        int slot;
    };
    static const row rows[] = {
        {"OB_MPFIST", TXT_DEATHMSG_FIST},
        {"OB_MPCHAINSAW", TXT_DEATHMSG_CHAINSAW},
        {"OB_MPPISTOL", TXT_DEATHMSG_GUN},
        {"OB_MPSHOTGUN", TXT_DEATHMSG_SHOTGUN},
        {"OB_MPSSHOTGUN", TXT_DEATHMSG_SUPSHOTGUN},
        {"OB_MPCHAINGUN", TXT_DEATHMSG_MACHGUN},
        {"OB_MPROCKET", TXT_DEATHMSG_ROCKET},
        {"OB_MPR_SPLASH", TXT_DEATHMSG_GIBROCKET},
        {"OB_MPPLASMARIFLE", TXT_DEATHMSG_PLASMA},
        {"OB_MPBFG_BOOM", TXT_DEATHMSG_BFGBALL},
        {"OB_MPBFG_SPLASH", TXT_DEATHMSG_BFGBALL},
        {"OB_MPTELEFRAG", TXT_DEATHMSG_TELEFRAG},
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (!strcasecmp(key, rows[i].key))
            return rows[i].slot;
    return -1;
}

static bool MonsterObituary(const char *key, int *mt, bool *melee)
{
    struct row
    {
        const char *key;
        int mt;
        bool melee;
    };
    static const row rows[] = {
        {"OB_ZOMBIE", MT_POSSESSED, false}, {"OB_SHOTGUY", MT_SHOTGUY, false},
        {"OB_VILE", MT_VILE, false},         {"OB_UNDEAD", MT_UNDEAD, false},
        {"OB_FATSO", MT_FATSO, false},       {"OB_CHAINGUY", MT_CHAINGUY, false},
        {"OB_SKULL", MT_SKULL, false},       {"OB_IMP", MT_TROOP, false},
        {"OB_CACO", MT_HEAD, false},         {"OB_BARON", MT_BRUISER, false},
        {"OB_KNIGHT", MT_KNIGHT, false},     {"OB_SPIDER", MT_SPIDER, false},
        {"OB_BABY", MT_BABY, false},         {"OB_CYBORG", MT_CYBORG, false},
        {"OB_WOLFSS", MT_WOLFSS, false},     {"OB_DEMONHIT", MT_SERGEANT, true},
        {"OB_SPECTREHIT", MT_SHADOWS, true}, {"OB_UNDEADHIT", MT_UNDEAD, true},
        {"OB_IMPHIT", MT_TROOP, true},       {"OB_CACOHIT", MT_HEAD, true},
        {"OB_BARONHIT", MT_BRUISER, true},   {"OB_KNIGHTHIT", MT_KNIGHT, true},
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
        if (!strcasecmp(key, rows[i].key))
        {
            *mt = rows[i].mt;
            *melee = rows[i].melee;
            return true;
        }
    return false;
}

static bool IsStoryKey(const char *key)
{
    static const char *keys[] = {
        "E1TEXT", "E2TEXT", "E3TEXT", "E4TEXT", "C1TEXT", "C2TEXT", "C3TEXT", "C4TEXT",
        "C5TEXT", "C6TEXT", "P1TEXT", "P2TEXT", "P3TEXT", "P4TEXT", "P5TEXT", "P6TEXT",
        "T1TEXT", "T2TEXT", "T3TEXT", "T4TEXT", "T5TEXT", "T6TEXT", "BGFLATE1", "BGFLATE2",
        "BGFLATE3", "BGFLATE4", "BGFLAT06", "BGFLAT11", "BGFLAT20", "BGFLAT30", "BGFLAT15",
        "BGFLAT31", "DOSY", "TXT_D1E1", "TXT_D1E2", "TXT_D1E3", "TXT_D1E4", "TXT_D2E1",
        "SKILL_BABY", "SKILL_EASY", "SKILL_NORMAL", "SKILL_HARD", "SKILL_NIGHTMARE"};
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (!strcasecmp(key, keys[i]))
            return true;
    return false;
}

static void ApplyBexString(dehacked_t *deh, const char *key, const char *value)
{
    if (!key || !key[0])
    {
        deh->error("[STRINGS]: missing mnemonic\n");
        return;
    }
    if (!value)
        value = "";
    char series = 'H';
    char lump[8];
    if (BexLevelLump(key, lump, (int)sizeof lump, &series))
    {
        deh->StoreMapName(lump, value, series);
        return;
    }
    if (BexKnownUnused(key))
    {
        deh_quiet++;
        return;
    }
    if (IsStoryKey(key))
    {
        StoreKeyed(key, value);
        if (!strcasecmp(key, "DOSY"))
            text[TXT_QUIT_OS_Y] = Z_StrDup(value);
        return;
    }
    int slot = PlayerObituarySlot(key);
    if (slot >= 0)
    {
        char fmt[1024];
        BexObituaryFormats(value, fmt, (int)sizeof fmt, true);
        text[slot] = Z_StrDup(fmt);
        StoreKeyed(key, fmt);
        return;
    }
    int mt = 0;
    bool melee = false;
    if (MonsterObituary(key, &mt, &melee))
    {
        char fmt[1024];
        BexObituaryFormats(value, fmt, (int)sizeof fmt, false);
        StoreKeyed(key, fmt);
        return;
    }
    for (string_mnemonic_t *m = BEX_StringMnemonics; m->name; m++)
    {
        if (strcasecmp(key, m->name))
            continue;
        if (m->num < 0 || m->num >= NUMTEXT)
        {
            deh->error("[STRINGS]: '%s' is not used\n", key);
            return;
        }
        text[m->num] = Z_StrDup(value);
        return;
    }
    deh->error("[STRINGS]: Unknown mnemonic '%s'\n", key);
}

// Parses the BEX [STRINGS] section. 1.x bex_strings: blank line ends the
// section, a trailing backslash continues the value, an unknown mnemonic is
// reported and skipped.
void dehacked_t::Read_STRINGS()
{
    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen() || !p.Peek())
            break;

        char *line = p.Pointer();
        char *eq = strchr(line, '=');
        if (!eq)
        {
            error("[STRINGS]: missing '=' in '%s'\n", line);
            continue;
        }
        *eq = '\0';
        char *key = line;
        while (*key == ' ' || *key == '\t')
            key++;
        char *kend = key;
        while (*kend && *kend != ' ' && *kend != '\t')
            kend++;
        *kend = '\0';

        char stxt[2001];
        int len = 0;
        char *cp = eq + 1;
        for (;;)
        {
            while (*cp == ' ' || *cp == '\t')
                cp++;
            if (*cp == '"')
                cp++;
            while (*cp && *cp != '\n' && len < 2000)
                stxt[len++] = *cp++;
            while (len > 0 && (stxt[len - 1] == ' ' || stxt[len - 1] == '\t'))
                len--;
            if (len > 0 && stxt[len - 1] == '"')
                len--;
            stxt[len] = '\0';
            if (!(len > 0 && stxt[len - 1] == '\\'))
                break;
            stxt[--len] = '\0';
            if (len > 0 && stxt[len - 1] == '"')
                stxt[--len] = '\0';
            if (!p.NewLine(false))
                break;
            cp = p.Pointer();
            if (!cp)
                break;
        }
        // Boom writes "\n" as two characters. The finale printer wants a real newline.
        {
            char *w = stxt;
            for (char *r = stxt; *r; r++)
            {
                if (*r == '\\' && r[1])
                {
                    r++;
                    *w++ = (*r == 'n') ? '\n' : (*r == 't') ? '\t' : *r;
                }
                else
                    *w++ = *r;
            }
            *w = 0;
        }
        ApplyBexString(this, key, stxt);
    }
}

// Parses MAPINFO defaultmap section
void dehacked_t::Read_DEFAULTMAP()
{
    // For now, just skip the section to avoid "Unknown command" errors
    // TODO: Implement full MAPINFO defaultmap parsing
    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record
        // Skip the line
        p.GetToken("\0");
    }
}

// Parses MAPINFO map section
void dehacked_t::Read_MAP()
{
    // For now, just skip the section to avoid "Unknown command" errors
    // TODO: Implement full MAPINFO map parsing
    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record
        // Skip the line
        p.GetToken("\0");
    }
}

// Parses MAPINFO clusterdef section
void dehacked_t::Read_CLUSTERDEF()
{
    // For now, just skip the section to avoid "Unknown command" errors
    // TODO: Implement full MAPINFO clusterdef parsing
    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record
        // Skip the line
        p.GetToken("\0");
    }
}

// Parses MAPINFO episode section
void dehacked_t::Read_EPISODE()
{
    // For now, just skip the section to avoid "Unknown command" errors
    // TODO: Implement full MAPINFO episode parsing
    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break; // a whitespace-only line ends the record
        // Skip the line
        p.GetToken("\0");
    }
}

// BEX [PARS] section parser
// Supports: par <episode> <level> <seconds>  (Doom1)
//           par <mapnum> <seconds>           (Doom2)
void dehacked_t::Read_PARS()
{
    while (p.NewLine(false))
    {
        char *start = p.Pointer();
        p.PassWS();
        if (!p.LineLen())
            break; // blank line ends section

        char *word = p.GetToken(" \t");
        if (!word)
            break;

        if (strcasecmp(word, "par") != 0)
        {
            // The next section's header (Freedoom puts [STRINGS] after the pars).
            p.SetPointer(start);
            p.UnreadLine();
            break;
        }

        char *s1 = p.GetToken(" \t");
        char *s2 = p.GetToken(" \t");
        char *s3 = p.GetToken(" \t");

        auto is_num = [](const char *s) -> bool {
            if (!s || !s[0])
                return false;
            if (*s == '+' || *s == '-')
                s++;
            if (!*s)
                return false;
            for (; *s; s++)
                if (!isdigit((unsigned char)*s))
                    return false;
            return true;
        };
        // A trailing "# comment" is not a third number. Doom 2 lines are "par map seconds".
        if (s1 && s2 && s3 && is_num(s1) && is_num(s2) && is_num(s3))
        {
            // Doom1 format: par episode level seconds
            int ep = atoi(s1), lv = atoi(s2), sec = atoi(s3);
            if (ep < 1 || ep > 3 || lv < 1 || lv > 9)
                error("BEX [PARS]: bad par E%dM%d\n", ep, lv);
            else
            {
                deh_pars[ep][lv] = sec;
                has_pars = true;
            }
        }
        else if (s1 && s2)
        {
            // Doom2 format: par mapnum seconds
            int mapnum = atoi(s1), sec = atoi(s2);
            if (mapnum < 1 || mapnum > 32)
                error("BEX [PARS]: bad par MAP%d\n", mapnum);
            else
            {
                deh_cpars[mapnum - 1] = sec;
                has_pars = true;
            }
        }
        else
            error("BEX [PARS]: invalid par format\n");
    }
}

// Apply stored BEX [PARS] overrides to MapInfo objects.
// Must be called after GameInfo::Read_MAPINFO() has populated the map table.
void dehacked_t::ApplyPars()
{
    if (has_pars)
    {
        // Doom1 maps: lumpname = "E<ep>M<lv>"
        for (int ep = 1; ep <= 3; ep++)
            for (int lv = 1; lv <= 9; lv++)
                if (deh_pars[ep][lv])
                {
                    char name[8];
                    snprintf(name, sizeof(name), "E%dM%d", ep, lv);
                    MapInfo *mi = game.FindMapInfo(name);
                    if (mi)
                        mi->partime = deh_pars[ep][lv];
                }

        // Doom2 maps: find by number (MAP01 = 1, etc.)
        for (int i = 0; i < 32; i++)
            if (deh_cpars[i])
            {
                MapInfo *mi = game.FindMapInfo(i + 1);
                if (mi)
                    mi->partime = deh_cpars[i];
            }
    }

    // HUSTR for Doom 1/2, PHUSTR for Plutonia, THUSTR for TNT. Fall back to HUSTR.
    char prefer = 'H';
    int group = D_BexStoryGroup();
    if (group == 2)
        prefer = 'T';
    else if (group == 3)
        prefer = 'P';
    for (int i = 0; i < deh_nmapnames; i++)
    {
        bool seen = false;
        for (int j = 0; j < i; j++)
            if (!strcasecmp(deh_mapnames[j].lump, deh_mapnames[i].lump))
            {
                seen = true;
                break;
            }
        if (seen)
            continue;
        const char *nm = StoredMapName(deh_mapnames[i].lump, prefer);
        if (!nm)
            nm = StoredMapName(deh_mapnames[i].lump, 'H');
        MapInfo *mi = nm ? game.FindMapInfo(deh_mapnames[i].lump) : NULL;
        if (mi)
            mi->nicename = nm;
    }

    if (game.mode == gm_doom1 || game.mode == gm_doom2)
    {
        struct spec_t
        {
            const char *textkey;
            const char *flatkey;
            int cluster;
            bool enter;
            int group;
        };
        static const spec_t specs[] = {
            {"E1TEXT", "BGFLATE1", 1, false, 0}, {"E2TEXT", "BGFLATE2", 2, false, 0},
            {"E3TEXT", "BGFLATE3", 3, false, 0}, {"E4TEXT", "BGFLATE4", 4, false, 0},
            {"C1TEXT", "BGFLAT06", 1, false, 1}, {"C2TEXT", "BGFLAT11", 2, false, 1},
            {"C3TEXT", "BGFLAT20", 3, false, 1}, {"C4TEXT", "BGFLAT30", 4, false, 1},
            {"C5TEXT", "BGFLAT15", 5, true, 1},  {"C6TEXT", "BGFLAT31", 6, true, 1},
            {"T1TEXT", "BGFLAT06", 1, false, 2}, {"T2TEXT", "BGFLAT11", 2, false, 2},
            {"T3TEXT", "BGFLAT20", 3, false, 2}, {"T4TEXT", "BGFLAT30", 4, false, 2},
            {"T5TEXT", "BGFLAT15", 5, true, 2},  {"T6TEXT", "BGFLAT31", 6, true, 2},
            {"P1TEXT", "BGFLAT06", 1, false, 3}, {"P2TEXT", "BGFLAT11", 2, false, 3},
            {"P3TEXT", "BGFLAT20", 3, false, 3}, {"P4TEXT", "BGFLAT30", 4, false, 3},
            {"P5TEXT", "BGFLAT15", 5, true, 3},  {"P6TEXT", "BGFLAT31", 6, true, 3},
        };
        for (size_t s = 0; s < sizeof specs / sizeof specs[0]; s++)
        {
            if (specs[s].group != group)
                continue;
            MapCluster *c = game.FindCluster(specs[s].cluster);
            if (!c)
                continue;
            const char *t = StoredKeyed(specs[s].textkey);
            if (t)
                (specs[s].enter ? c->entertext : c->exittext) = t;
            const char *flat = StoredKeyed(specs[s].flatkey);
            if (flat && flat[0])
                c->finalepic = flat;
        }

        if (group == 0)
        {
            const char *epn[] = {"TXT_D1E1", "TXT_D1E2", "TXT_D1E3", "TXT_D1E4"};
            for (int i = 0; i < 4 && i < (int)game.episodes.size(); i++)
            {
                const char *n = StoredKeyed(epn[i]);
                if (n && game.episodes[i])
                    game.episodes[i]->name = n;
            }
        }
        else if (group == 1 && !game.episodes.empty() && game.episodes[0])
        {
            const char *n = StoredKeyed("TXT_D2E1");
            if (n)
                game.episodes[0]->name = n;
        }
    }

    struct ob_t
    {
        const char *key;
        int mt;
        bool melee;
    };
    static const ob_t obs[] = {
        {"OB_ZOMBIE", MT_POSSESSED, false}, {"OB_SHOTGUY", MT_SHOTGUY, false},
        {"OB_VILE", MT_VILE, false},         {"OB_UNDEAD", MT_UNDEAD, false},
        {"OB_FATSO", MT_FATSO, false},       {"OB_CHAINGUY", MT_CHAINGUY, false},
        {"OB_SKULL", MT_SKULL, false},       {"OB_IMP", MT_TROOP, false},
        {"OB_CACO", MT_HEAD, false},         {"OB_BARON", MT_BRUISER, false},
        {"OB_KNIGHT", MT_KNIGHT, false},     {"OB_SPIDER", MT_SPIDER, false},
        {"OB_BABY", MT_BABY, false},         {"OB_CYBORG", MT_CYBORG, false},
        {"OB_WOLFSS", MT_WOLFSS, false},     {"OB_DEMONHIT", MT_SERGEANT, true},
        {"OB_SPECTREHIT", MT_SHADOWS, true}, {"OB_UNDEADHIT", MT_UNDEAD, true},
        {"OB_IMPHIT", MT_TROOP, true},       {"OB_CACOHIT", MT_HEAD, true},
        {"OB_BARONHIT", MT_BRUISER, true},   {"OB_KNIGHTHIT", MT_KNIGHT, true},
    };
    for (size_t i = 0; i < sizeof obs / sizeof obs[0]; i++)
    {
        const char *t = StoredKeyed(obs[i].key);
        if (!t)
            continue;
        ActorInfo *ai = aid[(mobjtype_t)obs[i].mt];
        if (!ai)
            continue;
        if (obs[i].melee)
            ai->hitobituary = t;
        else
            ai->obituary = t;
    }

    extern menuitem_t Skill_MI[];
    const char *skills[] = {"SKILL_BABY", "SKILL_EASY", "SKILL_NORMAL", "SKILL_HARD",
                            "SKILL_NIGHTMARE"};
    for (int i = 0; i < 5; i++)
    {
        const char *t = StoredKeyed(skills[i]);
        if (t)
            Skill_MI[i].text = t;
    }
}

// BEX [HELPER] section parser (1x dehacked.c:3460, from PrBoom): substitutes any thing for the
// helper dogs.
//   [HELPER]
//   TYPE = <thing number>       (DEH thing numbers start at 1)
void dehacked_t::Read_HELPER()
{
    while (p.NewLine(false))
    {
        p.PassWS();
        if (!p.LineLen())
            break;

        char *word = p.GetToken(" \t=");
        if (!word || strcasecmp(word, "TYPE") != 0)
            break; // not a TYPE line, done

        char *numstr = p.GetToken(" \t=");
        if (!numstr || atoi(numstr) <= 0)
        {
            error("Bad TYPE syntax\n");
            continue;
        }

        // only the common Doom things can be helpers (1x: tn <= ENDDOOM_MT)
        int t = ThingMap(numstr);
        if (t < MT_DOOM || t > MT_LEGACY_S_END)
        {
            error("Bad BEX thing number %s\n", numstr);
            continue;
        }
        helper_MT = t;
    }
}

// dehacked command parser
enum DEH_cmd_t
{
    DEH_Thing,
    DEH_Frame,
    DEH_Pointer,
    DEH_Sound,
    DEH_Sprite,
    DEH_Text,
    DEH_Weapon,
    DEH_Ammo,
    DEH_Misc,
    DEH_Cheat,
    DEH_Doom,
    DEH_Patch,
    DEH_CODEPTR,
    DEH_PARS,
    DEH_HELPER,
    DEH_STRINGS,
    DEH_DEFAULTMAP,
    DEH_MAP,
    DEH_CLUSTERDEF,
    DEH_EPISODE,
    DEH_CLUSTER,
    DEH_NEXTLEVEL,
    DEH_SKY1,
    DEH_INTERPIC,
    DEH_INTERMUSIC,
    DEH_PAR,
    DEH_MUSIC,
    DEH_PICNAME,
    DEH_BOSSDEATH,
    DEH_FLAT,
    DEH_EXITTEXT,
    DEH_ENTERTEXT,
    DEH_ENGINE,   // WhackEd2 metadata: "Engine config"
    DEH_DATAWAD,  // WhackEd2 metadata: "Data WAD"
    DEH_IWAD,     // WhackEd2 metadata: "IWAD"
    DEH_NUM
};

static const char *DEH_cmds[DEH_NUM + 1] = {"thing",
                                            "frame",
                                            "pointer",
                                            "sound",
                                            "sprite",
                                            "text",
                                            "weapon",
                                            "ammo",
                                            "misc",
                                            "cheat",
                                            "doom",
                                            "patch",
                                            "[CODEPTR]",
                                            "[PARS]",
                                            "[HELPER]",
                                            "[STRINGS]",
                                            "defaultmap",
                                            "map",
                                            "clusterdef",
                                            "episode",
                                            "cluster",
                                            "nextlevel",
                                            "sky1",
                                            "interpic",
                                            "intermusic",
                                            "par",
                                            "music",
                                            "picname",
                                            "bossdeath",
                                            "flat",
                                            "exittext",
                                            "entertext",
                                            "engine",   // WhackEd2: "Engine config"
                                            "data",     // WhackEd2: "Data WAD"
                                            "iwad",     // WhackEd2: "IWAD"
                                            NULL};

bool dehacked_t::LoadDehackedText(const char *text, int len)
{
    p.Clear();
    if (!text || len <= 0 || !p.Open(text, len))
        return false;
    return ParseLoaded();
}

// Parse a DeHackEd lump
// (there is special trick for converting .deh files into WAD lumps)
bool dehacked_t::LoadDehackedLump(int lump)
{
    p.Clear();
    if (!p.Open(lump))
        return false;
    return ParseLoaded();
}

bool dehacked_t::ParseLoaded()
{
    p.DeleteChars('\r'); // annoying cr's.

    num_errors = 0;
    deh_quiet = 0;

    // original values. A second lump replaces the saved originals from the current tables.
    if (d_actions)
        Z_Free(d_actions);
    if (w_actions)
        Z_Free(w_actions);
    d_actions = (actionf_p1 *)Z_Malloc(int(NUMSTATES) * sizeof(actionf_p1), PU_STATIC, NULL);
    w_actions = (actionf_p2 *)Z_Malloc(int(NUMWEAPONSTATES) * sizeof(actionf_p2), PU_STATIC, NULL);

    int i;

    // save original values
    for (i = 0; i < NUMSTATES; i++)
        d_actions[i] = states[i].action;
    for (i = 0; i < NUMWEAPONSTATES; i++)
        w_actions[i] = weaponstates[i].action;

    memcpy(save_sprnames, orig_sprnames, sizeof(save_sprnames));

    p.RemoveComments('#', true);
    p.RemoveComments(';', true); // MAPINFO uses ; for line comments
    while (p.NewLine())
    {
        char *word1, *word2;

        if ((word1 = p.GetToken(" \t")))
        {
            word2 = p.GetToken(" \t");
            if (word2)
                i = atoi(word2);
            else
            {
                i = 0;
                // error("Warning: missing argument for '%s'\n", word1);
            }

            switch (P_MatchString(word1, DEH_cmds))
            {
                case DEH_Thing:
                {
                    // the rest of the header line, "(Cyberdemon)", names the thing (1x dehacked.c:1219)
                    char *desc = word2 ? p.GetToken("\r\n") : NULL;
                    Read_Thing(word2, desc);
                }
                    break;

                case DEH_Frame:
                    Read_Frame(word2);
                    break;

                case DEH_Pointer:
                    /*
                  Syntax:
                  pointer uuu (frame xxx)
                  codep frame = yyy
                    */
                    p.GetToken(" \t"); // get rid of "(frame"
                    if ((word1 = p.GetToken(")")))
                    {
                        int s = StateMap(word1);
                        if (p.NewLine())
                        {
                            p.GetToken(" \t");
                            p.GetToken(" \t");
                            word2 = p.GetToken(" \t=");
                            SetAction(s, word2);
                        }
                    }
                    else
                        error("Pointer %d : (Frame xxx) missing\n", i);
                    break;

                case DEH_Sound:
                    Read_Sound(i);
                    break;

                case DEH_Sprite:
                    if (i < NUMSPRITES && i >= 0)
                    {
                        if (p.NewLine())
                        {
                            int k;
                            k = (FindValue() - 151328) / 8;
                            if (k >= 0 && k < NUMSPRITES)
                                strncpy(orig_sprnames[i], save_sprnames[k], 4);
                            else
                                error("Sprite %i : offset out of bound\n", i);
                        }
                    }
                    else
                        error("Sprite %d doesn't exist\n", i);
                    break;

                case DEH_Text:
                    if ((word1 = p.GetToken(" \t")))
                    {
                        int j = atoi(word1);
                        Read_Text(i, j);
                    }
                    else
                        error("Text : missing second number\n");
                    break;

                case DEH_Weapon:
                    Read_Weapon(i);
                    break;

                case DEH_Ammo:
                    Read_Ammo(i);
                    break;

                case DEH_Misc:
                    Read_Misc();
                    break;

                case DEH_Cheat:
                    Read_Cheat();
                    break;

                case DEH_Doom:
                    i = FindValue();
                    if (i != 19)
                        error("Warning : Patch from a different Doom version (%d), only version "
                              "1.9 is supported\n",
                              i);
                    break;

                case DEH_Patch:
                    if (word2 && !strcasecmp(word2, "format"))
                    {
                        if (FindValue() != 6)
                            error("Warning : Patch format not supported");
                    }
                    break;

                    // BEX stuff
                case DEH_CODEPTR:
                    Read_CODEPTR();
                    break;
                case DEH_PARS:
                    Read_PARS();
                    break;
                case DEH_HELPER:
                    Read_HELPER();
                    break;
                case DEH_STRINGS:
                    Read_STRINGS();
                    break;

                    // MAPINFO sections
                case DEH_DEFAULTMAP:
                    Read_DEFAULTMAP();
                    break;
                case DEH_MAP:
                    Read_MAP();
                    break;
                case DEH_CLUSTERDEF:
                    Read_CLUSTERDEF();
                    break;
                case DEH_EPISODE:
                    Read_EPISODE();
                    break;

                    // Individual MAPINFO commands (skip for now)
                case DEH_CLUSTER:
                case DEH_NEXTLEVEL:
                case DEH_SKY1:
                case DEH_INTERPIC:
                case DEH_INTERMUSIC:
                case DEH_PAR:
                case DEH_MUSIC:
                case DEH_PICNAME:
                case DEH_BOSSDEATH:
                case DEH_FLAT:
                case DEH_EXITTEXT:
                case DEH_ENTERTEXT:
                case DEH_ENGINE:
                case DEH_DATAWAD:
                case DEH_IWAD:
                    // Skip these lines silently (MAPINFO sub-commands / WhackEd2 metadata)
                    break;
                default:
                    if (word1[0] == ';')
                        break; // MAPINFO-style comment, silently skip
                    error("Unknown command : %s\n", word1);
            }
        }
        else
        {
            char *rest = p.GetToken("\0");
            error("No word in this line:\n%s\n", rest ? rest : "");
        }
    }

    if (num_errors > 0)
        CONS_Printf("DEH: %d warning(s).\n", num_errors);
    if (deh_quiet && devparm)
        CONS_Printf("DEH: %d unused BEX names skipped (STARTUP, TAG, HUSTR_PLR, OB_STEALTH, "
                    "QUITMSG8+)\n",
                    deh_quiet);

    // 1x dehacked.c:4453-4470
    DetectReport("DEH/BEX", deh_key_detect, true);
    DetectReport("DEH Things", deh_thing_detect, true);
    if (deh_key_detect & compat::DET_DEHEXTRA)
        CONS_Printf("DEH DEHEXTRA detected\n");
    if (deh_key_detect & compat::DET_LEGACY)
        CONS_Printf("DEH DoomLegacy extension detected\n");
    if (deh_key_detect & compat::DET_ACP2)
        CONS_Printf("DEH Player weapon state changes detected\n");
    deh_key_detect = deh_thing_detect = 0;

    loaded = true;
    p.Clear();

    // HACK fix for phobia.wad
    mobjinfo[MT_TELEPORTMAN].flags &= ~MF_NOSECTOR; // teleport destinations must have sector links!
    return true;
}
