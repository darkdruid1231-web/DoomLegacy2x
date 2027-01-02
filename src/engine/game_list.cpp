// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief The games on this computer (game_list.h).

#include <algorithm>
#include <ctype.h>
#include <map>
#include <memory>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <SDL3/SDL.h>

#include "doomdef.h"
#include "game_list.h"

#include "g_game.h"
#include "headless.h"
#include "i_handover.h"
#include "i_system.h"
#include "modern.h"
#include "m_archive.h"
#include "m_argv.h"
#include "m_misc.h"
#include "w_wad.h"
#include "z_zone.h"

/// In the order in which they are tried when none was chosen (as it has always been).
static const struct
{
    const char *file, *id, *name;
} KNOWN[] = {
    {"doom2.wad", "doom2", "Doom II"},
    {"doomu.wad", "doom", "Doom"},
    {"doom.wad", "doom", "Doom"},
    {"heretic.wad", "heretic", "Heretic"},
    {"hexen.wad", "hexen", "Hexen"},
    {"tnt.wad", "tnt", "TNT: Evilution"},
    {"plutonia.wad", "plutonia", "Plutonia"},
    {"doom1.wad", "doom1", "Doom Shareware"},
    {"heretic1.wad", "heretic1", "Heretic Shareware"},
    {"chex1.wad", "chex", "Chex Quest"},
    {"chex.wad", "chex", "Chex Quest"},
    {"chex3.wad", "chex3", "Chex Quest 3"},
    {"freedoom2.wad", "freedoom2", "Freedoom: Phase 2"},
    {"freedoom1.wad", "freedoom1", "Freedoom: Phase 1"},
    {"strife1.wad", "strife", "Strife"},
};

static std::string home = ".", choice_file, old_saves, running_id, running_file;

//===========================================================================
//  Looking into an IWAD
//===========================================================================

namespace
{
struct Directory
{
    struct Lump
    {
        int at, size;
    };
    std::map<std::string, Lump> lumps;
    FILE *f = NULL;

    explicit Directory(const std::string &name)
    {
        f = fopen(name.c_str(), "rb");
        byte head[12];
        if (!f || fread(head, 1, 12, f) != 12 || (memcmp(head, "IWAD", 4) && memcmp(head, "PWAD", 4)))
            return;
        const int n = Int(head + 4), at = Int(head + 8);
        if (n <= 0 || n > 100000 || at < 0 || fseek(f, at, SEEK_SET))
            return;
        for (int i = 0; i < n; i++)
        {
            byte e[16];
            if (fread(e, 1, 16, f) != 16)
                break;
            std::string lump;
            for (int k = 8; k < 16 && e[k]; k++)
                lump += char(toupper(e[k]));
            lumps[lump] = Lump{Int(e), Int(e + 4)};
        }
    }
    ~Directory()
    {
        if (f)
            fclose(f);
    }
    Directory(const Directory &) = delete;
    Directory &operator=(const Directory &) = delete;

    static int Int(const byte *b)
    {
        return int(b[0] | b[1] << 8 | b[2] << 16 | unsigned(b[3]) << 24);
    }
    bool Has(const char *name) const
    {
        return lumps.count(name) != 0;
    }
    std::vector<byte> Read(const char *name)
    {
        std::vector<byte> r;
        auto i = lumps.find(name);
        if (i == lumps.end() || i->second.size <= 0 || i->second.size > (4 << 20) || fseek(f, i->second.at, SEEK_SET))
            return r;
        r.resize(i->second.size);
        if (fread(r.data(), 1, r.size(), f) != r.size())
            r.clear();
        return r;
    }
};
} // namespace

static std::string Lower(std::string s)
{
    for (char &c : s)
        c = char(tolower(byte(c)));
    return s;
}

static bool FileThere(const std::string &name)
{
    struct stat st;
    return !stat(name.c_str(), &st) && (st.st_mode & S_IFMT) == S_IFREG;
}

