// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
/// \file
/// \brief What else a controller does: button names, its light, rumble and gyro aim.
///
/// No SDL and no engine here, so it can be tested on its own.

#ifndef padextras_h
#define padextras_h 1

#include <math.h>

namespace padextras
{

enum Kind
{
    XBOX, ///< and anything unknown
    PLAYSTATION,
    SWITCH
};

enum Button
{
    A,
    B,
    START,
    BACK
};

/// What is printed on the button.  SDL already maps a Switch controller by its labels.
inline const char *ButtonName(Kind k, Button b)
{
    static const char *const names[3][4] = {{"A", "B", "Start", "Back"},
                                            {"Cross", "Circle", "Options", "Share"},
                                            {"A", "B", "+", "-"}};
    return names[k][b];
}

/// The controls built into a Steam Deck.  Steam may show them as its own virtual controller
/// (on other machines too), so then it takes 'on_deck': the game runs on a Deck.
inline bool IsSteamDeck(int vendor, int product, bool on_deck)
{
    return vendor == 0x28de && (product == 0x1205 || (product == 0x11ff && on_deck));
}

struct Rgb
{
    unsigned char r, g, b;
};

/// The controller's light for a player colour (Color_cons_t order).
inline Rgb Light(int colour)
{
    static const Rgb lights[11] = {{0, 255, 0},     {160, 160, 160}, {110, 60, 10},  {255, 0, 0},
                                   {235, 235, 235}, {190, 130, 60},  {255, 90, 90},  {90, 180, 255},
                                   {0, 0, 255},     {255, 220, 0},   {230, 210, 150}};
    return lights[colour >= 0 && colour < 11 ? colour : 0];
}

struct Rumble
{
    int strength; ///< 0 ... 0xFFFF, 0 for none
    int ms;
};

/// Watches one player for shots and hits.
class Shake
{
    int shots = 0, hurt = 0;

  public:
    void Reset(int shots_now, int damagecount)
    {
        shots = shots_now;
        hurt = damagecount;
    }

    /// Called every tic with how many shots the player has fired and how red the screen is.
    Rumble Next(int shots_now, int damagecount)
    {
        Rumble r = {0, 0};
        if (damagecount > hurt)
        {
            const int s = 0x6000 + (damagecount - hurt) * 0x300;
            r = {s > 0xFFFF ? 0xFFFF : s, 250};
        }
        else if (shots_now > shots)
            r = {0x3000, 90};
        Reset(shots_now, damagecount);
        return r;
    }
};

struct Turn
{
    int yaw, pitch; ///< ticcmd units, left and up positive
};

/// One tic of the controller turning at these rates (radians a second, as SDL gives them).
inline Turn Gyro(float pitch_rate, float yaw_rate)
{
    const float still = 0.04f; // what a resting hand does
    const float units = 65536 / (2 * 3.14159265f) / 35;
    Turn t;
    t.yaw = fabsf(yaw_rate) < still ? 0 : static_cast<int>(lroundf(yaw_rate * units));
    t.pitch = fabsf(pitch_rate) < still ? 0 : static_cast<int>(lroundf(pitch_rate * units));
    return t;
}

} // namespace padextras

#endif
