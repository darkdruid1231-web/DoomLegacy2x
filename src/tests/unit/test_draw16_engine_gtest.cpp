// The highcolor (16 bit) software drawers, #68.  R_DrawColumn_16 read the 8-bit wall column as
// 16-bit values and indexed a half-size table with them, which crashed in a plain solo game on
// the first wall; the sky column drew a constant colour.  1x (r_draw16.c) maps every pixel as
// color8to16[ colormap[ source[...] ] ]; these tests pin that on a small hand-made framebuffer.
#include <gtest/gtest.h>

#include <string.h>
#include <vector>

#include "command.h"
#include "g_game.h"
#include "st_lib.h"
#include "cvars.h"
#include "i_video.h"
#include "r_data.h"
#include "r_draw.h"
#include "r_fogwater.h"
#include "r_main.h"
#include "r_plane.h"
#include "r_sky.h"
#include "sounds.h"
#include "r_sprite.h"
#include "hardware/hw_lightdefs.h"
#include "info.h"
#include "screen.h"
#include "swpixel.h"
#include "v_video.h"
#include "z_zone.h"

extern short color8to16[256];

namespace
{
const int W = 16, H = 16;

class Draw16 : public ::testing::Test
{
  protected:
    short fb[W * H];
    byte *rows[H];
    byte **saved_ylookup;
    int saved_width, saved_bpp, saved_centery;
    int saved_colofs[W];
    lighttable_t cmap[256];
    byte src[512];

    void SetUp() override
    {
        saved_ylookup = ylookup;
        saved_width = vid.width;
        saved_bpp = vid.BytesPerPixel;
        saved_centery = centery;
        memcpy(saved_colofs, columnofs, sizeof(saved_colofs));

        memset(fb, 0x55, sizeof(fb));
        for (int y = 0; y < H; y++)
            rows[y] = reinterpret_cast<byte *>(fb + y * W);
        ylookup = rows;
        vid.width = W;
        vid.height = H;
        vid.BytesPerPixel = 2;
        centery = 0;
        for (int x = 0; x < W; x++)
            columnofs[x] = x * 2;

        // an invertible palette and a "light" map that is not the identity
        for (int i = 0; i < 256; i++)
        {
            color8to16[i] = short(0x1000 + i);
            cmap[i] = lighttable_t((i + 7) & 255);
        }
        for (int i = 0; i < 512; i++)
            src[i] = byte(i * 3);
        dc_colormap = cmap;
        dc_source = src;
        dc_texheight = 128;
        ds_colormap = cmap;
        ds_source = src;
    }
    void TearDown() override
    {
        ylookup = saved_ylookup;
        vid.width = saved_width;
        vid.BytesPerPixel = saved_bpp;
        centery = saved_centery;
        memcpy(columnofs, saved_colofs, sizeof(saved_colofs));
    }
    short Expected(int srcindex) { return color8to16[cmap[src[srcindex]]]; }
};
} // namespace

TEST_F(Draw16, WallColumnMapsSourceThroughColormapToHighcolor)
{
    dc_x = 3;
    dc_yl = 2;
    dc_yh = 9;
    dc_iscale = fixed_t(1);
    dc_texturemid = fixed_t(5);
    R_DrawColumn_16();
    for (int y = dc_yl; y <= dc_yh; y++)
        EXPECT_EQ(Expected(5 + (y - centery)), fb[y * W + 3]) << "row " << y;
    EXPECT_EQ(0x5555, fb[1 * W + 3]); // nothing outside the column
    EXPECT_EQ(0x5555, fb[10 * W + 3]);
    EXPECT_EQ(0x5555, fb[5 * W + 4]);
}

TEST_F(Draw16, WallColumnWrapsAtTheTextureHeight)
{
    dc_x = 0;
    dc_yl = 0;
    dc_yh = 15;
    dc_iscale = fixed_t(1);
    dc_texturemid = fixed_t(126);
    dc_texheight = 128;
    R_DrawColumn_16();
    EXPECT_EQ(Expected(126), fb[0]);
    EXPECT_EQ(Expected(127), fb[1 * W]);
    EXPECT_EQ(Expected(0), fb[2 * W]);
}

