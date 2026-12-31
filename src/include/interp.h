/// \file
/// \brief Drawing between tics, for more than 35 pictures a second.
///
/// The game still runs at 35 tics a second.  Before each tic the positions of what is drawn are
/// noted; while a frame is being drawn they are set part of the way from there to where they are
/// now, and put back straight after.  The picture is up to one tic behind.

#ifndef interp_h
#define interp_h

#include "command.h"

extern consvar_t cv_interpolate; ///< "smoothmotion"

void Interp_Register();
/// Switch it on once for settings saved when it was off by default.  Call after the config is read.
void Interp_UpgradeSettings();
/// Is the game being drawn between tics?
bool Interp_Active();
/// Note where everything is.  Call before a level tic.
void Interp_BeforeTic();
/// The tic that has just run was due this many ms ago: draw it as if it had run then.
void Interp_TicWasDue(double ms);
/// Put everything part of the way, to draw it.  Interp_End() must follow.
void Interp_Begin();
void Interp_End();
/// How far the picture is behind the last tic: -1 to 0 tics.
float Interp_Behind();

#endif
