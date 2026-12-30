/// \file
/// \brief Pictures of levels, for the menus.
///
/// Another copy of the program, without a window, loads the level, draws what one sees at its
/// start and quits.  That takes well under a second and touches nothing here.  The pictures are
/// kept in the settings folder, so each is made once.

#ifndef scenery_h
#define scenery_h 1

#include "v_canvas.h"

class MapInfo;
class PlayerInfo;

/// The place where a level begins.  NULL: it is being made (ask again), or with \p failed, cannot be.
const canvas::Bitmap *Scenery_Picture(const MapInfo *m, bool &failed);

/// This is the copy that makes one.
bool Scenery_Making();
/// Turns the player to where there is something to see.
void Scenery_Look(PlayerInfo *p);

#endif