TEST_F(Draw16, WallColumnOfATallTextureIsNotCutAt128)
{
    dc_x = 0;
    dc_yl = 0;
    dc_yh = 3;
    dc_iscale = fixed_t(1);
    dc_texturemid = fixed_t(200);
    dc_texheight = 256;
    R_DrawColumn_16();
    EXPECT_EQ(Expected(200), fb[0]);
    EXPECT_EQ(Expected(203), fb[3 * W]);
}

TEST_F(Draw16, SkyColumnDrawsTheSkyNotAConstant)
{
    dc_x = 5;
    dc_yl = 0;
    dc_yh = 7;
    dc_iscale = fixed_t(1);
    dc_texturemid = fixed_t(10);
    dc_texheight = 128;
    R_DrawSkyColumn_16();
    for (int y = 0; y <= 7; y++)
        EXPECT_EQ(Expected(10 + y), fb[y * W + 5]) << "row " << y;
}

TEST_F(Draw16, SkyColumnWrapsAGenerated240RowColumn)
{
    // A 256-row mask would read src[240] here. The generated sky is 240 rows.
    dc_x = 1;
    dc_yl = 0;
    dc_yh = 3;
    dc_iscale = fixed_t(1);
    dc_texturemid = fixed_t(238);
    dc_texheight = 240;
    src[238] = 10;
    src[239] = 11;
    src[0] = 12;
    src[1] = 13;
    src[240] = 99;
    R_DrawSkyColumn_16();
    EXPECT_EQ(Expected(238), fb[0 * W + 1]);
    EXPECT_EQ(Expected(239), fb[1 * W + 1]);
    EXPECT_EQ(Expected(0), fb[2 * W + 1]);
    EXPECT_EQ(Expected(1), fb[3 * W + 1]);
}

TEST(SoftwareLights, CoronaColourFollowsTheSprite)
{
    SpriteCoronaInfo red, blue;
    EXPECT_TRUE(LookupSpriteCorona(SPR_TRED, red));
    EXPECT_TRUE(LookupSpriteCorona(SPR_TBLU, blue));
    EXPECT_GT(red.r, red.b);
    EXPECT_GT(blue.b, blue.r);
    EXPECT_FALSE(LookupSpriteCorona(SPR_PLAY, red));
}

TEST(SoftwareSkins, TranslationRangeAndNamedColour)
{
    byte *range = R_BuildSkinTranslation("name = redplayer\ntranslation = 112:127=32:47\n");
    ASSERT_TRUE(range != NULL);
    EXPECT_EQ(32, range[112]);
    EXPECT_EQ(47, range[127]);
    EXPECT_EQ(0, range[0]);
    Z_Free(range);

    byte *named = R_BuildSkinTranslation("color = blue\n");
    ASSERT_TRUE(named != NULL);
    EXPECT_EQ(0xc0, named[112]);
    EXPECT_EQ(0xc0 + 15, named[127]);
    Z_Free(named);

    EXPECT_EQ(NULL, R_BuildSkinTranslation("name = plain\nsprite = PLAY\n"));
}

TEST(PlayerColors, MonstersTakeThemElsewhereThanTheMarine)
{
    EXPECT_FALSE(R_IsSpecies("PLAY"));
    EXPECT_EQ(R_PlayerTranslation(3, 0, false), R_PlayerTranslation(3, 0, false, "PLAY"));
    EXPECT_TRUE(R_PlayerTranslation(0, 0, false, "TROO") == NULL); // the first color: as it is

    byte saved[sizeof(translationtables)];
    memcpy(saved, translationtables, sizeof(saved));
    for (int c = 0; c < MAXSKINCOLORS; c++)
        for (int i = 0; i < 256; i++)
            translationtables[c][i] = byte(i >= 112 && i < 128 ? (c == 3 ? 32 : 192) + i - 112 : i);
    byte pal[768] = {};
    int count[256] = {};
    bool part[256] = {};
    for (int i = 64; i < 80; i++) // an imp's browns, light to dark
    {
        pal[i * 3] = byte(240 - (i - 64) * 14);
        count[i] = 10;
        part[i] = true;
    }
    static byte tables[MAXSKINCOLORS * 256];
    R_BuildColorTables(count, pal, part, tables);
    const byte *red = tables + 3 * 256, *blue = tables + 8 * 256;
    EXPECT_EQ(32, red[64]); // the lightest
    for (int i = 64; i < 80; i++)
    {
        EXPECT_TRUE(red[i] >= 32 && red[i] < 48) << i;
        EXPECT_EQ(red[i] - 32, blue[i] - 192) << i;
        EXPECT_TRUE(i == 64 || red[i] >= red[i - 1]) << i;
    }
    EXPECT_GT(red[79], 40);
    EXPECT_EQ(63, red[63]);
    EXPECT_EQ(112, red[112]) << "green eyes stay";
    memcpy(translationtables, saved, sizeof(saved));
}

