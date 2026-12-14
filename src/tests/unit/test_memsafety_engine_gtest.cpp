// Engine-level tests for memory bugs found with AddressSanitizer on a joined client and a solo
// game (each test says which one).  They need no WAD: the objects are built by hand.
#include <gtest/gtest.h>

#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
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
// then destroyed items whose data was already gone, a second free.  I_Quit calls
// S_MarkSoundCacheDead() before exit().  This test must stay the last one that deletes sound items:
// the flag is for the life of the process.
TEST(SoundItem, DoesNotFreeDataTheFileCacheAlreadyFreedAtExit)
{
    sounditem_t *t = new sounditem_t("DSEXIT");
    t->data = Z_Malloc(100, PU_SOUND, 0);

    Z_Free(t->data); // the FileCache destructor
    S_MarkSoundCacheDead();

    delete t; // glibc aborts here on a double free without the flag
    SUCCEED();
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
