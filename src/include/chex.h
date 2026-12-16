/// \file
/// \brief Chex Quest support (1x p_chex.c, GM_chexquest1).

#ifndef chex_h
#define chex_h 1

/// The iwad is Chex Quest (d_main.cpp).
bool D_IsChexQuest();

/// A file besides the iwad was loaded (1x modifiedgame), by -file or autoload (d_main.cpp).
bool D_ModifiedGame();

/// Chex texts, monster changes and sprite lights (1x Chex1_PatchEngine). Called after the game is
/// identified and before the DeHackEd lumps are read, so that PWAD patches can change it again.
void Chex1_PatchEngine();

/// 1x Chex_safe_pictures: chex.wad has left some Doom pictures in. For such a picture the name of
/// the one that is shown instead is returned, a name that is none of those is returned as it is.
/// \param name the lump name
/// \return the name to draw. NULL: the picture is the Doom one and nothing is to be drawn
///         (1x M_EPI1: the Doom episode title).
const char *Chex_SafePicture(const char *name);

#endif
