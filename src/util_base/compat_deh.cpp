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
/// \brief DeHackEd sprite / frame remapping rules (1x dehacked.c, infoext.c).

#include <stdio.h>

#include "compat.h"
#include "safe/cstr.h"

namespace compat
{

// 1x dehacked.c:837 dsda_sprite_names, DEH sprites 140..144.
static const char *dsda_sprite_names[] = {"PLS1", "PLS2", "BON3", "BON4", "BLD2"};

DehSprite ClassifySprite(bool heretic, unsigned all_detect, int deh_value)
{
    DehSprite r = {DSK_NULL, 0, {0, 0, 0, 0, 0}};
    if (deh_value < 0)
        return r;

    if (heretic)
    {
        // heretic_sprite_remap, dehacked.c:808
        if (deh_value <= 83)
        {
            r.kind = DSK_HERETIC;
            r.index = deh_value;
            return r;
        }
        if (deh_value == 84)
        {
            r.kind = DSK_HERETIC_BLOOD;
            return r;
        }
        if (deh_value == 85)
        {
            r.kind = DSK_HERETIC_PLAYER;
            return r;
        }
        if (deh_value <= 125)
        {
            r.kind = DSK_HERETIC_FDTH;
            r.index = deh_value - 86;
            return r;
        }
    }
    else
    {
        // prboom_sprite_remap / dsda_sprite_remap, dehacked.c:817
        if (deh_value < DEH_FIRST_EXTRA_SPRITE)
        {
            r.kind = DSK_DOOM;
            r.index = deh_value;
            return r;
        }
        if (deh_value == 138)
        {
            r.kind = DSK_TNT1;
            return r;
        }
        if (deh_value == 139)
        {
            r.kind = DSK_DOGS;
            return r;
        }
    }

    r.kind = DSK_EXTRA;
    r.index = deh_value;

    // DSDA sprites 140..144 get their DSDA names (dehacked.c:985)
    if ((all_detect & DET_DSDA) && deh_value >= 140 && deh_value <= 144)
        safe::snprintf(r.name, sizeof(r.name), "%s", dsda_sprite_names[deh_value - 140]);
    // DEHEXTRA sprites 145..244 are SP00..SP99 (docs/whatsnew.html 1.48.18; the 1x code tests
    // <= 245, one too many, which would build "SP10" for 245)
    else if ((all_detect & (DET_DEHEXTRA | DET_DSDA)) && deh_value >= 145 && deh_value <= 244)
        safe::snprintf(r.name, sizeof(r.name), "SP%02d", deh_value - 145);
    return r;
}

DehFrame ClassifyDoomFrame(int deh_frame)
{
    DehFrame r = {DFK_NULL, 0};
    if (deh_frame <= 0)
        return r;
    r.index = deh_frame;
    if (deh_frame < DEH_FIRST_EXTRA_FRAME)
        r.kind = DFK_VANILLA;
    else if (deh_frame == 967) // STS_TNT1
        r.kind = DFK_TNT1;
    else if (deh_frame >= 972 && deh_frame <= 998) // STS_DOGS_PR_STND..STS_DOGS_RAISE6
    {
        r.kind = DFK_DOGS;
        r.index = deh_frame - 972;
    }
    else
        r.kind = DFK_EXTRA;
    return r;
}

// 1x sfx_extensions, sounds.c:716
static const struct
{
    const char *name;
    int priority;
} sfx_extensions[] = {{"SECRET", 60}, {"SPLASH", 96}, {"PLOOSH", 96}, {"LIVSIZ", 96},
                      {"SPLSML", 96}, {"PLOSML", 96}, {"LAVSML", 96}};

DehSfx ClassifySfx(unsigned all_detect, int deh_value)
{
    DehSfx r = {DSX_NULL, 0, {0}, 0};
    if (deh_value < 0)
        return r;
    r.index = deh_value;
    if (deh_value <= 108)
    {
        r.kind = DSX_DOOM;
        return r;
    }
    if (deh_value <= 113)
    {
        r.kind = DSX_DOG;
        r.index = deh_value - 109;
        return r;
    }
    r.kind = DSX_NEW;
    r.priority = 64;
    if (deh_value >= 114 && deh_value <= 120 && (all_detect & (DET_DSDA | DET_MBF21)))
    {
        safe::snprintf(r.name, sizeof(r.name), "%s", sfx_extensions[deh_value - 114].name);
        r.priority = sfx_extensions[deh_value - 114].priority;
    }
    else if (deh_value >= 500 && deh_value <= 699 &&
             (all_detect & (DET_DEHEXTRA | DET_DSDA | DET_MBF21)))
    {
        safe::snprintf(r.name, sizeof(r.name), "FRE%03d", deh_value - 500);
        r.priority = 127;
    }
    else
        safe::snprintf(r.name, sizeof(r.name), "SFX%03d", deh_value % 1000);
    return r;
}

int ClampRemapLevel(int level)
{
    if (level < 0)
        return 0;
    if (level > 5)
        return 5;
    return level;
}

int NoMapWindow(int level, int pool_size)
{
    switch (ClampRemapLevel(level))
    {
        case 0:
            return pool_size; // remap off: the numbers map straight on
        case 1:
            return 128 < pool_size ? 128 : pool_size;
        case 2:
            return 16 < pool_size ? 16 : pool_size;
        case 3:
            return 64 < pool_size ? 64 : pool_size;
        default:
            return 0;
    }
}

bool StateZeroDsda(int level, unsigned all_detect)
{
    if (level < 2)
        return level == 1;
    return (all_detect & (DET_MBF21 | DET_DEHEXTRA | DET_DSDA)) != 0;
}

} // namespace compat
