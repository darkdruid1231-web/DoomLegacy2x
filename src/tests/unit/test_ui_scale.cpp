// Whole-pixel HUD and menu scales.
#include "ui_scale.h"

#include <stdio.h>
#include <stdlib.h>
#include <string>

static int fails;

static void expect_scale(const char *what, ui_scale_t got, int x, int y)
{
    if (got.x != x || got.y != y)
    {
        fprintf(stderr, "%s: got %d by %d, wanted %d by %d\n", what, got.x, got.y, x, y);
        fails++;
    }
}

static void expect_near(const char *what, float got, float want)
{
    if (got < want - 0.01f || got > want + 0.01f)
    {
        fprintf(stderr, "%s: got %.3f, wanted %.3f\n", what, got, want);
        fails++;
    }
}

int main()
{
    expect_scale("4K HUD", UI_PickAspectScale(3840, 2160, 320, 42), 10, 12);
    expect_scale("1080p HUD", UI_PickAspectScale(1920, 1080, 320, 42), 5, 6);
    expect_scale("720p HUD", UI_PickAspectScale(1280, 720, 320, 42), 4, 5);
    expect_scale("1366 HUD", UI_PickAspectScale(1366, 768, 320, 42), 4, 5);
    expect_scale("1440p HUD", UI_PickAspectScale(2560, 1440, 320, 42), 5, 6);
    expect_scale("640x480 HUD", UI_PickAspectScale(640, 480, 320, 42), 2, 2);
    expect_scale("320x200 HUD", UI_PickAspectScale(320, 200, 320, 42), 1, 1);

    expect_scale("4K classic menu", UI_PickAspectScale(3840, 2160, 320, 200), 5, 6);
    expect_scale("1080p classic menu", UI_PickAspectScale(1920, 1080, 320, 200), 4, 5);
    expect_scale("640x400 classic menu", UI_PickAspectScale(640, 400, 320, 200), 2, 2);

    const std::string five = "5";
    const std::string automatic = "auto";
    const std::string one_half = "1.5";
    const std::string four = "4";
    expect_scale("hud_scale 5", UI_ScaleFromCvar(five, 3840, 2160, 320, 42), 5, 6);
    expect_scale("hud_scale auto", UI_ScaleFromCvar(automatic, 3840, 2160, 320, 42), 10, 12);

    expect_near("4K modern auto", UI_ModernMenuScale(automatic, 3840, 2160), 2.0f);
    expect_near("1080p modern auto", UI_ModernMenuScale(automatic, 1920, 1080), 1.35f);
    expect_near("modern override", UI_ModernMenuScale(one_half, 3840, 2160), 1.5f);
    expect_near("modern never above fit", UI_ModernMenuScale(four, 1920, 1080), 1.35f);

    if (fails)
        return 1;
    puts("ui_scale: ok");
    return 0;
}
