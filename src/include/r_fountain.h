/// \file
/// \brief The white fountains of ZDoom, as dots for either renderer.

#ifndef r_fountain_h
#define r_fountain_h 1

#include <vector>

struct spark_t
{
    float x, y, z;
    float half;  ///< half its size
    float shade; ///< 1 is white
    float alpha; ///< 1 is new, 0 is gone
};

/// All dots of a map at a time in tics.
void R_FountainSparks(const class Map *m, float now, std::vector<spark_t> &out);

#endif
