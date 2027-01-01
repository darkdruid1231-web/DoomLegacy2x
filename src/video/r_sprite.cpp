// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: r_sprite.cpp 533 2009-06-11 08:31:10Z smite-meister $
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
/// \brief Sprites and sprite presentations.

#include "doomdef.h"
#include "lnet.h" // lnet::BitStream for Pack/Unpack

#include "g_actor.h"
#include "g_decorate.h"
#include "g_game.h"

#include "hardware/hw_bend.h"
#include "hardware/hw_block.h"
#include "hardware/oglrenderer.hpp"
#include "i_video.h"
#include "command.h"
#include "interp.h"
#include "cvars.h"
#include "r_data.h"
#include "r_draw.h"
#include "r_render.h"
#include "r_sprite.h"
#include "r_things.h"

#include "info.h"
#include "sounds.h"
#include "st_lib.h"
#include "tables.h"
#include "w_wad.h"
#include "z_zone.h"
#include <cstdio>
#include <cstring>
#include <strings.h>

#include "hardware/md3.h"

using namespace lnet;

//==========================================================================
//                         Global functions
//==========================================================================

static void R_InitSkins();

/// Initialize sprite system. Called at program start.
void R_InitSprites()
{
    for (int i = 0; i < MAXVIDWIDTH; i++)
        negonearray[i] = -1;

    // sprites.SetDefaultItem("SMOK");
#ifdef TEST_MD3
    models.SetDefaultItem("models/players/imp/");
#endif
    // MD3_InitNormLookup();

    // now check for sprite skins
    R_InitSkins();
}

//==========================================================================
//                              SKINS CODE
//==========================================================================

// don't work because it must be inistilised before the config load
// #define SKINVALUES
#ifdef SKINVALUES
CV_PossibleValue_t skin_cons_t[MAXSKINS + 1];
#endif

skin_t::skin_t(const char *n, const char *spritename, const char *fprefix) : cacheitem_t(n)
{
    // make sure base face name is no more than 3 chars
    strncpy(faceprefix, fprefix, 3);
    faceprefix[3] = '\0';

    /*
    // FIXME skin sounds must be stored with the skins, not in S_Sfx
      for (int i=0;i<sfx_freeslot0;i++)
          if (S_sfx[i].skinsound!=-1)
          {
              skin->soundsid[S_sfx[i].skinsound] = i;
          }
    */
    index = 0;
    translation = NULL;
    for (int i = 0; i < NUMSKINSOUNDS; i++)
        soundsid[i] = 0;
    sprite = sprites.Get(spritename);

    char lumpname[9]{};
    strcpy(lumpname, faceprefix); // copy base name
    char *p = lumpname;
    while (*p > ' ')
        p++;

    // face states
    int facenum = 0;
    for (int i = 0; i < ST_NUMPAINFACES; i++)
    {
        for (int j = 0; j < ST_NUMSTRAIGHTFACES; j++)
        {
            sprintf(p, "ST%d%d", i, j);
            faces[facenum++] = materials.Get(lumpname);
        }
        sprintf(p, "TR%d0", i); // turn right
        faces[facenum++] = materials.Get(lumpname);
        sprintf(p, "TL%d0", i); // turn left
        faces[facenum++] = materials.Get(lumpname);
        sprintf(p, "OUCH%d", i); // ouch!
        faces[facenum++] = materials.Get(lumpname);
        sprintf(p, "EVL%d", i); // evil grin ;)
        faces[facenum++] = materials.Get(lumpname);
        sprintf(p, "KILL%d", i); // pissed off
        faces[facenum++] = materials.Get(lumpname);
    }
    strcpy(p, "GOD0");
    faces[facenum++] = materials.Get(lumpname);
    strcpy(p, "DEAD0");
    faces[facenum++] = materials.Get(lumpname);

    // face backgrounds for different player colors
    // added:08-02-98: uses only STFB0, which is remapped to the right
    //                colors using the player translation tables, so if
    //                you add new player colors, it is automatically
    //                used for the statusbar.
    strcpy(p, "B0");
    int i = fc.FindNumForName(lumpname);
    if (i != -1)
        faceback = materials.GetLumpnum(i);
    else
        faceback = materials.Get("STFB0");
}

skin_t::~skin_t()
{
    if (translation)
        Z_Free(translation);
    sprite->Release();

    for (int i = 0; i < SKIN_NUMFACES; i++)
        faces[i]->Release();

    faceback->Release();
}

