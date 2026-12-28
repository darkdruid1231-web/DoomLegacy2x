// Engine-level tests for memory bugs found with AddressSanitizer on a joined client and a solo
// game (each test says which one).  They need no WAD: the objects are built by hand.
#include <gtest/gtest.h>

#include "w_wad.h"
#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "s_sound.h"
#include "z_zone.h"

// A map whose nodes were built at load time (p_setup.cpp) has vertexes == glvertexes: the
// renderer's vertices ARE the GL vertices.  The destructor freed that one block twice
// ("double free or corruption" when the game quit).
TEST(MapTeardown, AliasedGLVertexesAreFreedOnce)
{
    MapInfo info;
    Map *m = new Map(&info);
    m->InitThinkers();

    m->vertexes = static_cast<vertex_t *>(Z_Malloc(16 * sizeof(vertex_t), PU_LEVEL, 0));
    m->glvertexes = m->vertexes; // what p_setup.cpp does after BuildGLData()
    m->lines = static_cast<line_t *>(Z_Malloc(sizeof(line_t), PU_LEVEL, 0));
    m->sides = static_cast<side_t *>(Z_Malloc(sizeof(side_t), PU_LEVEL, 0));
    m->sectors = static_cast<sector_t *>(Z_Malloc(sizeof(sector_t), PU_LEVEL, 0));
    m->subsectors = static_cast<subsector_t *>(Z_Malloc(sizeof(subsector_t), PU_LEVEL, 0));
    m->nodes = static_cast<node_t *>(Z_Malloc(sizeof(node_t), PU_LEVEL, 0));
    m->segs = static_cast<seg_t *>(Z_Malloc(sizeof(seg_t), PU_LEVEL, 0));
    m->linebuffer = static_cast<line_t **>(Z_Malloc(sizeof(line_t *), PU_LEVEL, 0));
    m->rejectmatrix = static_cast<byte *>(Z_Malloc(16, PU_LEVEL, 0));
    m->mapthings = static_cast<mapthing_t *>(Z_Malloc(sizeof(mapthing_t), PU_LEVEL, 0));

    int before = Z_TagUsage(PU_LEVEL);
    EXPECT_GT(before, 0);

    delete m; // glibc aborts here on a double free

    EXPECT_EQ(0, Z_TagUsage(PU_LEVEL)); // everything went back, each block once
}

// A map with separate GL vertices (nodes read from the WAD) frees both blocks.
TEST(MapTeardown, SeparateGLVertexesAreStillFreed)
{
    MapInfo info;
    Map *m = new Map(&info);
    m->InitThinkers();

    m->vertexes = static_cast<vertex_t *>(Z_Malloc(16 * sizeof(vertex_t), PU_LEVEL, 0));
    m->glvertexes = static_cast<vertex_t *>(Z_Malloc(32 * sizeof(vertex_t), PU_LEVEL, 0));
    m->lines = static_cast<line_t *>(Z_Malloc(sizeof(line_t), PU_LEVEL, 0));
    m->sides = static_cast<side_t *>(Z_Malloc(sizeof(side_t), PU_LEVEL, 0));
    m->sectors = static_cast<sector_t *>(Z_Malloc(sizeof(sector_t), PU_LEVEL, 0));
    m->subsectors = static_cast<subsector_t *>(Z_Malloc(sizeof(subsector_t), PU_LEVEL, 0));
    m->nodes = static_cast<node_t *>(Z_Malloc(sizeof(node_t), PU_LEVEL, 0));
    m->segs = static_cast<seg_t *>(Z_Malloc(sizeof(seg_t), PU_LEVEL, 0));
    m->linebuffer = static_cast<line_t **>(Z_Malloc(sizeof(line_t *), PU_LEVEL, 0));
    m->rejectmatrix = static_cast<byte *>(Z_Malloc(16, PU_LEVEL, 0));
    m->mapthings = static_cast<mapthing_t *>(Z_Malloc(sizeof(mapthing_t), PU_LEVEL, 0));

    delete m;

    EXPECT_EQ(0, Z_TagUsage(PU_LEVEL)); // nothing leaked
}

