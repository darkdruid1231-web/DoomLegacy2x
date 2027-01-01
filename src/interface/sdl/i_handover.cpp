// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief From one game to another without the window going away.  See i_handover.h.

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <process.h>
#include <windows.h>
#undef far
#undef near
#else
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "command.h"
#include "d_main.h"
#include "doomdef.h"
#include "g_game.h"
#include "game_list.h"
#include "headless.h"
#include "i_handover.h"
#include "i_sound.h"
#include "i_system.h"
#include "i_video.h"
#include "m_argv.h"
#include "m_misc.h"
#include "modern.h"

static const unsigned PATIENCE = 60000; ///< milliseconds for the other one to load

SDL_Window *I_TheWindow()
{
    int n = 0;
    SDL_Window **all = SDL_GetWindows(&n);
    SDL_Window *w = all && n ? all[0] : NULL;
    SDL_free(all);
    return w;
}

static bool Exists(const std::string &file)
{
    return SDL_GetPathInfo(file.c_str(), NULL);
}

/// Everything is closed and the other one runs.
[[noreturn]] static void Leave(long long pid)
{
    fflush(NULL);
#ifndef _WIN32
    const std::string program = I_ProgramName(), number = std::to_string(pid);
    // without the memory of a whole game
    execl(program.c_str(), program.c_str(), "-waitfor", number.c_str(), (char *)NULL);
    int status = 0;
    while (waitpid(pid_t(pid), &status, 0) < 0 && errno == EINTR)
        ;
#else
    (void)pid;
#endif
    _exit(0);
}

bool I_HandOver(const std::vector<std::string> &args, void (*draw)(unsigned ms))
{
    SDL_Window *window = I_TheWindow();
    if (headless::Active() || game.dedicated || !window)
        return false;

    // as in I_Quit
    game.RestoreDemoSettings();
    game.SV_Reset(true);
    M_SaveConfig(NULL);
    I_ShutdownSound();
    I_ShutdownCD();

    int x = 0, y = 0;
    SDL_GetWindowPosition(window, &x, &y);
    const std::string file = GameList_Home() + "/handover-" + std::to_string(SDL_GetTicksNS());
    std::vector<std::string> all(1, I_ProgramName());
    all.insert(all.end(), args.begin(), args.end());
    for (const std::string &a : {std::string("-handover"), file, std::to_string(x), std::to_string(y)})
        all.push_back(a);
    std::vector<const char *> argv;
    for (const std::string &a : all)
        argv.push_back(a.c_str());
    argv.push_back(NULL);

#ifdef _WIN32
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    fflush(NULL);
    I_ConsoleStderr(true);
    SDL_Process *process = SDL_CreateProcess(argv.data(), false);
    I_ConsoleStderr(false);
    if (!process)
    {
        CONS_Printf("Could not start %s: %s\n", all[0].c_str(), SDL_GetError());
        return false;
    }

    // The log files belong to the other one now
#ifdef _WIN32
    const char *const nowhere = "NUL";
#else
    const char *const nowhere = "/dev/null";
#endif
    if (!freopen(nowhere, "w", stdout) || !freopen(nowhere, "w", stderr))
        return false;

    const Uint64 start = SDL_GetTicks();
    bool ended = false;
    while (!Exists(file) && !ended && SDL_GetTicks() - start < PATIENCE)
    {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_QUIT)
            {
                SDL_KillProcess(process, true);
                I_Quit();
            }
        draw(unsigned(SDL_GetTicks() - start));
        SDL_Delay(15);
        ended = SDL_WaitProcess(process, false, NULL);
    }
    const bool there = Exists(file);
    SDL_RemovePath(file.c_str());
    if (!there)
    {
        if (!ended)
            SDL_KillProcess(process, true);
        SDL_DestroyProcess(process);
        return false;
    }

    // SDL forgets it when it closes
    const long long pid = SDL_GetNumberProperty(SDL_GetProcessProperties(process), SDL_PROP_PROCESS_PID_NUMBER, 0);
    I_ShutdownJoystick();
    I_ShutdownGraphics();
    Leave(pid);
}

//===========================================================================
//  One program for all games
//===========================================================================

bool &I_InLibrary()
{
    static bool in_library = false;
    return in_library;
}

