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
    byte saved_noclip[11];
    byte saved_commercial[7];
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
    // idspispopd does not fit the 7-byte Doom 2 slot, so that code is unchanged.
    EXPECT_EQ(0, memcmp(cheat_commercial_noclip_seq, saved_commercial, 7));

    // TXT_D2E1, the bogus key, the empty key, the out-of-range frame and the
    // cheat lines with no name or no '=' are warnings.
    EXPECT_GE(DEH.ErrorCount(), 4);

    ::text[TXT_GOTARMOR] = saved_armor;
    ::text[TXT_QUITMSG] = saved_quit;
    const_cast<weaponstate_t *>(flash)->tics = saved_tics;
    memcpy(cheat_noclip_seq, saved_noclip, sizeof saved_noclip);
    memcpy(cheat_commercial_noclip_seq, saved_commercial, sizeof saved_commercial);
}
