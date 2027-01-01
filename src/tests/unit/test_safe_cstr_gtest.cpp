// Bounds-checked C library wrappers: same results as the C calls they replace.
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <string.h>
#else
#include <strings.h>
#endif

#include "safe/cstr.h"

TEST(SafeCstr, StrcasecmpMatchesLibc)
{
    EXPECT_EQ(safe::strcasecmp("Wad", "wad"), strcasecmp("Wad", "wad"));
    EXPECT_EQ(safe::strcasecmp("abc", "abd") < 0, strcasecmp("abc", "abd") < 0);
    EXPECT_EQ(safe::strncasecmp("PK3x", "pk3y", 3), strncasecmp("PK3x", "pk3y", 3));
    EXPECT_NE(safe::strncasecmp("PK3x", "pk3y", 4) == 0, true);
}

TEST(SafeCstr, CopyFillMoveMatchLibc)
{
    unsigned char src[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    unsigned char a[8] = {};
    unsigned char b[8] = {};
    safe::copy(a, src, sizeof(src));
    std::memcpy(b, src, sizeof(src));
    EXPECT_EQ(std::memcmp(a, b, sizeof(a)), 0);

    safe::fill(a, 0x5a, sizeof(a));
    std::memset(b, 0x5a, sizeof(b));
    EXPECT_EQ(std::memcmp(a, b, sizeof(a)), 0);

    unsigned char overlap_a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    unsigned char overlap_b[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    safe::move(overlap_a + 2, 6, overlap_a, 8, 6);
    std::memmove(overlap_b + 2, overlap_b, 6);
    EXPECT_EQ(std::memcmp(overlap_a, overlap_b, sizeof(overlap_a)), 0);
}

TEST(SafeCstr, CopyFromVectorUsesItsSize)
{
    std::vector<unsigned char> src(4, 9);
    unsigned char dst[4] = {};
    safe::copy(dst, sizeof(dst), src.empty() ? 0 : &src[0], src.size(), src.size());
    EXPECT_EQ(dst[0], 9);
    EXPECT_EQ(dst[3], 9);
}

TEST(SafeCstr, SnprintfMatchesLibcAndTruncates)
{
    char a[8] = {};
    char b[8] = {};
    int na = safe::snprintf(a, "SP%02d", 7);
    int nb = std::snprintf(b, sizeof(b), "SP%02d", 7);
    EXPECT_EQ(na, nb);
    EXPECT_STREQ(a, b);

    char long_a[4] = {};
    char long_b[4] = {};
    int la = safe::snprintf(long_a, "%s", "abcdef");
    int lb = std::snprintf(long_b, sizeof(long_b), "%s", "abcdef");
    EXPECT_EQ(la, lb);
    EXPECT_STREQ(long_a, long_b);
    EXPECT_EQ(long_a[3], '\0');
}

TEST(SafeCstr, SnprintfPointerOverloadUsesCallerSize)
{
    char a[8] = {};
    char b[8] = {};
    int na = safe::snprintf(a, sizeof(a), "%s", "ok");
    int nb = std::snprintf(b, sizeof(b), "%s", "ok");
    EXPECT_EQ(na, nb);
    EXPECT_STREQ(a, b);
}
