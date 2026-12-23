// Polyobject movement and Heretic/Hexen morph, exercised without a commercial IWAD.
#include <gtest/gtest.h>

#include <cstring>
#include <set>

#include "command.h"
#include "cvars.h"
#include "tables.h"
#include "g_actor.h"
#include "g_blockmap.h"
#include "g_decorate.h"
#include "g_game.h"
#include "g_map.h"
#include "g_mapinfo.h"
#include "g_pawn.h"
#include "g_player.h"
#include "info.h"
#include "m_random.h"
#include "p_polyobj.h"
#include "r_defs.h"
#include "t_acs.h"
#include "z_zone.h"

extern char orig_sprnames[NUMSPRITES][5];

void P_TeleportOther(Actor *v);

static ActorInfo *BlockerInfo()
{
    static ActorInfo *ai = NULL;
    if (!ai)
    {
        ai = new ActorInfo("PolyBlocker");
        ai->spawnstate = &states[S_NULL];
        ai->deathstate = &states[S_NULL];
        ai->painstate = NULL;
        ai->painchance = 0;
        ai->spawnhealth = 100;
        ai->radius = 16;
        ai->height = 56;
        ai->mass = 100;
        ai->flags = MF_SOLID | MF_SHOOTABLE;
    }
    return ai;
}

static int g_line_hits;
static const line_t *g_watch_line;

static bool CountWatchLine(line_t *ld)
{
    if (ld == g_watch_line)
        g_line_hits++;
    return true;
}

static void EngineOnce()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    Z_Init();
    spritenames.resize(NUMSPRITES);
    for (int i = 0; i < NUMSPRITES; i++)
        spritenames[i] = orig_sprnames[i];
    cv_viewheight.value = 41;
    game.mode = gm_heretic;
    game.skill = sk_medium;
}

static const ActorInfo *NeedType(mobjtype_t t, int gm)
{
    EngineOnce();
    if (ActorInfo *have = aid[t])
        return have;
    ActorInfo *ai = new ActorInfo(mobjinfo[t], gm);
    aid.Insert(ai);
    return ai;
}

static PawnAI *PlayerBody()
{
    EngineOnce();
    static PawnAI *ai = NULL;
    if (!ai)
    {
        ActorInfo base(mobjinfo[MT_PLAYER], gm_doom2);
        ai = new PawnAI(base, PCLASS_NONE, wp_pistol);
        // Death states of the marine run weapon and item actions. The morph tests
        // only need a body, so the death sequence is the null state.
        ai->spawnstate = &states[S_NULL];
        ai->deathstate = &states[S_NULL];
        ai->xdeathstate = &states[S_NULL];
    }
    return ai;
}

// One open sector, a blockmap, and an optional BSP split at x = 256.
struct Arena
{
    MapInfo info;
    sector_t sector;
    subsector_t subs[2];
    node_t node;
    side_t side;
    vertex_t verts[8];
    line_t lines[8];
    Map map;

    explicit Arena(bool split) : map(&info)
    {
        EngineOnce();
        memset(&sector, 0, sizeof(sector));
        sector.floorheight = 0;
        sector.ceilingheight = 256;
        memset(subs, 0, sizeof(subs));
        subs[0].sector = &sector;
        subs[1].sector = &sector;
        memset(&side, 0, sizeof(side));
        memset(verts, 0, sizeof(verts));
        memset(lines, 0, sizeof(lines));
        memset(&node, 0, sizeof(node));

        map.subsectors = subs;
        map.numsubsectors = 1;
        map.numnodes = 0;
        map.lines = lines;
        map.numlines = 0;
        map.InitThinkers();
        map.root_bbox.box[BOXLEFT] = 0;
        map.root_bbox.box[BOXBOTTOM] = 0;
        map.root_bbox.box[BOXRIGHT] = 512;
        map.root_bbox.box[BOXTOP] = 512;

        if (split)
        {
            node.x = 256;
            node.y = 0;
            node.dx = 0;
            node.dy = 256;
            node.children[1] = NF_SUBSECTOR | 0; // x <= 256
            node.children[0] = NF_SUBSECTOR | 1; // x > 256
            map.nodes = &node;
            map.numnodes = 1;
            map.numsubsectors = 2;
        }
    }