TEST(PlayerColors, CommonHue)
{
    byte pal[768] = {};
    auto set = [&pal](int i, int r, int g, int b) { pal[i * 3] = r, pal[i * 3 + 1] = g, pal[i * 3 + 2] = b; };
    set(1, 150, 100, 50); // brown skin
    set(2, 90, 60, 30);
    set(3, 255, 0, 0); // eyes
    set(4, 120, 120, 120); // metal
    set(5, 0, 0, 200);
    int count[256] = {};
    count[0] = 500, count[1] = 60, count[2] = 50, count[3] = 5, count[4] = 70, count[5] = 10;
    bool part[256];
    R_CommonHue(count, pal, part);
    EXPECT_TRUE(part[1] && part[2]);
    EXPECT_FALSE(part[0] || part[4] || part[5]);
    count[4] = 900; // nearly all metal
    R_CommonHue(count, pal, part);
    EXPECT_TRUE(part[4]);
    EXPECT_FALSE(part[1] || part[5]);
}

namespace
{
struct Slider : HudSlider
{
    Slider(const int *v) : HudSlider(0, 0, v, 0, 100, NULL) {}
    void Draw() override { oldval = cval; }
    int At() const { return cval; }
};
} // namespace

TEST(Hud, TheHealthMarkerMovesWithTheTicsNotTheFrames)
{
    const tic_t was = game.tic;
    int health = 100;
    Slider s(&health);
    game.tic = 1000;
    for (int frame = 0; frame < 4; frame++)
        s.Update(true);
    EXPECT_EQ(8, s.At());
    game.tic++;
    s.Update(true);
    EXPECT_EQ(16, s.At());
    game.tic = was;
}

TEST(FogWater, HashTextureBuildsAnEffect)
{
    R_Clear_FW_effect();
    int id = R_Create_FW_effect(301, "#128F");
    EXPECT_GT(id, 4);
    EXPECT_EQ(128, R_GetFWAlpha(id));
    EXPECT_EQ(FW_fogdust, R_GetFWEffect(id));
    EXPECT_TRUE(R_FW_IsFog(R_GetFWEffect(id)));
    EXPECT_EQ(1, R_Create_FW_effect(301, "WATER0"));
}

TEST(SkinSounds, SlotsAndReplacementLumps)
{
    EXPECT_EQ((int)skin_t::SKSPLPAIN, R_SkinSoundSlot("plpain"));
    EXPECT_EQ((int)skin_t::SKSPLPAIN, R_SkinSoundSlot("DSPLPAIN"));
    EXPECT_EQ((int)skin_t::SKSOUCH, R_SkinSoundSlot("dsouch"));
    EXPECT_EQ((int)skin_t::SKSJUMP, R_SkinSoundSlot("jump"));
    EXPECT_EQ(-1, R_SkinSoundSlot("pistol"));
    EXPECT_EQ(-1, R_SkinSoundSlot("ds"));

    int id = S_AddSkinSound("ouch2");
    EXPECT_GT(id, 0);
    EXPECT_EQ(id, S_AddSkinSound("OUCH2"));
    const char *lump = S_GetSoundLump(id);
    ASSERT_TRUE(lump != NULL);
    EXPECT_STREQ("DSOUCH2", lump);

    // A normal DSPLPAIN is redirected through the skin table the way S_StartSound does.
    const int base = 9001;
    S_AddDehSound(base, "PLPAIN", 64);
    ASSERT_TRUE(S_GetSoundLump(base) != NULL);
    EXPECT_STREQ("DSPLPAIN", S_GetSoundLump(base));
    int soundsid[skin_t::NUMSKINSOUNDS];
    memset(soundsid, 0, sizeof(soundsid));
    EXPECT_EQ(base, S_ResolveSkinSound(base, soundsid));
    soundsid[skin_t::SKSPLPAIN] = id;
    EXPECT_EQ(id, S_ResolveSkinSound(base, soundsid));
    EXPECT_EQ(base, S_ResolveSkinSound(base, NULL));
}

