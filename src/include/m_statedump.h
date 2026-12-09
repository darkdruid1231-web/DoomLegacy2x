// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Deterministic game-state dump / trace facility.
//
// Purpose: catch behavioural divergences (script, DeHacked, spawn, lighting
// state ...) by comparing text logs between engine builds or branches,
// instead of comparing what ends up on screen.
//
// Enable from the command line:
//   -statedump <file>   write the log to <file> (enables everything below)
//   -dumpevery <N>      full snapshot every N map tics (default 35, 0 = never)
//   -dumpmaxtic <N>     quit after N map tics (default: never)
//   -dumptables         dump the states[] and ActorInfo tables at level start
//   -dumpdraw           keep rendering on (default: rendering is skipped while dumping)
//
// Log format is line based and deliberately engine independent; see
// tools/statediff.py for the consumer.
//
//-----------------------------------------------------------------------------

#ifndef m_statedump_h
#define m_statedump_h 1

#include <cstring>

#include "m_fixed.h"

class Map;
class Actor;

/// Raw 16.16 value of a fixed_t (the class keeps it private), so logs are exact.
/// -dumpwalk <tic>: after that map tic the local player is forced to run straight forward
/// (returns true and sets *fw when active).  Lets the dump exercise player movement headlessly.
bool SD_ForcedWalk(int *fw);
bool SD_ForcedSide(int *sd);

inline int SD_Raw(const fixed_t &f)
{
    static_assert(sizeof(fixed_t) == sizeof(int), "fixed_t must be a single 32-bit value");
    int v;
    std::memcpy(&v, &f, sizeof v);
    return v;
}

/// Parse the command line. Call once at startup. Cheap no-op when not enabled.
void SD_Init();

/// True if -statedump was given.
bool SD_Enabled();

/// Log a free-form event line, tagged with the current map tic.
void SD_Event(const char *fmt, ...);

/// Log a spawn (script or otherwise) of a DActor.
void SD_Spawn(const char *source, int type, int x, int y, int z);

/// In-engine screenshot hand-off (Windows has no ImageMagick): true once when the renderer
/// should save the frame it is about to present to `path`; call SD_ShotDone() afterwards.
bool SD_ShotRequest(char *path, size_t n);
void SD_ShotDone();

/// Called at the end of every Map::Ticker().
void SD_Tick(Map *m);

/// Dump the DeHacked-affected tables (states[], ActorInfo). Idempotent per level.
void SD_DumpTables();

/// Set the "current map tic" used to tag events that happen outside Map::Ticker.
void SD_SetMap(Map *m);

#endif
