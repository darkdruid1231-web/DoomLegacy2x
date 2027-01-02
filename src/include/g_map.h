// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id: g_map.h 526 2008-01-22 23:28:24Z smite-meister $
//
// Copyright (C) 2002-2007 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Map class definition.

#ifndef g_map_h
#define g_map_h 1

#include <deque>
#include <list>
#include <map>
#include <string>
#include <vector>

#include "doomdef.h"
#include "ctf.h"
#include "dom.h"
#include "assault.h"
#include "g_think.h"
#include "info.h" // mobjtype_t
#include "m_bbox.h"
#include "m_fixed.h"
#include "p_flow.h"
#include "p_liquid.h"
#include "r_defs.h"
#include "vect.h"

using namespace std;

typedef bool (*thing_iterator_t)(class Actor *a);
typedef bool (*thinker_iterator_t)(Thinker *t);

/// \brief A single game map and all the stuff it contains.
/// \nosubgrouping
/// \ingroup g_central
/*!
  This class stores all gameplay-related information about one map,
  including geometry, BSP, blockmap, reject, mapthings, Thinker list,
  player list, ambient sounds, physics...
*/
class Map
{
    friend class GameInfo;

  public:
    /// \name Essentials
    //@{
    class MapInfo *info; ///< the controlling MapInfo struct for this map

    string lumpname; ///< map lumpname
    int lumpnum;     ///< lumpnum of the separator beginning the map

    tic_t starttic, maptic;    ///< number of tics the map has played
    int kills, items, secrets; ///< map totals

    bool hexen_format; ///< is this map stored in the Hexen format?
    //@}

    /// \name Geometry
    //@{
    int numvertexes;
    struct vertex_t *vertexes; ///< normal vertices

    int numlines;
    struct line_t *lines; ///< linedefs

    int numsides;
    struct side_t *sides; ///< sidedefs

    int numsectors;
    struct sector_t *sectors; ///< map sectors

    int numsubsectors;
    struct subsector_t *subsectors; ///< subsectors, aka BSP leaves

    int numnodes;
    struct node_t *nodes; ///< BSP nodes

    int numsegs;
    struct seg_t *segs; ///< what linedefs are to sectors, segs are to subsectors

    int numglvertexes;
    vertex_t *glvertexes; ///< additional vertices from GL nodes

    int NumPolyobjs;
    struct polyobj_t *polyobjs; ///< polyobjects

    byte *glvis; ///<  Subsector visibility data from glVIS.

    // GL nodes (for OpenGL rendering)
    int numglsegs;
    struct seg_t *glsegs; ///< GL-optimized segs
    int numglsubsectors;
    struct subsector_t *glsubsectors; ///< GL-optimized subsectors
    int numglnodes;
    struct node_t *glnodes; ///< GL nodes

    bbox_t root_bbox;    ///< bounding box for all the vertices in the map
    line_t **linebuffer; ///< combining sectors and lines
    //@}

    /// \name Rendering
    /// Map-specific stuff only the renderer uses.
    //@{
    class fadetable_t *fadetable; ///< colormaps the software renderer uses to simulate light levels
    bool R_SetFadetable(const char *name);

    class Material *skytexture; ///< current sky texture
    class Actor *skybox_pov;    ///< default skybox viewpoint

    std::vector<WaterFlow> flows; ///< the waters whose kind the level says
    WaterFlow unsaid;             ///< for the others
    const WaterFlow &Flow(int control) const; ///< by control sector
    void SpawnWaterFlows();
    std::vector<WaterRing> rings; ///< on them, the oldest first
    std::vector<WaterRing> trail; ///< where somebody waded through algae, the oldest first
    void Ripple(const vec_t<fixed_t> &pos, float strength); ///< something touches the water here, if there is some
    void Wade(const vec_t<fixed_t> &pos); ///< somebody moves here: algae give way
    void AddRing(int sector, const vec_t<fixed_t> &pos, float strength);
    void AddWaterFlow(int control, int said);
    LiquidMap liquids; ///< those on its floors
    void FindLiquids();
    //@}

