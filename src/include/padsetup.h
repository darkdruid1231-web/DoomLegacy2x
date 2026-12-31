// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
/// \file
/// \brief The panel a player at a controller sets their own name, colour and skin in.
///
/// No SDL and no engine here, so it can be tested on its own.

#ifndef padsetup_h
#define padsetup_h 1

#include "skincolors.h"

#include <string>
#include <vector>

namespace padsetup
{

enum
{
    COLOURS = MAXSKINCOLORS,
    NAME_LIMIT = 16, ///< as long as a name spelled here gets
    GYRO_TURN_SPEED = 475, ///< at first, percent: what felt right on a Steam Deck
    GYRO_LOOK_SPEED = 300
};

struct Profile
{
    std::string name;
    int colour = 0;
    int skin = 0;
    int side = 0; ///< 1 blue, 2 red (sides.h); 0: the game has no sides
    int pclass = 0; ///< index into the game's player classes
    int crosshair = 0;
    bool autoaim = true;
    bool rumble = true;
    int turning = 100; ///< how fast the right stick turns, percent
    int deadzone = 20; ///< middle of a stick that does nothing, percent
    bool gyro = false;
    int gyro_turn = GYRO_TURN_SPEED; ///< how far the view turns with the controller, left and right, percent
    int gyro_look = GYRO_LOOK_SPEED; ///< the same up and down
};

class Panel
{
  public:
    enum Key
    {
        UP,
        DOWN,
        LEFT,
        RIGHT,
        ACCEPT,
        BACK
    };
    enum RowId
    {
        NAME,
        COLOUR,
        SIDE,
        SKIN,
        CLASS,
        CROSSHAIR,
        AUTOAIM,
        RUMBLE,
        TURNING,
        DEADZONE,
        GYRO,
        GYRO_TURN,
        GYRO_LOOK,
        DONE
    };

    Panel() : Panel(Profile(), 1, 1) {}

    Panel(const Profile &p, int skins, int classes, bool has_gyro = false) : now(p), num_skins(skins), num_classes(classes)
    {
        rows = {NAME, COLOUR};
        if (p.side)
            rows.push_back(SIDE);
        if (skins > 1)
            rows.push_back(SKIN);
        if (classes > 1)
            rows.push_back(CLASS);
        rows.push_back(CROSSHAIR);
        rows.push_back(AUTOAIM);
        rows.push_back(RUMBLE);
        rows.push_back(TURNING);
        rows.push_back(DEADZONE);
        if (has_gyro)
        {
            rows.push_back(GYRO);
            rows.push_back(GYRO_TURN);
            rows.push_back(GYRO_LOOK);
        }
        rows.push_back(DONE);

        names = {"Doomguy", "Ranger", "Sarge", "Phobos", "Deimos", "Reaper", "Slayer", "Daisy"};
        for (const std::string &n : names)
            if (n == p.name)
                return;
        names.insert(names.begin(), p.name); // one of their own
    }

    const Profile &Get() const
    {
        return now;
    }
    const std::vector<int> &Rows() const
    {
        return rows;
    }
    int Row() const
    {
        return rows[at];
    }
    bool Closed() const
    {
        return closed;
    }
    bool Spelling() const
    {
        return spelling;
    }
    int Cursor() const
    {
        return cursor;
    }
    const std::string &Word() const
    {
        return word;
    }

    void Press(Key k)
    {
        if (spelling)
        {
            Spell(k);
            return;
        }
        const int n = int(rows.size());
        switch (k)
        {
        case UP:
            at = (at + n - 1) % n;
            break;
        case DOWN:
            at = (at + 1) % n;
            break;
        case LEFT:
            Change(-1);
            break;
        case RIGHT:
            Change(1);
            break;
        case ACCEPT:
            if (Row() == NAME)
            {
                spelling = true;
                word = now.name.substr(0, NAME_LIMIT);
                cursor = 0;
            }
            else if (Row() == DONE)
                closed = true;
            else
                Change(1);
            break;
        case BACK:
            closed = true;
            break;
        }
    }

  private:
    Profile now;
    int num_skins, num_classes;
    std::vector<int> rows;
    std::vector<std::string> names;
    int at = 0;
    bool closed = false, spelling = false;
    std::string word;
    int cursor = 0;

    static int Round(int v, int d, int n)
    {
        return (v + d + n) % n;
    }

    static int Clamp(int v, int low, int high)
    {
        return v < low ? low : v > high ? high : v;
    }

    void Change(int d)
    {
        switch (Row())
        {
        case NAME:
        {
            int i = 0;
            while (i < int(names.size()) && names[i] != now.name)
                i++;
            if (i == int(names.size())) // they spelled a new one
            {
                names.insert(names.begin(), now.name);
                i = 0;
            }
            now.name = names[Round(i, d, int(names.size()))];
            break;
        }
        case COLOUR:
            now.colour = Round(now.colour, d, COLOURS);
            break;
        case SIDE:
            now.side = 3 - now.side;
            break;
        case SKIN:
            now.skin = Round(now.skin, d, num_skins);
            break;
        case CLASS:
            now.pclass = Round(now.pclass, d, num_classes);
            break;
        case CROSSHAIR:
            now.crosshair = Round(now.crosshair, d, 4);
            break;
        case AUTOAIM:
            now.autoaim = !now.autoaim;
            break;
        case RUMBLE:
            now.rumble = !now.rumble;
            break;
        case TURNING:
            now.turning = Clamp(now.turning + 25 * d, 25, 200);
            break;
        case DEADZONE:
            now.deadzone = Clamp(now.deadzone + 5 * d, 5, 40);
            break;
        case GYRO:
            now.gyro = !now.gyro;
            break;
        case GYRO_TURN:
            now.gyro_turn = Clamp(now.gyro_turn + 25 * d, 25, 600);
            break;
        case GYRO_LOOK:
            now.gyro_look = Clamp(now.gyro_look + 25 * d, 25, 600);
            break;
        default:
            break;
        }
    }

    void Spell(Key k)
    {
        static const std::string letters = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.!";
        const int n = int(letters.size());
        switch (k)
        {
        case UP:
        case DOWN:
        {
            if (cursor >= int(word.size()))
                word.push_back(' ');
            const size_t i = letters.find(word[cursor]);
            word[cursor] = letters[Round(i == std::string::npos ? 0 : int(i), k == UP ? 1 : -1, n)];
            break;
        }
        case LEFT:
            if (cursor > 0)
                cursor--;
            break;
        case RIGHT:
            // one past the last letter is where the next one goes
            if (cursor < int(word.size()) && cursor + 1 < NAME_LIMIT)
                cursor++;
            break;
        case ACCEPT:
        {
            const size_t a = word.find_first_not_of(' '), b = word.find_last_not_of(' ');
            if (a != std::string::npos)
                now.name = word.substr(a, b - a + 1);
            spelling = false;
            break;
        }
        case BACK:
            spelling = false;
            break;
        }
    }
};

} // namespace padsetup

#endif
