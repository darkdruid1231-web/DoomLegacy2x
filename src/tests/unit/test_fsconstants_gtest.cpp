// FraggleScript flag constants (resources/FS_things.h) must be the bit positions of the engine's
// flag enums, because objflag/objflag2/objeflag/lineflag shift 1 by the script number.
// 1x scripts: t_func.c:1698 (objflag), 1749 (objflag2), 1795 (objeflag), 3838 (lineflag).
#include <gtest/gtest.h>

#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "game/g_actor.h"
#include "r_defs.h"

static std::map<std::string, int> LoadConstants()
{
    std::map<std::string, int> m;
    std::ifstream in(FS_THINGS_PATH);
    EXPECT_TRUE(in.good()) << FS_THINGS_PATH;
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    // strip // comments
    std::string clean;
    std::istringstream lines(text);
    for (std::string l; std::getline(lines, l);)
    {
        size_t c = l.find("//");
        clean += (c == std::string::npos ? l : l.substr(0, c)) + "\n";
    }
    std::istringstream is(clean);
    std::string tok;
    while (is >> tok)
    {
        if (tok != "const")
            continue;
        std::string name, eq, val;
        is >> name >> eq >> val;
        if (eq != "=")
            continue;
        if (!val.empty() && val.back() == ';')
            val.pop_back();
        try
        {
            m[name] = std::stoi(val);
        }
        catch (...)
        {
        }
    }
    return m;
}

static int Bit(unsigned mask)
{
    for (int i = 0; i < 32; i++)
        if (mask == (1u << i))
            return i;
    return -1;
}