static skin_t *the_skin; // TEMP
static const int MAX_SKINS = 32;
static skin_t *skin_list[MAX_SKINS];
static int skin_count = 0;

//
// Initialize the basic skins
//
void R_InitSkins()
{
#ifdef SKINVALUES
    for (i = 0; i <= MAXSKINS; i++)
    {
        skin_cons_t[i].value = 0;
        skin_cons_t[i].strvalue = NULL;
    }

    skin_cons_t[0].strvalue = skins[0].name;
#endif

    // make the standard Doom2 marine as the default skin
    skin_count = 0;
    the_skin = new skin_t("marine", "PLAY", "STF");
    the_skin->index = 0;
    skin_list[0] = the_skin;
    skin_count = 1;

    int nwads = fc.Size();
    for (int i = 0; i < nwads; i++)
        R_AddSkins(i);
}

skin_t *R_SkinByIndex(int index)
{
    if (index < 0 || index >= skin_count || !skin_list[index])
        return skin_list[0];
    return skin_list[index];
}

int R_NumSkins()
{
    return skin_count;
}

const char *R_SkinName(int index)
{
    return R_SkinByIndex(index)->Name();
}

int R_FindSkin(const char *name)
{
    for (int i = 0; i < skin_count; i++)
        if (skin_list[i] && !strcasecmp(skin_list[i]->Name(), name))
            return i;
    return -1;
}

byte *R_GetSkinColormap(int skin)
{
    skin_t *s = R_SkinByIndex(skin);
    return (s && s->index == skin) ? s->translation : NULL;
}

skin_t *GetSkin()
{
    return the_skin;
}

// network code calls this when a 'skin change' is received
void SetPlayerSkin(int playernum, char *skinname)
{
    /*
    int   i;

      // FIXME!
      for (i=0;i<numskins;i++)
      {
          // search in the skin list
          if (strcasecmp(skins[i].name,skinname)==0)
          {

              // change the face graphics
            // FIXME this should be done in HUD, not here.
              if (playernum == hud.sbpawn->player->number &&
              // for save time test it there is a real change
                  strcmp (skins[players[playernum].skin].faceprefix, skins[i].faceprefix) )
              {
                  ST_unloadFaceGraphics ();
                  ST_loadFaceGraphics (skins[i].faceprefix);
              }

              players[playernum].skin = i;
              if (players[playernum].mo)
                  players[playernum].mo->skin = &skins[i];

              return;
          }
      }

      CONS_Printf("Skin %s not found\n",skinname);
      players[playernum].skin = 0;  // not found put the old marine skin

      // a copy of the skin value
      // so that dead body detached from respawning player keeps the skin
      if (players[playernum].mo)
          players[playernum].mo->skin = &skins[0];
    */
}

//
// Add skins from a pwad, each skin preceded by 'S_SKIN' marker
//
// Does the same is in w_wad, but check only for
// the first 6 characters (this is so we can have S_SKIN1, S_SKIN2..
// for wad editors that don't like multiple resources of the same name)
//
// Find skin sprites, sounds & optional status bar face, & add them
//
int R_SkinSoundSlot(const char *name_or_lump)
{
    if (!name_or_lump || !name_or_lump[0])
        return -1;
    const char *n = name_or_lump;
    if ((n[0] == 'd' || n[0] == 'D') && (n[1] == 's' || n[1] == 'S'))
        n += 2;
    static const char *const names[skin_t::NUMSKINSOUNDS] = {
        "plpain", "slop", "oof", "pldeth", "pdiehi", "noway", "punch", "radio", "jump", "ouch"};
    for (int i = 0; i < skin_t::NUMSKINSOUNDS; i++)
        if (!strcasecmp(n, names[i]))
            return i;
    return -1;
}