    void AddLine(int i, int v1, int v2)
    {
        lines[i].v1 = &verts[v1];
        lines[i].v2 = &verts[v2];
        lines[i].sideptr[0] = &side;
        lines[i].sideptr[1] = NULL;
        lines[i].frontsector = &sector;
        lines[i].backsector = NULL;
        lines[i].SetDims();
        if (i + 1 > map.numlines)
            map.numlines = i + 1;
    }

    void BuildBlockmap()
    {
        map.blockmap = new blockmap_t(&map);
    }

    ~Arena()
    {
        // Map::~Map only frees geometry when vertexes were loaded. This arena
        // keeps its lines and sectors on the stack, so it owns the blockmap,
        // the polyobj Build() buffers, and any actor still linked in.
        for (Thinker *t = map.thinkercap.Next(); t && t != &map.thinkercap; t = t->Next())
        {
            if (Actor *actor = t->Inherits<Actor>())
            {
                if (actor->subsector)
                    actor->UnsetPosition(true);
            }
        }

        for (auto &entry : map.PO_map)
        {
            polyobj_t *po = entry.second;
            if (!po)
                continue;
            if (map.blockmap)
                map.blockmap->PO_Unlink(po);
            if (po->segs)
            {
                Z_Free(po->segs);
                po->segs = NULL;
            }
            if (po->base_points)
            {
                Z_Free(po->base_points);
                po->base_points = NULL;
            }
            if (po->current_points)
            {
                Z_Free(po->current_points);
                po->current_points = NULL;
            }
        }
        map.PO_map.clear();

        delete map.blockmap;
        map.blockmap = NULL;
    }

    // Square in the left half of the map. Linedef 0 is a dummy so the blockmap's
    // leading 0 is not one of the poly lines.
    void Square(int x, int y, int s)
    {
        verts[0].x = 0;
        verts[0].y = 0;
        verts[1].x = 1;
        verts[1].y = 1;
        AddLine(0, 0, 1);

        verts[2].x = x;
        verts[2].y = y;
        verts[3].x = x + s;
        verts[3].y = y;
        verts[4].x = x + s;
        verts[4].y = y + s;
        verts[5].x = x;
        verts[5].y = y + s;
        AddLine(1, 2, 3);
        AddLine(2, 3, 4);
        AddLine(3, 4, 5);
        AddLine(4, 5, 2);
    }
};

static void FillPoly(polyobj_t *po, Arena *a, unsigned id, int anchor_x, int anchor_y)
{
    po->mp = &a->map;
    po->id = id;
    po->origin.x = anchor_x;
    po->origin.y = anchor_y;
    po->lines.push_back(&a->lines[1]);
    po->lines.push_back(&a->lines[2]);
    po->lines.push_back(&a->lines[3]);
    po->lines.push_back(&a->lines[4]);
    a->map.PO_map[id] = po;
}

static void LinkActor(Arena *a, Actor *actor)
{
    actor->mp = &a->map;
    actor->bnext = a->map.blockmap->Replace(actor->pos.x, actor->pos.y, actor);
    actor->bprev = NULL;
    if (actor->bnext)
        actor->bnext->bprev = actor;
}

static void DestroyActor(Actor *actor)
{
    if (!actor)
        return;
    if (actor->subsector)
        actor->UnsetPosition(true);
    else if (actor->mp && actor->mp->blockmap && !(actor->flags & MF_NOBLOCKMAP))
    {
        if (actor->bnext)
            actor->bnext->bprev = actor->bprev;
        if (actor->bprev)
            actor->bprev->bnext = actor->bnext;
        else
            actor->mp->blockmap->Replace(actor->pos.x, actor->pos.y, actor->bnext);
        actor->bprev = actor->bnext = NULL;
    }
    delete actor;
}

TEST(Polyobj, MoveRotateAndSubsector)
{
    Arena a(true);
    a.Square(96, 96, 64);
    a.BuildBlockmap();

    polyobj_t po{};
    FillPoly(&po, &a, 1, 128, 128);
    ASSERT_TRUE(po.Build());
    EXPECT_EQ(0, po.segs[0].side);
    EXPECT_EQ(&a.side, po.segs[0].sidedef);
    EXPECT_GT(po.num_points, 0);

    fixed_t x0 = a.verts[2].x;
    ASSERT_TRUE(po.Move(256, 0));
    EXPECT_EQ(x0 + 256, a.verts[2].x);
    EXPECT_EQ(&a.subs[1], po.subsector);
    EXPECT_EQ(&po, a.subs[1].poly);
    EXPECT_EQ(NULL, a.subs[0].poly);

    fixed_t moved = a.verts[2].x;
    ASSERT_TRUE(po.Rotate(ANG90));
    EXPECT_NE(moved.value(), a.verts[2].x.value());
    EXPECT_EQ(&po, po.subsector->poly);
}

