// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: d_main.cpp 1108 2014-05-17 16:57:46Z smite-meister $
//
// Copyright (C) 1993-1996 by id Software, Inc.
// Copyright (C) 1998-2008 by DooM Legacy Team.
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
/// \brief Startup and initialization (D_DoomMain),
/// game loop (D_DoomLoop), event system.

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "m_random.h"
#include "p_fab.h"
#include "headless.h"
#include "n_interface.h"
#include "frame_dump.h"
#include "m_statedump.h"
#include <sys/stat.h>
#include <unistd.h>

#include <SDL3/SDL.h>

#include "chex.h"
#include "compat.h"
#include "command.h"
#include "cvars.h"
#include "console.h"

#include "d_event.h"
#include "doomdef.h"
#include "interp.h"
#include "g_game.h"
#include "chat.h"
#include "g_input.h"

#include "i_sound.h"
#include "i_picker.h"
#include "i_system.h"
#include "i_handover.h"
#include "i_video.h"
#include <fstream>
#include "screen.h"

#include "game_list.h"
#include "m_argv.h"
#include "m_menu.h"
#include "menu/menudef.h"
#include "m_misc.h" // configfile

#include "s_sound.h"
#include "sounds.h"
#include "z_ascache.h"
#include "r_data.h"

#include "g_actor.h"
#include "g_player.h"
#include "g_pawn.h"

#include "interfaces/i_game_backend.h"

#include "doomdata.h"

#include "w_wad.h"
#include "z_zone.h"
#include "m_fixed.h"

void GenerateTables();
void SV_Init();
void NetWait_ParseCommandLine();
void CL_Init();
void PrepareGameData();

#ifndef SVN_REV
#define SVN_REV "none"
#endif

// Version number: major.minor.revision
const int LEGACY_VERSION = 200; // major*100 + minor
const int LEGACY_REVISION = 0;  // for bugfix releases, should not affect compatibility
const char LEGACY_VERSIONSTRING[] = "alpha8 (rev " SVN_REV ")";
char LEGACY_VERSION_BANNER[80];

// Name of local directory for config files and savegames
#ifdef LINUX
#define DEFAULTDIR "/.legacy"
#elif defined(__MACOS__) || defined(__APPLE_CC__)
#define DEFAULTDIR "/Library/Application Support/DooMLegacy"
#else
#define DEFAULTDIR "/legacy"
#endif

// the file where all game vars and settings are saved
#define CONFIGFILENAME "config.cfg"

bool devparm = false;    // started game with -devparm
bool singletics = false; // timedemo

// "Mission packs". Used only during startup.
enum gamemission_t
{
    gmi_shareware, // DOOM 1 shareware (E1M9)
    gmi_doom1,     // registered (E3M27)
    gmi_ultimate,  // retail (Ultimate DOOM) (E4M36)
    gmi_doom2,     // DOOM 2, default
    gmi_tnt,       // TNT Evilution mission pack
    gmi_plut,      // Plutonia Experiment pack
    gmi_heretic,
    gmi_hexen,
    gmi_chex1 // Chex Quest (1x GM_chexquest1), a Doom 1 based game
};

static gamemission_t mission = gmi_doom2;

/// 1x A_Bosstype_Death uses the old rules in shareware and registered Doom.
bool D_OldDoomBossRules()
{
    return mission == gmi_shareware || mission == gmi_doom1;
}

/// 1x GM_chexquest1: the iwad is Chex Quest. Doom 1 rules, with other texts, a few monster and
/// item changes and no Doom pictures.
bool D_IsChexQuest()
{
    return mission == gmi_chex1;
}

// Which BEX story/map-name set to apply. 0 = Doom 1 (E*TEXT, HUSTR_E*),
// 1 = Doom 2 (C*TEXT, HUSTR_n), 2 = TNT (T*TEXT, THUSTR_*), 3 = Plutonia.
int D_BexStoryGroup()
{
    switch (mission)
    {
        case gmi_tnt: return 2;
        case gmi_plut: return 3;
        case gmi_doom2: return 1;
        default: return 0;
    }
}

static bool modified_game = false;

/// 1x modifiedgame: PWADs were loaded.
bool D_ModifiedGame()
{
    return modified_game;
}

// Autoload functionality
#define MAX_AUTOLOAD_FILES 32
static char *autoload_files[MAX_AUTOLOAD_FILES];
static int num_autoload_files = 0;
static bool autoload_frozen = false; // true once file cache is built; ignores further autoload cmds

// Add a file to the autoload list (called from sv_cmds.cpp via extern declaration)
void D_AddAutoloadFile(const char *file)
{
    if (autoload_frozen)
    {
        CONS_Printf("autoload: '%s' ignored (file cache already built)\n", file);
        return;
    }

    if (num_autoload_files >= MAX_AUTOLOAD_FILES)
    {
        CONS_Printf("Too many autoload files (max %d)\n", MAX_AUTOLOAD_FILES);
        return;
    }

    char *newfile = (char *)malloc(strlen(file) + 1);
    strcpy(newfile, file);
    autoload_files[num_autoload_files++] = newfile;
}

// Resolve path variables like $PROGDIR
static char *D_ResolveAutoloadPath(const char *path)
{
    static char resolved_path[1024];

    if (path[0] == '$')
    {
        if (!strncmp(path, "$PROGDIR", 8))
        {
            // Get the directory where the executable is located
            const char *basepath = SDL_GetBasePath(); // SDL keeps it
            snprintf(resolved_path, sizeof(resolved_path), "%s%s",
                     basepath ? basepath : "", path + 8);
            return resolved_path;
        }
        // Add other path variables here if needed
    }

    // No variable to resolve, return as-is
    return (char *)path;
}