    /// Blockmap for this Map
    class blockmap_t *blockmap;
    // MAXRADIUS is for precalculated sector block boxes
    // the spider demon is larger, but we do not have any moving sectors nearby
#define MAXRADIUS 32

    /// \name Reject
    /// Binary sector-to-sector visibility matrix for fast sight rejection.
    /// Speeds up enemy AI by skipping detailed LineOfSight calculation.
    /// Without the "Reject special effects" hacks in some PWADs, this could be used as a PVS lookup
    /// as well.
    //@{
    byte *rejectmatrix;
    //@}

    /// \name Scripting
    //@{
    // FS
    bool FS_levelscript_pending;               ///< the level script waits for the first player pawn
    struct script_t *FS_levelscript;           ///< the mother of all FS scripts in this map
    struct runningscript_t *FS_runningscripts; ///< linked list of currently active FS scripts

    // ACS
    byte *ACS_base; ///< the raw BEHAVIOR lump, base for offsets
    typedef map<unsigned, struct acs_script_t>::iterator acs_script_iter_t;
    map<unsigned, acs_script_t> ACS_scripts; ///< mapping from script numbers to script definitions
    vector<char *> ACS_strings;              ///< array of the ACS strings in this map
#define ACS_MAP_VARS 32
    Sint32 ACS_map_vars[ACS_MAP_VARS]; ///< ACS map variables

    bool ACS_LoadScripts(int lump);
    void ACS_StartOpenScript(acs_script_t *s);
    bool ACS_StartScriptInMap(int mapnum, unsigned scriptnum, byte *args);
    class acs_t *
    ACS_StartScript(unsigned number, byte *args, Actor *activator, line_t *line, int side);
    void ACS_StartDeferredScripts();
    bool ACS_Terminate(unsigned number);
    bool ACS_Suspend(unsigned number);
    void ACS_ScriptFinished(unsigned number);

    acs_script_t *ACS_FindScript(unsigned number);
    const char *ACS_FindString(unsigned number);

    void TagFinished(unsigned tag);
    void PO_Finished(unsigned po);
    //@}

    /// \name Mapthings and Thinkers
    //@{
    int nummapthings;
    struct mapthing_t *mapthings; ///< things

    /// Things of ZDoom that are only seen: the game goes on as if they were not there.
    struct stack_t
    {
        float dx, dy; ///< from the lower part of the map to the upper one
    };
    std::vector<stack_t> stacks;
    std::deque<struct slope_t> slopes; ///< the sectors point into it
    void SetupSlopes();
    void AlignPlane(const struct line_t &line, struct sector_t *s, const struct sector_t *to, bool floor);
    std::vector<vec_t<fixed_t>> fountains; ///< white particles
    std::vector<WaterJet> jets;
    void SetupStacks(const std::vector<const struct mapthing_t *> &uppers, const std::vector<const struct mapthing_t *> &lowers);

    Thinker
        thinkercap; ///< Linked list of Thinkers in the map. The head and tail of the thinker list.
    Thinker *runner_next = NULL; ///< successor of the Thinker that is running (see RunThinkers)

    bool force_pointercheck;        ///< force a Thinker pointer cleanup
    vector<Thinker *> DeletionList; ///< Thinkers to be deleted are stored here
    vector<Thinker *> HeldList;     ///< removed Actors that a bot still points at (1x keeps them alive by reference count)

    deque<mapthing_t *> itemrespawnqueue; ///< for respawning items
    deque<tic_t> itemrespawntime;         ///< this could be combined to the previous one, but...

    deque<Actor *> bodyqueue; ///< queue for player/monster corpses

    multimap<short, Actor *> TID_map; ///< Thing ID, a system for grouping things.
    typedef multimap<short, Actor *>::iterator TID_map_iter_t;

    /// Currently active dynamic geometry elements, based on BOOM code.
    list<class ceiling_t *> activeceilings;
    list<class plat_t *> activeplats;
    //@}

