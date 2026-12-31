// Debug output categories, see debug_cats.h.
#include "debug_cats.h"

#include <ctype.h>
#include <string.h>
#include <vector>
#include "safe/cstr.h"

namespace dbg
{
static const struct
{
    const char *name, *what;
} info[NUM_CATS] = {
    {"video", "video mode, renderer set-up and sizes"},
    {"map", "map loading: lumps, nodes, polyobjs, things"},
    {"acs", "ACS scripts starting, running and ending"},
    {"special", "line specials and use traces"},
    {"texture", "texture, patch and sprite generation, the sky"},
    {"sound", "sound and music"},
    {"net", "networking"},
    {"demo", "demo recording and playback"},
    {"ai", "monsters and bots"},
    {"game", "other developer-only game messages"},
};

static bool on[NUM_CATS];

const char *Name(Cat c)
{
    return (c >= 0 && c < NUM_CATS) ? info[c].name : "?";
}

const char *Describe(Cat c)
{
    return (c >= 0 && c < NUM_CATS) ? info[c].what : "";
}

Cat Find(const char *name)
{
    for (int i = 0; i < NUM_CATS; i++)
    {
#ifdef _WIN32
        if (_stricmp(name, info[i].name) == 0)
#else
        if (safe::strcasecmp(name, info[i].name) == 0)
#endif
            return Cat(i);
    }
    return NUM_CATS;
}

bool Enabled(Cat c)
{
    return c >= 0 && c < NUM_CATS && on[c];
}

bool AnyEnabled()
{
    for (int i = 0; i < NUM_CATS; i++)
        if (on[i])
            return true;
    return false;
}

void DisableAll()
{
    for (int i = 0; i < NUM_CATS; i++)
        on[i] = false;
}

bool Parse(const char *list, std::string *err)
{
    // split first, so that a bad name leaves the state as it was
    std::vector<std::string> words;
    std::string w;
    for (const char *p = list ? list : ""; ; p++)
    {
        if (*p == ',' || *p == ' ' || *p == '\t' || *p == 0)
        {
            if (!w.empty())
                words.push_back(w);
            w.clear();
            if (!*p)
                break;
        }
        else
            w += char(tolower((unsigned char)*p));
    }

    bool next[NUM_CATS];
    safe::memcpy(next, on, sizeof(next));
    for (size_t i = 0; i < words.size(); i++)
    {
        const std::string &s = words[i];
        if (s == "all" || s == "none")
        {
            for (int c = 0; c < NUM_CATS; c++)
                next[c] = (s == "all");
            continue;
        }
        const bool off = s[0] == '-';
        Cat c = Find(s.c_str() + (off ? 1 : 0));
        if (c == NUM_CATS)
        {
            if (err)
                *err = "unknown debug category '" + s + "'";
            return false;
        }
        next[c] = !off;
    }
    safe::memcpy(on, next, sizeof(on));
    return true;
}

std::string Status()
{
    std::string s;
    int n = 0;
    for (int i = 0; i < NUM_CATS; i++)
        if (on[i])
        {
            n++;
            s += (s.empty() ? "" : ",");
            s += info[i].name;
        }
    if (n == 0)
        return "none";
    if (n == NUM_CATS)
        return "all";
    return s;
}
} // namespace dbg
