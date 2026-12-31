// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
/// \file
/// \brief What each button of a player's controller does in the game.
///
/// Start (the menu) and Back (the player's own panel) are not here: they always work.  No SDL and
/// no engine, so it can be tested on its own.

#ifndef padbind_h
#define padbind_h 1

#include <string.h>

namespace padbind
{

/// The first eight are in the order of padextras::Button's, without Start and Back.
enum Input
{
    A,
    B,
    X,
    Y,
    L1,
    R1,
    L2,
    R2,
    L3, ///< the left stick, pressed
    R3,
    UP,
    DOWN,
    LEFT,
    RIGHT,
    L4, ///< behind the controller, the upper left one
    R4,
    L5,
    R5,
    NUM_INPUTS
};

enum Action
{
    NOTHING,
    FIRE,
    USE,
    JUMP,
    FLYDOWN,
    MAP,
    PREVWEAPON,
    NEXTWEAPON,
    CENTER,
    ITEMPREV,
    ITEMNEXT,
    ITEMUSE,
    CHAT, ///< with players elsewhere
    NUM_ACTIONS
};

/// In the config file: player 0 button_l1 prevweapon
inline const char *InputWord(int i)
{
    static const char *const words[NUM_INPUTS] = {"a",  "b",    "x",    "y",     "l1", "r1", "l2", "r2", "l3",
                                                  "r3", "up",   "down", "left",  "right", "l4", "r4", "l5", "r5"};
    return i >= 0 && i < NUM_INPUTS ? words[i] : "";
}

inline const char *ActionWord(int a)
{
    static const char *const words[NUM_ACTIONS] = {"none",       "fire",       "use",    "jump",     "flydown",  "map",
                                                   "prevweapon", "nextweapon", "center", "itemprev", "itemnext", "itemuse", "chat"};
    return a >= 0 && a < NUM_ACTIONS ? words[a] : "";
}

/// As the menu says it.
inline const char *ActionName(int a)
{
    static const char *const names[NUM_ACTIONS] = {"Nothing",         "Fire",        "Use, open doors", "Jump",
                                                   "Fly down, drop the flag",        "Map",         "Previous weapon", "Next weapon",
                                                   "Look ahead",      "Item to the left", "Item to the right", "Use the item", "Chat"};
    return a >= 0 && a < NUM_ACTIONS ? names[a] : "";
}

struct Layout
{
    unsigned char action[NUM_INPUTS];

    Layout()
    {
        for (int i = 0; i < NUM_INPUTS; i++)
            action[i] = static_cast<unsigned char>(Usual(i));
    }

    static Action Usual(int input)
    {
        switch (input)
        {
            case A: return USE;
            case B: return JUMP;
            case X: return FLYDOWN;
            case Y: return MAP;
            case L1: return PREVWEAPON;
            case R1: return NEXTWEAPON;
            case L2: return JUMP;
            case R2: return FIRE;
            case R3: return CENTER;
            case UP: return CHAT;
            case DOWN: return ITEMUSE;
            case LEFT: return ITEMPREV;
            case RIGHT: return ITEMNEXT;
            default: return NOTHING;
        }
    }

    /// The first button that does it, or -1.
    int Find(int a) const
    {
        for (int i = 0; i < NUM_INPUTS; i++)
            if (action[i] == a)
                return i;
        return -1;
    }

    /// Whether one of the buttons (a bit for each) that are held does it.
    bool Held(int a, unsigned buttons) const
    {
        for (int i = 0; i < NUM_INPUTS; i++)
            if (action[i] == a && (buttons >> i & 1))
                return true;
        return false;
    }

    /// By the words of the config file.  False if there is no such button or action.
    bool Set(const char *input, const char *what)
    {
        for (int i = 0; i < NUM_INPUTS; i++)
            if (!strcmp(input, InputWord(i)))
                for (int a = 0; a < NUM_ACTIONS; a++)
                    if (!strcmp(what, ActionWord(a)))
                    {
                        action[i] = static_cast<unsigned char>(a);
                        return true;
                    }
        return false;
    }
};

} // namespace padbind

#endif