// Helper function: start a new game
void BeginGame(int episode, int skill, bool public_server)
{
    if (public_server)
        COM.AppendText(va("newgame %s server %d %d\n", game.mapinfo_lump.c_str(), episode, skill));
    else
        COM.AppendText(va("newgame %s local %d %d\n", game.mapinfo_lump.c_str(), episode, skill));
}

//======================================================================
// EVENT HANDLING
//
// Events are asynchronous inputs generally generated by the game user.
// Events can be discarded if no responder claims them
// referenced from i_system.c for I_GetKey()
//======================================================================

event_t events[MAXEVENTS];
int eventhead = 0;
int eventtail = 0;

// FPS limiter CVar
static CV_PossibleValue_t fpslimit_cons_t[] = {
    {0,"Uncapped"},{35,"35"},{40,"40"},{45,"45"},{60,"60"},{90,"90"},{120,"120"},{144,"144"},{240,"240"},{0,NULL}
};
consvar_t cv_fpslimit = {"fpslimit","0", CV_SAVE, fpslimit_cons_t, NULL};

bool shiftdown = false, altdown = false;

//
// Called by the I/O functions when input is detected
//
void D_PostEvent(const event_t *ev)
{
    events[eventhead] = *ev;
    eventhead = (eventhead + 1) & (MAXEVENTS - 1);
}

//
// Send all the events of the given timestamp down the responder chain
//
void D_ProcessEvents()
{
    for (; eventtail != eventhead; eventtail = (eventtail + 1) & (MAXEVENTS - 1))
    {
        event_t *ev = &events[eventtail];

        if (game.dedicated)
            con.Responder(ev); // dedicated server only has a console interface
        else
        {
            // whoever writes to the others writes, whatever the keys do otherwise
            if (chat::Responder(ev))
                continue;
            // Console toggle key always wins — even over open menus.
            // Exception: KEY_BACKSPACE is bound as a fallback toggle for non-US keyboards,
            // but when the console is already active it must reach the text-editing handler.
            if (ev->type == ev_keydown)
            {
                int key = ev->data1;
                if (key == commoncontrols[gk_console][0] || key == commoncontrols[gk_console][1])
                {
                    if (con.IsOpen() && key == KEY_BACKSPACE)
                        ; // fall through — let con.Responder handle it as a delete
                    else
                    {
                        con.Toggle();
                        continue;
                    }
                }
            }
            // Menu input
            if (Menu::Responder(ev))
                continue; // menu ate the event
            // console input
            if (con.Responder(ev))
                continue; // ate the event
            game.Responder(ev);
        }
    }
}

// =========================================================================
//   D_DoomLoop
// =========================================================================

void D_DoomLoop()
{
    // timekeeping for the game
    tic_t rendertimeout = 0;     // next time the screen MUST be updated
    tic_t rendertic = 0;         // last rendered gametic
    tic_t oldtics = I_GetTics(); // current time

    // main game loop
    while (1)
    {
        // One tic, one presented frame, no sleep. Only when -framedump is set.
        if (FrameDump_Active())
        {
            game.TryRunTics(1);
            if (!game.dedicated)
                game.Display();
            continue;
        }

        // How much time has elapsed?
        tic_t now = I_GetTics();
        tic_t elapsed = now - oldtics;
        oldtics = now;

        // The virtual clock moves on at every look at it, also the network code's: still one tic
        // at a time, or bots and players would get one command for several tics
        if (elapsed > 1 && I_VirtualClock())
            elapsed = 1;

        // With smooth motion a level is drawn between tics as well, as often as the frame limit lets it
        const bool between = Interp_Active() && game.state == GameInfo::GS_LEVEL;

        // give time to the OS
        if (elapsed == 0 && !between)
        {
            I_Sleep(1);
            // a server's tics come when they are due, not on this machine's own beat
            if (!game.net || !game.net->CL_RunDue() || headless::Active())
                continue;
        }

#ifdef HW3SOUND
        HW3S_BeginFrameUpdate();
#endif

        // A headless client has nothing to wait on and would flood the server with input
        // (one in a netgame has a real clock, and its input goes out once a tic)
        if (headless::Active() && !game.server && !(game.net && game.net->server_con))
            I_Sleep(1000 / TICRATE);

        // run tickers, advance game state
        if (elapsed)
            game.TryRunTics(elapsed);
        else if (!game.net || !game.net->CL_RunDue())
            I_Sleep(1); // do not take a whole core when nothing limits the frame rate

        if (!game.dedicated && !headless::Active())
        {
            if (singletics || game.tic > rendertic)
            {
                // render if gametics have passed since last rendering
                rendertic = game.tic;
                rendertimeout = now + TICRATE / 17;

                // Update listener (player) position for 3D audio
                if (ViewPlayers.size() > 0 && ViewPlayers[0]->pawn)
                {
                    PlayerPawn *p = ViewPlayers[0]->pawn;
                    // Position (fixed-point to float conversion using Float() method)
                    float px = p->pos.x.Float();
                    float py = p->pos.y.Float();
                    float pz = p->pos.z.Float();
                    // Velocity (for Doppler effect)
                    float vx = p->vel.x.Float();
                    float vy = p->vel.y.Float();
                    float vz = p->vel.z.Float();
                    // Forward direction (facing)
                    float fx = 0, fy = 0, fz = -1; // Simplified - would need actual yaw/pitch
                    float ux = 0, uy = 1, uz = 0;  // Up direction

                    I_SetListenerPosition(px, py, pz, vx, vy, vz, fx, fy, fz, ux, uy, uz);
                }

                // move positional sounds, adjust volumes
                S.UpdateSounds();
                // Update display, next frame, with current state.
                game.Display();
            }
            else if (between)
                game.Display();
            else if (rendertimeout < now)
            {
                // otherwise render if enough real time has elapsed since last rendering
                // in case the server hang or netsplit
                game.Display();
            }
            if (I_HandoverFrame() && game.state == GameInfo::GS_INTRO)
                Menu::Open(); // where the player was
        }

        // Process async resource loading completions (single call per frame)
        if (cv_async_loading.value)
            AsyncCache_ProcessCompletions();

        // check for media change, loop music..
        I_UpdateCD();

#ifdef HW3SOUND
        HW3S_EndFrameUpdate();
#endif

        // FPS limiter: sleep remainder of the frame budget if a cap is set
        if (cv_fpslimit.value > 0)
        {
            // Count from when this frame was due, not from when it came: 45 and 90 are not whole
            // milliseconds, and a sleep that takes a little too long must not add up.
            static Uint64 due = 0;
            const Uint64 now_ns = SDL_GetTicksNS();
            due += SDL_NS_PER_SECOND / cv_fpslimit.value;
            if (due > now_ns + SDL_NS_PER_SECOND / cv_fpslimit.value || due < now_ns)
                due = now_ns; // too late, or the limit has changed
            else
                SDL_DelayNS(due - now_ns);
        }
    }
}