    /// \name Players
    //@{
    vector<class PlayerInfo *> players; ///< players currently in the map
    deque<PlayerInfo *> respawnqueue;   ///< players queuing to be respawned

    multimap<int, mapthing_t *> playerstarts; ///< Mapping from player number to playerstart.
                                              ///< args[0] holds the entrypoint number.
    static const unsigned MAX_DM_STARTS = 32;
    vector<mapthing_t *> dmstarts; ///< DeathMatch starts
    vector<mapthing_t *> teamstarts[sides::NUM_SIDES]; ///< where blue and red start, if the map says so

    /// \name Capture the flag (ctf.cpp)
    //@{
    mapthing_t *flagspots[sides::NUM_SIDES] = {}; ///< where the flags stand
    vector<ctf::Flag> flags; ///< by side; empty when it is not played here
    void SpawnFlags();
    void FlagTicker();
    /// Only flags or posts score, not frags.
    bool FragsDoNotScore() const { return !flags.empty() || !posts.empty(); }
    /// Or that of the posts.
    bool CaptureLimitReached() const;
    /// Which flag this player carries, or 0.
    int CarriedFlag(const class PlayerInfo *p) const;

    /// \name Domination (dom.cpp)
    //@{
    mapthing_t *postspots[dom::MOST] = {}; ///< where the level wants them
    vector<dom::Post> posts;               ///< empty when it is not played here; also the goals of assault
    void ChoosePosts();
    void SpawnPosts();
    void PostTicker();
    //@}

    /// \name Assault (assault.cpp)
    //@{
    std::vector<assault::Mark> marks; ///< what the level marks for it, and the players' starts
    assault::Match match;             ///< the goals are posts
    void StartAssault(); ///< before anybody comes in
    void AssaultTicker();
    void AssaultLeave(); ///< everybody goes, and comes back when the map has been loaded again
    bool AssaultRespawn(PlayerInfo *p);
    /// Whoever has fallen waits for a moment.
    bool MayComeBack(const PlayerInfo *p) const;
    void AssaultFell(const PlayerInfo *p, PlayerInfo *by);
    /// Attackers stay at their start until the attack begins, also where no gate is in the way.
    bool AssaultHolds(const class PlayerPawn *w) const;
    /// A barrier stands on that line for this player; NULL: for a shot and all else.
    bool Barred(const line_t *l, const PlayerInfo *p) const;
    bool InRing(const PlayerInfo *p, int goal);
    bool AssaultGun(const PlayerInfo *p, vec_t<fixed_t> &at); ///< where they come back, if it lies there and they have none
    //@}

  private:
    void AssaultRound(int round);
    void AssaultAfresh(PlayerInfo *p); ///< back to the place of their side
    assault::Start AssaultBase(int side, int next); ///< where a side begins or comes back while that goal is fought for
    void AssaultArm(PlayerInfo *p);
    vec_t<fixed_t> SupplyPlace(const assault::Start &base, int n);
    void AssaultSupplies(const assault::Start &base, bool there); ///< lays out what is missing, or takes it away
    bool MoveGates(int goal, bool open);
    void ShowBarriers(); ///< those that stand now, and only those
    void FlagHome(int side);
    void FlagDrop(int side, const class Actor *where);
    void FlagSetPosition(class DActor *mo, const struct vec_t<fixed_t> &to);

  public:
    //@}
    //@}

    /// \name Sound sequences
    //@{
    list<class ActiveSndSeq *> ActiveSeqs;
    vector<int> AmbientSeqs;
    ActiveSndSeq *ActiveAmbientSeq;
    int AmbSfxTics = 10 * 35; ///< Heretic p_spec.c P_AmbientSound state
    int AmbSfxVolume = 0;
    const int *AmbSfxPtr = NULL;
    //@}

    //-----------------------------------
    class MapEffect *effects; ///< Hexen lightning effect
    class BotNodes *botnodes; // TEST
    class BotNav *botnav = NULL; ///< for bots in capture the flag and domination, made when somebody needs it
    BotNav *Nav();

