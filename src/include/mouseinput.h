/// \file
/// \brief The mouse: which key each button is, and whole steps out of fractional movement.
///
/// No SDL and no engine here, so it can be tested on its own.

#ifndef mouseinput_h
#define mouseinput_h 1

/// The key, counted from KEY_MOUSE1, for SDL's mouse button <button> (1 left, 2 middle,
/// 3 right, 4 and 5 the side buttons), or -1.  1x's numbering, where 3 and 4 are the wheel.
inline int MouseButtonOffset(int button)
{
    if (button >= 1 && button <= 3)
        return button - 1;
    if (button >= 4 && button <= 6)
        return button + 1;
    return -1;
}

/// Turns movement that arrives in fractions into whole steps, keeping what is left over.
class MouseSteps
{
    float rest = 0;

  public:
    int Take(float amount)
    {
        rest += amount;
        const int steps = static_cast<int>(rest); // towards zero
        rest -= steps;
        return steps;
    }
};

#endif