// A door swings in many small steps about its hinge. The renderer links the polyobj to the subsector
// of its center, so the center must stay the average of the current vertices through the whole
// swing. (Rotate() used to turn the already rotated center by the total angle again, so it left the
// door after a few steps, the door was linked into a subsector behind the wall and was clipped.)
TEST(Polyobj, RotationKeepsCenterOnTheVertices)
{
    Arena a(true);
    a.Square(96, 96, 64);
    a.BuildBlockmap();

    polyobj_t po{};
    FillPoly(&po, &a, 1, 96, 96); // hinge at a corner, not at the center
    ASSERT_TRUE(po.Build());

    for (int step = 1; step <= 16; step++)
    {
        ASSERT_TRUE(po.Rotate(ANG90 / 16)) << "step " << step;
        float ax = 0, ay = 0;
        for (int i = 0; i < po.num_points; i++)
        {
            ax += po.current_points[i]->x.Float();
            ay += po.current_points[i]->y.Float();
        }
        ax /= po.num_points;
        ay /= po.num_points;
        EXPECT_NEAR(ax, po.center.x.Float(), 0.5f) << "step " << step;
        EXPECT_NEAR(ay, po.center.y.Float(), 0.5f) << "step " << step;
    }
}

TEST(Polyobj, BlockCrushAndRelink)
{
    Arena a(false);
    a.Square(96, 96, 64);
    a.BuildBlockmap();
    a.sector.ceilingheight = 8; // the solid actor cannot step up, so a crusher hurts it

    polyobj_t po{};
    FillPoly(&po, &a, 1, 128, 128);
    ASSERT_TRUE(po.Build());
    for (int i = 1; i <= 4; i++)
        a.lines[i].SetDims();
    po.damage = 3;

    DActor *guy = new DActor(160, 128, 0, BlockerInfo());
    guy->radius = 16;
    guy->height = 56;
    guy->health = 100;
    LinkActor(&a, guy);

    fixed_t x0 = a.verts[2].x;
    EXPECT_FALSE(po.Move(0, 0)); // already overlapping, and it cannot be pushed clear
    EXPECT_EQ(x0.value(), a.verts[2].x.value());
    EXPECT_LT(guy->health, 100);
    EXPECT_NE(0, (guy->vel.x.value() | guy->vel.y.value()));

    // He is still standing on the wall, so another slide does not happen.
    // Take him off the blockmap and the same slide is free. A trace at the new
    // spot sees the wall only through the poly blockmap chain.
    a.map.blockmap->Replace(guy->pos.x, guy->pos.y, NULL);
    ASSERT_TRUE(po.Move(256, 0));

    g_watch_line = &a.lines[1];
    g_line_hits = 0;
    a.map.blockmap->IterateLinesRadius(a.verts[2].x, a.verts[2].y, 8, CountWatchLine);
    EXPECT_GT(g_line_hits, 0);

    // Unlink drops the chain. A trace that does not reach the original cells
    // must miss the wall. Linking again puts the wall back, from the freelist.
    a.map.blockmap->PO_Unlink(&po);
    g_line_hits = 0;
    a.map.blockmap->IterateLinesRadius(a.verts[2].x, a.verts[2].y, 8, CountWatchLine);
    EXPECT_EQ(0, g_line_hits);

    a.map.blockmap->PO_Link(&po);
    g_line_hits = 0;
    a.map.blockmap->IterateLinesRadius(a.verts[2].x, a.verts[2].y, 8, CountWatchLine);
    EXPECT_GT(g_line_hits, 0);

    DestroyActor(guy);
}