//
// D_AddFile
//
static char *startupwadfiles[MAX_WADFILES];

static void D_AddFile(const char *file)
{
    static int i = 0;

    CONS_Printf(" D_AddFile: queuing '%s'\n", file);

    if (i >= MAX_WADFILES)
        return;

    char *newfile = (char *)malloc(strlen(file) + 1);
    strcpy(newfile, file);

    startupwadfiles[i++] = newfile;
}

// ==========================================================================
// Identify the Doom version, and IWAD file to use.
// Sets 'game.mode' to determine whether registered/commmercial features are
// available (notable loading PWAD files).
// ==========================================================================

// Decide between Doom or Ultimate Doom, use size to detect which one
static gamemission_t D_GetDoomType(const char *wadname)
{
    struct stat sbuf;
    // Fab: and if I patch my main wad and the size gets
    // bigger ? uh?
    // BP: main wad MUST not be patched !
    stat(wadname, &sbuf);
    if (sbuf.st_size < 12408292)
        return gmi_doom1;
    else
        return gmi_ultimate; // Ultimate
}

// 1x GDESC_chex1: the identifying lumps of Chex Quest, a Chex picture and a Chex monster sprite
static bool D_WadHasLumps(const char *path, const char *a, const char *b)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;

    bool foundA = false, foundB = false;
    int hdr[3]; // magic, number of lumps, directory offset
    if (fread(hdr, 4, 3, f) == 3 && hdr[1] > 0 && hdr[1] < 100000 && !fseek(f, hdr[2], SEEK_SET))
    {
        for (int i = 0; i < hdr[1]; i++)
        {
            char e[16];
            if (fread(e, 1, 16, f) != 16)
                break;
            foundA |= !strncasecmp(e + 8, a, 8) && strlen(a) <= 8;
            foundB |= !strncasecmp(e + 8, b, 8) && strlen(b) <= 8;
        }
    }
    fclose(f);
    return foundA && foundB;
}

static string D_LegacyHome();

/// The classic menus cannot change the game, so with them it is asked for before each start.  The
/// modern ones ask once, with the title pictures ("Which game?"), and have Change game.
static bool D_AskFirst()
{
#ifdef HAVE_TTF
    if (M_CheckParm("-pickkeys"))
        return true;
    for (int i = 1; i + 1 < myargc; i++)
        if (!strcasecmp(myargv[i], "+menustyle"))
            return !strcasecmp(myargv[i + 1], "Classic");
    std::ifstream config(configfile);
    for (string name, value; config >> name && std::getline(config, value);)
        if (name == "menustyle")
            return value.find("Classic") != string::npos;
    return false;
#else
    return true;
#endif
}

/// More than one game and nobody said which: ask.  Remembers the answer for the next time.
/// Returns -1 to quit.
static int D_ChooseGame(const std::vector<PickerGame> &games)
{
    if (games.size() < 2 || game.dedicated || M_CheckParm("-headless") || FrameDump_Active())
        return 0;
    const char *driver = getenv("SDL_VIDEODRIVER");
    if (!driver)
        driver = getenv("SDL_VIDEO_DRIVER");
    if (driver && (!strcmp(driver, "dummy") || !strcmp(driver, "offscreen")) && !M_CheckParm("-pickkeys"))
        return 0; // nobody to ask

    const string memory = D_LegacyHome() + "/lastgame.cfg";
    string last;
    std::ifstream(memory) >> last;
    int current = 0;
    for (size_t i = 0; i < games.size(); i++)
        if (!strcasecmp(games[i].file.c_str(), last.c_str()))
            current = i;

    const int chosen = I_PickGame(games, current);
    if (chosen >= 0)
        std::ofstream(memory) << games[chosen].file << "\n";
    return chosen;
}

