/// \file
/// \brief UMAPINFO storage, ported from Doom Legacy 1.x umapinfo.c.

#include <cstdio>
#include <cstring>

extern "C"
{
#include "doom_umi.h"
}

void CONS_Printf(const char *fmt, ...);
#include "g_umapinfo.h"

UMAPINFO umapinfo;

// the entry that the parser is filling
static umi_map_t *cur_entry = NULL;

static void UMI_Print(int8_t errcode, const char *m1, const char *m2, const char *m3)
{
    // 1x prints the verbose and debug messages at levels that are normally hidden
    if (errcode >= 0)
        return;
    CONS_Printf("%s: %s %s\n", m1, m2 ? m2 : "", m3 ? m3 : "");
}

static void UMI_Error(int8_t errcode, const char *msg)
{
    UMI_Print(errcode, "UMAPINFO", umi_error_name(errcode), msg);
}

static std::string UMI_QString(const umi_qstring_t &q, unsigned maxlen = ~0u)
{
    unsigned n = q.len < maxlen ? q.len : maxlen;
    return std::string((const char *)q.octet, n);
}

// 1x UMI_replace_string
static void ReplaceString(const umi_line_value_t *v, umi_str_t &out)
{
    if (v->type != UMI_TYPE_QSTRING || !v->v.qstring.octet)
        return;
    out.set = true;
    out.s = UMI_QString(v->v.qstring);
}

// 1x UMI_replace_string_max8: longer strings are cut to 8 characters
static void ReplaceString8(const umi_line_value_t *v, umi_str_t &out)
{
    if (v->type != UMI_TYPE_QSTRING || !v->v.qstring.octet)
        return;
    out.set = true;
    out.s = UMI_QString(v->v.qstring, 8);
}

// 1x UMI_replace_string_clear: "clear" gives an empty string
static void ReplaceStringClear(const umi_line_value_t *v, umi_str_t &out)
{
    if (v->type == UMI_TYPE_CLEAR)
    {
        out.set = true;
        out.s.clear();
    }
    else
        ReplaceString(v, out);
}

// 1x UMI_replace_multistring: the values are the lines of one text
static void ReplaceMultiString(const umi_line_t *ld, umi_str_t &out)
{
    std::string multi;
    unsigned valnum;
    for (valnum = 0; valnum < ld->num_value; valnum++)
    {
        const umi_line_value_t *v = &ld->value[valnum];
        if (v->type != UMI_TYPE_QSTRING || !v->v.qstring.octet)
            break;
        // 1x skips empty lines, also their line break
        if (v->v.qstring.len)
        {
            if (valnum > 0)
                multi += '\n';
            multi += UMI_QString(v->v.qstring);
        }
    }

    if (ld->num_value == 0 || valnum != ld->num_value)
        UMI_Error(-1, "(RMS) Incomplete multi-line string");

    out.set = true;
    out.s = multi;
}

static void ReplaceMultiStringClear(const umi_line_t *ld, umi_str_t &out)
{
    if (ld->value[0].type == UMI_TYPE_CLEAR)
    {
        out.set = true;
        out.s.clear();
    }
    else
        ReplaceMultiString(ld, out);
}

static void StoreFlag(const umi_line_value_t *v, umi_map_t *m, byte flag)
{
    if (v->type == UMI_TYPE_BOOL || v->type == UMI_TYPE_NUMBER)
    {
        if (v->v.number)
            m->flags |= flag;
        else
            m->flags &= ~flag;
    }
}

static umi_map_t *GetMapEntry(byte episode, byte map)
{
    for (umi_map_t &m : umapinfo.maps)
        if (m.episode == episode && m.map == map)
            return &m;
    umapinfo.maps.push_back(umi_map_t());
    umi_map_t &m = umapinfo.maps.back();
    m.episode = episode;
    m.map = map;
    return &m;
}