TEST(Polyobj, ExplicitLinesMirrorAndFinish)
{
    Arena a(false);
    a.Square(96, 96, 64);
    // A second, disjoint segment. Explicit polys are allowed to be disjoint.
    a.verts[6].x = 96;
    a.verts[6].y = 200;
    a.verts[7].x = 160;
    a.verts[7].y = 200;
    a.AddLine(5, 6, 7);
    a.BuildBlockmap();

    polyobj_t po{};
    FillPoly(&po, &a, 1, 128, 128);
    po.lines.push_back(&a.lines[5]);
    ASSERT_TRUE(po.Build());
    EXPECT_EQ(6, po.num_points); // 4 square corners + 2 of the disjoint segment

    polyobj_t broken{};
    broken.mp = &a.map;
    broken.id = 9;
    broken.lines.push_back(&a.lines[1]);
    broken.lines.push_back(NULL);
    broken.lines.push_back(&a.lines[3]);
    EXPECT_FALSE(broken.Build());

    polyobj_t mirror{};
    FillPoly(&mirror, &a, 2, 128, 128);
    // Share the same lines only for the thinker test; geometry is not moved here.
    mirror.lines = po.lines;
    po.mirror_id = 2;

    polyrotator_t *busy = new polyrotator_t(&po, 1, 100);
    a.map.AddThinker(busy);
    po.thinker = busy;

    EXPECT_TRUE(a.map.EV_ActivatePolyobj(1, polyobject_t::po_move, 4, 0, 8, 0, false));
    EXPECT_EQ(busy, po.thinker); // the busy poly is left alone
    EXPECT_NE(static_cast<polyobject_t *>(NULL), mirror.thinker);

    EXPECT_TRUE(a.map.EV_ActivatePolyobj(1, polyobject_t::po_move, 4, 0, 8, 0, true));
    EXPECT_NE(busy, po.thinker);
    ASSERT_NE(static_cast<polyobject_t *>(NULL), po.thinker);

    acs_script_t &script = a.map.ACS_scripts[4];
    script.number = 4;
    script.code = NULL;
    script.num_args = 0;
    script.state = ACS_waitforpoly;
    script.wait_data = 1;
    script.instance = NULL;

    // The override thinker is a fresh mover. Run it to completion.
    po.thinker->Think();
    // dist 8 at speed 4 takes two tics if the first did not finish.
    if (po.thinker)
        po.thinker->Think();
    if (po.thinker)
        po.thinker->Think();
    EXPECT_EQ(NULL, po.thinker);
    EXPECT_EQ(ACS_running, a.map.ACS_scripts[4].state);
}

TEST(Polyobj, ClosingDoorStaysWhenBlocked)
{
    Arena a(false);
    a.Square(96, 96, 64);
    a.BuildBlockmap();

    polyobj_t po{};
    FillPoly(&po, &a, 7, 128, 128);
    ASSERT_TRUE(po.Build());
    for (int i = 1; i <= 4; i++)
        a.lines[i].SetDims();

    ASSERT_TRUE(a.map.EV_ActivatePolyobj(7, polyobject_t::po_door_slide, 16, 0, 16, 1, false));
    ASSERT_NE(static_cast<polyobject_t *>(NULL), po.thinker);
    po.thinker->Think(); // slides open and arms the close
    fixed_t open_x = po.origin.x;

    const ActorInfo *body = NeedType(MT_TROOP, gm_doom2);
    DActor *guy = new DActor(160 + 16, 128, 0, body);
    guy->flags |= MF_SOLID | MF_SHOOTABLE;
    guy->radius = 32;
    guy->height = 56;
    guy->health = 100;
    LinkActor(&a, guy);

    po.thinker->Think(); // delay
    po.thinker->Think(); // try to close, blocked
    EXPECT_EQ(open_x.value(), po.origin.x.value());
    EXPECT_NE(static_cast<polyobject_t *>(NULL), po.thinker);
    DestroyActor(guy);
}

static Arena *OpenArena()
{
    Arena *a = new Arena(false);
    a->map.numlines = 0;
    a->BuildBlockmap();
    return a;
}

static DActor *Spawn(Arena *a, mobjtype_t type, int gm)
{
    const ActorInfo *ai = NeedType(type, gm);
    DActor *d = new DActor(128, 128, 0, ai);
    d->mp = &a->map;
    d->pos.z = 0;
    return d;
}

