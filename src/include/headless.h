// Headless scenario mode: pure helpers (no engine dependencies).
//
// -headless runs the game with the SDL dummy drivers and a virtual clock, and
// writes one state line per map tic so that two engines can be compared tic for
// tic.  The same line format is produced by the 1x reference patch
// (tests/parity/ref1x.patch), so tests/parity/compare_dumps.py can diff them.
//
//   T <maptic> <rndindex>
//   M <doomednum> <x> <y> <z> <health>      one per player pawn / monster, in
//                                           ascending (doomednum,x,y,z) order
#ifndef headless_h
#define headless_h

#include <cstdio>
#include <string>

class Map;

namespace headless
{

/// A state-dump tic line.
inline std::string FormatTicLine(unsigned maptic, unsigned rndindex)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "T %u %u", maptic, rndindex);
    return buf;
}

/// An actor line; coordinates in map units with 2 decimals (fixed point 1/65536
/// is exactly representable to that precision for comparison purposes).
inline std::string FormatActorLine(int doomednum, double x, double y, double z, int health)
{
    char buf[128];
    snprintf(buf, sizeof(buf), "M %d %.4f %.4f %.4f %d", doomednum, x, y, z, health);
    return buf;
}

/// Whether the run is over.  maxtics <= 0 means unlimited.
inline bool ShouldQuit(int maxtics, unsigned tics_run)
{
    return maxtics > 0 && tics_run >= unsigned(maxtics);
}

// engine side, engine/headless.cpp
bool Active();        ///< -headless was given
bool ClientDump();    ///< -clientdump was given: a netgame client writes the dump too
void Init();          ///< parse the command line (call before I_SysInit)
void OnGameStart();   ///< -rndindex
void OnTic(Map *m);   ///< end of Map::Ticker (server, or -clientdump): dump state, quit when done
void StampNetMove();  ///< -netmove: local players walk forward (multi-client loopback tests)
void PostKeys();      ///< -keys "SCRIPT": press keys as a player would (menu tests)

} // namespace headless

#endif