TEST(SkyGen, BlobExtendsASolidRunPastTheSource)
{
    // A run only a few columns wide is pinched shut by the 1.x slope (about 6
    // columns per row near the texture). A 33-column run survives one step.
    const int tw = 64, th = 8;
    byte cols[tw * th];
    memset(cols, 7, sizeof(cols));
    for (int r = 0; r < th; r++)
        for (int c = 8; c <= 40; c++)
            cols[c * th + r] = 20;
    byte *pict = R_SkyGen_FromColumns(cols, tw, th, 12);
    ASSERT_TRUE(pict != NULL);
    // Source band starts at row 240-12-8 = 220. The blob walk paints the row above it.
    const int sky_top = 240 - 12 - th;
    uint32_t *colofs = reinterpret_cast<uint32_t *>(pict);
    bool extended = false;
    for (int c = 8; c <= 40; c++)
    {
        byte *col = pict + colofs[c];
        if (col[sky_top - 1] == 20)
            extended = true;
        EXPECT_EQ(20, col[sky_top]) << "source row kept in column " << c;
    }
    EXPECT_EQ(7, (pict + colofs[0])[sky_top]);
    EXPECT_TRUE(extended);
    byte *again = R_SkyGen_FromColumns(cols, tw, th, 12);
    ASSERT_TRUE(again != NULL);
    uint32_t *aofs = reinterpret_cast<uint32_t *>(pict);
    uint32_t *bofs = reinterpret_cast<uint32_t *>(again);
    for (int c = 0; c < tw; c++)
        EXPECT_EQ(0, memcmp(pict + aofs[c], again + bofs[c], 240)) << "column " << c;
    Z_Free(pict);
    Z_Free(again);

    R_SkyGen_ResetRandom();
    EXPECT_EQ(44429, R_SkyGen_Random());
    EXPECT_EQ(17655, R_SkyGen_Random());
    EXPECT_EQ(45512, R_SkyGen_Random());
    EXPECT_EQ(64688, R_SkyGen_Random());
}

// A sky in memory. Counts the reads of its software data, which OpenGL must not see.
class FakeSky : public Texture
{
  public:
    byte *data;
    int reads;
    FakeSky(int h) : Texture("FAKESKY"), reads(0)
    {
        width = 256;
        height = h;
        InitializeTexture();
        data = static_cast<byte *>(Z_Malloc(width * h, PU_STATIC, NULL));
        for (int c = 0; c < width; c++)
            for (int r = 0; r < h; r++)
                data[c * h + r] = (byte)(r + 1);
    }
    byte *GetData() override
    {
        reads++;
        if (!pixels) // kept, as the real ones do
        {
            pixels = static_cast<byte *>(Z_Malloc(width * height, PU_STATIC, NULL));
            memcpy(pixels, data, width * height);
        }
        return pixels;
    }
    bool Kept() const
    {
        return pixels != NULL;
    }
};

class SkySetup : public ::testing::Test
{
  protected:
    int saved_mode, saved_skygen;
    void SetUp() override
    {
        saved_mode = rendermode;
        saved_skygen = cv_skygen.value;
        rendermode = render_soft;
        cv_skygen.value = 0;
    }
    void TearDown() override
    {
        rendermode = static_cast<decltype(rendermode)>(saved_mode);
        cv_skygen.value = saved_skygen;
    }
    // the materials live as long as the program, as the engine's do
    static Material *Sky(FakeSky *t)
    {
        // LeakSanitizer looks for them after the statics are gone, so the list stays too
        static std::vector<Material *> &kept = *new std::vector<Material *>;
        kept.push_back(new Material("FAKESKY", t, 1, 1, TEX_wall));
        return kept.back();
    }
};

TEST_F(SkySetup, GeneratedSkyShowsTheSourceAtTheHorizon)
{
    Material *m = Sky(new FakeSky(128));
    R_SetupSkyDraw(m);
    ASSERT_EQ(240, R_SkyGen_Height());
    // Horizon row 100 of the source is row 200 of the picture. With 100 the view showed only
    // the fill above the source: Doom II skies were one flat colour.
    EXPECT_EQ(200, skytexturemid);
    EXPECT_EQ(100 + 1, R_SkyGen_GetColumn(0)[skytexturemid]);
    EXPECT_FLOAT_EQ(1, skyyscale);
}

