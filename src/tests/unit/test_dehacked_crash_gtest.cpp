// Freedoom 0.13's DEHACKED lump. The [STRINGS] section ends on TXT_D2E1 and the
// next record is "Cheat 0" / "No Clipping 1 = idclip". The cheat reader called
// strcasecmp on a null token and segfaulted. Unknown strings and a code that
// does not fit its slot are warnings.
#include <gtest/gtest.h>

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "dehacked.h"
#include "dstrings.h"
#include "info.h"
#include "sounds.h"
#include "z_zone.h"

extern byte cheat_noclip_seq[];
extern byte cheat_commercial_noclip_seq[];

static std::string FixtureText()
{
    std::string path = __FILE__;
    std::string::size_type slash = path.rfind('/');
    path = path.substr(0, slash) + "/../fixtures/freedoom_deh_tail.deh";
    FILE *fp = fopen(path.c_str(), "rb");
    EXPECT_TRUE(fp != NULL) << path;
    if (!fp)
        return std::string();
    std::string text;
    char buf[512];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, fp)) > 0)
        text.append(buf, n);
    fclose(fp);
    return text;
}

TEST(DehackedFreedoom, StringsAndCheatDoNotCrash)
{
    const char *saved_armor = text[TXT_GOTARMOR];
    const char *saved_quit = text[TXT_QUITMSG];
    const weaponstate_t *flash = DEH_FrameToWeaponState(47);
    ASSERT_TRUE(flash != NULL);
    int saved_tics = flash->tics;
    byte saved_noclip[16];
    byte saved_commercial[16];
    memcpy(saved_noclip, cheat_noclip_seq, sizeof saved_noclip);
    memcpy(saved_commercial, cheat_commercial_noclip_seq, sizeof saved_commercial);

    std::string text = FixtureText();
    ASSERT_FALSE(text.empty());
    ASSERT_TRUE(DEH.LoadDehackedText(text.data(), (int)text.size()));

    EXPECT_STREQ("Put on a force field vest.", ::text[TXT_GOTARMOR]);
    EXPECT_STREQ("line one line two", ::text[TXT_QUITMSG]);
    EXPECT_STREQ("E1M1: Outer Prison", DEH.StoredMapName("E1M1"));
    // Frame 47 is a weapon frame (the super-shotgun flash Freedoom shortens).
    EXPECT_EQ(4, flash->tics);

    // "No Clipping 1 = idclip" lands in the Doom 1 slot.
    EXPECT_EQ(0, memcmp(cheat_noclip_seq, "idclip", 6));
    EXPECT_EQ(0xff, cheat_noclip_seq[6]);
    // The Doom 2 slot is longer than the original "idclip", so idspispopd fits.
    EXPECT_EQ(0, memcmp(cheat_commercial_noclip_seq, "idspispopd", 10));
    EXPECT_EQ(0xff, cheat_commercial_noclip_seq[10]);

    // TXT_D2E1, the bogus key, the empty key, the out-of-range frame and the
    // cheat lines with no name or no '=' are warnings.
    EXPECT_GE(DEH.ErrorCount(), 4);

    // ApplyBexString stores Z_StrDup copies in text[]. Restoring the original
    // literals drops those copies, so free them first. The originals are
    // string literals and must not be freed.
    if (::text[TXT_GOTARMOR] != saved_armor)
        Z_Free(const_cast<char *>(::text[TXT_GOTARMOR]));
    if (::text[TXT_QUITMSG] != saved_quit)
        Z_Free(const_cast<char *>(::text[TXT_QUITMSG]));
    ::text[TXT_GOTARMOR] = saved_armor;
    ::text[TXT_QUITMSG] = saved_quit;
    const_cast<weaponstate_t *>(flash)->tics = saved_tics;
    memcpy(cheat_noclip_seq, saved_noclip, sizeof saved_noclip);
    memcpy(cheat_commercial_noclip_seq, saved_commercial, sizeof saved_commercial);
}

TEST(DehackedFreedoom, StoryNamesObituariesAndQuietList)
{
    const char *lump =
        "[STRINGS]\n"
        "E1TEXT = Free at last!\\nNext episode.\n"
        "PHUSTR_1 = Containment Area\n"
        "HUSTR_1 = Entryway\n"
        "OB_ZOMBIE = %o was killed by a zombie.\n"
        "OB_MPFIST = %o was beaten up by %k.\n"
        "STARTUP5 = banner\n"
        "TAG_FIST = Fist\n"
        "QUITMSG9 = still here?\n"
        "OB_STEALTHZOMBIE = %o saw a shadow.\n"
        "NOT_A_REAL_BEX_KEY = nope\n";
    ASSERT_TRUE(DEH.LoadDehackedText(lump, (int)strlen(lump)));
    const char *story = DEH.StoredKeyed("E1TEXT");
    ASSERT_TRUE(story != NULL);
    EXPECT_NE((const char *)NULL, strstr(story, "Free at last!\nNext episode."));
    EXPECT_STREQ("Containment Area", DEH.StoredMapName("MAP01", 'P'));
    EXPECT_STREQ("Entryway", DEH.StoredMapName("MAP01", 'H'));
    const char *zombie = DEH.StoredKeyed("OB_ZOMBIE");
    ASSERT_TRUE(zombie != NULL);
    EXPECT_STREQ("%s was killed by a zombie.", zombie);
    EXPECT_STREQ("%s was beaten up by %s.", text[TXT_DEATHMSG_FIST]);
    // STARTUP5, TAG_FIST, QUITMSG9, OB_STEALTHZOMBIE. One real unknown key.
    EXPECT_EQ(4, DEH.QuietCount());
    EXPECT_EQ(1, DEH.ErrorCount());
}

// A Text block renames a music lump by its short name ("e1m1", without the "D_"),
// as in 1x (dehacked.c read_text: len1 and len2 at most 6, exact match against the
// original names).  2x compared against "D_E1M1", and wrote into the literal.
TEST(DehackedMusic, TextRenamesAMusicLumpByItsShortName)
{
    const char *lump = "Text 4 4\ne1m1e2m7\n"
                       "Text 4 4\ne1m2e1m3\n" // swap two: the old name is the original one
                       "Text 4 4\ne1m3e1m2\n"
                       "Text 6 6\nD_E1M4D_E1M5\n"; // not a short name: ignored, no crash
    ASSERT_TRUE(DEH.LoadDehackedText(lump, (int)strlen(lump)));

    EXPECT_STREQ("D_E2M7", MusicNames[mus_e1m1]);
    EXPECT_STREQ("D_E1M3", MusicNames[mus_e1m2]);
    EXPECT_STREQ("D_E1M2", MusicNames[mus_e1m3]);
    EXPECT_STREQ("D_E1M4", MusicNames[mus_e1m4]);

    // Level music is asked for by lump name (MapInfo), so that is renamed too, once
    EXPECT_STREQ("D_E2M7", S_MusicLumpName("D_E1M1"));
    EXPECT_STREQ("D_E1M3", S_MusicLumpName("D_E1M2"));
    EXPECT_STREQ("D_E1M2", S_MusicLumpName("d_e1m3"));
    EXPECT_STREQ("D_RUNNIN", S_MusicLumpName("D_RUNNIN"));
}