/// Which game that file is.  A name nobody knows is a game of its own.
static GameFile Identify(const std::string &file, const Directory &d)
{
    GameFile g;
    g.file = file;
    const std::string base = Lower(FIL_StripPath(file.c_str()));
    for (const auto &k : KNOWN)
        if (base == k.file)
        {
            g.id = k.id;
            g.name = k.name;
            break;
        }
    if (g.id.empty())
    {
        for (char c : base.substr(0, base.rfind('.')))
            g.id += isalnum(byte(c)) || c == '-' || c == '_' ? c : '_';
        if (g.id.empty())
            g.id = "other";
        g.name = g.id;
        if (d.Has("W94_1") && d.Has("POSSH0M0"))
            g.name = "Chex Quest";
    }
    if (d.Has("FREEDOOM")) // often under the name of the game it stands in for
    {
        g.id = d.Has("MAP01") ? "freedoom2" : "freedoom1";
        g.name = d.Has("MAP01") ? "Freedoom: Phase 2" : "Freedoom: Phase 1";
    }
    g.runs = g.id != "strife";

    int maps = 0, episodes = 0;
    for (int i = 1; i < 100; i++)
        maps += d.Has(va("MAP%02d", i));
    for (int e = 1; e < 10; e++)
        episodes += d.Has(va("E%dM1", e));
    if (g.id == "heretic")
        episodes = min(episodes, 5); // the sixth is three spare levels, and in no menu
    if (!g.runs)
        g.info = "Doom Legacy can't run it yet.";
    else if (g.id == "hexen")
        g.info = "3 classes";
    else if (maps)
        g.info = std::to_string(maps) + " levels";
    else if (episodes)
        g.info = std::to_string(episodes) + (episodes == 1 ? " episode" : " episodes");
    return g;
}

//===========================================================================
//  Finding them
//===========================================================================

static std::vector<std::string> Listing(const std::string &dir)
{
    std::vector<std::string> r;
    SDL_EnumerateDirectory(
        dir.c_str(),
        [](void *to, const char *, const char *name) {
            static_cast<std::vector<std::string> *>(to)->push_back(name);
            return SDL_ENUM_CONTINUE;
        },
        &r);
    std::sort(r.begin(), r.end());
    return r;
}

/// The folders games of Steam are in, on all its drives.
static std::vector<std::string> SteamFolders()
{
    std::vector<std::string> roots, r;
#ifdef _WIN32
    if (const char *p = getenv("ProgramFiles(x86)"))
        roots.push_back(std::string(p) + "/Steam");
#else
    if (const char *h = getenv("HOME"))
        for (const char *s : {"/.steam/steam", "/.local/share/Steam",
                              "/.var/app/com.valvesoftware.Steam/.local/share/Steam",
                              "/Library/Application Support/Steam"})
            roots.push_back(std::string(h) + s);
#endif
    for (size_t i = 0; i < roots.size() && i < 32; i++)
    {
        // "path"  "/run/media/deck/SD"
        if (FILE *f = fopen((roots[i] + "/steamapps/libraryfolders.vdf").c_str(), "r"))
        {
            char line[1024], path[1024];
            while (fgets(line, sizeof(line), f))
                if (sscanf(line, " \"path\" \"%1000[^\"]\"", path) == 1)
                {
                    std::string p;
                    for (const char *c = path; *c; c++)
                        if (*c != '\\' || c[1] != '\\') // written twice
                            p += *c;
                    if (std::find(roots.begin(), roots.end(), p) == roots.end())
                        roots.push_back(p);
                }
            fclose(f);
        }
        const std::string common = roots[i] + "/steamapps/common";
        for (const std::string &name : Listing(common))
        {
            const std::string low = Lower(name);
            for (const char *word : {"doom", "heretic", "hexen", "chex", "strife"})
                if (low.find(word) != std::string::npos)
                {
                    r.push_back(common + "/" + name);
                    break;
                }
        }
    }
    // the changed files of the BFG edition only if there are no others
    std::stable_partition(r.begin(), r.end(),
                          [](const std::string &s) { return Lower(s).find("bfg") == std::string::npos; });
    return r;
}

static void LookIn(const std::string &dir, int depth, std::vector<std::string> &found)
{
    const std::vector<std::string> names = Listing(dir);
    for (const auto &k : KNOWN)
        for (const std::string &n : names)
            if (Lower(n) == k.file && FileThere(dir + "/" + n))
                found.push_back(dir + "/" + n);
    if (depth > 0)
        for (const std::string &n : names)
            if (n.find('.') == std::string::npos)
                LookIn(dir + "/" + n, depth - 1, found);
}

const std::vector<GameFile> &GameList_Find()
{
    static std::vector<GameFile> r;
    static bool looked = false;
    if (looked)
        return r;
    looked = true;

    std::vector<std::string> files;
    // the order that has always been used comes first
    for (const auto &k : KNOWN)
        if (const char *f = fc.Access(k.file))
            files.push_back(f);
    for (const std::string &dir : fc.Paths())
        LookIn(dir, 0, files); // DOOM2.WAD in capitals
    LookIn(home, 0, files);
    for (const std::string &dir : SteamFolders())
        LookIn(dir, 3, files);

    for (const std::string &f : files)
    {
        const Directory d(f);
        if (d.lumps.empty())
            continue;
        const GameFile g = Identify(f, d);
        if (std::none_of(r.begin(), r.end(), [&](const GameFile &o) { return o.id == g.id; }))
            r.push_back(g);
    }
    // a part of a game that is there whole
    for (const auto &part : {std::make_pair("doom1", "doom"), std::make_pair("heretic1", "heretic")})
        if (std::any_of(r.begin(), r.end(), [&](const GameFile &g) { return g.id == part.second; }))
            r.erase(std::remove_if(r.begin(), r.end(),
                                   [&](const GameFile &g) { return g.id == part.first; }),
                    r.end());
    return r;
}