TEST_F(SkySetup, OnlyStretchScalesAndItDoesNotAddUp)
{
    Material *m = Sky(new FakeSky(128));
    cv_skygen.value = 250;
    R_SetupSkyDraw(m);
    R_SetupSkyDraw(m);
    EXPECT_FLOAT_EQ(0.5f, skyyscale);
    EXPECT_FLOAT_EQ(1, m->tex[0].yscale);
    EXPECT_EQ(100, skytexturemid);
    cv_skygen.value = 248;
    R_SetupSkyDraw(m);
    EXPECT_FLOAT_EQ(1, skyyscale);
}

TEST_F(SkySetup, NoPictureIsLeftFromTheSkyBefore)
{
    Material *m = Sky(new FakeSky(128));
    R_SetupSkyDraw(m);
    ASSERT_TRUE(R_SkyGen_GetColumn(0) != NULL);
    cv_skygen.value = 248;
    R_SetupSkyDraw(m);
    EXPECT_TRUE(R_SkyGen_GetColumn(0) == NULL);

    // a tall sky is drawn as it is
    cv_skygen.value = 0;
    R_SetupSkyDraw(Sky(new FakeSky(240)));
    EXPECT_TRUE(R_SkyGen_GetColumn(0) == NULL);
    EXPECT_EQ(200, skytexturemid);
}

TEST_F(SkySetup, OpenGLFindsNoSoftwareDataInTheTexture)
{
    // GLPrepare would take it for its own: the sky came out white
    FakeSky *t = new FakeSky(128);
    rendermode = render_opengl;
    R_SetupSkyDraw(Sky(t));
    EXPECT_FALSE(t->Kept());
    EXPECT_TRUE(R_SkyGen_GetColumn(0) != NULL);
    EXPECT_EQ(200, skytexturemid);
}

TEST(OldWater, SpanMixesTheScreenCopyWithTheFlat)
{
    const int W = 8, H = 4;
    byte view[W * H];
    byte copy[W * H];
    byte *rows[H];
    byte **saved_ylookup = ylookup;
    int saved_w = vid.width, saved_h = vid.height, saved_bpp = vid.BytesPerPixel;
    int saved_col[W];
    memcpy(saved_col, columnofs, sizeof(saved_col));
    memset(view, 0, sizeof(view));
    memset(copy, 100, sizeof(copy));
    byte flat[64 * 64];
    memset(flat, 168, sizeof(flat));
    std::vector<byte> mix(256 * 256, 7), shade(256, 9);
    mix[(168 << 8) + 100] = 42;
    shade[42] = 105;
    byte *saved_mix = ds_transmap, *saved_shade = ds_colormap;
    ds_transmap = mix.data();
    ds_colormap = shade.data();
    for (int y = 0; y < H; y++)
        rows[y] = view + y * W;
    ylookup = rows;
    vid.width = W;
    vid.height = H;
    vid.BytesPerPixel = 1;
    for (int x = 0; x < W; x++)
        columnofs[x] = x;
    R_SetWaterScreen(copy);
    ds_source = flat;
    ds_xbits = 6;
    ds_ybits = 6;
    ds_xfrac.setvalue(0);
    ds_yfrac.setvalue(0);
    ds_xstep.setvalue(0);
    ds_ystep.setvalue(0);
    ds_x1 = 1;
    ds_x2 = 3;
    ds_y = 2;
    R_DrawWaterSpan_8();
    EXPECT_EQ(105, view[2 * W + 1]);
    EXPECT_EQ(105, view[2 * W + 3]);
    EXPECT_EQ(0, view[2 * W + 0]);
    R_SetWaterScreen(NULL);
    ds_transmap = saved_mix;
    ds_colormap = saved_shade;
    ylookup = saved_ylookup;
    vid.width = saved_w;
    vid.height = saved_h;
    vid.BytesPerPixel = saved_bpp;
    memcpy(columnofs, saved_col, sizeof(saved_col));
}

