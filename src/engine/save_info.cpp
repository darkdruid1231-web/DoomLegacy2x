/// \file
/// \brief What the menu shows of a saved game, see save_info.h.

#include "save_info.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "doomdef.h"
#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "m_archive.h"
#include "m_misc.h"
#include "modern.h"

static const char MAGIC[8] = {'D', 'L', 'S', 'A', 'V', 'E', '1', '\n'};
static const int PIC_W = 160, PIC_H = 100;

static canvas::Bitmap shot;
static bool shot_taken = false;
static int waiting = -1; ///< a slot saved without a picture to go with it

static std::string FileName(int slot, const char *ext)
{
    char name[300];
    snprintf(name, sizeof(name), "%s%d.%s", savegamename, slot, ext);
    return name;
}

static void Put(std::string &s, int v)
{
    for (int i = 0; i < 4; i++)
        s += char((unsigned(v) >> (8 * i)) & 0xff);
}

static void Put(std::string &s, const std::string &t)
{
    Put(s, int(t.size()));
    s += t;
}

namespace
{
/// Reads what Put wrote; a file cut short gives zeros and ok = false.
struct Reader
{
    const std::string &s;
    size_t at;
    bool ok;

    int Int()
    {
        if (!ok || s.size() - at < 4)
        {
            ok = false;
            return 0;
        }
        unsigned v = 0;
        for (int i = 0; i < 4; i++)
            v |= unsigned(byte(s[at++])) << (8 * i);
        return int(v);
    }

    std::string Text(int limit)
    {
        const int n = Int();
        if (!ok || n < 0 || n > limit || s.size() - at < size_t(n))
        {
            ok = false;
            return "";
        }
        at += n;
        return s.substr(at - n, n);
    }
};
} // namespace

static std::string Load(const std::string &name, size_t limit)
{
    std::string s;
    if (FILE *f = fopen(name.c_str(), "rb"))
    {
        char buf[4096];
        size_t n;
        while (s.size() < limit && (n = fread(buf, 1, sizeof(buf), f)) > 0)
            s.append(buf, n);
        fclose(f);
    }
    return s;
}

SaveInfo ReadSaveInfo(int slot)
{
    SaveInfo r;
    struct stat st;
    const std::string sav = FileName(slot, "sav");
    if (stat(sav.c_str(), &st))
        return r;
    savegame_header_t head;
    const std::string start = Load(sav, sizeof(head));
    if (start.size() < sizeof(head))
        return r;
    memcpy(&head, start.data(), sizeof(head));
    r.used = true;
    r.when = st.st_mtime;
    r.name.assign(head.description, strnlen(head.description, SAVEGAME_DESC_SIZE));

    const std::string pic = Load(FileName(slot, "pic"), 1 << 20);
    if (pic.compare(0, sizeof(MAGIC), std::string(MAGIC, sizeof(MAGIC))))
        return r;
    Reader in = {pic, sizeof(MAGIC), true};
    // saved again since by a version that does not write these: it tells of another game
    if (in.Int() != int(st.st_size))
        return r;
    r.mode = in.Int();
    r.seconds = in.Int();
    r.health = in.Int();
    r.map = in.Text(200);
    r.skill = in.Text(200);
    const int w = in.Int(), h = in.Int();
    const std::string rgb = in.Text(1 << 20);
    r.details = in.ok;
    if (in.ok && w > 0 && h > 0 && w <= 1024 && h <= 1024 && rgb.size() == size_t(w) * h * 3)
    {
        r.picture.w = w;
        r.picture.h = h;
        r.picture.rgb.assign(rgb.begin(), rgb.end());
    }
    return r;
}

static void Write(int slot, const canvas::Bitmap *picture)
{
    PlayerInfo *p = LocalPlayers[0].info;
    struct stat st;
    if (!p || !p->mp || stat(FileName(slot, "sav").c_str(), &st))
        return;
    std::string s(MAGIC, sizeof(MAGIC));
    Put(s, int(st.st_size));
    Put(s, int(game.mode));
    Put(s, int(p->mp->maptic / TICRATE));
    Put(s, p->pawn ? max(0, p->pawn->health) : 0);
    Put(s, modern::MapTitle(p->mp->info));
    Put(s, modern::SkillName(game.skill));
    Put(s, picture ? picture->w : 0);
    Put(s, picture ? picture->h : 0);
    Put(s, picture ? std::string(picture->rgb.begin(), picture->rgb.end()) : std::string());
    FIL_WriteFile(FileName(slot, "pic").c_str(), const_cast<char *>(s.data()), int(s.size()));
}

void SaveInfo_Saved(int slot)
{
    if (game.dedicated)
        return;
    Write(slot, shot_taken ? &shot : NULL);
    waiting = shot_taken ? -1 : slot; // a quick save: the next frame will do
}

void SaveInfo_Frame(bool menu_open)
{
    if (game.state != GameInfo::GS_LEVEL || demoplayback)
    {
        shot_taken = false;
        waiting = -1;
        return;
    }
    if (menu_open && !shot_taken)
    {
        canvas::Snapshot(shot, PIC_W, PIC_H);
        shot_taken = true;
    }
    else if (!menu_open)
    {
        shot_taken = false;
        if (waiting >= 0)
        {
            canvas::Bitmap b;
            canvas::Snapshot(b, PIC_W, PIC_H);
            Write(waiting, &b);
            waiting = -1;
        }
    }
}

void DeleteSave(int slot)
{
    remove(FileName(slot, "sav").c_str());
    remove(FileName(slot, "pic").c_str());
}
