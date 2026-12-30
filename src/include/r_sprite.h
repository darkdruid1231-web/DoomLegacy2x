// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: r_sprite.h 533 2009-06-11 08:31:10Z smite-meister $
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
/// \brief Sprites, sprite presentations and sprite skins.

#ifndef r_sprite_h
#define r_sprite_h 1

#include "doomtype.h"
#include "info.h"
#include "r_presentation.h"
#include "z_cache.h"

//========================================================
//                       Sprites
//========================================================

/// \brief One frame of a sprite_t
///
/// A sprite is a set of Materials that represent
/// a three dimensional object seen from different angles.
/// Doom sprites in wads are patches with a special naming convention
/// so they can be recognized by R_InitSprites.
/// The base name is NNNNFx or NNNNFxFx, with x indicating the rotation, x = 0--7.
/// Horizontal flipping is used to save space, thus NNNNF2F5 defines a mirrored patch.
/// Some sprites only have one picture used for all directions: NNNNF0
struct spriteframe_t
{
    // If false use 0 for any position.
    // NOTE: as eight entries are available,
    //  we might as well insert the same name eight times.
    char rotate;

    class Material *tex[8]; ///< Material to use for view angles 0-7.
    bool flip[8];           ///< Flip bit to use for view angles 0-7.
};

/// \brief An animated collection of 2D frames
class sprite_t : public cacheitem_t
{
    friend class spritecache_t;
    friend class spritepres_t;
    // protected: // FIXME R_DrawPSprite() wants to use spriteframes directly.
  public:
    sprite_t(const char *name);
    virtual ~sprite_t();

    Sint32 iname; ///< sprite name (4 chars) as an int
    int numframes;
    spriteframe_t *spriteframes;
};

/// \brief Cache for sprite_t's.
class spritecache_t : public cache_t<sprite_t>
{
  protected:
    virtual sprite_t *Load(const char *name);
};

extern spritecache_t sprites;

/// \brief Sprite presentation
///
/// Sprites can be animated in two ways, either using SetAnim or SetFrame.
/// Both use the states table. A sprite presentation is defined by an ActorInfo.
class spritepres_t : public presentation_t
{
  protected:
    sprite_t *spr;
    const class ActorInfo *info; ///< this is used to know which sequence corresponds to which state
    const state_t *state;        ///< animation frames are tied to the states table
    const state_t *last_picture = NULL; ///< what it showed before this one
    unsigned picture_tic = 0;           ///< when that changed

  public:
    spritepres_t(){};                                ///< simple constructor for unserialization
    spritepres_t(const ActorInfo *inf, int col = 0); ///< normal constructor
    spritepres_t(lnet::BitStream &s);
    virtual ~spritepres_t();

    virtual void SetFrame(const state_t *st); // Only used by DActors with sprites
    virtual void SetAnim(animseq_e seq);

    virtual bool Update(int nowtic);
    virtual void Project(Actor *p);
    virtual bool Draw(const Actor *p);
    /// The picture of p that is seen from a place on the map, or NULL.
    /// \param turn sine of the angle between that place and the one it was drawn from
    class Material *SeenFrom(const Actor *p, float x, float y, bool &flip, float &turn,
                             const state_t *st = NULL) const;
    /// The in-between frame that p is in, or NULL.  \p amount is how far it bends.
    const struct state_t *Bends(const Actor *p, float &amount) const;
    /// Whether it looks different from behind.
    bool HasSides() const;
    /// The palette remap p is drawn with (skin or player colour), or NULL.
    byte *Translation(const Actor *p) const;
    virtual spriteframe_t *GetFrame();
    const char *SpriteName() const; ///< of the current frame, four letters
    virtual int GetFrameFlags() { return state ? state->frame : 0; }
    virtual int Marshal(LArchive &a);

    /// Netcode
    virtual void Pack(lnet::BitStream &s);
    virtual void Unpack(lnet::BitStream &s)
    {
    }
    virtual void PackAnim(lnet::BitStream &s);
    virtual void UnpackAnim(lnet::BitStream &s);
};

//========================================================
//                    Sprite skins
//========================================================

struct skin_t : public cacheitem_t
{
    // 10 customisable sounds for Skins
    enum skinsound_t
    {
        SKSPLPAIN,
        SKSSLOP,
        SKSOOF,
        SKSPLDETH,
        SKSPDIEHI,
        SKSNOWAY,
        SKSPUNCH,
        SKSRADIO,
        SKSJUMP,
        SKSOUCH,
        NUMSKINSOUNDS
    };

#define SKIN_NUMFACES 42

    sprite_t *sprite;
    char faceprefix[4];             ///< 3 chars+'\0', default is "STF"
    Material *faces[SKIN_NUMFACES]; ///< marine face graphics
    Material *faceback;             ///< face background
    int index;                      ///< index in the skin list (0 = marine)
    byte *translation;              ///< optional 256-byte colour remap, or NULL

    /// Replacement sound ids for the 10 skin sounds. 0 = keep the normal sound.
    /// Indexed by skinsound_t. 1.x skins[].soundsid.
    int soundsid[NUMSKINSOUNDS];

  public:
    skin_t(const char *name, const char *spritename, const char *fprefix);
    ~skin_t();
};

skin_t *GetSkin();
skin_t *R_SkinByIndex(int index);
int R_NumSkins();
const char *R_SkinName(int index);
int R_FindSkin(const char *name); ///< -1 if there is no skin of that name
byte *R_GetSkinColormap(int skin);
/// Build a 256-byte remap from an S_SKIN lump. NULL when it names no translation.
byte *R_BuildSkinTranslation(const char *text);
/// Marks the colors of the palette that are of the hue most common in \p count (or the grays).
void R_CommonHue(const int *count, const byte *pal, bool *part);
/// A remap of 256 for each player color: the marked part gets its shades, light to dark.
void R_BuildColorTables(const int *count, const byte *pal, const bool *part, byte *tables);
/// "plpain" or "DSPLPAIN" -> skinsound_t, or -1 when it is not a skin sound.
int R_SkinSoundSlot(const char *name_or_lump);
void SetPlayerSkin(int playernum, char *skinname);
void R_AddSkins(int wadnum);

#endif
