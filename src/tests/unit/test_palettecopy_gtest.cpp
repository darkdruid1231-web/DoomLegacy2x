// OGLRenderer used to keep a pointer into the shared PLAYPAL lump cache entry.  Video::LoadPalette
// frees that entry after use, so the automap's line colours were read from freed memory and the
// renderer's destructor freed the block a second time.  The renderer now owns a copy.
#include <gtest/gtest.h>
#include <stdlib.h>
#include <string.h>
#include "palettecopy.h"

using namespace palettecopy;

TEST(PaletteCopy, CopiesTheFirstPalette)
{
    uint8_t lump[BYTES];
    for (size_t i = 0; i < BYTES; i++)
        lump[i] = uint8_t(i * 7 + 1);

    std::vector<uint8_t> c = Copy(lump, sizeof(lump));
    ASSERT_EQ(BYTES, c.size());
    EXPECT_EQ(0, memcmp(&c[0], lump, BYTES));
}

TEST(PaletteCopy, SurvivesTheSourceBeingFreed)
{ // the bug: the lump cache entry was freed under the renderer
    uint8_t *lump = static_cast<uint8_t *>(malloc(BYTES));
    for (size_t i = 0; i < BYTES; i++)
        lump[i] = uint8_t(255 - (i % 251));

    std::vector<uint8_t> c = Copy(lump, BYTES);
    memset(lump, 0xEE, BYTES); // what a freed block's contents may become
    free(lump);

    for (size_t i = 0; i < BYTES; i++)
        ASSERT_EQ(uint8_t(255 - (i % 251)), c[i]) << "entry byte " << i;
}

TEST(PaletteCopy, ChangingTheSourceDoesNotChangeTheCopy)
{
    uint8_t lump[BYTES];
    memset(lump, 0x40, sizeof(lump));
    std::vector<uint8_t> c = Copy(lump, sizeof(lump));
    lump[0] = 0x99;
    EXPECT_EQ(0x40, c[0]);
}

TEST(PaletteCopy, RealPLAYPALHasFourteenPalettesAndOnlyTheFirstIsCopied)
{ // the lump of Doom is 14 palettes of 768 bytes
    std::vector<uint8_t> lump(14 * BYTES);
    for (size_t i = 0; i < lump.size(); i++)
        lump[i] = uint8_t(i / BYTES + 1); // palette number
    std::vector<uint8_t> c = Copy(&lump[0], lump.size());
    ASSERT_EQ(BYTES, c.size());
    for (size_t i = 0; i < BYTES; i++)
        ASSERT_EQ(1, c[i]);
}

TEST(PaletteCopy, ShortLumpIsPaddedWithBlack)
{
    uint8_t lump[BYTES]; // only the first 30 bytes belong to the lump, the rest must not be read
    memset(lump, 0xAB, sizeof(lump));
    std::vector<uint8_t> c = Copy(lump, 30);
    ASSERT_EQ(BYTES, c.size());
    EXPECT_EQ(0xAB, c[29]);
    EXPECT_EQ(0, c[30]);
    EXPECT_EQ(0, c[BYTES - 1]);
}

TEST(PaletteCopy, MissingLumpGivesABlackPalette)
{
    std::vector<uint8_t> c = Copy(NULL, 0);
    ASSERT_EQ(BYTES, c.size());
    for (size_t i = 0; i < BYTES; i++)
        ASSERT_EQ(0, c[i]);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
