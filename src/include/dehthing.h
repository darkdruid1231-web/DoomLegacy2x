// DeHackEd thing number translation: 1x dehacked.c:1060-1262 (lookup_thing_type).
// The ports do not agree on what the thing numbers after the Doom ones are, so a patch's numbers
// are translated according to the port it was written for (-dehthingcode, or detected), and as a
// last resort by the characteristic word in the "Thing N (description)" header.
#ifndef DEHTHING_H
#define DEHTHING_H

#include <string.h>
#include <strings.h>

#include "info.h"

namespace dehthing
{

/// 1x TTC_spec_code_e
enum Code
{
    TTC_UNK,
    TTC_LEGACY,
    TTC_BOOM,
    TTC_PRBOOM,
    TTC_EE,
    TTC_MBF,
    TTC_HERETIC
};

struct Entry
{
    const char *desc;
    int prboom_type; ///< thing number in PrBoom (and Boom up to 139) patches
    int ee_type;     ///< thing number in Eternity patches
    int mt_type;     ///< our mobjtype_t
};

/// 1x deh_thing_desc_table[], the entries our mobj table has.
inline const Entry *Table(int &n)
{
    static const Entry t[] = {
        {"push", 137, 138, MT_PUSH},
        {"pull", 138, 139, MT_PULL},
        {"dog", 139, 140, MT_DOGS},
        {"plasma1", 0, 141, MT_PLASMA1},
        {"plasma2", 0, 142, MT_PLASMA2},
        {"soul", 0, 142, MT_PLASMA2},
        {"plasma3", 0, 144, MT_FIREBOMB},
        {"camera", 0, 143, MT_CAMERA},
        {"lunch", 0, 143, MT_CAMERA},
        {"splash", 0, 0, MT_SPLASH},
        {"smoke", 0, 0, MT_SMOK},
        {"spirit", 0, 0, MT_SPIRIT},
    };
    n = int(sizeof(t) / sizeof(t[0]));
    return t;
}

/// Case insensitive substring search (1x dl_strcasestr).
inline bool Contains(const char *s, const char *word)
{
    size_t wl = strlen(word);
    for (; *s; s++)
        if (!strncasecmp(s, word, wl))
            return true;
    return false;
}

/// 1x lookup_thing_type.  \p ttc: the command line setting (TTC_UNK when none); \p legacy and \p boom:
/// the patch or WAD was detected as that standard; \p ttin: the number read; \p desc: the header's
/// description or NULL.  Returns the mobjtype_t, or -1 when the number is to be kept as it is.
/// \p found_legacy is set when the description named a Legacy only thing.
/// \p found_dog is set when the description named the MBF dog (the patch then is an MBF one).
inline int Lookup(Code ttc, bool legacy, bool boom, int ttin, const char *desc, bool *found_dog = 0,
                  bool *found_legacy = 0)
{
    if (found_dog)
        *found_dog = false;
    if (found_legacy)
        *found_legacy = false;
    if (ttc == TTC_UNK)
    {
        if (legacy)
            ttc = TTC_LEGACY;
        else if (boom)
            ttc = TTC_BOOM;
    }

    int n;
    const Entry *t = Table(n);
    if (ttc == TTC_PRBOOM || (ttc == TTC_BOOM && ttin <= 139))
        for (int i = 0; i < n; i++)
            if (t[i].prboom_type == ttin)
                return t[i].mt_type;

    if (ttc == TTC_EE)
        for (int i = 0; i < n; i++)
            if (t[i].ee_type == ttin)
                return t[i].mt_type;

    if (desc)
        for (int i = 0; i < n; i++)
            if (Contains(desc, t[i].desc))
            {
                if (found_dog && t[i].mt_type == MT_DOGS)
                    *found_dog = true;
                // 1x: an entry without a Boom or Eternity number is a Legacy thing
                else if (found_legacy && !t[i].ee_type && !t[i].prboom_type)
                    *found_legacy = true;
                return t[i].mt_type;
            }

    return -1;
}

} // namespace dehthing

#endif