TEST(Morph, MonsterUnmorphSpaceAndNomorp)
{
    NeedType(MT_TFOG, gm_doom2);
    NeedType(MT_CHICKEN, gm_heretic);
    NeedType(MT_PIG, gm_heretic);
    NeedType(MT_FIGHTER_BOSS, gm_hexen);
    Arena *a = OpenArena();

    DActor *imp = Spawn(a, MT_TROOP, gm_doom2);
    ASSERT_TRUE(imp->Morph(MT_CHICKEN));
    EXPECT_EQ(MT_CHICKEN, imp->type);
    EXPECT_TRUE(imp->flags3 & MF3_NOMORPH);
    mobjtype_t back = mobjtype_t(imp->special2);
    EXPECT_EQ(MT_TROOP, back);

    imp->special1 = 1;
    ASSERT_TRUE(imp->UpdateMorph(1));
    EXPECT_EQ(MT_TROOP, imp->type);
    EXPECT_EQ(0, imp->special1);
    EXPECT_EQ(0, imp->special2);
    EXPECT_FALSE(imp->flags3 & MF3_NOMORPH);

    ASSERT_TRUE(imp->Morph(MT_CHICKEN));
    a->sector.ceilingheight = imp->height + 1; // chicken fits, the imp does not
    const ActorInfo *impinfo = NeedType(MT_TROOP, gm_doom2);
    ASSERT_GT(impinfo->height, a->sector.ceilingheight);
    imp->special1 = 1;
    EXPECT_FALSE(imp->UpdateMorph(1));
    EXPECT_EQ(MT_CHICKEN, imp->type);
    EXPECT_EQ(5 * TICRATE, imp->special1);
    EXPECT_TRUE(imp->flags3 & MF3_NOMORPH);

    DActor *chicken = Spawn(a, MT_CHICKEN, gm_heretic);
    EXPECT_TRUE(chicken->flags3 & MF3_NOMORPH);
    EXPECT_FALSE(chicken->Morph(MT_PIG));
    EXPECT_EQ(MT_CHICKEN, chicken->type);

    DActor *boss = Spawn(a, MT_TROOP, gm_doom2);
    boss->flags2 |= MF2_BOSS;
    EXPECT_FALSE(boss->Morph(MT_CHICKEN));

    DActor *fboss = Spawn(a, MT_FIGHTER_BOSS, gm_hexen);
    EXPECT_TRUE(fboss->flags3 & MF3_NOMORPH);
    EXPECT_FALSE(fboss->Morph(MT_PIG));

    DActor *stuck = Spawn(a, MT_CHICKEN, gm_heretic);
    stuck->special1 = 1;
    stuck->special2 = MT_WRAITHB;
    EXPECT_FALSE(stuck->UpdateMorph(1));
    EXPECT_EQ(MT_CHICKEN, stuck->type);

    DestroyActor(imp);
    DestroyActor(chicken);
    DestroyActor(boss);
    DestroyActor(fboss);
    DestroyActor(stuck);
    delete a;
}

