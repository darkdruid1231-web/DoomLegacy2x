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
    SWITCH,
    DECK ///< the buttons on a Steam Deck itself
};

enum Button
{
    A,
    B,
    START,
    BACK,
    X,
    Y,
    L1,
    R1,
    L2,
    R2,
    NUM_BUTTONS
};

/// What is printed on the button.  SDL already maps a Switch controller by its labels.
inline const char *ButtonName(Kind k, Button b)
{
    static const char *const names[4][NUM_BUTTONS] = {
        {"A", "B", "Start", "Back", "X", "Y", "LB", "RB", "LT", "RT"},
        {"Cross", "Circle", "Options", "Share", "Square", "Triangle", "L1", "R1", "L2", "R2"},
        {"A", "B", "+", "-", "X", "Y", "L", "R", "ZL", "ZR"},
        {"A", "B", "Start", "Back", "X", "Y", "L1", "R1", "L2", "R2"}};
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
/// 'turn' (left and right) and 'look' (up and down) in percent: at 100 the view turns as far as
/// the controller.
inline Turn Gyro(float pitch_rate, float yaw_rate, int turn = 100, int look = 100)
{
    const float still = 0.04f; // what a resting hand does
    const float units = 65536 / (2 * 3.14159265f) / 35 / 100;
    Turn t;
    t.yaw = fabsf(yaw_rate) < still ? 0 : static_cast<int>(lroundf(yaw_rate * units * turn));
    t.pitch = fabsf(pitch_rate) < still ? 0 : static_cast<int>(lroundf(pitch_rate * units * look));
    return t;
}

/// Turning a controller, however it is held.  A Steam Deck is tipped up towards the player, so
/// turning it left is not a turn around the axis through its face; gravity says which way is up.
class GyroAim
{
    float up[3];
    bool known = false;

  public:
    /// One tic at these rates (radians a second).  'accel' is what the accelerometer says, or NULL.
    Turn Tic(const float rates[3], const float accel[3], int turn = 100, int look = 100)
    {
        const float g = accel ? sqrtf(accel[0] * accel[0] + accel[1] * accel[1] + accel[2] * accel[2]) : 0;
        if (g < 1)
        {
            known = false; // no accelerometer, or not switched on
            return Gyro(rates[0], rates[1], turn, look);
        }
        // slowly, for the hands shake it too
        for (int i = 0; i < 3; i++)
            up[i] = known ? up[i] + (accel[i] / g - up[i]) * 0.1f : accel[i] / g;
        known = true;

        // around the upright; hands do not turn it quite that way, so allow for up to 45 degrees
        const float level = rates[1] * up[1] + rates[2] * up[2];
        const float most = sqrtf(rates[1] * rates[1] + rates[2] * rates[2]);
        const float yaw = fminf(fabsf(level) * 1.41f, most);
        return Gyro(rates[0], level < 0 ? -yaw : yaw, turn, look);
    }
};

/// A stick working the menu like the arrow keys: a push is one press, and repeats when held.
struct MenuStick
{
    enum { NONE, UP, DOWN, LEFT, RIGHT };
    int dir = NONE;     ///< the way it is pushed
    int held = 0;       ///< tics since the last press
    bool armed = false; ///< it has been let go since the menu opened

    /// Call every frame with the stick (-1 to 1, down and right positive), the tics gone by and
    /// whether there is a menu to work.  Returns the arrow to press.
    int Tic(float x, float y, int tics, bool menu)
    {
        const float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
        const float limit = dir ? 0.35f : 0.5f; // a stick at the edge does not flutter
        int now = NONE;
        if (ax > limit || ay > limit)
        {
            const bool was_upright = dir == UP || dir == DOWN;
            const float keep = dir ? 0.2f : 0; // nor does one that is pushed at an angle
            const bool upright = ay + (was_upright ? keep : -keep) >= ax;
            now = upright ? (y < 0 ? UP : DOWN) : (x < 0 ? LEFT : RIGHT);
        }
        if (!menu || !now)
        {
            armed = menu;
            dir = now;
            held = 0;
            return NONE;
        }
        if (!armed)
            return NONE;
        if (now != dir)
        {
            dir = now;
            held = 0;
            return now;
        }
        held += tics;
        if (held < 14) // 0.4 s, then nine a second
            return NONE;
        held = 10;
        return now;
    }
};

} // namespace padextras

#endif