    //------------------------------------
    // TODO: from this line on it's badly designed stuff to be fixed someday
    vector<mapthing_t *> braintargets; // DoomII demonbrain spawnbox targets
    int braintargeton;

    vector<mapthing_t *> BossSpots;
    vector<mapthing_t *> MaceSpots;

  public:
    // constructor and destructor
    Map(MapInfo *i);
    ~Map(); // also destroys all objects that belong to this map

    // not yet implemented
    void Reset(); // resets the map to starting position. Lighter than Setup().

    int Serialize(class LArchive &a);
    int Unserialize(LArchive &a);

    // in p_tick.cpp
    void Ticker();

    /// Apply pending network ticcmds to players before running thinkers

    /// \name MBF class lists (1x thinkerclasscap, p_tick.c)
    /// Live friends and live enemies, in the order they were added.  The monster target search
    /// walks them (P_LookForMonsters, P_HelpFriend), so the order and the rotation are observable.
    //@{
    enum { CL_FRIENDS = 0, CL_ENEMIES = 1, CL_COUNT = 2 };
    std::list<Actor *> classlist[CL_COUNT];
    void ClassUpdate(Actor *a, int cls = -2); ///< 1x P_UpdateClassThink; -2 = classify (TH_unknown)
    void ClassMove(Actor *a, bool first);     ///< 1x P_MoveClassThink: first or last of its side's list
    void ClassRemove(Actor *a);               ///< leave the class list (removal)
    //@}

    void InitThinkers();
    /// Last thinker spawned before the player start in the thing list, so a demo's pawn thinks in 1x order.
    Thinker *player_think_anchor[4] = {NULL, NULL, NULL, NULL}; ///< where each player's start is in the thinker list
    int player_start_order[4] = {-1, -1, -1, -1};            ///< index of each player's start in the thing list
    Thinker *player_pulled[4] = {NULL, NULL, NULL, NULL};    ///< the pawns already moved to their start's place
    /// Single-player corpse of a player who has just pressed use: vanilla Raven games only reload the level at the
    /// next tic, so monsters still see a dead players[0] for the rest of this one.
    PlayerPawn *reborn_corpse = NULL;
    /// Heretic netgames: the corpse a player left when pressing use, until the respawn's G_CheckSpot touches it.
    std::map<PlayerInfo *, PlayerPawn *> raven_old_corpse;

    /// What a vanilla Hexen co-op player keeps through a death (G_DoReborn)
    struct raven_kept_t
    {
        int keycards;
        std::vector<int> weapons; ///< owned weapontype_t values, lowest first
        std::vector<int> pieces;  ///< artifact types of the fourth weapon pieces
    };
    std::map<PlayerInfo *, raven_kept_t> raven_kept;
    bool raven_probe_set = false;             ///< G_CheckSpot probes with the respawning player's old mobj
    fixed_t raven_probe_radius, raven_probe_height; ///< ...and these are its size (a bloody skull, a crushed corpse)
    void AddThinker(Thinker *thinker);
    void DetachThinker(Thinker *thinker);
    void RemoveThinker(Thinker *thinker);
    void RunThinkers();
    /// every Actor that thinks here
    template <typename F> void ForEachActor(F f)
    {
        for (Thinker *t = thinkercap.next; t != &thinkercap; t = t->next)
            if (class Actor *a = t->Inherits<class Actor>())
                f(a);
    }
    void PointerCleanup();

    // in g_map.cpp
    void AddPlayer(PlayerInfo *p); // adds a new player to the map (and respawnqueue)
    bool RemovePlayer(PlayerInfo *p);
    void LeaveRespawnQueue(const PlayerInfo *p);
    void RebornPlayer(PlayerInfo *p); // adds a player to respawnqueue, gets rid of corpse
    PlayerInfo *
    FindPlayer(int number); // returns player 'number' if he is in the map, otherwise NULL
    int RespawnPlayers();
    void RestoreKeptItems(PlayerInfo *p);
    int HandlePlayers();