// A sound item's data is lump cache memory.  While the game runs, dropping the item gives the
// memory back.
TEST(SoundItem, FreesItsDataWhileTheFileCacheLives)
{
    int before = Z_TagUsage(PU_SOUND);
    sounditem_t *t = new sounditem_t("DSTEST");
    t->data = Z_Malloc(100, PU_SOUND, 0);
    EXPECT_EQ(before + 100, Z_TagUsage(PU_SOUND));

    delete t;
    EXPECT_EQ(before, Z_TagUsage(PU_SOUND));
}

TEST(SoundItem, ANewItemHasNoData)
{ // the destructor tests data, so it must start out NULL
    sounditem_t t("DSNONE");
    EXPECT_TRUE(t.data == NULL);
    EXPECT_TRUE(t.sdata == NULL);
}

// At exit the FileCache is destroyed first and frees the lump cache; the static sound cache
// then destroyed items whose data was already gone, a second free.  Only I_Quit guarded against
// it, so any other exit() still did that.  This test must stay the last one that deletes sound
// items: the lump data counts as gone for the life of the process.
TEST(SoundItem, DoesNotFreeDataTheFileCacheAlreadyFreedAtExit)
{
    sounditem_t *t = new sounditem_t("DSEXIT");
    t->data = Z_Malloc(100, PU_SOUND, 0);

    Z_Free(t->data);      // what closing the files does with the lump cache
    { FileCache closing; } // the FileCache destructor, as exit() runs it

    delete t; // glibc aborts here on a double free
    SUCCEED();
}

// Players who never went through the setup menu (remote players on a server, a joined client)
// keep ptype -1.  PlayerInfo::Unserialize did pawn_aid[ptype] and gave the pawn a garbage
// pointer as its info; the Hexen class scan in p_setup.cpp did the same.
namespace
{
class PawnType : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        saved_mode = game.mode;
        saved_aid = pawn_aid;
        pawn_aid.assign(41, static_cast<PawnAI *>(NULL)); // as many as MakePawnAIs() makes
    }
    void TearDown() override
    {
        pawn_aid = saved_aid;
        game.mode = saved_mode;
    }
    gamemode_t saved_mode;
    std::vector<PawnAI *> saved_aid;
};
} // namespace

TEST(PawnTypeSetup, APlayerWhoNeverUsedTheMenuHasNoPawnType)
{ // the premise of the bug
    PlayerOptions o;
    EXPECT_EQ(-1, o.ptype);
}

TEST_F(PawnType, ValidTypesPassThrough)
{
    game.mode = gm_doom2;
    EXPECT_EQ(0, PawnTypeOrDefault(0));
    EXPECT_EQ(7, PawnTypeOrDefault(7));
    EXPECT_EQ(40, PawnTypeOrDefault(40));
}

TEST_F(PawnType, NoTypeGivesTheGamesDefault)
{
    game.mode = gm_doom1;
    EXPECT_EQ(0, PawnTypeOrDefault(-1));
    game.mode = gm_doom2;
    EXPECT_EQ(0, PawnTypeOrDefault(-1));
    game.mode = gm_heretic;
    EXPECT_EQ(19, PawnTypeOrDefault(-1));
    game.mode = gm_hexen;
    EXPECT_EQ(37, PawnTypeOrDefault(-1));
}

TEST_F(PawnType, OutOfRangeIsNotAnIndex)
{
    game.mode = gm_doom2;
    EXPECT_EQ(0, PawnTypeOrDefault(41));
    EXPECT_EQ(0, PawnTypeOrDefault(1000));
    EXPECT_EQ(0, PawnTypeOrDefault(-2));
    game.mode = gm_hexen;
    EXPECT_EQ(37, PawnTypeOrDefault(41));
}

TEST_F(PawnType, TheResultIsAlwaysAnIndexOfPawnAid)
{
    const int inputs[] = {-100, -1, 0, 5, 40, 41, 99999};
    const gamemode_t modes[] = {gm_none, gm_doom1, gm_doom2, gm_heretic, gm_hexen};
    for (size_t m = 0; m < sizeof(modes) / sizeof(modes[0]); m++)
    {
        game.mode = modes[m];
        for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++)
        {
            int r = PawnTypeOrDefault(inputs[i]);
            EXPECT_GE(r, 0);
            EXPECT_LT(r, int(pawn_aid.size())) << "mode " << modes[m] << " input " << inputs[i];
        }
    }
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