std::string GameList_First()
{
    for (const GameFile &g : GameList_Find())
        if (g.runs)
            return g.file;
    return "";
}

//===========================================================================
//  The one that was chosen, and its saved games
//===========================================================================

void GameList_Init(const std::string &h)
{
    home = h;
    choice_file = h + "/game.cfg";
    old_saves = h + "/savegame_";
}

std::string GameList_Chosen()
{
    char line[1024] = "";
    if (FILE *f = fopen(choice_file.c_str(), "r"))
    {
        if (!fgets(line, sizeof(line), f))
            line[0] = 0;
        fclose(f);
    }
    line[strcspn(line, "\r\n")] = 0;
    return line[0] && FileThere(line) ? line : "";
}

void GameList_Choose(const std::string &file)
{
    std::string whole = file;
    // it has to be found from another folder too
    if (whole[0] != '/' && whole[0] != '\\' && (whole.size() < 2 || whole[1] != ':'))
        if (char *here = SDL_GetCurrentDirectory())
        {
            whole = std::string(here) + whole;
            SDL_free(here);
        }
    if (FILE *f = fopen(choice_file.c_str(), "w"))
    {
        fprintf(f, "%s\n", whole.c_str());
        fclose(f);
    }
    else
        CONS_Printf("Could not save the choice of game in %s.\n", choice_file.c_str());
}

static bool new_folder = false;
static std::string folder;

void GameList_Running(const std::string &file)
{
    running_id = Identify(file, Directory(file)).id;
    running_file = file;
    const std::string saves = home + "/saves", dir = saves + "/" + running_id;
    struct stat st;
    new_folder = stat(dir.c_str(), &st) != 0;
    I_mkdir(saves.c_str(), 0700);
    if (new_folder)
        folder = dir; // made by GameList_AdoptSaves
    snprintf(savegamename, sizeof(savegamename), "%s/savegame_", dir.c_str());
}

const std::string &GameList_RunningId()
{
    return running_id;
}

const std::string &GameList_RunningFile()
{
    return running_file;
}

const std::string &GameList_Home()
{
    return home;
}

/// The game in a savegame (what GameInfo::Serialize begins with): gamemode_t and the name of its first map.
static bool SavedGame(const std::string &file, int &mode, std::string &first_map)
{
    byte *buffer = NULL;
    const int length = FileThere(file) ? FIL_ReadFile(file.c_str(), &buffer) : 0;
    if (!length)
        return false;
    LArchive a;
    const bool ok = a.Open(buffer, length);
    Z_Free(buffer);
    if (!ok)
        return false;
    // the beginning of GameInfo::Unserialize and MapInfo::Unserialize, with their marker
    int n = 0;
    bool b = false;
    std::string lump;
    a << n << mode << n << n;
    a << b << b << b << b << b;
    a << n << n;
    if (!a.Marker(0x71717171))
        return false;
    a << n;
    if (n < 1)
        return false;
    a << n << b << lump << first_map;
    return true;
}

/// Is there a map of that name in this list of maps?
static bool MapIn(const char *lump, const std::string &name)
{
    const int n = fc.FindNumForName(lump);
    if (n < 0)
        return false;
    std::string text(fc.LumpLength(n), 0);
    fc.ReadLump(n, &text[0]);
    return text.find("\"" + name + "\"") != std::string::npos;
}

void GameList_AdoptSaves()
{
    if (!new_folder)
        return;
    new_folder = false;
    I_mkdir(folder.c_str(), 0700);
    // Doom and Freedoom cannot be told apart by it: the first one to ask gets a saved game, and
    // that is noted.  The old files stay where they are.
    const std::string note = home + "/saves/taken.cfg";
    char taken[16] = "";
    if (FILE *f = fopen(note.c_str(), "r"))
    {
        if (!fgets(taken, sizeof(taken), f))
            taken[0] = 0;
        fclose(f);
    }
    for (int i = 0; i < 6; i++)
    {
        const std::string number = std::to_string(i), old = old_saves + number;
        if (strstr(taken, number.c_str()))
            continue;
        int mode = -1;
        std::string first;
        if (!SavedGame(old + ".sav", mode, first) || mode != game.mode)
            continue;
        // Doom II, TNT and Plutonia have the same mode.  A name that none of them has is of an add-on:
        // then it may be this game.
        bool other = false;
        if (!MapIn(game.mapinfo_lump.c_str(), first))
            for (const char *lump : {"MI_DOOM2", "MI_TNT", "MI_PLUT"})
                other = other || MapIn(lump, first);
        if (other)
            continue;
        for (const char *ext : {".sav", ".pic"})
            if (FileThere(old + ext) && !SDL_CopyFile((old + ext).c_str(), (savegamename + number + ext).c_str()))
                CONS_Printf("Could not copy %s%s: %s\n", old.c_str(), ext, SDL_GetError());
        if (FILE *f = fopen(note.c_str(), "a"))
        {
            fputs(number.c_str(), f);
            fclose(f);
        }
        CONS_Printf("Savegame %d is now in %s%d.sav\n", i + 1, savegamename, i);
    }
}