TEST_F(Draw16, SpanMapsFlatThroughColormapToHighcolor)
{
    // a 64x64 flat that is a ramp along its first row
    static byte flat[64 * 64];
    for (int i = 0; i < 64 * 64; i++)
        flat[i] = byte(i);
    ds_source = flat;
    ds_xbits = ds_ybits = 6;
    ds_y = 4;
    ds_x1 = 2;
    ds_x2 = 9;
    ds_xfrac = fixed_t(0);
    ds_yfrac = fixed_t(0);
    ds_xstep = fixed_t(1);
    ds_ystep = fixed_t(0);
    R_DrawSpan_16();
    for (int x = ds_x1; x <= ds_x2; x++)
    {
        int texel = x - ds_x1; // moving one texel along u per pixel
        bool found = false;
        for (int s = 0; s < 64 * 64 && !found; s++)
            found = (color8to16[cmap[flat[s]]] == fb[4 * W + x]) && (s == texel || s == texel * 64);
        EXPECT_TRUE(found) << "x " << x;
    }
    EXPECT_EQ(0x5555, fb[4 * W + 1]);
    EXPECT_EQ(0x5555, fb[4 * W + 10]);
}

// ---------------------------------------------------------------------------------------------
// DrawPatchData, the software drawer for Doom patches (#68, found by AddressSanitizer on the
// crosshair of the first frame of a solo game).  The old loop drew as many rows per post as fit
// in the destination, so it read past the end of each post and finally past the patch.
namespace
{
// 3 wide, 6 tall.  col 0: rows 1-2 = 'A','B' and row 4 = 'C'; col 1: empty; col 2: rows 0-5 = 1..6
struct TestPatch
{
    byte d[128];
    size_t len;
    TestPatch()
    {
        memset(d, 0, sizeof(d));
        short hdr[4] = {3, 6, 0, 0};
        memcpy(d, hdr, 8);
        size_t pos = 8 + 3 * 4;
        auto col = [&](int i) {
            uint32_t o = uint32_t(pos);
            memcpy(d + 8 + 4 * i, &o, 4);
        };
        auto post = [&](int top, const char *px, int n) {
            d[pos++] = byte(top);
            d[pos++] = byte(n);
            d[pos++] = 0;
            for (int i = 0; i < n; i++)
                d[pos++] = byte(px[i]);
            d[pos++] = 0;
        };
        col(0);
        post(1, "AB", 2);
        post(4, "C", 1);
        d[pos++] = 0xff;
        col(1);
        d[pos++] = 0xff;
        col(2);
        post(0, "\1\2\3\4\5\6", 6);
        d[pos++] = 0xff;
        len = pos;
    }
};
} // namespace

TEST(PatchDraw, UnscaledPostsLandOnTheirRows)
{
    TestPatch p;
    byte fb[3 * 6];
    memset(fb, '.', sizeof(fb));
    vid.width = 3;
    DrawPatchData(p.d, p.len, fb, fb + 3, fb + 18, fixed_t(0), fixed_t(0), fixed_t(1), fixed_t(1), 0);
    EXPECT_EQ('.', fb[0 * 3 + 0]);
    EXPECT_EQ('A', fb[1 * 3 + 0]);
    EXPECT_EQ('B', fb[2 * 3 + 0]);
    EXPECT_EQ('.', fb[3 * 3 + 0]);
    EXPECT_EQ('C', fb[4 * 3 + 0]);
    EXPECT_EQ('.', fb[5 * 3 + 0]);
    for (int r = 0; r < 6; r++)
    {
        EXPECT_EQ('.', fb[r * 3 + 1]) << "empty column, row " << r;
        EXPECT_EQ(r + 1, fb[r * 3 + 2]) << "row " << r;
    }
}

TEST(PatchDraw, NeverReadsPastThePatchWhenTheDestinationIsTaller)
{
    // the destination has 20 rows; the patch only 6.  The patch lives in an exact-size heap
    // block so AddressSanitizer (and a guard byte check) sees any over-read.
    TestPatch p;
    byte *exact = new byte[p.len];
    memcpy(exact, p.d, p.len);
    byte fb[3 * 20];
    memset(fb, '.', sizeof(fb));
    vid.width = 3;
    DrawPatchData(exact, p.len, fb, fb + 3, fb + 3 * 20, fixed_t(0), fixed_t(0), fixed_t(1), fixed_t(1), 0);
    for (int r = 6; r < 20; r++)
        for (int c = 0; c < 3; c++)
            EXPECT_EQ('.', fb[r * 3 + c]) << "row " << r;
    EXPECT_EQ(6, fb[5 * 3 + 2]);
    delete[] exact;
}