static void AddOneSkin(const char *text)
{
    if (skin_count >= MAX_SKINS)
        return;
    char name[32] = "skin";
    char sprite[8] = "PLAY";
    char face[4] = "STF";
    snprintf(name, sizeof(name), "skin %d", skin_count);

    // Line-oriented. Keywords are the same ones 1.x reads (name, sprite, face)
    // plus a translation range, which the software drawer applies as a colormap.
    const char *p = text;
    while (*p)
    {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            p++;
        if (*p == '/' && p[1] == '/')
        {
            while (*p && *p != '\n')
                p++;
            continue;
        }
        char key[32]{}, val[64]{};
        int k = 0, v = 0;
        while (*p && *p != '=' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' && k < 31)
            key[k++] = *p++;
        key[k] = 0;
        while (*p == ' ' || *p == '\t' || *p == '=')
            p++;
        while (*p && *p != '\n' && *p != '\r' && v < 63)
            val[v++] = *p++;
        val[v] = 0;
        while (v > 0 && (val[v - 1] == ' ' || val[v - 1] == '\t'))
            val[--v] = 0;
        if (!key[0] || !val[0])
            continue;
        if (!strcasecmp(key, "name"))
            strncpy(name, val, sizeof(name) - 1);
        else if (!strcasecmp(key, "sprite") && strlen(val) >= 4)
        {
            memcpy(sprite, val, 4);
            sprite[4] = 0;
        }
        else if (!strcasecmp(key, "face") && strlen(val) >= 3)
        {
            memcpy(face, val, 3);
            face[3] = 0;
        }
    }

    skin_t *sk = new skin_t(name, sprite, face);
    sk->index = skin_count;
    sk->translation = R_BuildSkinTranslation(text);
    // Second pass: ds<sound> = ds<lump> replacements (1.x r_things.c R_AddSkins).
    p = text;
    while (*p)
    {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            p++;
        if (*p == '/' && p[1] == '/')
        {
            while (*p && *p != '\n')
                p++;
            continue;
        }
        char key[32]{}, val[64]{};
        int k = 0, v = 0;
        while (*p && *p != '=' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' && k < 31)
            key[k++] = *p++;
        key[k] = 0;
        while (*p == ' ' || *p == '\t' || *p == '=')
            p++;
        while (*p && *p != '\n' && *p != '\r' && v < 63)
            val[v++] = *p++;
        val[v] = 0;
        while (v > 0 && (val[v - 1] == ' ' || val[v - 1] == '\t'))
            val[--v] = 0;
        int slot = R_SkinSoundSlot(key);
        if (slot < 0 || !val[0])
            continue;
        const char *repl = val;
        if ((repl[0] == 'd' || repl[0] == 'D') && (repl[1] == 's' || repl[1] == 'S'))
            repl += 2;
        if (repl[0])
            sk->soundsid[slot] = S_AddSkinSound(repl);
    }
    skin_list[skin_count++] = sk;
    CONS_Printf("added skin '%s' (sprite %s)\n", name, sprite);
}

void R_AddSkins(int wadnum)
{
    unsigned n = fc.GetNumLumps(wadnum);
    for (unsigned i = 0; i < n; i++)
    {
        int lump = (wadnum << 16) + i;
        const char *lname = fc.FindNameForNum(lump);
        if (!lname || strncmp(lname, "S_SKIN", 6) != 0)
            continue;
        int len = fc.LumpLength(lump);
        if (len <= 0 || len > 8192)
            continue;
        char *data = (char *)Z_Malloc(len + 1, PU_STATIC, NULL);
        fc.ReadLump(lump, data);
        data[len] = 0;
        AddOneSkin(data);
        Z_Free(data);
    }
}

#if 0
void R_AddSkins_old(int wadnum)
{
    int lump = 0;
    int numskins = 0;
    /*

    char*       sprname=NULL;
    //
    // search for all skin markers in pwad
    //

    while ((lump = fc.FindNumForNameFile("S_SKIN", wadnum, lump)) != -1)
      {
        if (++numskins > MAXSKINS)
          {
        //CONS_Printf ("ignored skin (%d skins maximum)\n",MAXSKINS);
        lump++;
        continue;
          }

        // cache skin lump, add NUL to the end
        char *buf  = static_cast<char*>(fc.CacheLumpNum(lump, PU_DAVE, true));

        // set defaults
        Sk_SetDefaultValue(&skins[numskins]);
        sprintf (skins[numskins].name,"skin %d",numskins);

        // parse
        char *token = strtok(buf, "\r\n= ");
        while (token)
          {
            if (token[0]=='/' && token[1]=='/') // skip comments
              {
                token = strtok(NULL, "\r\n"); // skip end of line
                goto next_tokn;               // find the real next token
              }

        char *value = strtok(NULL, "\r\n= ");
            //            CONS_Printf("token = %s, value = %s",token,value);
            //            CONS_Error("ga");

            if (!value)
              I_Error("R_AddSkins: syntax error in S_SKIN lump# %d in WAD %d\n", lump & 0xFFFF,
  wadnum);

            if (!strcasecmp(token, "name"))
              {
            // the skin name must uniquely identify a single skin
            // I'm lazy so if name is already used I leave the 'skin x'
            // default skin name set above
            if (!R_SkinAvailable (value))
                  {
            strncpy (skins[numskins].name, value, SKINNAMESIZE);
            strlwr (skins[numskins].name);
                  }
              }
        else if (!strcasecmp(token, "face"))
              {
            strncpy (skins[numskins].faceprefix, value, 3);
            skins[numskins].faceprefix[3] = 0;
            strupr (skins[numskins].faceprefix);
              }
        else if (!strcasecmp(token, "sprite"))
              {
            sprname = value;
            strupr(sprname);
              }
        else
              {
            int found=false;
            // copy name of sounds that are remapped for this skin
            for (i=0;i<sfx_freeslot0;i++)
                  {
            if (!S_sfx[i].name)
              continue;
            if (S_sfx[i].skinsound!=-1 &&
                !strcasecmp(S_sfx[i].name, token+2) )
                      {
                skins[numskins].soundsid[S_sfx[i].skinsound]=
              S_AddSoundFx(value+2,S_sfx[i].singularity);
                found=true;
                      }
                  }
            if(!found)
          I_Error("R_AddSkins: Unknown keyword '%s' in S_SKIN lump# %d (WAD
  %i)\n",token,lumpnum&0xFFFF, wadnum);
              }
      next_token:
        token = strtok (NULL,"\r\n= ");
          }

        // if no sprite defined use spirte juste after this one
        if( !sprname )
          {
              lumpnum &= 0xFFFF;      // get rid of wad number
              lumpnum++;
              lumpinfo = fc.GetLumpinfo(wadnum);

              // get the base name of this skin's sprite (4 chars)
              sprname = lumpinfo[lumpnum].name;
              int intname = *(int *)sprname;

              // skip to end of this skin's frames
              lastlump = lumpnum;
              while (*(int *)lumpinfo[lastlump].name == intname)
                  lastlump++;
              // allocate (or replace) sprite frames, and set spritedef
              R_AddSingleSpriteDef (sprname, &skins[numskins].spritedef, wadnum, lumpnum, lastlump);
          }
          else
          {
              // search in the normal sprite tables
              char **name;
              bool found = false;
              for(name = sprnames;*name;name++)
                  if( strcmp(*name, sprname) == 0 )
                  {
                      found = true;
                      skins[numskins].spritedef = sprites[sprnames-name];
                  }

              // not found so make a new one
              if( !found )
                  R_AddSingleSpriteDef (sprname, &skins[numskins].spritedef, wadnum, 0, MAXINT);
          }

          CONS_Printf ("added skin '%s'\n", skins[numskins].name);
  #ifdef SKINVALUES
          skin_cons_t[numskins].value=numskins;
          skin_cons_t[numskins].strvalue=skins[numskins].name;
  #endif

          numskins++;
          free(buf);
      }
      return;
    */
}
#endif

//==========================================================================
//                              sprite_t
//==========================================================================

sprite_t::sprite_t(const char *n) : cacheitem_t(n)
{
    iname = numframes = 0;
    spriteframes = NULL;
}

sprite_t::~sprite_t()
{
    /*
    for (int i = 0; i < numframes; i++)
      {
        spriteframe_t *frame = &spriteframes[i];
        // TODO Release() the textures of each frame...
      }
    */
    if (spriteframes)
        Z_Free(spriteframes);
}

//==========================================================================
//                           spritecache_t
//==========================================================================

spritecache_t sprites;

// used when building a sprite from lumps
static spriteframe_t sprtemp[29];
static int maxframe;

static void R_InstallSpriteLump(const char *name, int frame, int rot, bool flip)
{
    // uses sprtemp array, maxframe
    if (frame >= 29 || rot > 8)
        I_Error("R_InstallSpriteLump: Bad frame characters in lump %s", name);

    if (frame > maxframe)
        maxframe = frame;

    Material *mat = materials.Get(name, TEX_sprite);

    if (rot == 0)
    {
        // the lump should be used for all rotations
        if (sprtemp[frame].rotate == 0 && devparm)
            CONS_Printf("R_InitSprites: Sprite %s frame %c has "
                        "multiple rot=0 lump\n",
                        name,
                        'A' + frame);

        if (sprtemp[frame].rotate == 1 && devparm)
            CONS_Printf("R_InitSprites: Sprite %s frame %c has rotations "
                        "and a rot=0 lump\n",
                        name,
                        'A' + frame);

        sprtemp[frame].rotate = 0;
        for (int r = 0; r < 8; r++)
        {
            sprtemp[frame].tex[r] = mat;
            sprtemp[frame].flip[r] = flip;
        }
    }
    else
    {
        // the lump is only used for one rotation
        if (sprtemp[frame].rotate == 0 && devparm)
            CONS_Printf("R_InitSprites: Sprite %s frame %c has rotations "
                        "and a rot=0 lump\n",
                        name,
                        'A' + frame);

        sprtemp[frame].rotate = 1;
        rot--; // make 0 based

        if (sprtemp[frame].tex[rot] != (Material *)(-1) && devparm)
            CONS_Printf("R_InitSprites: Sprite %s : %c : %c "
                        "has two lumps mapped to it\n",
                        name,
                        'A' + frame,
                        '1' + rot);

        // lumppat & lumpid are the same for original Doom, but different
        // when using sprites in pwad : the lumppat points the new graphics
        sprtemp[frame].tex[rot] = mat;
        sprtemp[frame].flip[rot] = flip;
    }
}

// Sprite names live in 5-byte records, so the first four characters are often
// not aligned for a Sint32 load. Copy the bytes instead. Names shorter than
// four characters are zero-padded and never read past the terminator.
static Sint32 Sprite_NameWord(const char *p)
{
    char word[4] = {0, 0, 0, 0};
    if (p)
    {
        int n = 0;
        while (n < 4 && p[n])
            n++;
        if (n)
            memcpy(word, p, n);
    }
    Sint32 packed = 0;
    memcpy(&packed, word, sizeof(packed));
    return packed;
}

// We assume that the sprite is in Doom sprite format
sprite_t *spritecache_t::Load(const char *p)
{
    // seeks a S_START lump in each file, adds any
    // consequental lumps starting with p to the sprite

    int i, l;
    int intname = Sprite_NameWord(p);

    memset(sprtemp, -1, sizeof(sprtemp));
    maxframe = -1;

    // CONS_Printf(" Sprite: %s  |  ", p);

    int nwads = fc.Size();
    for (i = 0; i < nwads; i++)
    {
        // find the sprites section in this file
        // we need at least the S_END
        // (not really, but for speedup)

        int start = fc.FindNumForNameFile("S_START", i, 0);
        if (start == -1)
            start = fc.FindNumForNameFile("SS_START", i, 0); // deutex compatib.

        if (start == -1)
            start = 0; // search frames from start of wad (lumpnum low word is 0)
        else
            start++; // just after S_START

        start &= 0xFFFF; // 0 based in waddir

        int end = fc.FindNumForNameFile("S_END", i, 0);
        if (end == -1)
            end = fc.FindNumForNameFile("SS_END", i, 0); // deutex compatib.

        if (end == -1)
            continue; // no S_END, no sprites accepted
        end &= 0xFFFF;

        const char *fullname = NULL;

        // scan the lumps, filling in the frames for whatever is found
        l = fc.FindPartialName(intname, i, start, &fullname);
        while (l != -1 && l < end)
        {
            int lump = (i << 16) + l;
            int frame = fullname[4] - 'A';
            int rotation = fullname[5] - '0';

            // skip NULL sprites from very old dmadds pwads
            if (fc.LumpLength(lump) <= 8)
                continue;

            const char *name = fc.FindNameForNum(lump);

            R_InstallSpriteLump(name, frame, rotation, false);
            if (fullname[6])
            {
                frame = fullname[6] - 'A';
                rotation = fullname[7] - '0';
                R_InstallSpriteLump(name, frame, rotation, true);
            }

            l = fc.FindPartialName(intname, i, l + 1, &fullname);
        }
    }

    // if no frames found for this sprite
    if (maxframe == -1)
        return NULL;

    maxframe++;

    //  some checks to help development
    for (i = 0; i < maxframe; i++)
        switch (sprtemp[i].rotate)
        {
            case -1:
                // no rotations were found for that frame at all
                // (Chex Quest 3 has left one out that its monster never shows)
                for (l = 0; l < maxframe && sprtemp[l].rotate == -1; l++)
                    ;
                CONS_Printf("No patches found for sprite %s frame %c\n", p, i + 'A');
                sprtemp[i] = sprtemp[l];
                break;

            case 0:
                // only the first rotation is needed
                break;

            case 1:
                // must have all 8 frames
                for (l = 0; l < 8; l++)
                    // we test the patch lump, or the id lump whatever
                    // if it was not loaded the two are -1
                    if (sprtemp[i].tex[l] == (Material *)(-1))
                        I_Error("Sprite %s frame %c is missing rotations", p, i + 'A');
                break;
        }

    sprite_t *t = new sprite_t(p);

    // allocate this sprite's frames
    t->iname = intname;
    t->numframes = maxframe;
    t->spriteframes = (spriteframe_t *)Z_Malloc(maxframe * sizeof(spriteframe_t), PU_STATIC, NULL);
    memcpy(t->spriteframes, sprtemp, maxframe * sizeof(spriteframe_t));

    // CONS_Printf("frames = %d\n", maxframe);

    return t;
}

/*

//
// Search for sprites replacements in a wad whose names are in namelist
//
static void R_AddSpriteDefs (char** namelist, int wadnum)
{
  int         i;

  // find the sprites section in this pwad
  // we need at least the S_END
  // (not really, but for speedup)

  int start = fc.FindNumForNamePwad("S_START", wadnum, 0);
  if (start == -1)
    start = fc.FindNumForNamePwad("SS_START", wadnum, 0); //deutex compatib.

  if (start == -1)
    start = 0;      // search frames from start of wad (lumpnum low word is 0)
  else
    start++;   // just after S_START

  start &= 0xFFFF;    // 0 based in lumpinfo

  int end = fc.FindNumForNamePwad("S_END",wadnum,0);
  if (end == -1)
    end = fc.FindNumForNamePwad("SS_END",wadnum,0);     //deutex compatib.

  if (end == -1)
    {
      if (devparm)
        CONS_Printf ("no sprites in pwad %d\n", wadnum);
      return;
      //I_Error ("R_AddSpriteDefs: S_END, or SS_END missing for sprites "
      //         "in pwad %d\n",wadnum);
    }
  end &= 0xFFFF;

  //
  // scan through lumps, for each sprite, find all the sprite frames
  //
  int addsprites = 0;
  for (i=0 ; i<numsprites ; i++)
    {
      spritename = namelist[i];

      if (R_AddSingleSpriteDef (spritename, &sprites[i], wadnum, start, end) )
        {
          // if a new sprite was added (not just replaced)
          addsprites++;
          if (devparm)
            CONS_Printf ("sprite %s set in pwad %d\n", namelist[i], wadnum);//Fab
        }
    }

  CONS_Printf ("%d sprites added from file %d\n", addsprites, wadnum);//Fab
  //CONS_Error ("press enter\n");
}
*/

//=================================================================
//                      presentation_t
//=================================================================

void *presentation_t::operator new(size_t size)
{
    return Z_Malloc(size, PU_LEVSPEC, NULL); // same tag as with thinkers
}

void presentation_t::operator delete(void *mem)
{
    Z_Free(mem);
}

void spritepres_t::Pack(lnet::BitStream &s)
{
    s.writeInt(info->GetMobjType(), 16); // DActorInfo defines the spritepres
    s.writeInt(color, 8);
    PackAnim(s);
    // flags and lastupdate need not be sent
}

/// replaces Unpack()
spritepres_t::spritepres_t(lnet::BitStream &s)
{
    int temp = s.readInt(16);
    info = aid[mobjtype_t(temp)];
    color = s.readInt(8);

    spr = NULL;
    UnpackAnim(s);
}

void spritepres_t::PackAnim(lnet::BitStream &s)
{
    s.writeInt(animseq, 8);
    s.writeInt(G_StateNumber(state), 16);
}

void spritepres_t::UnpackAnim(lnet::BitStream &s)
{
    animseq = animseq_e(s.readInt(8));
    SetFrame(G_StateFromNumber(s.readInt(16) & 0xFFFF));
}

spritepres_t::spritepres_t(const ActorInfo *inf, int col)
{
    info = inf;
    spr = NULL;
    color = col;
    animseq = Idle;

    if (info && info->spawnstate)
        SetFrame(info->spawnstate); // corresponds to Idle animation
    else
    {
        state = &states[S_NULL]; // SetFrame or SetAnim fixes this
        flags = 0;
        lastupdate = -1;
    }
}

spritepres_t::~spritepres_t()
{
    if (spr)
        spr->Release();
}

static bool SamePicture(const state_t *a, const state_t *b)
{
    return a->sprite == b->sprite && !((a->frame ^ b->frame) & TFF_FRAMEMASK);
}

/// This function does all the necessary frame changes for DActors and other state machines
/// (but what about 3d models, which have no frames???)
void spritepres_t::SetFrame(const state_t *st)
{
    // SPR_NONE is the invisible/null sprite (used by S_NULL and MF2_DONTDRAW actors).
    // There is no WAD lump for it and sprites.default_item is unset, so calling
    // sprites.Get("NONE") would null-deref default_item.  Just clear spr and record
    // the state so that rendering code can skip the draw.
    if (st->sprite == SPR_NONE)
    {
        if (spr)
        {
            spr->Release();
            spr = NULL;
        }
        state = st;
        flags = 0;
        lastupdate = -1;
        return;
    }

    // some sprites change name during animation (!!!)
    const char *name = spritenames[st->sprite];

    if (!spr || spr->iname != Sprite_NameWord(name))
    {
        if (spr)
            spr->Release();
        spr = sprites.Get(name);
        state = NULL;
    }

    if (!state || !SamePicture(state, st))
    {
        last_picture = state;
        picture_tic = game.tic;
    }
    state = st;
    flags = st->frame & ~TFF_FRAMEMASK; // the low 15 bits are wasted, but so what
    lastupdate = -1; // hack, since it will be Updated on this same tic TODO lastupdate should be
                     // set to nowtic
}

/// This is needed for PlayerPawns.
void spritepres_t::SetAnim(animseq_e seq)
{
    const state_t *st;

    if (animseq == seq)
      return; // do not interrupt the animation

    animseq = seq;
    switch (seq)
      {
      case Idle:
      default:
        st = info->spawnstate;
        break;

      case Run:
      case Back:  // For now, use the same animation for forward/back
        st = info->seestate;
        break;

      case Pain:
        st = info->painstate;
        break;

      case Melee:
        st = info->meleestate;
        if (st && st != &states[S_NULL])
          break;
        // if no melee anim, fallthrough to shoot anim

      case Shoot:
        st = info->missilestate;
        break;

      case Death1:
        st = info->deathstate;
        break;

      case Death2:
        st = info->xdeathstate;
        break;

      case Death3:
        st = info->crashstate;
        break;

      case Raise:
        st = info->raisestate;
        break;
      }

    if (st)
        SetFrame(st);
}

bool spritepres_t::Update(int advance)
{
    // TODO replace "tics elapsed since last update" with "nowtic"...
    // the idea is to keep the count inside the presentation, not outside
    advance += lastupdate; // how many tics to advance, lastupdate is the remainder from last update

    const state_t *st = state;
    while (st->tics >= 0 && advance >= st->tics)
    {
        advance -= st->tics;
        st = st->nextstate;
    }

    if (st != state)
        SetFrame(st);

    lastupdate = advance;

    if (state == info->spawnstate)
        animseq = Idle; // another HACK, since higher animations often end up here

    return true;
}

const char *spritepres_t::SpriteName() const
{
    return spritenames[state->sprite];
}

spriteframe_t *spritepres_t::GetFrame()
{
    if (!spr)
        return NULL; // No sprite loaded

    int frame = state->frame & TFF_FRAMEMASK;
    if (frame >= spr->numframes)
    {
        return NULL; // Invalid frame, reject like legacy_one does
    }
    return &spr->spriteframes[frame];
}

Material *spritepres_t::SeenFrom(const Actor *p, float x, float y, bool &flip, float &turn, const state_t *st) const
{
    if (!st)
        st = state;
    turn = 0;
    if (!spr)
        return NULL;
    // Thing may require more frames than the defaultsprite has...
    const spriteframe_t *sprframe = &spr->spriteframes[min((st->frame & TFF_FRAMEMASK), spr->numframes - 1)];
    if (!sprframe->rotate)
    {
        flip = sprframe->flip[0];
        return sprframe->tex[0];
    }
    const angle_t ang =
        (angle_t)((double)atan2(p->pos.y.Float() - y, p->pos.x.Float() - x) * (0x80000000UL / M_PI));
    const angle_t side = ang - p->yaw + (unsigned int)(ANG45 / 2) * 9;
    const unsigned int rot = side >> 29;
    turn = sinf(float(0.5 - (side & (ANG45 - 1)) / double(ANG45)) * float(M_PI / 4));
    flip = sprframe->flip[rot & 7];
    return sprframe->tex[rot & 7];
}

bool spritepres_t::HasSides() const
{
    return spr && spr->spriteframes[min((state->frame & TFF_FRAMEMASK), spr->numframes - 1)].rotate;
}

const state_t *spritepres_t::Bends(const Actor *p, float &amount) const
{
    const DActor *d = dynamic_cast<const DActor *>(p);
    int left = d ? d->tics : state->tics - std::max(lastupdate, 0);
    const state_t *next = NULL;
    if (state->tics >= 0)
        for (const state_t *st = state; !next;)
        {
            const state_t *n = st->nextstate;
            if (!n || n->sprite != state->sprite || n->tics < 0 && SamePicture(n, state) || left > 35)
                break;
            if (SamePicture(n, state))
                left += n->tics;
            else
                next = n;
            st = n;
        }
    const float behind = Interp_Behind();
    amount = bend::Amount(int(game.tic - picture_tic) + behind, next ? std::max(left - 1 - behind, 0.0f) : -1);
    const state_t *to = amount > 0 ? next : last_picture;
    amount = fabsf(amount);
    return amount > 0 ? to : NULL;
}

bool spritepres_t::Draw(const Actor *p)
{
    if (!spr)
        return false;

    bool flip = 0;
    float turn = 0;
    Material *mat = SeenFrom(p, oglrenderer->x, oglrenderer->y, flip, turn);

    if (const byte *table = Translation(p))
        mat = R_TranslatedMaterial(mat, table);

    // TODO TFF_FULLBRIGHT
    int flags = OGLRenderer::BLEND_CONST;
    float alpha = 1.0;
    if (state->frame & TFF_TRANSMASK)
    {
        // legacy_one hw_main.c translucent_lookup[]: med 0x78, more 0x40, hi 0x30,
        // fire additive 0x80, fx1 opaque (torches), 75% 0xB8.
        const float convert[] = {1.0f, 0x78 / 255.0f, 0x40 / 255.0f, 0x30 / 255.0f, 0x80 / 255.0f, 1.0f, 0xB8 / 255.0f, 1.0f};
        int tr_table = (state->frame & TFF_TRANSMASK) >> TFF_TRANSSHIFT;
        alpha = convert[tr_table & 7];

        if (tr_table == tr_transfir)
            flags = OGLRenderer::BLEND_ADD;
    }
    else if (state->frame & TFF_SMOKESHADE)
        alpha = 0.5;
    else if (p->flags & (MF_SHADOW | MF_ALTSHADOW))
        alpha = 0.1; // TODO ALTSHADOW reverses src and dest (transposes the transmap)

    if (flip)
        flags |= OGLRenderer::FLIP_X;

    // hardware renderer part
    int lightlevel = -1; // fullbright
    if (!(state->frame & TFF_FULLBRIGHT) && p->subsector && p->subsector->sector)
        lightlevel = p->subsector->sector->lightlevel;
    // Items and barrels as models.  They are drawn from the front only, and nothing of them moves.
    if (cv_grblocks.value && alpha == 1 && !HasSides() && !(p->flags & (MF_SHADOW | MF_MISSILE | MF_CORPSE)) &&
        mat->mode == TEX_sprite && !mat->tex.empty() && mat->tex[0].t && !mat->shader)
    {
        const block::kind_t kind = block::KindOf(SpriteName());
        if (kind >= block::ROUND || p->flags & MF_SPECIAL)
        {
            oglrenderer->AddBlockItem(p->pos, mat, p->yaw, lightlevel, kind);
            return true;
        }
    }
    if (cv_grsoft.value)
    {
        // fireballs and explosions shine; smoke and puffs are in no block and see-through
        const bool effect = p->flags & (MF_MISSILE | MF_NOBLOCKMAP | MF_NOGRAVITY) && !(p->flags & MF_COUNTKILL);
        if (effect && !(p->flags & (MF_SHADOW | MF_ALTSHADOW)) && (lightlevel < 0 || alpha < 1))
            flags |= OGLRenderer::SOFT;
        else if (lightlevel >= 0 && alpha == 1 && p->pos.z <= p->floorz)
            flags |= OGLRenderer::STANDS;
    }
    const bend::field_t *field = NULL;
    float amount = 0;
    if (cv_grbetween.value && alpha == 1 && HasSides())
        if (const state_t *to = Bends(p, amount))
        {
            bool other_flip = 0;
            float other_turn = 0;
            Material *other = SeenFrom(p, oglrenderer->x, oglrenderer->y, other_flip, other_turn, to);
            if (const byte *table = Translation(p))
                other = R_TranslatedMaterial(other, table);
            if (other && other != mat && other_flip == flip)
                field = oglrenderer->FieldBetween(mat, other, flip);
        }
    oglrenderer->DrawSpriteItem(p->pos, mat, flags, alpha, lightlevel, turn, field, amount);
    return true;
}