// identifies the iwad used.  False to quit.
static bool D_IdentifyVersion()
{
    // Specify the name of an IWAD file to use.
    // Internally the game makes no difference between IWADs and PWADs.
    // Non-free files are just not offered for upload in network games.
    // The -iwad parameter just means that we MUST have this wad file
    // in order to continue. It is also loaded right after legacy.wad.

#define NUM_IWADS 14
    struct
    {
        const char *wadname;
        gamemode_t mode;
        gamemission_t mission;
        const char *name;
    } iwads[NUM_IWADS] = {
        // order of preference
        {"doom2.wad", gm_doom2, gmi_doom2, "Doom II"},
        {"doomu.wad", gm_doom1, gmi_ultimate, "The Ultimate Doom"},
        {"doom.wad", gm_doom1, gmi_doom1, "Doom"},
        {"heretic.wad", gm_heretic, gmi_heretic, "Heretic"},
        {"hexen.wad", gm_hexen, gmi_hexen, "Hexen"},
        {"tnt.wad", gm_doom2, gmi_tnt, "TNT: Evilution"},
        {"plutonia.wad", gm_doom2, gmi_plut, "Plutonia Experiment"},
        {"doom1.wad", gm_doom1, gmi_shareware, "Doom Shareware"},
        {"heretic1.wad", gm_heretic, gmi_heretic, "Heretic Shareware"},
        {"chex1.wad", gm_doom1, gmi_chex1, "Chex Quest"},
        {"chex.wad", gm_doom1, gmi_chex1, "Chex Quest"},
        {"chex3.wad", gm_doom1, gmi_chex1, "Chex Quest 3"},
        {"freedoom2.wad", gm_doom2, gmi_doom2, "Freedoom: Phase 2"},
        {"freedoom1.wad", gm_doom1, gmi_ultimate, "Freedoom: Phase 1"},
    };

    // default
    game.mode = gm_doom2;
    mission = gmi_doom2;

    std::string found_path;
    if (M_CheckParm("-iwad"))
    {
        const char *s = M_GetNextParm();

        // First try the path as specified
        if (const char *there = fc.Access(s))
            found_path = there;
        else if (const char *basepath = SDL_GetBasePath()) // relative to the executable; SDL keeps it
        {
            const std::string beside = std::string(basepath) + "/" + s;
            if (fc.Access(beside.c_str()))
                found_path = beside;
        }

        if (found_path.empty())
            I_Error("IWAD %s not found!\n", s);
    }
    // TODO perhaps we should not try to find a wadfile here, rather
    // start the game without any preloaded wadfiles other than legacy.wad
    else
    {
        if (!D_AskFirst())
            found_path = GameList_Chosen();
        std::vector<PickerGame> games;
        std::vector<string> paths;
        for (int i = 0; i < NUM_IWADS && found_path.empty(); i++)
        {
            const string path = fc.FindAnyCase(iwads[i].wadname);
            if (path.empty())
                continue;
            const bool ultimate = iwads[i].mission == gmi_doom1 && D_GetDoomType(path.c_str()) == gmi_ultimate;
            games.push_back(PickerGame{ultimate ? "The Ultimate Doom" : iwads[i].name, iwads[i].wadname});
            paths.push_back(path);
        }
        if (!games.empty())
        {
            const int n = D_AskFirst() ? D_ChooseGame(games) : 0;
            if (n < 0)
                return false;
            found_path = paths[n];
        }
        if (found_path.empty())
            found_path = GameList_First(); // in Steam, say

        if (found_path.empty())
        {
            I_Error("Main IWAD file not found.\n"
                    "You need either doom.wad, doom1.wad, doomu.wad, doom2.wad,\n"
                    "tnt.wad, plutonia.wad, heretic.wad, heretic1.wad, hexen.wad, chex.wad,\n"
                    "chex3.wad, freedoom1.wad or freedoom2.wad.\n"
                    "Put it in the same folder as the game.\n");
        }
    }

    D_AddFile(found_path.c_str());
    GameList_Running(found_path);

    // try to find implied gamemode from the start of the filename only
    const char *s = FIL_StripPath(found_path.c_str());
    for (int i = 0; i < NUM_IWADS; i++)
        if (!strcasecmp(s, iwads[i].wadname))
        {
            game.mode = iwads[i].mode;
            mission = iwads[i].mission;
            break;
        }

    // another file name, but it is Chex Quest
    if (mission == gmi_doom2 && D_WadHasLumps(found_path.c_str(), "W94_1", "POSSH0M0"))
    {
        game.mode = gm_doom1;
        mission = gmi_chex1;
    }

    // Ultimate doom or not?
    if (mission == gmi_doom1)
        mission = D_GetDoomType(found_path.c_str());

    // should we enable inventory?
    game.inventory = (game.mode >= gm_heretic);
    return true;
}

// ========================================================================
// Just print the nice red titlebar like the original DOOM2 for DOS.
// ========================================================================
#ifdef PC_DOS
void D_Titlebar(char *title1, char *title2)
{
    // DOOM LEGACY banner
    clrscr();
    textattr((BLUE << 4) + WHITE);
    clreol();
    cputs(title1);

    // standard doom/doom2 banner
    textattr((RED << 4) + WHITE);
    clreol();
    gotoxy((80 - strlen(title2)) / 2, 2);
    cputs(title2);
    normvideo();
    gotoxy(1, 3);
}
#endif

//
//  Center the title string, then add the date and time of compilation.
//
static const char *D_MakeTitleString(const char *s)
{
    static char banner[81];
    memset(banner, ' ', sizeof(banner));

    int i;

    for (i = (80 - strlen(s)) / 2; *s;)
        banner[i++] = *s++;

    const char *u = __DATE__;
    for (i = 0; i < 11; i++)
        banner[i + 1] = u[i];

    u = __TIME__;
    for (i = 0; i < 8; i++)
        banner[i + 71] = u[i];

    banner[80] = '\0';
    return banner;
}

