// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 1998-2007 by DooM Legacy Team.
// Copyright (C) 2026 by Doom Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Doom/Boom/MBF/Legacy linedef numbers to the Hexen special 2.x runs.
///
/// The XDOOM lump is the first pass. 1.48.18 does not use that table: it
/// switches on the original number. Where the table is empty, or its speed
/// and damage bytes disagree with 1.48.18, the corrections below win.

#include "g_game.h"
#include "p_setup.h"
#include "p_spec.h"

namespace
{

void LegacyScript(line_t *ld, int trig, int onesided, bool passuse)
{
    ld->special = LINE_LEGACY_EXT;
    ld->args[0] = LINE_LEGACY_FS;
    ld->args[1] = static_cast<byte>(onesided);
    ld->args[2] = ld->args[3] = ld->args[4] = 0;
    ld->flags |= (trig & 0x0f) << (ML_SPAC_SHIFT - 1);
    if (passuse && GET_SPAC(ld->flags) == SPAC_USE)
    {
        ld->flags &= ~ML_SPAC_MASK;
        ld->flags |= SPAC_PASSUSE << ML_SPAC_SHIFT;
    }
}

void ScrollCeiling(line_t *ld, int control)
{
    ld->special = 224; // Scroll_Ceiling
    ld->args[0] = 0;
    ld->args[1] = static_cast<byte>(control);
    ld->args[2] = ld->args[3] = ld->args[4] = 0;
}

void ScrollFloor(line_t *ld, int control, int carry)
{
    ld->special = 223; // Scroll_Floor
    ld->args[0] = 0;
    ld->args[1] = static_cast<byte>(control);
    ld->args[2] = static_cast<byte>(carry);
    ld->args[3] = ld->args[4] = 0;
}

void ScrollWall(line_t *ld, int control)
{
    ld->special = 222; // Scroll_Texture_Model
    ld->args[0] = 0;
    ld->args[1] = static_cast<byte>(control);
    ld->args[2] = ld->args[3] = ld->args[4] = 0;
}

} // namespace

