// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The program around the library with the game.  See i_engine.h.

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <stdio.h>
#include <stdlib.h>

#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#else
#include <dlfcn.h>
#include <link.h>
#include <string.h>
#include <unistd.h>
#endif

#include "i_engine.h"

static std::vector<std::string> next;

static void Argument(const char *argument)
{
    next.push_back(argument);
}

#ifndef _WIN32
static int KeepOne(struct dl_phdr_info *info, size_t, void *)
{
    if (info->dlpi_name[0] && !strstr(info->dlpi_name, ENGINE_FILE))
        dlopen(info->dlpi_name, RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE);
    return 0;
}
#endif

/// What the library uses (SDL with the window, OpenGL, the sound) stays when the library goes.
static void KeepTheOthers(SDL_SharedObject *library)
{
#ifdef _WIN32
    HMODULE all[1024];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), all, sizeof(all), &bytes))
        return;
    for (DWORD i = 0; i < bytes / sizeof(HMODULE) && i < 1024; i++)
    {
        HMODULE pinned;
        if (all[i] != reinterpret_cast<HMODULE>(library))
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                               reinterpret_cast<LPCWSTR>(all[i]), &pinned);
    }
#else
    (void)library;
    dl_iterate_phdr(KeepOne, NULL);
#endif
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    // While a game loads, nobody looks at the messages.  Windows would put a pale copy over the window.
    DisableProcessWindowsGhosting();
#endif
    const char *base = SDL_GetBasePath();
    const std::string name = std::string(base ? base : "") + ENGINE_FILE;
    next.assign(argv, argv + argc);
    int code = 0;
    for (bool more = true; more;)
    {
        SDL_SharedObject *library = SDL_LoadObject(name.c_str());
        const engine_play_t play =
            library ? reinterpret_cast<engine_play_t>(SDL_LoadFunction(library, ENGINE_PLAY)) : NULL;
        if (!play)
        {
            const std::string error = std::string("Could not load the game: ") + SDL_GetError();
            fprintf(stderr, "%s\n", error.c_str());
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Doom Legacy", error.c_str(), NULL);
            return 1;
        }

        std::vector<std::string> words = next;
        next.resize(1); // the name of the program
        std::vector<char *> pointers;
        for (std::string &w : words)
            pointers.push_back(&w[0]);
        pointers.push_back(NULL);

        more = play(int(words.size()), pointers.data(), Argument, &code);
        if (more)
        {
            KeepTheOthers(library);
            SDL_UnloadObject(library);
        }
    }
    fflush(NULL);
    _exit(code); // the library is not made for the end of its variables, see I_Quit()
}