void I_NextGame(std::vector<std::string> args, const std::string &before, void (*draw)(unsigned ms))
{
    // as in I_Quit
    game.RestoreDemoSettings();
    game.SV_Reset(true);
    M_SaveConfig(NULL);
    I_ShutdownSound();
    I_ShutdownCD();
    if (!headless::Active() && !game.dedicated && I_TheWindow())
    {
        // the last of these pictures stays until the game is there
        const Uint64 start = SDL_GetTicks();
        for (unsigned ms = 0; ms < 400; ms = unsigned(SDL_GetTicks() - start))
        {
            SDL_PumpEvents();
            draw(ms);
            SDL_Delay(5);
        }
    }
    args.push_back("-samewindow");
    args.push_back(before);
    throw NextGame{args};
}

/// The word after \p name on the command line, or nothing.
static std::string After(const std::vector<std::string> &words, const std::string &name)
{
    bool next = false;
    for (const std::string &w : words)
    {
        if (next)
            return w;
        next = w == name;
    }
    return std::string();
}

void I_BackToGameBefore()
{
    if (!I_InLibrary() || !I_HandoverPending() || !SDL_IsMainThread())
        return;
    const std::vector<std::string> now = GameList_Words();
    const std::string before = After(now, "-samewindow");
    GameList_Choose(before);
    throw NextGame{GameList_Arguments(now, before)};
}

bool I_HandoverLoading()
{
    static struct
    {
        bool drawing = false, started = false;
        Uint64 first = 0, shown = 0;
    } loading;
    if (!I_InLibrary() || !I_HandoverPending())
        return false;
    const Uint64 now = SDL_GetTicks();
    if (loading.drawing || (loading.started && now - loading.shown < 30) || headless::Active())
        return true;
    loading.drawing = true;
    if (!loading.started)
    {
        modern::StartLoading(After(GameList_Words(), "-iwad"));
        loading.first = now;
        loading.started = true;
    }
    SDL_PumpEvents();
    modern::DrawLoading(unsigned(now - loading.first) + 400); // 400: it has come up already
    loading.shown = now;
    loading.drawing = false;
    return true;
}

//===========================================================================
//  The program that comes
//===========================================================================

static struct
{
    bool looked = false, pending = false;
    std::string mark;
    int x = 0, y = 0;
} coming;

bool I_HandoverPending()
{
    if (!coming.looked)
    {
        coming.looked = true;
        const int p = M_CheckParm("-handover");
        if (p && p + 3 < myargc)
        {
            coming.pending = true;
            coming.mark = myargv[p + 1];
            coming.x = atoi(myargv[p + 2]);
            coming.y = atoi(myargv[p + 3]);
        }
        coming.pending = coming.pending || M_CheckParm("-samewindow");
    }
    return coming.pending;
}

bool I_HandoverHidden()
{
    return I_HandoverPending() && !coming.mark.empty();
}

void I_HandoverPlace(SDL_Window *window)
{
    if (I_HandoverHidden())
        SDL_SetWindowPosition(window, coming.x, coming.y);
}

bool I_HandoverFrame()
{
    static int frames = 0;
    if (!I_HandoverPending())
        return false;
    switch (++frames)
    {
        case 1: return true;
        case 4:
            if (SDL_Window *w = I_HandoverHidden() ? I_TheWindow() : NULL)
            {
                SDL_ShowWindow(w);
                SDL_RaiseWindow(w);
                SDL_SyncWindow(w);
            }
            break;
        case 8: // it has been drawn some times since
            coming.pending = false;
            if (FILE *f = coming.mark.empty() ? NULL : fopen(coming.mark.c_str(), "w"))
                fclose(f);
            break;
        default: break;
    }
    return false;
}

#ifndef _WIN32
static pid_t awaited = 0;
static void PassOn(int sig)
{
    kill(awaited, sig);
}
#endif

int I_HandoverWait(int argc, char **argv)
{
    if (argc != 3 || strcmp(argv[1], "-waitfor"))
        return -1;
#ifndef _WIN32
    awaited = pid_t(atoi(argv[2]));
    if (awaited <= 0)
        return 1;
    signal(SIGINT, SIG_IGN); // a terminal sends it to both
    signal(SIGTERM, PassOn);
    signal(SIGHUP, PassOn);
    int status = 0;
    while (waitpid(awaited, &status, 0) < 0)
        if (errno != EINTR)
            return 0;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
#else
    return 0;
#endif
}