#define EXPECT_BIT(map, name, mask)                                                              \
    do                                                                                           \
    {                                                                                            \
        ASSERT_TRUE(map.count(#name)) << #name << " missing from FS_things.h";                   \
        EXPECT_EQ(Bit(mask), map[#name]) << #name;                                               \
    } while (0)

TEST(FsConstants, ThingFlags)
{
    auto c = LoadConstants();
    EXPECT_BIT(c, MF_NOSECTOR, MF_NOSECTOR);
    EXPECT_BIT(c, MF_NOBLOCKMAP, MF_NOBLOCKMAP);
    EXPECT_BIT(c, MF_SOLID, MF_SOLID);
    EXPECT_BIT(c, MF_SHOOTABLE, MF_SHOOTABLE);
    EXPECT_BIT(c, MF_NOCLIPLINE, MF_NOCLIPLINE);
    EXPECT_BIT(c, MF_NOCLIP, MF_NOCLIPLINE);
    EXPECT_BIT(c, MF_NOCLIPTHING, MF_NOCLIPTHING);
    EXPECT_BIT(c, MF_NOGRAVITY, MF_NOGRAVITY);
    EXPECT_BIT(c, MF_PICKUP, MF_PICKUP);
    EXPECT_BIT(c, MF_FLOAT, MF_FLOAT);
    EXPECT_BIT(c, MF_DROPOFF, MF_DROPOFF);
    EXPECT_BIT(c, MF_AMBUSH, MF_AMBUSH);
    EXPECT_BIT(c, MF_NOSPLASH, MF_NOSPLASH);
    EXPECT_BIT(c, MF_SHADOW, MF_SHADOW);
    EXPECT_BIT(c, MF_ALTSHADOW, MF_ALTSHADOW);
    EXPECT_BIT(c, MF_NOBLOOD, MF_NOBLOOD);
    EXPECT_BIT(c, MF_SPAWNCEILING, MF_SPAWNCEILING);
    EXPECT_BIT(c, MF_SPAWNFLOAT, MF_SPAWNFLOAT);
    EXPECT_BIT(c, MF_NOTDMATCH, MF_NOTDMATCH);
    EXPECT_BIT(c, MF_NORESPAWN, MF_NORESPAWN);
    EXPECT_BIT(c, MF_COUNTKILL, MF_COUNTKILL);
    EXPECT_BIT(c, MF_COUNTITEM, MF_COUNTITEM);
    EXPECT_BIT(c, MF_SPECIAL, MF_SPECIAL);
    EXPECT_BIT(c, MF_DROPPED, MF_DROPPED);
    EXPECT_BIT(c, MF_MISSILE, MF_MISSILE);
    EXPECT_BIT(c, MF_CORPSE, MF_CORPSE);
    EXPECT_BIT(c, MF_MONSTER, MF_MONSTER);
    EXPECT_BIT(c, MF_PLAYER, MF_PLAYER);
    EXPECT_BIT(c, MF_ICECORPSE, MF_ICECORPSE);
}

TEST(FsConstants, ThingFlags2)
{
    auto c = LoadConstants();
    EXPECT_BIT(c, MF2_LOGRAV, MF2_LOGRAV);
    EXPECT_BIT(c, MF2_WINDTHRUST, MF2_WINDTHRUST);
    EXPECT_BIT(c, MF2_FLOORBOUNCE, MF2_FLOORBOUNCE);
    EXPECT_BIT(c, MF2_FULLBOUNCE, MF2_FULLBOUNCE);
    EXPECT_BIT(c, MF2_SLIDE, MF2_SLIDE);
    EXPECT_BIT(c, MF2_PUSHABLE, MF2_PUSHABLE);
    EXPECT_BIT(c, MF2_CANNOTPUSH, MF2_CANNOTPUSH);
    EXPECT_BIT(c, MF2_FLOORHUGGER, MF2_FLOORHUGGER);
    EXPECT_BIT(c, MF2_CEILINGHUGGER, MF2_CEILINGHUGGER);
    EXPECT_BIT(c, MF2_NONBLASTABLE, MF2_NONBLASTABLE);
    EXPECT_BIT(c, MF2_QUICKTORETALIATE, MF2_QUICKTORETALIATE);
    EXPECT_BIT(c, MF2_NOTARGET, MF2_NOTARGET);
    EXPECT_BIT(c, MF2_FLOATBOB, MF2_FLOATBOB);
    EXPECT_BIT(c, MF2_THRUGHOST, MF2_THRUGHOST);
    EXPECT_BIT(c, MF2_RIP, MF2_RIP);
    EXPECT_BIT(c, MF2_NOPASSMOBJ, MF2_NOPASSMOBJ);
    EXPECT_BIT(c, MF2_NOTELEPORT, MF2_NOTELEPORT);
    EXPECT_BIT(c, MF2_NONSHOOTABLE, MF2_NONSHOOTABLE);
    EXPECT_BIT(c, MF2_INVULNERABLE, MF2_INVULNERABLE);
    EXPECT_BIT(c, MF2_DORMANT, MF2_DORMANT);
    EXPECT_BIT(c, MF2_CANTLEAVEFLOORPIC, MF2_CANTLEAVEFLOORPIC);
    EXPECT_BIT(c, MF2_BOSS, MF2_BOSS);
    EXPECT_BIT(c, MF2_SEEKERMISSILE, MF2_SEEKERMISSILE);
    EXPECT_BIT(c, MF2_REFLECTIVE, MF2_REFLECTIVE);
    EXPECT_BIT(c, MF2_FOOTCLIP, MF2_FOOTCLIP);
    EXPECT_BIT(c, MF2_DONTDRAW, MF2_DONTDRAW);
    EXPECT_BIT(c, MF2_NODMGTHRUST, MF2_NODMGTHRUST);
    EXPECT_BIT(c, MF2_TELESTOMP, MF2_TELESTOMP);
    EXPECT_BIT(c, MF2_IMPACT, MF2_IMPACT);
    EXPECT_BIT(c, MF2_PUSHWALL, MF2_PUSHWALL);
    EXPECT_BIT(c, MF2_MCROSS, MF2_MCROSS);
    EXPECT_BIT(c, MF2_PCROSS, MF2_PCROSS);
}

TEST(FsConstants, ExtraFlags)
{
    auto c = LoadConstants();
    EXPECT_BIT(c, MFE_ONGROUND, MFE_ONGROUND);
    EXPECT_BIT(c, MFE_ONMOBJ, MFE_ONMOBJ);
    EXPECT_BIT(c, MFE_JUSTHITFLOOR, MFE_JUSTHITFLOOR);
    EXPECT_BIT(c, MFE_JUSTHITCEILING, MFE_JUSTHITCEILING);
    EXPECT_BIT(c, MFE_TOUCHWATER, MFE_TOUCHWATER);
    EXPECT_BIT(c, MFE_UNDERWATER, MFE_UNDERWATER);
    EXPECT_BIT(c, MFE_SWIMMING, MFE_SWIMMING);
    EXPECT_BIT(c, MFE_FLY, MFE_FLY);
    EXPECT_BIT(c, MFE_INFLOAT, MFE_INFLOAT);
    EXPECT_BIT(c, MFE_SKULLFLY, MFE_SKULLFLY);
    EXPECT_BIT(c, MFE_BLASTED, MFE_BLASTED);
    EXPECT_BIT(c, MFE_ARMED, MFE_ARMED);
    EXPECT_BIT(c, MFE_JUSTHIT, MFE_JUSTHIT);
    EXPECT_BIT(c, MFE_JUSTATTACKED, MFE_JUSTATTACKED);
    EXPECT_BIT(c, MFE_IGNOREPLAYER, MFE_IGNOREPLAYER);
}

TEST(FsConstants, LineFlags)
{
    auto c = LoadConstants();
    EXPECT_BIT(c, ML_BLOCKING, ML_BLOCKING);
    EXPECT_BIT(c, ML_BLOCKMONSTERS, ML_BLOCKMONSTERS);
    EXPECT_BIT(c, ML_TWOSIDED, ML_TWOSIDED);
    EXPECT_BIT(c, ML_DONTPEGTOP, ML_DONTPEGTOP);
    EXPECT_BIT(c, ML_DONTPEGBOTTOM, ML_DONTPEGBOTTOM);
    EXPECT_BIT(c, ML_SECRET, ML_SECRET);
    EXPECT_BIT(c, ML_SOUNDBLOCK, ML_SOUNDBLOCK);
    EXPECT_BIT(c, ML_DONTDRAW, ML_DONTDRAW);
    EXPECT_BIT(c, ML_MAPPED, ML_MAPPED);
    EXPECT_BIT(c, ML_REPEAT_SPECIAL, ML_REPEAT_SPECIAL);
    // Doom's ML_ALLTRIGGER is converted to "monsters can activate" at load
    EXPECT_BIT(c, ML_ALLTRIGGER, ML_MONSTERS_CAN_ACTIVATE);
    EXPECT_EQ((int)ML_SPAC_SHIFT, c["ML_SPAC_SHIFT"]);
    EXPECT_EQ((int)SPAC_CROSS, c["SPAC_CROSS"]);
    EXPECT_EQ((int)SPAC_USE, c["SPAC_USE"]);
    EXPECT_EQ((int)SPAC_MCROSS, c["SPAC_MCROSS"]);
    EXPECT_EQ((int)SPAC_IMPACT, c["SPAC_IMPACT"]);
    EXPECT_EQ((int)SPAC_PUSH, c["SPAC_PUSH"]);
    EXPECT_EQ((int)SPAC_PCROSS, c["SPAC_PCROSS"]);
    EXPECT_EQ((int)SPAC_PASSUSE, c["SPAC_PASSUSE"]);
}