    bool DeathMatchRespawn(PlayerInfo *p);
    void RavenDMSetup(); ///< Heretic/Hexen deathmatch spawn choices at level load
    mapthing_t *dm_spot[4] = {NULL, NULL, NULL, NULL}; ///< the start RavenDMSetup chose for each player
    void RavenSpawnFog(mapthing_t *m);
    bool StartEmpty(mapthing_t *m); ///< is there room for a player at this start?
    bool RavenSpotFree(mapthing_t *m, mapthing_t *from); ///< vanilla G_CheckSpot's teleport fog
    bool CoopRespawn(PlayerInfo *p);
    bool CrowdRespawn(PlayerInfo *p); ///< no start is free: more players than starts
    /// At a place that is none of the starts, if somebody can stand there, or else if \p anyhow.
    bool SpawnPlayerAt(PlayerInfo *p, const assault::Start &at, bool anyhow);
    bool StartUsable(PlayerInfo *p, struct mapthing_t *spot);
    void SpawnTargetVoodoos(PlayerInfo *p); // voodoo_mode Target
    bool CheckRespawnSpot(PlayerInfo *p, mapthing_t *mthing);
    void QueueBody(Actor *p);

    void BossDeath(const class DActor *mo, bool keen = false);
    void DoomBossDeath(const class DActor *mo, bool keen);
    int Massacre();
    void ExitMap(Actor *activator, int exit, int entrypoint = 0);

    void RespawnSpecials();
    void RespawnWeapons();

    Actor *SpawnActor(Actor *a, fixed_t spawnheight);
    void SpawnExtraDogs(); ///< MBF helper dogs at unused player starts (dogs_cnt)
    void SpawnHostages();  ///< 1x ENABLE_HOSTAGE map variation (add_hostage)
    bool SpawnExtraDog(struct mapthing_t *spot); ///< 1x G_SpawnExtraDog; NULL spot = scatter near the starts
    void ExtraDogKilled(class DActor *dog);      ///< 1x G_KillDog: coop dogs respawn after a delay
    void ExtraDogTicker();                       ///< coop respawn countdown
    int extra_dog_count = 0;                     ///< helper dogs alive (1x extra_dog_count)
    int extra_dog_respawn = 0;
    /// 1x come_here (ENABLE_COME_HERE): tics left of a player's "come here"; dogs and bots of the
    /// player's side then walk to the player.  \p come_here_pnum is who called.
    int come_here = 0;
    int come_here_pnum = -1;
    class PlayerPawn *ComeHerePlayer(); ///< the caller's pawn while the call lasts, else NULL
    int teleport_delay = 0; ///< 1x teleport_delay: telecontrol rate limit, counts down per tic
    /// 1x adjust_monster_teleport (telecontrol): 0 = normal teleport, 1 = adjusted (destination
    /// and/or delay changed), 9 = do not teleport now. \p dest may be NULL for line-to-line.
    int AdjustMonsterTeleport(class Actor *mon, vec_t<fixed_t> *dest, angle_t *ang);                   ///< tics until the next coop respawn attempt
    DActor *SpawnDActor(fixed_t nx, fixed_t ny, fixed_t nz, const class ActorInfo *ai);
    DActor *SpawnDActor(fixed_t nx, fixed_t ny, fixed_t nz, mobjtype_t t);
    inline DActor *SpawnDActor(const vec_t<fixed_t> &r, mobjtype_t t)
    {
        return SpawnDActor(r.x, r.y, r.z, t);
    }
    inline DActor *SpawnDActor(const vec_t<fixed_t> &r, const ActorInfo *ai)
    {
        return SpawnDActor(r.x, r.y, r.z, ai);
    }
    void SpawnPlayer(PlayerInfo *pi, mapthing_t *mthing);
    DActor *SpawnSplash(const vec_t<fixed_t> &pos,
                        fixed_t z,
                        int sound,
                        mobjtype_t base,
                        mobjtype_t chunk = MT_NONE,
                        bool randtics = true);
    DActor *SpawnBlood(const vec_t<fixed_t> &r, int damage);
    void SpawnBloodSplats(const vec_t<fixed_t> &r, int damage, fixed_t px, fixed_t py);
    void SpawnPuff(const vec_t<fixed_t> &r, mobjtype_t pufftype, bool hit_thing);
    void SpawnSmoke(const vec_t<fixed_t> &r);

