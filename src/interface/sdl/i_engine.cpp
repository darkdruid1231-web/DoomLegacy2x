// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The way into the library with the game.  See i_engine.h.

#include <SDL3/SDL.h>

#include <stdio.h>

#include "doomtype.h"
#include "i_engine.h"
#include "i_handover.h"
#include "i_sound.h"
#include "i_system.h"
#include "i_video.h"
#include "z_ascache.h"

extern int myargc;
extern char **myargv;

void D_DoomLoop();
bool D_DoomMain();
void I_ShutdownSystem();

#ifdef _WIN32
#define ENGINE_EXPORT extern "C" __declspec(dllexport)
#else
#define ENGINE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// The linker sends the library's requests to have its variables destroyed here (--wrap).  That would
// happen when the library is closed, and it was never made for it, see I_Quit().
extern "C" int __wrap_atexit(void (*)())
{
    return 0;
}

extern "C" int __wrap___cxa_atexit(void (*)(void *), void *, void *)
{
    return 0;
}

/// Closes everything but the window.
static void CloseForNext()
{
    AsyncCache_Shutdown();
    I_ShutdownSound();
    I_ShutdownCD();
    I_ShutdownJoystick();
    I_ShutdownGraphics(true);
    I_ShutdownSystem();
    SDL_QuitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO);
    fflush(NULL);
    I_ConsoleStderr(true);
}

ENGINE_EXPORT bool DoomLegacy_Play(int argc, char **argv, engine_argument_t argument, int *code)
{
    *code = 0;
    myargc = argc;
    myargv = argv;
    I_InLibrary() = true;
    try
    {
        if (D_DoomMain())
            D_DoomLoop();
    }
    catch (const NextGame &next)
    {
        CloseForNext();
        for (const std::string &a : next.arguments)
            argument(a.c_str());
        return true;
    }
    return false;
}