//===========================================================================
//  Another one
//===========================================================================

std::vector<std::string> GameList_Arguments(const std::vector<std::string> &args, const std::string &iwad)
{
    // what belongs to one game, or starts something, and does not go on to another
    static const char *const drop[] = {"-iwad", "-file", "-deh", "-bex", "-warp", "-skill", "-episode", "-playdemo",
                                       "-timedemo", "-record", "-loadgame", "-connect", "-server", "-keys",
                                       "-handover", "-samewindow"};
    std::vector<std::string> r;
    bool dropping = false;
    for (const std::string &a : args)
    {
        if (!a.empty() && (a[0] == '-' || a[0] == '+'))
            dropping = std::any_of(std::begin(drop), std::end(drop),
                                   [&](const char *d) { return !strcasecmp(a.c_str(), d); }) ||
                       !strcasecmp(a.c_str(), "+map") || !strcasecmp(a.c_str(), "+load") ||
                       !strcasecmp(a.c_str(), "+connect");
        if (!dropping)
            r.push_back(a);
    }
    r.push_back("-iwad");
    r.push_back(iwad);
    return r;
}

std::vector<std::string> GameList_Words()
{
    return std::vector<std::string>(myargv + 1, myargv + myargc);
}

void GameList_Switch(const std::string &file)
{
    const std::vector<std::string> now = GameList_Words();
    const std::string before = GameList_RunningFile();
    GameList_Choose(file);
    const std::vector<std::string> next = GameList_Arguments(now, file);
    if (I_InLibrary())
    {
        modern::StartLoading(file);
        I_NextGame(next, before, modern::DrawLoading);
    }
#ifdef __ANDROID__
    I_Restart(next); // no program of its own there that could run beside this one
#endif
    if (headless::Active())
        I_Restart(next);
    modern::StartLoading(file);
    if (I_HandOver(next, modern::DrawLoading))
        return;
    // it cannot be played after all: back to the one that can
    GameList_Choose(before);
    I_Restart(GameList_Arguments(now, before));
}

//===========================================================================
//  Title pictures
//===========================================================================

bool GameList_TitlePicture(const std::string &file, int &w, int &h, std::vector<unsigned char> &rgb)
{
    Directory d(file);
    const std::vector<byte> pal = d.Read("PLAYPAL");
    std::vector<byte> pic;
    for (const char *name : {"TITLEPIC", "TITLE", "DMENUPIC"})
        if (pic.empty())
            pic = d.Read(name);
    return GameList_Decode(pic, pal, w, h, rgb);
}

bool GameList_Decode(const std::vector<unsigned char> &pic, const std::vector<unsigned char> &pal, int &w, int &h,
                     std::vector<unsigned char> &rgb)
{
    if (pal.size() < 768 || pic.size() < 8)
        return false;
    std::vector<byte> index;
    if (pic.size() == 64000) // Heretic and Hexen
    {
        w = 320;
        h = 200;
        index = pic;
    }
    else
    {
        w = pic[0] | pic[1] << 8;
        h = pic[2] | pic[3] << 8;
        if (w < 1 || w > 2048 || h < 1 || h > 1200 || pic.size() < 8 + size_t(w) * 4)
            return false;
        index.assign(size_t(w) * h, 0);
        for (int x = 0; x < w; x++)
        {
            size_t at = unsigned(Directory::Int(&pic[8 + x * 4]));
            int top = -1;
            while (at + 3 < pic.size() && pic[at] != 0xff)
            {
                top = pic[at] <= top ? top + pic[at] : pic[at]; // tall patches
                const int n = pic[at + 1];
                for (int k = 0; k < n && at + 3 + k < pic.size() && top + k < h; k++)
                    index[size_t(top + k) * w + x] = pic[at + 3 + k];
                at += n + 4;
            }
        }
    }
    rgb.resize(index.size() * 3);
    for (size_t i = 0; i < index.size(); i++)
        memcpy(&rgb[i * 3], &pal[index[i] * 3], 3);
    return true;
}