    void InsertIntoTIDmap(Actor *p, int tid);
    void RemoveFromTIDmap(Actor *p);

    // in p_map.cpp
    bool CheckSector(sector_t *sector, int crunch);
    bool ChangeSector(sector_t *sector, int crunch);

    // in p_setup.cpp
    bool Setup(tic_t start, bool spawnthings = true);
    /// make the actors of a loaded savegame ready for a client (heights, apos/avel)
    void SyncActorsAfterLoad();
    /// Savegame: what the game logic reads and the rest of the archive does not hold exactly.
    /// Stores or retrieves; comes after the maps and players, so that pointers resolve.
    void SerializeExact(class LArchive &a);
    void LoadVertexes(int lump);
    void LoadSegs(int lump);
    void LoadSubsectors(int lump);
    void LoadSectors1(int lump);
    void LoadSectors2(int lump);
    void LoadNodes(int lump);
    /// ZDoom extended and DeepBSP nodes (p_extnodes.cpp), see the enum for the result
    enum ext_nodes_e { EXT_NODES_NONE, EXT_NODES_BSP, EXT_NODES_GL };
    ext_nodes_e LoadExtendedNodes(int nodes_lump);
    void LoadThings(int lump, bool heed_spawnflags);
    void LoadLineDefs(int lump);
    void LoadLineDefs2();
    void LoadSideDefs(int lump);
    void LoadSideDefs2(int lump);
    void LoadBlockMap(int lump);
    void GroupLines();
    void SetupSky();
    void GenerateBlockMap();

    int LoadGLVertexes(const int lump);
    void LoadGLSegs(const int lump, const int glversion);
    void LoadGLSegsData(byte *data, int len, const int glversion);
    void LoadGLSubsectors(const int lump, const int glversion);
    void LoadGLNodes(const int lump, const int glversion);
    void LoadGLVis(const int lump);

    // in p_sight.cpp
    bool CrossSubsector(int num);
    bool CrossBSPNode(int bspnum);
    bool CheckSight(Actor *t1, Actor *t2);
    bool CheckSight2(Actor *t1, Actor *t2, fixed_t nx, fixed_t ny, fixed_t nz);

    // in p_maputl.cpp
    subsector_t *GetSubsector(fixed_t x, fixed_t y) const;
    subsector_t *FindSubsector(fixed_t x, fixed_t y);
    bool IterateThinkers(thinker_iterator_t func);
    bool IterateActors(thing_iterator_t func);
    void CreateSecNodeList(Actor *thing, fixed_t x, fixed_t y);

    // in p_hpspr.cpp
    void PlaceWeapons();
    void RepositionMace(DActor *mo);

    // in p_telept.cpp
    bool EV_Teleport(unsigned tag, line_t *line, Actor *thing, int type, int flags);
    bool EV_SilentLineTeleport(unsigned lineid, line_t *line, Actor *thing, bool reverse);

    // in p_spec.cpp
    void InitTagLists();
    int FindSectorFromTag(unsigned tag, int start);
    line_t *FindLineFromID(unsigned lineid, int *start);
    bool TagBusy(unsigned tag);

    void AddFakeFloor(sector_t *sec, sector_t *sec2, line_t *master, int flags);

    /// \param as_player treat \p thing as a living player for the activation rules (1x A_LineEffect
    /// runs lines with a fake player); locked doors still need a real PlayerPawn with keys.
    bool ActivateLine(line_t *line, Actor *thing, int side, int activationType,
                      bool as_player = false);
    bool ExecuteLineSpecial(unsigned special, byte *args, line_t *line, int side, Actor *mo);