TEST(Morph, PlayerWeaponViewHeightDeathAndSpace)
{
    NeedType(MT_TFOG, gm_doom2);
    NeedType(MT_CHICPLAYER, gm_heretic);
    NeedType(MT_PIGPLAYER, gm_hexen);
    Arena *a = OpenArena();
    PawnAI *body = PlayerBody();
    const ActorInfo *chick = NeedType(MT_CHICPLAYER, gm_heretic);

    PlayerInfo pi(NULL);
    PlayerPawn *p = new PlayerPawn();
    p->info = body;
    p->mp = &a->map;
    p->player = &pi;
    p->pos.x = 128;
    p->pos.y = 128;
    p->pos.z = 0;
    p->radius = body->radius;
    p->height = body->height;
    p->health = 100;
    p->maxhealth = 100;
    p->mass = body->mass;
    p->speed = body->speed;
    p->flags = MF_SOLID | MF_SHOOTABLE | MF_PLAYER;
    p->weaponinfo = wpnlev1info;
    p->readyweapon = wp_pistol;
    p->weaponowned[wp_pistol] = true;
    pi.pawn = p;

    p->powers[pw_invulnerability] = 5;
    EXPECT_FALSE(p->Morph(MT_CHICPLAYER));
    p->powers[pw_invulnerability] = 0;

    ASSERT_TRUE(p->Morph(MT_CHICPLAYER));
    EXPECT_GT(p->morphTics, 0);
    EXPECT_EQ(wp_beak, p->readyweapon);
    EXPECT_EQ(wp_pistol, p->premorph_weapon);
    EXPECT_EQ(PCLASS_NONE, p->pclass);
    EXPECT_TRUE(p->flags & MF_PLAYER);
    EXPECT_FALSE(p->flags & MF_MONSTER);
    EXPECT_TRUE(p->flags2 & MF2_LOGRAV);
    fixed_t eyes = (chick->height * 41) / 56;
    if (eyes < 4)
        eyes = 4;
    EXPECT_EQ(eyes.value(), pi.viewheight.value());

    // The beak timer must not replace the weapon we put away.
    p->attackphase = 12;
    p->morphTics = 10; // inside the "super chicken" window, and still morphed
    EXPECT_FALSE(p->Morph(MT_CHICPLAYER));
    EXPECT_GT(p->powers[pw_weaponlevel2], 0);
    EXPECT_EQ(wp_pistol, p->premorph_weapon);

    a->sector.ceilingheight = chick->height + 1;
    ASSERT_LT(a->sector.ceilingheight, body->height);
    EXPECT_FALSE(p->UndoMorph());
    EXPECT_EQ(2 * TICRATE, p->morphTics);
    EXPECT_EQ(chick->height.value(), p->height.value());
    EXPECT_EQ(wp_beak, p->readyweapon);

    a->sector.ceilingheight = 256;
    ASSERT_TRUE(p->UndoMorph());
    EXPECT_EQ(0, p->morphTics);
    EXPECT_EQ(wp_none, p->premorph_weapon);
    EXPECT_EQ(wp_pistol, p->readyweapon);
    EXPECT_EQ(body->height.value(), p->height.value());
    EXPECT_EQ(body->pclass, p->pclass);

    game.mode = gm_hexen;
    ASSERT_TRUE(p->Morph(MT_PIGPLAYER));
    EXPECT_EQ(PCLASS_PIG, p->pclass);
    EXPECT_EQ(wp_snout, p->readyweapon);
    EXPECT_EQ(wp_pistol, p->premorph_weapon);
    int frozen = p->morphTics;
    p->health = 50;
    p->Die(NULL, NULL, dt_normal);
    EXPECT_LT(p->morphTics, 0);
    EXPECT_EQ(-frozen, p->morphTics);
    EXPECT_EQ(wp_snout, p->readyweapon);
    EXPECT_TRUE(p->flags & MF_CORPSE);
    EXPECT_EQ(50, p->health); // death does not unmorph, and it does not rewrite health

    DestroyActor(p);
    delete a;
    game.mode = gm_heretic;
}

TEST(Morph, PlayerStartChoiceAndSorcererScript)
{
    EngineOnce();
    M_ClearRandom();
    Arena *a = OpenArena();

    mapthing_t starts[3];
    memset(starts, 0, sizeof(starts));
    starts[0].x = 10;
    starts[0].args[0] = 0;
    starts[1].x = 20;
    starts[1].args[0] = 0;
    starts[2].x = 30;
    starts[2].args[0] = 1;
    a->map.playerstarts.insert(std::make_pair(0, &starts[0]));
    a->map.playerstarts.insert(std::make_pair(0, &starts[1]));
    a->map.playerstarts.insert(std::make_pair(1, &starts[2]));

    EXPECT_EQ(&starts[2], P_SelectPlayerStart(&a->map, 1, 1));

    std::set<mapthing_t *> seen;
    for (int i = 0; i < 40; i++)
        seen.insert(P_SelectPlayerStart(&a->map, 0, 0));
    EXPECT_EQ(2u, seen.size());

    // Nowhere to send him, and he is not a boss: the call must not crash.
    a->map.playerstarts.clear();
    DActor *imp = Spawn(a, MT_TROOP, gm_doom2);
    imp->special = 1; // Poly Start Line: a no-op special, cleared because he was banished
    P_TeleportOther(imp);
    EXPECT_EQ(0, imp->special);

    DActor *sorc = Spawn(a, MT_SORCBOSS, gm_hexen);
    EXPECT_TRUE(sorc->flags2 & MF2_BOSS);
    acs_script_t &script = a->map.ACS_scripts[9];
    script.number = 9;
    script.code = NULL;
    script.state = ACS_stopped;
    script.wait_data = 0;
    script.instance = NULL;
    sorc->special3 = 9;
    P_TeleportOther(sorc);
    EXPECT_EQ(ACS_stopped, script.state); // a boss is not banished

    sorc->flags2 &= ~MF2_BOSS;
    sorc->special = 0;
    sorc->special3 = 9;
    P_TeleportOther(sorc);
    EXPECT_EQ(ACS_running, a->map.ACS_scripts[9].state);
    EXPECT_EQ(0, sorc->special3);

    DestroyActor(imp);
    DestroyActor(sorc);
    delete a;
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