// 1x dl_umi_doom_store: the parser calls this for every assignment
extern "C" void UMI_Store(const umi_line_t *ld)
{
    // the vector may have grown since the last line
    if (cur_entry && (cur_entry->episode != ld->epimap.episode || cur_entry->map != ld->epimap.map))
        cur_entry = NULL;
    if (!cur_entry)
        cur_entry = GetMapEntry(ld->epimap.episode, ld->epimap.map);
    umi_map_t *m = cur_entry;

    static const umi_line_value_t invalid = {UMI_TYPE_INVALID, {0}};
    const umi_line_value_t *v = &ld->value[0];
    if (ld->num_value == 0)
        v = &invalid; // only UMI_KEY_none has no values

    switch (ld->keyid)
    {
        case UMI_KEY_author:
            ReplaceString(v, m->author);
            break;
        case UMI_KEY_label:
            ReplaceStringClear(v, m->label);
            break;
        case UMI_KEY_levelname:
            ReplaceString(v, m->levelname);
            break;
        case UMI_KEY_intertext:
            ReplaceMultiStringClear(ld, m->intertext);
            break;
        case UMI_KEY_intertextsecret:
            ReplaceMultiStringClear(ld, m->intertextsecret);
            break;
        case UMI_KEY_interbackdrop:
            ReplaceString8(v, m->interbackdrop);
            break;
        case UMI_KEY_intermusic:
            ReplaceString8(v, m->intermusic);
            break;
        case UMI_KEY_next:
            ReplaceString8(v, m->nextmap);
            break;
        case UMI_KEY_nextsecret:
            ReplaceString8(v, m->nextsecret);
            break;
        case UMI_KEY_music:
            ReplaceString8(v, m->music);
            break;
        case UMI_KEY_skytexture:
            ReplaceString8(v, m->skytexture);
            break;
        case UMI_KEY_levelpic:
            ReplaceString8(v, m->levelpic);
            break;
        case UMI_KEY_exitpic:
            ReplaceString8(v, m->exitpic);
            break;
        case UMI_KEY_enterpic:
            ReplaceString8(v, m->enterpic);
            break;
        case UMI_KEY_endpic:
            ReplaceString8(v, m->endpic);
            break;
        case UMI_KEY_episode:
            // belongs to the game, not to the map
            if (v->type == UMI_TYPE_CLEAR)
            {
                umapinfo.episodes.clear();
                umapinfo.episodes_clear = true;
            }
            else
            {
                if (ld->num_value < 3 || ld->value[0].type != UMI_TYPE_QSTRING ||
                    ld->value[1].type != UMI_TYPE_QSTRING || ld->value[2].type != UMI_TYPE_QSTRING)
                {
                    UMI_Error(UMI_ERROR_INTERNAL, "(AEME) append menu entry");
                    break;
                }
                umi_episode_t e;
                e.patch = UMI_QString(ld->value[0].v.qstring);
                e.name = UMI_QString(ld->value[1].v.qstring);
                e.key = UMI_QString(ld->value[2].v.qstring);
                umapinfo.episodes.push_back(e);
            }
            break;
        case UMI_KEY_bossaction:
            if (v->type == UMI_TYPE_CLEAR)
            {
                m->bossactions.clear();
                m->flags |= UMA_bossactions_clear;
            }
            else
            {
                if (ld->num_value < 3 || ld->value[0].type != UMI_TYPE_THING ||
                    ld->value[1].type != UMI_TYPE_NUMBER || ld->value[2].type != UMI_TYPE_NUMBER)
                {
                    UMI_Error(UMI_ERROR_INTERNAL, "(ABA) append boss action");
                    break;
                }
                umi_bossaction_t b;
                b.thing = ld->value[0].v.identifier;
                b.special = ld->value[1].v.number;
                b.tag = ld->value[2].v.number;
                m->bossactions.push_back(b);
                m->flags &= ~UMA_bossactions_clear;
            }
            break;
        case UMI_KEY_endgame:
            m->flags &= ~UMA_endgame_field;
            if (v->type == UMI_TYPE_NUMBER || v->type == UMI_TYPE_BOOL)
                m->flags |= v->v.number ? UMA_endgame_enabled : UMA_endgame_disabled;
            break;
        case UMI_KEY_partime:
            if (v->type == UMI_TYPE_NUMBER)
                m->partime = v->v.number;
            break;
        case UMI_KEY_nointermission:
            StoreFlag(v, m, UMA_nointermission);
            break;
        case UMI_KEY_endbunny:
            StoreFlag(v, m, UMA_endbunny);
            break;
        case UMI_KEY_endcast:
            StoreFlag(v, m, UMA_endcast);
            break;
        case UMI_KEY_none:
            break;
        default:
            UMI_Error(UMI_ERROR_INTERNAL, "(SKD) Store, Unknown key ignored");
            break;
    }
}

int UMAPINFO::Parse(const byte *text, unsigned len)
{
    umi_doom_print = UMI_Print;
    umi_doom_store = UMI_Store;
    cur_entry = NULL;

    int ret = umi_parse_umapinfo_lump(text, len, 0);
    if (ret <= UMI_ERROR_FATAL)
        UMI_Error(ret, "Parsing umapinfo lump failed");
    else if (ret == UMI_ERROR_PARTIAL)
        UMI_Error(UMI_ERROR_PARTIAL, "umapinfo lump may be incomplete");
    cur_entry = NULL;
    return ret;
}

void UMAPINFO::Clear()
{
    maps.clear();
    episodes.clear();
    episodes_clear = false;
    cur_entry = NULL;
}

const umi_map_t *UMAPINFO::Find(int episode, int map) const
{
    for (const umi_map_t &m : maps)
        if (m.episode == episode && m.map == map)
            return &m;
    return NULL;
}

// 1x UMI_Parse_mapname
bool UMI_ParseMapname(const char *name, int *episode, int *map)
{
    unsigned epi = 0, mapnum = 0;
    bool ok = false;
    if (sscanf(name, "%*[Mm]%*[Aa]%*[Pp]%u", &mapnum) == 1 && mapnum <= 255u)
        ok = true; // Doom 2 numbering
    else if (sscanf(name, "%*[Ee]%u%*[Mm]%u", &epi, &mapnum) == 2 && epi > 0 && epi <= 255u &&
             mapnum > 0 && mapnum <= 255u)
        ok = true;

    if (ok)
    {
        if (episode)
            *episode = epi;
        if (map)
            *map = mapnum;
    }
    return ok;
}

const umi_map_t *UMI_ForMap(const std::string &lumpname)
{
    int e, m;
    if (!UMI_ParseMapname(lumpname.c_str(), &e, &m))
        return NULL;
    return umapinfo.Find(e, m);
}
