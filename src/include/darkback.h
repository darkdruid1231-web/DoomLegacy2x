/// \file
/// \brief How dark the screen is behind a menu (1.48.18 v_video.c, "darkback").
#ifndef darkback_h
#define darkback_h

namespace darkback
{
/// Row of the light table an 8-bit screen is drawn through (v_video.c:2669).
/// \p setting 0 Half, 1 Med, 2 Dark.
inline int ColormapLevel(int setting)
{
    static const int level[3] = {16, 20, 24};
    return level[setting < 0 ? 0 : setting > 2 ? 2 : setting];
}

/// What is left of each colour component, out of 256 (v_video.c:2677).
inline int Alpha(int setting)
{
    static const int alpha[3] = {0x70, 0x44, 0x2C};
    return alpha[setting < 0 ? 0 : setting > 2 ? 2 : setting];
}

/// A 5:5:5 pixel with every component scaled by alpha / 256.
inline int Dim555(int pixel, int alpha)
{
    const int r = (((pixel >> 10) & 31) * alpha) >> 8;
    const int g = (((pixel >> 5) & 31) * alpha) >> 8;
    const int b = ((pixel & 31) * alpha) >> 8;
    return (r << 10) | (g << 5) | b;
}
} // namespace darkback

#endif
