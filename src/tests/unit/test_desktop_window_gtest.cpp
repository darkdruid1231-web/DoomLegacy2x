/// \file
/// \brief An OpenGL window that fills a Windows screen stays on the desktop, where Discord can see it.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef far
#undef near

#include <string.h>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include "i_video.h"

TEST(DesktopWindow, ReachesOverTheTopOfTheScreen)
{
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        GTEST_SKIP() << SDL_GetError();
    SDL_Window *win = strcmp(SDL_GetCurrentVideoDriver(), "windows")
                          ? NULL : SDL_CreateWindow("test", 640, 480, SDL_WINDOW_OPENGL);
    if (!win)
    {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        GTEST_SKIP() << "no window: " << SDL_GetError();
    }
    const HWND hwnd =
        HWND(SDL_GetPointerProperty(SDL_GetWindowProperties(win), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL));
    RECT r;
    int w = 0, h = 0;

    GetWindowRect(hwnd, &r);
    const RECT before = r;
    I_StayOnDesktop(win); // not a window that fills the screen
    GetWindowRect(hwnd, &r);
    EXPECT_TRUE(EqualRect(&r, &before));
    SDL_GetWindowSizeInPixels(win, &w, &h);
    h -= I_RowsOffScreen(win);
    EXPECT_EQ(w, 640);
    EXPECT_EQ(h, 480);

    MONITORINFO info;
    info.cbSize = sizeof(info);
    ASSERT_TRUE(GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info));
    const RECT m = info.rcMonitor;
    for (int again = 0; again < 2; again++) // also after it was a window in between
    {
        I_SetWindowFullscreen(win, 2, 0, 0);
        for (int frame = 0; frame < 3; frame++)
        {
            I_StayOnDesktop(win);
            SDL_GL_SwapWindow(win);
            SDL_PumpEvents();
        }
        ASSERT_TRUE(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN);
        GetWindowRect(hwnd, &r);
        EXPECT_EQ(r.left, m.left);
        EXPECT_EQ(r.right, m.right);
        EXPECT_EQ(r.top, m.top - 1);
        EXPECT_EQ(r.bottom, m.bottom);
        SDL_GetWindowSizeInPixels(win, &w, &h);
        h -= I_RowsOffScreen(win);
        EXPECT_EQ(w, m.right - m.left);
        EXPECT_EQ(h, m.bottom - m.top);
        SDL_SetWindowFullscreen(win, false);
        SDL_SyncWindow(win);
        SDL_GetWindowSizeInPixels(win, &w, &h);
        h -= I_RowsOffScreen(win);
        EXPECT_EQ(w, 640);
        EXPECT_EQ(h, 480);
    }
    SDL_DestroyWindow(win);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
#endif