TEST(PatchDraw, UpscaledTwiceStretchesEachPostRowOverTwoRows)
{
    TestPatch p;
    byte fb[6 * 12];
    memset(fb, '.', sizeof(fb));
    vid.width = 6;
    // 2x: one texel per half a destination pixel
    DrawPatchData(p.d, p.len, fb, fb + 6, fb + 6 * 12, fixed_t(0), fixed_t(0), fixed_t(0.5), fixed_t(0.5), 0);
    EXPECT_EQ('.', fb[1 * 6]);
    EXPECT_EQ('A', fb[2 * 6]);
    EXPECT_EQ('A', fb[3 * 6]);
    EXPECT_EQ('B', fb[4 * 6]);
    EXPECT_EQ('B', fb[5 * 6]);
    EXPECT_EQ('.', fb[6 * 6]);
    EXPECT_EQ('C', fb[8 * 6]);
    EXPECT_EQ('C', fb[9 * 6]);
    EXPECT_EQ('.', fb[10 * 6]);
}

TEST(PatchDraw, ClippedAtTheTopStartsInTheMiddleOfAPost)
{
    TestPatch p;
    byte fb[3 * 4];
    memset(fb, '.', sizeof(fb));
    vid.width = 3;
    // the destination starts at texel row 2 (clipped by 2): rows 2..5 of the patch
    DrawPatchData(p.d, p.len, fb, fb + 3, fb + 12, fixed_t(0), fixed_t(2), fixed_t(1), fixed_t(1), 0);
    EXPECT_EQ('B', fb[0 * 3]);
    EXPECT_EQ('.', fb[1 * 3]);
    EXPECT_EQ('C', fb[2 * 3]);
    EXPECT_EQ(3, fb[0 * 3 + 2]);
}

TEST_F(Draw16, TranslucentColumnIsAnEvenBlend555)
{
    color8to16[src[8]] = 0x7fff; // white over black
    fb[3 * W + 2] = 0x0000;
    dc_x = 2;
    dc_yl = 3;
    dc_yh = 3;
    dc_iscale = fixed_t(1);
    dc_texturemid = fixed_t(8);
    centery = 3; // row 3 samples texel 8
    R_DrawTranslucentColumn_16();
    EXPECT_EQ(0x3def, fb[3 * W + 2]);
}

TEST_F(Draw16, FuzzDimsTheNeighbourBy8Percent)
{
    extern int fuzzpos;
    extern int fuzzoffset[];
    extern int viewheight;
    int sv = viewheight;
    viewheight = H;
    fuzzpos = 0;
    int off = fuzzoffset[0];
    short px = short((20 << 10) | (10 << 5) | 31);
    fb[5 * W + 4 + off] = px;
    dc_x = 4;
    dc_yl = 5;
    dc_yh = 5;
    dc_iscale = fixed_t(1);
    dc_texturemid = fixed_t(0);
    R_DrawFuzzColumn_16();
    viewheight = sv;
    unsigned dc = (unsigned short)px;
    short want = short(((((dc & 0x7C00) * 235) >> 8) & 0x7C00) | ((((dc & 0x03E0) * 235) >> 8) & 0x03E0) |
                       ((((dc & 0x001F) * 235) >> 8) & 0x001F));
    EXPECT_EQ(want, fb[5 * W + 4]);
}

TEST_F(Draw16, SwPixelPutFillAndBlend)
{
    EXPECT_EQ(2, swpixel::Bpp());
    EXPECT_EQ(W * 2, swpixel::RowBytes());
    byte *d = reinterpret_cast<byte *>(&fb[0]);
    swpixel::Put(d, 7);
    EXPECT_EQ(color8to16[7], fb[0]);
    swpixel::Fill(d + 2, 3, 9);
    EXPECT_EQ(color8to16[9], fb[1]);
    EXPECT_EQ(color8to16[9], fb[3]);
    EXPECT_EQ(0x5555, fb[4]);
    EXPECT_EQ(0x3def, swpixel::Blend555(0x7fff, 0));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