static void D_CheckWadVersion()
{
    // check version of legacy.wad using version lump
    int wadversion = 0;
    int lump = fc.FindNumForName("VERSION", true);
    if (lump != -1)
    {
        char s[128];
        int l = fc.ReadLumpHeader(lump, s, 127);
        s[l] = '\0';
        if (sscanf(s, "Doom Legacy WAD v%d.%d.%*d", &l, &wadversion) == 2)
            wadversion += l * 100;
    }

    if (wadversion != LEGACY_VERSION)
        I_Error("Your legacy.wad file is version %d.%d, you need version %d.%d\n"
                "Use the legacy.wad coming from the same zip file as this executable\n"
                "\n"
                "Use -noversioncheck to remove this check,\n"
                "but this can cause Legacy to crash\n",
                wadversion / 100,
                wadversion % 100,
                LEGACY_VERSION / 100,
                LEGACY_VERSION % 100);
}

/// The user's own folder for config files, saves and logs.
static string D_LegacyHome()
{
    char *userhome;

    if (M_CheckParm("-home") && M_IsNextParm())
        userhome = M_GetNextParm();
    else
        userhome = getenv("HOME");

#ifdef LINUX // user home directory
    if (!userhome)
        I_Error("Please set $HOME to your home directory\n");
#endif

    if (!userhome)
        return ".";

    // use user specific config files and saves
    const string home = string(userhome) + DEFAULTDIR;
    I_mkdir(home.c_str(), S_IRWXU);
    return home;
}

/// Send what the game prints to a file in its own folder, or where it was started if that fails.
/// The tests want it where they started the game: LEGACY_LOGDIR.
static void D_LogTo(FILE *stream, const char *name)
{
    const char *dir = getenv("LEGACY_LOGDIR");
    const string best = (dir ? string(dir) : D_LegacyHome()) + "/" + name;
    const char *file = best.c_str();
    if (FILE *f = fopen(file, "w"))
        fclose(f);
    else
        file = name;
    if (freopen(file, "w", stream) == NULL)
        CONS_Printf("freopen didnt work\n");
}

// set up correct paths to wads, configfiles and saves
void D_SetPaths()
{
    const char *wadpath = getenv("DOOMWADDIR");
    if (!wadpath)
        wadpath = I_GetWadPath();

    // store the wad path
    fc.SetPath(wadpath);

    const string legacyhome = D_LegacyHome();

    I_LoadRendererChoice((legacyhome + "/renderer.cfg").c_str());

    // check for a custom config file
    if (M_CheckParm("-config") && M_IsNextParm())
    {
        strcpy(configfile, M_GetNextParm());
        CONS_Printf("Using config file '%s'\n", configfile);
    }
    else
    {
        // little hack to allow a different config file for opengl
        // may be a problem if opengl cannot really be started
        const string soft = legacyhome + "/" CONFIGFILENAME, gl = legacyhome + "/gl" CONFIGFILENAME;
        const string &mine = I_WantOpenGL() ? gl : soft, &other = I_WantOpenGL() ? soft : gl;
        strcpy(configfile, mine.c_str());

        // The first time with this renderer, and not by a switch (chosen in the menu, or a Steam
        // Deck): somebody who has played with the other one keeps their settings
        if (!M_CheckParm("-opengl") && !M_CheckParm("-software") && !M_CheckParm("-headless") && !std::ifstream(mine))
        {
            std::ifstream from(other, std::ios::binary);
            if (from)
                std::ofstream(mine, std::ios::binary) << from.rdbuf();
        }
    }

    // where the saved games are is known with the game: GameList_Running
    GameList_Init(legacyhome);
}

//
// D_DoomMain
//
/// 1x d_main.c:3366-3440: the switches that set game cvars.  They affect only the game started at the
/// command line (the cvars are NETVARs, so a server sends them to its clients).
static void D_ApplyGameSwitches()
{
    if (M_CheckParm("-nomonsters"))
        cv_nomonsters.Set(1);
    if (M_CheckParm("-respawn"))
        cv_respawnmonsters.Set(1);
    if (M_CheckParm("-coopmonsters"))
        cv_monbehavior.Set(1);
    if (M_CheckParm("-infight"))
        cv_monbehavior.Set(2);
    if (M_CheckParm("-teamplay"))
        cv_teamplay.Set(1);
    if (M_CheckParm("-teamskin"))
        cv_teamplay.Set(2);
    // setting deathmatch also sets itemrespawn
    if (M_CheckParm("-altdeath"))
        cv_deathmatch.Set(2);
    else if (M_CheckParm("-deathmatch"))
        cv_deathmatch.Set(1);
    if (M_CheckParm("-fast"))
        cv_fastmonsters.Set(1);

    if (M_CheckParm("-timer"))
    {
        if (M_IsNextParm())
            cv_timelimit.Set(M_GetNextParm());
        else
            CONS_Printf("Switch  -timer <minutes>\n");
    }
    if (M_CheckParm("-avg")) // "Austin Virtual Gaming": 20 minute games
        cv_timelimit.Set(20);

    // not meant to be saved in the config, still supported at the command line
    if (M_CheckParm("-turbo"))
    {
        if (M_IsNextParm())
            COM.AppendText(va("turbo %s\n", M_GetNextParm()));
        else
            CONS_Printf("Switch  -turbo <10-255>\n");
    }

    if (M_CheckParm("-window")) // 1x d_main.c:3228: do not use fullscreen
        cv_fullscreen.Set(0);
    if (M_CheckParm("-nomouse"))
        cv_usemouse[0].Set(0);

    // 1x switches that belong to other platforms or to features 2x does not have: accepted, with a note
    static const char *const ignored[] = {"-predicting", "-nodinput", "-sounddriver", "-ds3d",    "-winmidi",
                                          "-winvoodoo",  "-doomatic", "-gettickcount", "-cdrom",  "-cddev",
                                          "-display",    "-statcopy", "-native",     "-highcolor", "-truecolor",
                                          "-bpp",        "-screendeg", "-left",      "-right",    "-lang",
                                          "-game",       "-devgame",  "-wart",       "-v",        "-v2"};
    for (const char *sw : ignored)
        if (M_CheckParm(sw))
            CONS_Printf("The 1x switch %s is not used by this version.\n", sw);
}


