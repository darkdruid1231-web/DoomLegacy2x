// Safe C++ scan fixes: favorite-weapon ammo[-1], and archive Pack() after Compress fails.
#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "d_items.h"
#include "g_game.h"
#include "g_pawn.h"
#include "g_player.h"
#include "m_archive.h"
#include "z_zone.h"

static void EngineOnce()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    Z_Init();
    game.mode = gm_doom2;
}

static void ClearWeapons(PlayerPawn *p)
{
    for (int i = 0; i < NUMWEAPONS; i++)
        p->weaponowned[i] = false;
    for (int i = 0; i < NUMAMMO; i++)
        p->ammo[i] = 0;
}

// Fist is owned from the start, default weaponpref[fist] is 1, and the fist uses
// am_noammo.  UseFavoriteWeapon used to read ammo[-1] for that slot.
TEST(FavoriteWeapon, FistWithNoAmmoTypeIsSelectable)
{
    EngineOnce();
    PlayerInfo pi(NULL);
    PlayerPawn p;
    p.player = &pi;
    p.weaponinfo = wpnlev1info;
    ClearWeapons(&p);
    p.weaponowned[wp_fist] = true;
    p.readyweapon = wp_pistol;
    p.pendingweapon = wp_none;

    p.UseFavoriteWeapon();

    EXPECT_EQ(wp_fist, p.pendingweapon);
}

TEST(FavoriteWeapon, ChainsawBeatsFistWhenOwned)
{
    EngineOnce();
    PlayerInfo pi(NULL);
    PlayerPawn p;
    p.player = &pi;
    p.weaponinfo = wpnlev1info;
    ClearWeapons(&p);
    p.weaponowned[wp_fist] = true;
    p.weaponowned[wp_chainsaw] = true;
    p.readyweapon = wp_pistol;
    p.pendingweapon = wp_none;

    p.UseFavoriteWeapon();

    // default prefs: fist 1, chainsaw 4
    EXPECT_EQ(wp_chainsaw, p.pendingweapon);
}

TEST(FavoriteWeapon, PistolWinsWhenItHasAmmo)
{
    EngineOnce();
    PlayerInfo pi(NULL);
    PlayerPawn p;
    p.player = &pi;
    p.weaponinfo = wpnlev1info;
    ClearWeapons(&p);
    p.weaponowned[wp_fist] = true;
    p.weaponowned[wp_pistol] = true;
    p.ammo[am_clip] = 20;
    p.readyweapon = wp_fist;
    p.pendingweapon = wp_none;

    p.UseFavoriteWeapon();

    EXPECT_EQ(wp_pistol, p.pendingweapon);
}

TEST(FavoriteWeapon, EmptyPistolFallsBackToFist)
{
    EngineOnce();
    PlayerInfo pi(NULL);
    PlayerPawn p;
    p.player = &pi;
    p.weaponinfo = wpnlev1info;
    ClearWeapons(&p);
    p.weaponowned[wp_fist] = true;
    p.weaponowned[wp_pistol] = true;
    p.ammo[am_clip] = 0;
    p.readyweapon = wp_pistol;
    p.pendingweapon = wp_none;

    p.UseFavoriteWeapon();

    EXPECT_EQ(wp_fist, p.pendingweapon);
}

TEST(FavoriteWeapon, AlreadyChangingWeaponIsLeftAlone)
{
    EngineOnce();
    PlayerInfo pi(NULL);
    PlayerPawn p;
    p.player = &pi;
    p.weaponinfo = wpnlev1info;
    ClearWeapons(&p);
    p.weaponowned[wp_fist] = true;
    p.readyweapon = wp_pistol;
    p.pendingweapon = wp_shotgun;

    p.UseFavoriteWeapon();

    EXPECT_EQ(wp_shotgun, p.pendingweapon);
}

TEST(FavoriteWeapon, HexenAxeNeedsNoAmmoDespiteAmmoPerShot)
{
    EngineOnce();
    PlayerInfo pi(NULL);
    PlayerPawn p;
    p.player = &pi;
    p.weaponinfo = wpnlev1info;
    ClearWeapons(&p);
    p.weaponowned[wp_timons_axe] = true;
    p.readyweapon = wp_fpunch;
    p.pendingweapon = wp_none;
    pi.options.weaponpref[wp_timons_axe] = 9;

    p.UseFavoriteWeapon();

    EXPECT_EQ(wp_timons_axe, p.pendingweapon);
}

TEST(ArchivePack, CompressedBytesOpenAgain)
{
    EngineOnce();
    LArchive out;
    out.Create("pack");
    byte payload[] = {1, 2, 3, 4, 5, 6, 7, 8};
    out.Write(payload, sizeof(payload));

    byte *buffer = NULL;
    int length = out.Compress(&buffer, 1);
    ASSERT_GT(length, 0);
    ASSERT_TRUE(buffer != NULL);

    LArchive in;
    ASSERT_TRUE(in.Open(buffer, length));
    byte got[8] = {0};
    EXPECT_EQ(8, in.Read(got, 8));
    EXPECT_EQ(0, memcmp(payload, got, 8));
    Z_Free(buffer);
}

TEST(ArchivePack, UncompressedFallbackStillOpens)
{
    EngineOnce();
    LArchive out;
    out.Create("raw");
    byte payload[] = {9, 8, 7, 6};
    out.Write(payload, sizeof(payload));

    byte *buffer = NULL;
    int length = out.Compress(&buffer, 0);
    ASSERT_GT(length, 0);
    ASSERT_TRUE(buffer != NULL);

    LArchive in;
    ASSERT_TRUE(in.Open(buffer, length));
    byte got[4] = {0};
    EXPECT_EQ(4, in.Read(got, 4));
    EXPECT_EQ(0, memcmp(payload, got, 4));
    Z_Free(buffer);
}

TEST(ArchivePack, FailedCompressLeavesBufferUnwritten)
{
    EngineOnce();
    LArchive storing;
    storing.Create("fail");
    byte payload[] = {1, 2, 3};
    storing.Write(payload, sizeof(payload));

    // Compress reports failure as -1 and does not write *result.  HubSave
    // notices that, retries uncompressed, and only then copies the bytes.
    byte *poison = reinterpret_cast<byte *>(uintptr_t(0x1));
    byte *buffer = poison;
    int length = storing.Compress(&buffer, 1);
    ASSERT_GT(length, 0);
    ASSERT_TRUE(buffer != poison);
    Z_Free(buffer);

    buffer = NULL;
    length = storing.Compress(&buffer, 0);
    ASSERT_GT(length, 0);
    ASSERT_TRUE(buffer != NULL);
    LArchive in;
    EXPECT_TRUE(in.Open(buffer, length));
    Z_Free(buffer);
}

// A file that is too short for its header, or for what the header promises, is refused, not read past its end.
TEST(SafeCppEngine, ArchiveRefusesShortFiles)
{
    LArchive storing;
    storing.Create("short");
    byte payload[64] = {1, 2, 3};
    storing.Write(payload, sizeof(payload));
    byte *buffer = NULL;
    const int length = storing.Compress(&buffer, 0);
    ASSERT_GT(length, 64);
    for (int n : {0, 33, length - 1})
    {
        std::vector<byte> cut(buffer, buffer + n);
        cut.shrink_to_fit();
        LArchive in;
        EXPECT_FALSE(in.Open(cut.data(), cut.size())) << n;
    }
    Z_Free(buffer);
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
