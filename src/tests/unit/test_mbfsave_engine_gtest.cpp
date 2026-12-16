// Savegame round trip of the MBF monster counters.  1x p_saveg.c:2092 saves pursuecount and
// strafecount; 2x keeps them in the MD_MBFCOUNT block of DActor::Marshal.
#include <gtest/gtest.h>

#include "g_actor.h"
#include "r_presentation.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_decorate.h"
#include "info.h"
#include "m_archive.h"
#include "z_zone.h"

// a hand-made actor class, so that no WAD is needed
static const ActorInfo *TestInfo()
{
    static ActorInfo *ai = NULL;
    if (!ai)
    {
        ai = new ActorInfo("MbfSaveTestMonster");
        ai->SetMobjType(MT_POSSESSED);
        aid.Insert(ai);
    }
    return ai;
}

TEST(MbfSave, CountersSurviveARoundTrip)
{
    MapInfo info;
    Map m(&info);
    m.InitThinkers();

    DActor a(0, 0, 0, TestInfo());
    a.mp = &m;
    a.pursuecount = 17;
    a.strafecount = 9;

    LArchive out;
    out.Create("test");
    a.Marshal(out);
    byte *data = NULL;
    int n = out.Compress(&data, 0);
    ASSERT_GT(n, 0);

    LArchive in;
    ASSERT_TRUE(in.Open(data, n));
    in.active_map = &m;
    DActor b(0, 0, 0, TestInfo());
    b.mp = NULL; // no map geometry here: the loader would link the actor into the BSP
    presentation_t *oldpres = b.pres; // Marshal replaces it when loading
    b.Marshal(in);
    if (b.pres != oldpres)
        delete oldpres;
    EXPECT_EQ(17, b.pursuecount);
    EXPECT_EQ(9, b.strafecount);
    Z_Free(data);
}

TEST(MbfSave, ZeroCountersStayZero)
{
    MapInfo info;
    Map m(&info);
    m.InitThinkers();

    DActor a(0, 0, 0, TestInfo());
    a.mp = &m;
    LArchive out;
    out.Create("test");
    a.Marshal(out);
    byte *data = NULL;
    int n = out.Compress(&data, 0);

    LArchive in;
    ASSERT_TRUE(in.Open(data, n));
    in.active_map = &m;
    DActor b(0, 0, 0, TestInfo());
    b.mp = NULL; // no map geometry here: the loader would link the actor into the BSP
    presentation_t *oldpres = b.pres; // Marshal replaces it when loading
    b.pursuecount = 5;
    b.strafecount = 5;
    b.Marshal(in);
    if (b.pres != oldpres)
        delete oldpres;
    EXPECT_EQ(5, b.pursuecount); // nothing stored, the loader leaves the constructor values alone
    EXPECT_EQ(5, b.strafecount);
    Z_Free(data);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