bool D_DoomMain()
{
    sprintf(LEGACY_VERSION_BANNER,
            "Doom Legacy %d.%d.%d %s",
            LEGACY_VERSION / 100,
            LEGACY_VERSION % 100,
            LEGACY_REVISION,
            LEGACY_VERSIONSTRING);

    // 1x d_main.c:2942: DSDA-isms for DEH
    if (M_CheckParm("-dsda"))
        compat::AddDetect(compat::Get(), compat::DET_DSDA);

    if (M_CheckParm("--version"))
    {
        printf("%s\n", D_MakeTitleString(LEGACY_VERSION_BANNER));
        return false;
    }

    // TODO: Better commandline help
    if (M_CheckParm("--help") || M_CheckParm("-h"))
    {
        printf("%s\n", D_MakeTitleString(LEGACY_VERSION_BANNER));
        printf("Usage: legacy [-opengl] [-newui] [-iwad xxx.wad] [-file pwad.wad stuff.zip ...] "
               "[-warp <map>] [-skill <1-5>]\n");
        printf("  -framedump file -frametic N   write one software PPM at map tic N and quit\n");
        return false;
    }

    SD_Init();

    // we need to check for dedicated before initialization of some subsystems
    game.dedicated = M_CheckParm("-dedicated");

    // keep error messages until the final flush(stderr)
    // if (setvbuf(stderr,NULL,_IOFBF,1000)) CONS_Printf("setvbuf didnt work\n");
    if (!game.dedicated)
    {
        // FIXME: these files should be placed in ~/Library/Logs/ as Legacy_%s.log
#ifndef __APPLE_CC__
        // Enable log files for debugging
        I_KeepConsole(); // for I_Error
        D_LogTo(stdout, "stdout.txt");
        D_LogTo(stderr, "stderr.txt");
#endif
    }

    setbuf(stdout, NULL); // non-buffered output

    // start console output by the banner line
    CONS_Printf("%s\n", D_MakeTitleString(LEGACY_VERSION_BANNER));

    // get parameters from a response file (eg: legacy @parms.txt)
    // adds parameters found within file to myargc, myargv.
    M_FindResponseFile();

    Menu::SetNewUI(M_CheckParm("-newui"));

    // set up correct paths to wads, configfiles and saves
    D_SetPaths();

    // Started from somewhere else (a menu entry, Steam), the files are still found beside the
    // AppImage, which holds the program, and beside the program itself.
    if (const char *appimage = getenv("APPIMAGE"))
    {
        const std::string whole(appimage);
        const size_t slash = whole.find_last_of('/');
        if (slash != std::string::npos)
            fc.AddSearchPath(whole.substr(0, slash).c_str());
    }
    if (const char *base = SDL_GetBasePath())
        fc.AddSearchPath(base);

    // external Legacy data file (load it before iwad!)
    // Make it optional - if it doesn't exist, continue without it
    if (fc.Access("legacy.wad"))
        D_AddFile("legacy.wad");
    if (fc.Access("legacy_ui.pk3"))
        D_AddFile("legacy_ui.pk3");

    // identify the main IWAD file to use (if any),
    // set game.mode, mission accordingly
    if (!D_IdentifyVersion())
        return false;

    // Early config loading for autoload support
    //------------------------------------- CONFIG.CFG (after IWAD identification)
    // We need to load config after IWAD but before file cache init
    {
        // command buffer (needed for config loading)
        COM.Init();

        // system-specific stuff (needed for some config vars)
        I_SysInit();

        // generate a couple of lookup tables (needed before SV_Init)
        GenerateTables();

        // Server init (registers autoload command; R_ServerInit moved to after file cache)
        SV_Init();

        // NOTE: CL_Init is intentionally NOT called here.
        // CL_Init calls vid.Startup/R_Init/con.Init which all require the file cache.
        // It is called after fc.InitMultipleFiles below.

        // Load config early to collect autoload entries.
        // Client CVARs (video, input, etc.) are not yet registered, so
        // we suppress "Unknown command" errors during this early load.
        COM_SetSuppressUnknownCommands(true);
        M_FirstLoadConfig(true);
        COM_SetSuppressUnknownCommands(false);
    }

    // game title
    const char *Titles[] = {//"No game mode chosen.",
                            "DOOM Shareware Startup",
                            "DOOM Registered Startup",
                            "The Ultimate DOOM Startup",
                            "DOOM 2: Hell on Earth",
                            "DOOM 2: TNT - Evilution",
                            "DOOM 2: Plutonia Experiment",
                            "Heretic: Shadow of the Serpent Riders",
                            "Hexen: Beyond Heretic",
                            "Chex(R) Quest"};

    const char *title = Titles[mission];

    // print out game title
    CONS_Printf("%s\n\n", title);

    // "developement parameter"
    devparm = M_CheckParm("-devparm");
    if (devparm)
    {
        dbg::Parse("all", NULL); // -devparm has always meant "show me everything"
        CONS_Printf("Development mode on.\n");
    }

    // -debug <list> or DL_DEBUG=<list>: debug messages of just those categories on the screen
    {
        std::string list, err;
        const char *env = getenv("DL_DEBUG");
        if (env)
            list = env;
        int dp = M_CheckParm("-debug");
        if (dp && dp + 1 < myargc && myargv[dp + 1][0] != '-' && myargv[dp + 1][0] != '+')
            list += std::string(",") + myargv[dp + 1];
        if (!list.empty() && !dbg::Parse(list.c_str(), &err))
            CONS_Printf("\2%s (see the 'debug' command for the list)\n", err.c_str());
    }

    // add any files specified on the command line with -file to the wad list
    // Support multiple -file flags: -file a.pk3 -file b.pk3
    CONS_Printf("Scanning %d argv for -file flags\n", myargc);
    for (int p = 1; p < myargc; p++)
    {
        CONS_Printf(" argv[%d] = '%s'\n", p, myargv[p]);
        if (!strcasecmp(myargv[p], "-file"))
        {
            for (p++; p < myargc && myargv[p][0] != '-' && myargv[p][0] != '+'; p++)
            {
                D_AddFile(myargv[p]);
                if (strcasecmp(FIL_StripPath(myargv[p]), "legacy.wad")) // the engine data is no PWAD
                    modified_game = true;
            }
            p--; // outer loop will increment again
        }
    }

    // 1x d_main.c:2910: -dehacked / -deh <files> load DeHackEd patches (the file cache recognizes them)
    for (int p = 1; p < myargc; p++)
    {
        if (!strcasecmp(myargv[p], "-deh") || !strcasecmp(myargv[p], "-dehacked"))
        {
            for (p++; p < myargc && myargv[p][0] != '-' && myargv[p][0] != '+'; p++)
                D_AddFile(myargv[p]);
            p--;
        }
    }

    // Load autoload files into startup list (before file cache initialization)
    for (int i = 0; i < num_autoload_files; i++)
    {
        char *resolved_path = D_ResolveAutoloadPath(autoload_files[i]);
        CONS_Printf("Autoloading %s\n", resolved_path);
        D_AddFile(resolved_path);
        modified_game = true;
        free(autoload_files[i]);
    }
    num_autoload_files = 0;
    // Note: autoload_frozen is set to true AFTER CL_Init() in the
    // "continue subsystem initializations" block, so that config.cfg
    // can be executed in M_FirstLoadConfig() after all CVARs are registered.

    //========================== continue subsystem initializations ==========================

    // memory management
    Z_Init();

    // Chex Quest changes its texts and monsters before the DeHackEd lumps are read
    if (D_IsChexQuest())
        Chex1_PatchEngine();

    // file cache
    if (!fc.InitMultipleFiles(startupwadfiles))
        I_Error("A WAD file was not found\n");

    // see that legacy.wad version matches program version (only if legacy.wad was loaded)
    if (!M_CheckParm("-noversioncheck") && !M_CheckParm("-nocheckwadversion") && fc.FindNumForName("VERSION", true) != -1)
        D_CheckWadVersion();

    // Initialize renderer data (textures, sprites) now that the file cache is ready.
    // R_ServerInit was removed from SV_Init because SV_Init is called early (before
    // the file cache) to register CVars for config loading.
    extern void R_ServerInit();
    R_ServerInit(); // R_InitSprites -> R_InitSkins (the S_SKIN loader in r_sprite.cpp)

    // Start async resource loader after file cache is ready
    AsyncCache_Init();

    // Now that the file cache is ready, initialize the client subsystems.
    // This was intentionally omitted from the early block above.
    if (!game.dedicated)
        CL_Init();

    // Freeze autoload list: we've collected autoload entries from config.cfg,
    // and any further autoload commands should be ignored.
    autoload_frozen = true;

    // Second config load: all CVars (including client CVars from CL_Init) are now
    // registered, so saved video/input/sound settings are properly applied.
    M_FirstLoadConfig(true);
    S.UpgradeSettings();
    if (!game.dedicated)
    {
        extern void OGL_UpgradeSettings();
        Interp_UpgradeSettings();
        OGL_UpgradeSettings(); // in software mode too: the menus show them
    }
    NetWait_ParseCommandLine(); // -server N wins over the saved wait_players

    // Convert old static game data structures into dynamic ones.
    // DEHACKED patches etc. must be applied before this.
    PrepareGameData();

    // 1x Translucency_OnChange: the translucent state ranges depend on the thing flags, which
    // DeHackEd may have changed.
    P_SetTranslucencies();

    if (!game.dedicated)
    {
        // set user default mode or mode set at cmdline
        vid.CheckDefaultMode();
    }

    // ------------- starting the game ----------------

    if (game.mode == gm_hexen)
        M_UseHexenRandomTable();

    const char *m;

    if (fc.FindNumForName("MAPINFO") >= 0)
        m = "MAPINFO";
    else
        switch (game.mode)
        {
            case gm_hexen:
                I_Error("No MAPINFO lump found!\n");
                break;
            case gm_heretic:
                m = "MI_HTIC";
                break;
            case gm_doom2:
                if (mission == gmi_tnt)
                    m = "MI_TNT";
                else if (mission == gmi_plut)
                    m = "MI_PLUT";
                else
                    m = "MI_DOOM2";
                break;
            default:
                m = "MI_DOOM1";
        }

    game.mapinfo_lump = m;

    // Parse MENUDEF lumps (mod-declared menus) now that all WADs are loaded.
    MenuDef_LoadAll();

    D_ApplyGameSwitches();

    bool public_server = game.dedicated || M_CheckParm("-server");
    bool autostart = public_server; // server starts automatically
    int episode = 1;
    skill_t sk = sk_medium;
    int warp_map = 0; // 0 means no warp specified

    // get skill / episode / warp (map number)

    int p = M_CheckParm("-skill");
    if (p && M_IsNextParm())
    {
        sk = skill_t(myargv[p + 1][0] - '1');
        autostart = true;
    }

    p = M_CheckParm("-episode");
    if (p && M_IsNextParm())
    {
        episode = myargv[p + 1][0] - '0';
        autostart = true;
    }

    // -warp <mapnumber>: skip directly to specified map, skipping menus
    p = M_CheckParm("-warp");
    if (p && M_IsNextParm())
    {
        // Warp directly to the specified map number
        warp_map = atoi(myargv[p + 1]);
        if (warp_map > 0)
        {
            autostart = true;
        }
    }

    // 1x d_main.c: -playdemo / -timedemo play a demo and quit, -record records the game started
    bool demo_given = false; // the demo replaces the title screen loop
    p = M_CheckParm("-playdemo");
    if (p && M_IsNextParm())
    {
        demo_given = true;
        singledemo = true; // quit after playing a demo from cmdline
        G_DeferedPlayDemo(myargv[p + 1]);
        autostart = false;
    }
    else if ((p = M_CheckParm("-timedemo")) && M_IsNextParm())
    {
        demo_given = true;
        singledemo = true;
        G_TimeDemo(myargv[p + 1]);
        autostart = false;
    }
    else if ((p = M_CheckParm("-record")) && M_IsNextParm())
        G_RecordDemo(myargv[p + 1]);

    // -splitscreen [players], two if not given.  Set here, once the graphics are loaded (the
    // screen layout changes with it) and before a -warp starts the level.
    if (M_CheckParm("-splitscreen"))
    {
        int players = M_IsNextParm() ? atoi(M_GetNextParm()) : 2;
        cv_splitscreen.Set(max(1, min(players, int(NUM_LOCALHUMANS))) - 1);
    }

    p = M_CheckParm("-loadgame");
    if (p && M_IsNextParm())
        COM.AppendText(va("load %d\n", atoi(myargv[p + 1])));
    else if (autostart)
    {
        if (warp_map > 0)
        {
            // Direct warp to specific map - bypass the newgame command.
            // A dedicated server or -server must still open the socket: SV_StartGame alone
            // left netgame clear, so the wait for players never ran and nobody could join.
            game.SV_SpawnServer(false);
            if (public_server)
                game.SV_SetServerState(true);
            game.SV_StartGame(sk, warp_map, 0);
        }
        else
        {
            BeginGame(episode, sk, public_server);
        }
        // a new game sets its rules back; the level is not loaded yet
        D_ApplyGameSwitches();
    }
    else if (!demo_given)
        game.StartIntro(); // start up intro loop

    GameList_AdoptSaves();

    // push all "+" parameter into the command buffer (they are not yet executed!)
    M_PushSpecialParameters();

    // user settings
    // a missing autoexec.cfg is normal, not worth a message
    if (FILE *af = fopen("autoexec.cfg", "rb"))
    {
        fclose(af);
        COM.AppendText("exec autoexec.cfg\n");
    }

    // execute all the waiting commands in the buffer
    COM.BufExecute();

    // end of loading screen: CONS_Printf() will no more call FinishUpdate()
    con.refresh = false;
    // Always close the startup full-screen console; the -warp/autostart path skips StartIntro()
    // which normally does this. Safe to call even when StartIntro() already closed it (idempotent).
    con.Toggle(true);
    vid.SetMode(); // change video mode if needed, recalculate...
    return true;
}

