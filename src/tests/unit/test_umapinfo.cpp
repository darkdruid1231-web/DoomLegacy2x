/// \file
/// \brief UMAPINFO storage tests. Each check cites the 1x behaviour (umapinfo.c, the library of
/// doom_umi_*.c) that it characterises.

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "g_umapinfo.h"

// the storage reports its errors to the console
void CONS_Printf(const char *, ...) {}
void CONS_Message(const char *, ...) {}

static int failures = 0;
#define CHECK(cond)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static void Load(const char *text)
{
    umapinfo.Parse((const byte *)text, strlen(text));
}

int main()
{
    // ---- strings, flags and numbers of a map
    umapinfo.Clear();
    Load("map MAP07\n"
         "{\n"
         "  levelname = \"Dead Simple\"\n"
         "  author = \"Somebody\"\n"
         "  label = \"Lvl7: \"\n"
         "  next = \"MAP09\"\n"
         "  nextsecret = \"MAP31\"\n"
         "  music = \"D_RUNNIN\"\n"
         "  skytexture = \"RSKY2\"\n"
         "  levelpic = \"CWILV06\"\n"
         "  exitpic = \"INTERPIC\"\n"
         "  partime = 75\n"
         "  nointermission = true\n"
         "}\n");
    const umi_map_t *m = umapinfo.Find(0, 7);
    CHECK(m);
    if (!m)
        return 1;
    CHECK(m->levelname.s == "Dead Simple");
    CHECK(m->author.s == "Somebody");
    CHECK(m->label.set && m->label.s == "Lvl7: ");
    CHECK(m->nextmap.s == "MAP09");
    CHECK(m->nextsecret.s == "MAP31");
    CHECK(m->music.s == "D_RUNNIN");
    CHECK(m->skytexture.s == "RSKY2");
    CHECK(m->levelpic.s == "CWILV06");
    CHECK(m->exitpic.s == "INTERPIC");
    CHECK(m->partime == 75);
    CHECK(m->flags & UMA_nointermission);
    CHECK(!umapinfo.Find(0, 8));
    CHECK(!umapinfo.Find(1, 7)); // episode 0 is Doom 2

    // ---- 1x UMI_replace_string_max8: the name keys keep 8 characters
    umapinfo.Clear();
    Load("map E1M2 { next = \"E1M3LONGNAME\" music = \"D_E1M2EXTRA\" }\n");
    m = umapinfo.Find(1, 2);
    CHECK(m && m->nextmap.s == "E1M3LONG");
    CHECK(m && m->music.s == "D_E1M2EX");
    // ... but the level name does not
    umapinfo.Clear();
    Load("map E1M2 { levelname = \"A name that is longer than eight\" }\n");
    m = umapinfo.Find(1, 2);
    CHECK(m && m->levelname.s == "A name that is longer than eight");

    // ---- 1x UMI_replace_string_clear: label = clear is an empty string that is set
    umapinfo.Clear();
    Load("map MAP01 { label = clear }\n");
    m = umapinfo.Find(0, 1);
    CHECK(m && m->label.set && m->label.s.empty());

    // ---- 1x UMI_replace_multistring: lines are joined with line breaks
    umapinfo.Clear();
    Load("map MAP06 { intertext = \"line one\", \"line two\", \"line three\" "
         "intertextsecret = clear }\n");
    m = umapinfo.Find(0, 6);
    CHECK(m && m->intertext.s == "line one\nline two\nline three");
    CHECK(m && m->intertextsecret.set && m->intertextsecret.s.empty());

    // ---- endgame, endbunny and endcast (1x store: endgame has three states)
    umapinfo.Clear();
    Load("map E1M8 { endgame = true }\n"
         "map E2M8 { endgame = false }\n"
         "map E3M8 { endbunny = true }\n"
         "map MAP30 { endcast = true }\n"
         "map MAP31 { }\n");
    CHECK(umapinfo.Find(1, 8) && (umapinfo.Find(1, 8)->flags & UMA_endgame_field) == UMA_endgame_enabled);
    CHECK(umapinfo.Find(2, 8) && (umapinfo.Find(2, 8)->flags & UMA_endgame_field) == UMA_endgame_disabled);
    CHECK(umapinfo.Find(3, 8) && (umapinfo.Find(3, 8)->flags & UMA_endbunny));
    CHECK(umapinfo.Find(0, 30) && (umapinfo.Find(0, 30)->flags & UMA_endcast));
    CHECK(!umapinfo.Find(0, 31) || umapinfo.Find(0, 31)->flags == 0);

    // ---- later lumps replace earlier assignments of the same map, others stay
    umapinfo.Clear();
    Load("map MAP01 { levelname = \"First\" author = \"A\" partime = 10 }\n");
    Load("map MAP01 { levelname = \"Second\" }\n");
    m = umapinfo.Find(0, 1);
    CHECK(m && m->levelname.s == "Second");
    CHECK(m && m->author.s == "A" && m->partime == 10);
    CHECK(umapinfo.maps.size() == 1);

    // ---- episodes: the menu entries are kept in order, clear empties the list and is remembered
    umapinfo.Clear();
    Load("map E1M1 { episode = \"M_EPI1\", \"Hangar\", \"k\" }\n"
         "map E2M1 { episode = \"M_EPI2\", \"Shores\", \"s\" }\n");
    CHECK(umapinfo.episodes.size() == 2);
    CHECK(umapinfo.episodes.size() == 2 && umapinfo.episodes[1].patch == "M_EPI2" &&
          umapinfo.episodes[1].name == "Shores" && umapinfo.episodes[1].key == "s");
    CHECK(!umapinfo.episodes_clear);
    Load("map E1M1 { episode = clear }\n");
    CHECK(umapinfo.episodes.empty() && umapinfo.episodes_clear);

    // ---- bossaction: the thing, the line special and the tag; clear sets the clear flag
    umapinfo.Clear();
    Load("map MAP07 { bossaction = Fatso, 666, 1 bossaction = Arachnotron, 667, 2 }\n");
    m = umapinfo.Find(0, 7);
    CHECK(m && m->bossactions.size() == 2);
    CHECK(m && m->bossactions.size() == 2 && m->bossactions[0].special == 666 &&
          m->bossactions[0].tag == 1 && m->bossactions[1].special == 667 &&
          m->bossactions[1].tag == 2);
    CHECK(m && !(m->flags & UMA_bossactions_clear));
    Load("map MAP07 { bossaction = clear }\n");
    m = umapinfo.Find(0, 7);
    CHECK(m && m->bossactions.empty() && (m->flags & UMA_bossactions_clear));

    // ---- 1x UMI_Parse_mapname
    int e = -1, n = -1;
    CHECK(UMI_ParseMapname("MAP07", &e, &n) && e == 0 && n == 7);
    CHECK(UMI_ParseMapname("map30", &e, &n) && e == 0 && n == 30);
    CHECK(UMI_ParseMapname("E2M3", &e, &n) && e == 2 && n == 3);
    CHECK(UMI_ParseMapname("e1m10", &e, &n) && e == 1 && n == 10);
    CHECK(!UMI_ParseMapname("E0M3", &e, &n));
    CHECK(!UMI_ParseMapname("E1M0", &e, &n));
    CHECK(!UMI_ParseMapname("MAP256", &e, &n));
    CHECK(!UMI_ParseMapname("TITLEPIC", &e, &n));

    // ---- garbage is not a crash
    umapinfo.Clear();
    Load("this is not umapinfo {{{ \"\n");
    Load("map MAP01 { levelname = \n");
    Load("");

    if (failures)
    {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("umapinfo tests passed\n");
    return 0;
}