/// Does the Doom => Hexen linedef type conversion for the given linedef.
void ConvertLineDef(line_t *ld)
{
    int j, trig;
    bool passuse = ld->flags & ML_PASSUSE;
    bool alltrigger = ld->flags & ML_ALLTRIGGER;
    ld->flags &= 0x1ff; // only basic Doom flags are kept
    ld->doomspecial = ld->special; // remember the original type for zero-tag checks

    if (ld->special < linedef_xtable_size)
    {
        // we use a pregenerated binary lookup table in legacy.wad
        xtable_t *p = &linedef_xtable[ld->special];

        if (p->type)
            ld->special = p->type; // some specials are unaffected

        for (j = 0; j < 5; j++)
            ld->args[j] = p->args[j];

        trig = p->trigger;

        // flags
        ld->flags |= (trig & 0x0f) << (ML_SPAC_SHIFT - 1); // activation and repeat

        if (passuse && (GET_SPAC(ld->flags) == SPAC_USE))
        {
            ld->flags &= ~ML_SPAC_MASK;
            ld->flags |= SPAC_PASSUSE << ML_SPAC_SHIFT;
        }

        if (trig & T_ALLOWMONSTER)
            ld->flags |= ML_MONSTERS_CAN_ACTIVATE;
    }
    else if (ld->special >= GenCrusherBase)
    {
        // Boom generalized linedefs
        ld->flags |= ML_BOOM_GENERALIZED;
        if (passuse)
            ld->flags |= SPAC_PASSUSE << ML_SPAC_SHIFT;
    }

    // put flags back
    if (alltrigger)
        ld->flags |= ML_MONSTERS_CAN_ACTIVATE;

    // 1.x P_CrossSpecialLine / P_UseSpecialLine let monsters activate these vanilla
    // types. The XDOOM table leaves T_ALLOWMONSTER clear on them, so a monster
    // crossing a retriggerable lift (special 88) or a one-shot door/plat never
    // starts it. Locked manual doors still fail in P_CheckKeys for a monster.
    //
    // Those lifts also move at the wrong speed: 1.x uses PLATSPEED*4 (and *8 for
    // the blazing ones). XDOOM stores 8 and 32, and SPEED() is byte/8, so 2.x
    // runs them at 1 and 4. A lift that has already returned in 1.x is still
    // down in 2.x, and the monster that stepped onto it walks a different way.
    // vanilla Heretic P_UseSpecialLine lets monsters use the plain door and the three locked
    // door lines too (the key check then refuses them, but the move still counts as handled)
    if (game.mode == gm_heretic && (ld->doomspecial >= 32 && ld->doomspecial <= 34))
        ld->flags |= ML_MONSTERS_CAN_ACTIVATE;

    if (game.mode == gm_heretic && (ld->doomspecial == 6 || ld->doomspecial == 77))
    {
        // vanilla Heretic fastCrushAndRaise is the Doom one: CEILSPEED*2, down to the
        // floor + 8, damage 10, and no crawl when something is in the way
        ld->special = 205; // Generic_Crusher (tag, down speed, up speed, flags, damage)
        ld->args[1] = 16;
        ld->args[2] = 16;
        ld->args[3] = 2;
        ld->args[4] = 10;
    }

    if (game.mode == gm_heretic && ld->doomspecial == 8)
        ld->args[1] = 8; // vanilla Heretic builds every stair at FLOORSPEED (SPEED() is byte/8)

    if (game.mode <= gm_doom2)
    {
        switch (ld->doomspecial)
        {
        case 4:  // W1 door raise
        case 32: // D1 door blue
        case 33: // D1 door red
        case 34: // D1 door yellow
            ld->flags |= ML_MONSTERS_CAN_ACTIVATE;
            break;

        case 10: // W1 plat down-wait-up-stay (monsters may cross it)
        case 88: // WR plat down-wait-up-stay
            ld->flags |= ML_MONSTERS_CAN_ACTIVATE;
            ld->args[1] = 32; // SPEED 4
            break;

        case 21: // S1 plat down-wait-up-stay (player switch)
        case 62: // SR plat down-wait-up-stay
            ld->args[1] = 32; // SPEED 4
            break;

        case 120: // WR blazing plat
        case 121: // W1 blazing plat
        case 122: // S1 blazing plat
        case 123: // SR blazing plat
            ld->args[1] = 64; // SPEED 8
            break;

        case 20: // S1 raise floor to nearest and change
        case 22: // W1 raise floor to nearest and change
        case 47: // G1 raise floor to nearest and change
        case 68: // SR raise floor to nearest and change
        case 95: // WR raise floor to nearest and change
            // 1x p_plats.c uses PLATSPEED/2. XDOOM stores 8, and SPEED() is byte/8,
            // which would run the plat at full speed.
            ld->args[1] = 4; // SPEED 0.5
            break;

        case 14: // S1 raise floor 32 and change
        case 15: // S1 raise floor 24 and change
        case 66: // SR raise floor 24 and change
        case 67: // SR raise floor 32 and change
        case 143:
        case 144:
        case 148:
        case 149:
            // Same PLATSPEED/2. The height byte stays 3 (24) or 4 (32): special
            // 230 multiplies it by 8.
            ld->args[1] = 4;
            break;

        case 36: // W1 turbo lower
        case 70: // SR turbo lower
        case 71: // S1 turbo lower
        case 98: // WR turbo lower
            // 1x FT_turboLower: down at FLOORSPEED*4 toward the highest neighbor,
            // then 8 units past it. XDOOM stores height 136, so the destination
            // lands above the floor and the downward move never starts.
            ld->args[2] = 8;
            break;

        case 6:   // W1 fast crush
        case 77:  // WR fast crush
        case 164: // S1 fast crush
        case 183: // SR fast crush
            // 1x CT_fastCrushAndRaise is CEILSPEED*2 and does not crawl when blocked.
            // XDOOM maps this to Hexen special 42, whose args are speed, damage, up speed
            // and silent. These bytes are the generic crusher layout, so the special has
            // to become 205: down speed, up speed, NoSlowdown, damage 10.
            ld->special = 205;
            ld->args[1] = 16;
            ld->args[2] = 16;
            ld->args[3] = 2; // NoSlowdown, not silent
            ld->args[4] = 10;
            break;

        case 25:  // W1 slow crush
        case 49:  // S1 slow crush
        case 73:  // WR slow crush
        case 184: // SR slow crush
            ld->args[4] = 10;
            break;

        case 141: // W1 silent slow crush
        case 150: // WR silent slow crush
        case 165: // S1 silent slow crush
        case 185: // SR silent slow crush
            ld->args[3] = 1;
            ld->args[4] = 10;
            break;

        case 48: // scroll wall left
        case 85: // scroll wall right
            // 1x scrolls by FRACUNIT. Scroll_Texture_* shifts the arg by 6,
            // so the arg has to be 64, not the 1 XDOOM stores.
            ld->args[0] = 64;
            break;

        case 100: // W1 turbo stairs
        case 127: // S1 turbo stairs
        case 257: // WR turbo stairs
        case 259: // SR turbo stairs
            // 1x ST_turbo16: FLOORSPEED*4, step 16, and it crushes under Boom.
            // XDOOM stores speed 16 (which is 2) and a step of 8.
            ld->args[1] = 32;
            ld->args[2] = 16;
            break;

        // Boom scrollers. The XDOOM slots are zero, so the number used to survive
        // and then collide with a ZDoom elevator, donut or floor scroller.
        // control 4 = line vector, 5 = displacement, 6 = accelerative.
        // carry 0 = floor, 1 = carry, 2 = floor and carry.
        case 250:
            ScrollCeiling(ld, 4);
            break;
        case 245:
            ScrollCeiling(ld, 5);
            break;
        case 214:
            ScrollCeiling(ld, 6);
            break;
        case 251:
            ScrollFloor(ld, 4, 0);
            break;
        case 246:
            ScrollFloor(ld, 5, 0);
            break;
        case 215:
            ScrollFloor(ld, 6, 0);
            break;
        case 252:
            ScrollFloor(ld, 4, 1);
            break;
        case 247:
            ScrollFloor(ld, 5, 1);
            break;
        case 216:
            ScrollFloor(ld, 6, 1);
            break;
        case 253:
            ScrollFloor(ld, 4, 2);
            break;
        case 248:
            ScrollFloor(ld, 5, 2);
            break;
        case 217:
            ScrollFloor(ld, 6, 2);
            break;
        case 254:
            ScrollWall(ld, 0);
            break;
        case 249:
            ScrollWall(ld, 1);
            break;
        case 218:
            ScrollWall(ld, 2);
            break;
        case 255: // wall by sidedef offsets
            ld->special = 225;
            ld->args[0] = ld->args[1] = ld->args[2] = ld->args[3] = ld->args[4] = 0;
            break;

        case 213: // floor light from the control sector
            ld->special = 210;
            break;
        case 261: // ceiling light from the control sector
            ld->special = 211;
            break;
        case 223: // friction by linedef length. Must not stay 223 (Scroll_Floor).
            ld->special = 219;
            ld->args[0] = ld->args[1] = ld->args[2] = ld->args[3] = ld->args[4] = 0;
            break;
        case 224: // wind. Must not stay 224 (Scroll_Ceiling).
            ld->special = 218;
            ld->args[0] = ld->args[1] = ld->args[2] = ld->args[3] = ld->args[4] = 0;
            break;
        case 225: // current. Must not stay 225 (Scroll_Texture_Offsets).
            ld->special = 220;
            ld->args[0] = ld->args[1] = ld->args[2] = ld->args[3] = ld->args[4] = 0;
            break;
        case 226: // point push
            ld->special = 227;
            ld->args[0] = ld->args[1] = ld->args[2] = ld->args[3] = ld->args[4] = 0;
            break;

        case 290: // instant floor lower
            ld->special = LINE_LEGACY_EXT;
            ld->args[0] = LINE_LEGACY_MISC;
            ld->args[1] = 0;
            ld->args[2] = ld->args[3] = ld->args[4] = 0;
            break;
        case 291: // instant ceiling raise
            ld->special = LINE_LEGACY_EXT;
            ld->args[0] = LINE_LEGACY_MISC;
            ld->args[1] = 1;
            ld->args[2] = ld->args[3] = ld->args[4] = 0;
            break;

        // 1.48.18 FraggleScript triggers. 272 is not an MBF sky transfer.
        case 272:
            LegacyScript(ld, T_REPEAT | (T_CROSS << T_ASHIFT), 0, passuse);
            break;
        case 273:
            LegacyScript(ld, T_REPEAT | (T_CROSS << T_ASHIFT), 1, passuse);
            break;
        case 274:
            LegacyScript(ld, T_CROSS << T_ASHIFT, 0, passuse);
            break;
        case 275:
            LegacyScript(ld, T_CROSS << T_ASHIFT, 1, passuse);
            break;
        case 276:
            LegacyScript(ld, T_REPEAT | (T_USE << T_ASHIFT), 0, passuse);
            break;
        case 277:
            LegacyScript(ld, T_USE << T_ASHIFT, 0, passuse);
            break;
        case 278:
            LegacyScript(ld, T_REPEAT | (T_IMPACT << T_ASHIFT), 0, passuse);
            break;
        case 279:
            LegacyScript(ld, T_IMPACT << T_ASHIFT, 0, passuse);
            break;

        // Numbers 1.48.18 does not run. Leaving them would print "Unhandled"
        // or, for 271, invite an MBF sky transfer this port never had.
        case 270:
        case 271:
        case 284:
        case 285:
        case 286:
        case 287:
        case 288:
        case 292:
        case 293:
        case 294:
        case 295:
        case 296: // unused gap before the 300-series fake floors
        case 297:
        case 298:
        case 299:
            ld->special = 0;
            break;
        }
    }

    // XDOOM stops at the generalized Boom lines. Legacy's own numbers (242, 260,
    // 280-306) stay as Doom specials, and the sidedef loader and spawner only
    // recognise them after they have been rewritten into the Hexen extension
    // (special 150 plus a subtype). 1.48.18 reads those numbers directly.
    switch (ld->doomspecial)
    {
    case 242: // Boom 242: fake floor / ceiling, colormap in the texture fields
        ld->special = LINE_LEGACY_EXT;
        ld->args[0] = LINE_LEGACY_EXOTIC_TEXTURE;
        ld->args[1] = 1;
        break;
    case 260: // Boom 260: translucent middle
        ld->special = LINE_LEGACY_EXT;
        ld->args[0] = LINE_LEGACY_EXOTIC_TEXTURE;
        ld->args[1] = 2;
        break;
    case 280: // swimmable water, colormap in the texture fields
        ld->special = LINE_LEGACY_EXT;
        ld->args[0] = LINE_LEGACY_EXOTIC_TEXTURE;
        ld->args[1] = 3;
        break;
    case 282: // generate a colormap for every tagged sector
        ld->special = LINE_LEGACY_EXT;
        ld->args[0] = LINE_LEGACY_EXOTIC_TEXTURE;
        ld->args[1] = 4;
        break;
    case 283: // fog sheet: keep the special so the masked drawer can see it
        ld->special = LINE_LEGACY_EXT;
        ld->args[0] = LINE_LEGACY_RENDERER;
        ld->args[1] = 0;
        break;
    case 281: // solid 3D floor
    case 289: // solid 3D floor, no shadow
    case 300: // translucent 3D floor
    case 301: // translucent swimmable water
    case 302: // 3D fog
    case 303: // light effect
    case 304: // opaque water
    case 305: // double light
    case 306: // invisible barrier
        ld->special = LINE_LEGACY_EXT;
        ld->args[0] = LINE_LEGACY_FAKEFLOOR;
        ld->args[1] = ld->doomspecial - 281;
        break;
    }
}