//====================================================================
// IGameBackend adapter - delegates to global game state and functions
//====================================================================

/// \brief Adapter that implements IGameBackend by delegating to global functions.
/// \details This allows production code to use IGameBackend pointers while
///         still accessing the real game state. In tests, MockGameBackend
///         can be injected instead.
class GameBackendAdapter : public IGameBackend {
public:
    void runGameLoop() override {
        D_DoomLoop();
    }

    void advanceTics(int elapsed) override {
        game.TryRunTics(elapsed);
    }

    void setGameState(int state) override {
        game.SetState(static_cast<GameInfo::gamestate_t>(state));
    }

    void startIntro() override {
        game.StartIntro();
    }

    void advanceIntro() override {
        game.AdvanceIntro();
    }

    void pauseGame(bool on) override {
        game.Pause(on);
    }

    void updateDisplay() override {
        game.Display();
    }

    void drawFrame() override {
        game.Drawer();
    }

    bool spawnServer(bool force_mapinfo) override {
        return game.SV_SpawnServer(force_mapinfo);
    }

    bool isPlaying() override {
        return game.Playing();
    }

    void quit() override {
        I_Quit();
    }
};

// Global adapter instance
static GameBackendAdapter s_gameBackendAdapter;

/// \brief Get the global IGameBackend instance.
/// \details Returns an adapter pointing to the global game functions.
///         Production code should use this instead of directly calling globals.
IGameBackend* GetGlobalGameBackend() {
    return &s_gameBackendAdapter;
}