    void UpdateSpecials();

    int SpawnSectorSpecial(int sp, sector_t *sec);
    void SpawnLineSpecials();
    void SpawnScroller(line_t *l, unsigned tag, int type, int control);
    void SpawnFriction(line_t *l, unsigned tag);
    void SpawnPusher(line_t *l, unsigned tag, int type);

    // some event functions that fit nowhere else
    int EV_SectorSoundChange(unsigned tag, int seq);
    bool EV_LineSearchForPuzzleItem(line_t *line, byte *args, Actor *mo);

    // in a_action.cpp
    bool EV_LocalQuake(byte *args);

    // in p_switch.cpp
    void ChangeSwitchTexture(line_t *line, int useAgain);

    // in p_genlin.cpp
    int EV_DoGenFloor(line_t *line);
    int EV_DoGenCeiling(line_t *line);
    int EV_DoGenLift(line_t *line);
    int EV_DoGenStairs(line_t *line);
    int EV_DoGenCrusher(line_t *line);
    int EV_DoGenDoor(line_t *line);
    int EV_DoGenLockedDoor(line_t *line);

    // in p_lights.cpp
    void SpawnPhasedLightSequence(sector_t *sec, int indexStep);
    void SpawnStrobeLight(sector_t *sec, short brighttime, short darktime, bool inSync);
    void SpawnFlickerLight(sector_t *sec);   ///< Doom special 1: random flicker
    void SpawnGlowLight(sector_t *sec);      ///< Doom special 8: glowing light
    void SpawnFireFlickerLight(sector_t *sec); ///< Doom special 17: fire flicker
    int EV_StartLightStrobing(unsigned tag, short brighttime, short darktime);
    int EV_FadeLight(unsigned tag, int destvalue, int speed);
    int EV_SpawnLight(
        unsigned tag, int type, short maxl, short minl = 0, short maxt = 0, short mint = 0);
    int EV_TurnTagLightsOff(unsigned tag);
    int EV_LightTurnOn(unsigned tag, int bright);

    // in p_plats.cpp
    void AddActivePlat(plat_t *plat);
    int ActivateInStasisPlat(unsigned tag);
    void RemoveActivePlat(plat_t *plat);
    void RemoveAllActivePlats();
    int EV_DoPlat(unsigned tag, line_t *line, int type, fixed_t speed, int wait, fixed_t height);
    int EV_StopPlat(unsigned tag);

    // in p_ceiling.cpp
    void AddActiveCeiling(ceiling_t *ceiling);
    int ActivateInStasisCeiling(unsigned tag);
    void RemoveActiveCeiling(ceiling_t *ceiling);
    void RemoveAllActiveCeilings();
    int
    EV_DoCeiling(unsigned tag, line_t *line, int type, fixed_t speed, int crush, fixed_t height);
    int EV_DoCrusher(
        unsigned tag, int type, fixed_t upspeed, fixed_t downspeed, int crush, fixed_t height);
    int EV_StopCeiling(unsigned tag);
    class floor_t *MoveFloor(sector_t *sec, fixed_t speed, int crush, fixed_t height);

    // in p_doors.cpp
    void EV_OpenDoor(unsigned tag, int speed, int wait_time);
    void EV_CloseDoor(unsigned tag, int speed);
    int EV_DoDoor(unsigned tag, line_t *line, Actor *mo, byte type, fixed_t speed, int delay);
    void MoveDoor(sector_t *sec, int type, fixed_t speed, int delay);
    void SpawnDoorCloseIn30(sector_t *sec);
    void SpawnDoorRaiseIn5Mins(sector_t *sec);

    // in p_floor.cpp
    int EV_DoFloor(unsigned tag, line_t *line, int type, fixed_t speed, int crush, fixed_t height);
    int EV_DoChange(line_t *line, int changetype);
    int EV_BuildStairs(unsigned tag, int type, fixed_t speed, fixed_t stepsize, int crush);
    int EV_BuildHexenStairs(unsigned tag,
                            int type,
                            fixed_t speed,
                            fixed_t stepdelta,
                            int resetdelay,
                            int stepdelay = 0);
    int EV_DoDonut(unsigned tag, fixed_t pspeed, fixed_t sspeed);
    int EV_DoElevator(unsigned tag,
                      int type,
                      fixed_t speed,
                      fixed_t height_f,
                      fixed_t height_c = 0,
                      int crush = 0);
    int EV_DoFloorWaggle(unsigned tag, fixed_t amp, angle_t freq, angle_t offset, int wait);
    int T_MovePlane(sector_t *sector, fixed_t speed, fixed_t dest, int crush, int floorOrCeiling);

    // in s_sndseq.cpp
    bool SN_StartSequence(struct mappoint_t *m, int seq);
    bool SN_StartSequence(Actor *a, int seq);
    bool SN_StartSequenceName(mappoint_t *m, const char *name);
    bool SN_StopSequence(void *origin, bool quiet = false);
    void UpdateSoundSequences();
    void UpdateHereticAmbientSound();
    /// Its state is part of the game: it rolls the gameplay P_Random.  Saves or loads it.
    void ArchiveHereticAmbient(class LArchive &a);

    // elsewhere, usually former R_* functions

    // in p_polyobj.cpp
    map<unsigned, polyobj_t *> PO_map;
    /// Hexen Scroll_xxx sector specials (201-224): sector number -> thrust angle and strength,
    /// applied to a player standing on the floor only (vanilla P_PlayerInSpecialSector)
    map<int, pair<angle_t, fixed_t>> hexen_push;
    typedef map<unsigned, polyobj_t *>::iterator PO_iter_t;
    void PO_Init();
    bool PO_FindLines(polyobj_t *p, line_t *line);

    polyobj_t *PO_FindPolyobj(unsigned num);
    bool PO_Busy(unsigned num);
    bool EV_ActivatePolyobj(
        unsigned id, int type, float speed, angle_t angle, float dist, int delay, bool override);

    // in p_things.cpp
    bool EV_ThingProjectile(
        int tid, const ActorInfo *ai, angle_t angle, float hspeed, float vspeed, bool gravity);
    bool EV_ThingSpawn(int tid, const ActorInfo *ai, angle_t angle, bool fog);
    bool EV_ThingActivate(int tid);
    bool EV_ThingDeactivate(int tid);
    bool EV_ThingRemove(int tid);
    bool EV_ThingDestroy(int tid);

    // FS scripting
    void FS_ClearScripts();
    void FS_ClearRunningScripts();
    void FS_LoadScripts(char *data, bool defer = false);
    void FS_RunLevelScript();
    bool FS_RunScript(int n, Actor *trig);
    void FS_DelayedScripts();
    void FS_AddRunningScript(runningscript_t *s);

  protected:
    bool FS_wait_finished(runningscript_t *script);

  public:
    /// Class for iterating through the TID map.
    class Iterate_TID
    {
      protected:
        Map::TID_map_iter_t low, high;
        int count;

      public:
        Iterate_TID(Map *m, int tid)
        {
            low = m->TID_map.lower_bound(tid);
            high = m->TID_map.upper_bound(tid);
            count = m->TID_map.count(tid);
        }

        inline int Count() const
        {
            return count;
        }
        inline Actor *Next()
        {
            return (low == high) ? NULL : (low++)->second;
        }
    };
};

/// The map number that an exit leads to (-1: the end of the game). next: 0 normal exit, 100 secret
/// exit, else the map number. Includes the end of the original Chex Quest after E1M5.
int ResolveExitMap(const class MapInfo *info, int next);

/// Pick a player start. playernum 0 searches every start and, when several match the episode,
/// picks one at random (Hexen banishment / chaos device with no player number). A positive
/// playernum keeps the first match. NULL when the map has no starts.
mapthing_t *P_SelectPlayerStart(class Map *m, int playernum, int episode);

#endif
