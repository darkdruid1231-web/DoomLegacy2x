// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
// Copyright (C) 2026 by Doom Legacy Team.
// GNU General Public License v2 or later.
//-----------------------------------------------------------------------------
/// \file
/// \brief Domination: where the posts of a map are, and what they do.
///
/// All of it happens within a tic of the map, from what every machine of a netgame has.

#include "dom.h"

#include <algorithm>
#include <climits>

#include "doomdef.h"
#include "assault.h"
#include "b_nav.h"
#include "chat.h"
#include "command.h"
#include "cvars.h"
#include "g_actor.h"
#include "g_game.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "g_team.h"
#include "info.h"
#include "p_maputl.h"
#include "sounds.h"
#include "tables.h"

extern char orig_sprnames[NUMSPRITES][5];

namespace dom
{

Story story;

bool On()
{
    return cv_deathmatch.value && cv_teamplay.value == sides::TEAMPLAY && cv_domination.value && !cv_assault.value;
}

void PrepareSprites()
{
    // the palettes differ, so each game has its own
    const char game_letter = game.mode == gm_hexen ? 'X' : game.mode == gm_heretic ? 'H' : 'L';
    sprintf(orig_sprnames[SPR_DOMPOST], "D%cPO", game_letter);
    for (int i = 0; i < 6; i++)
    {
        state_t &s = states[S_DOMPOST + i];
        s.sprite = spritenum_t(SPR_DOMPOST);
        s.frame = i | (i >= 3 ? TFF_FULLBRIGHT : 0); // the lamps glow in the dark
        s.tics = -1;
        s.action = NULL;
        s.nextstate = &states[S_NULL];
    }
}

void Paint(const Post &p, int whole)
{
    auto set = [](DActor *a, int state) {
        if (a && a->state != &states[state])
            a->SetState(&states[state]);
    };
    set(p.mo, S_DOMPOST + p.owner);
    const int taken = p.taker == sides::EITHER ? 0 : (LAMPS * p.work + whole - 1) / whole;
    for (int i = 0; i < LAMPS; i++)
        set(p.lamp[i], S_DOMLAMP + (i < taken ? p.taker : p.owner));
}

static vec_t<fixed_t> PlaceOf(Map *m, const mapthing_t *t)
{
    const fixed_t x = t->x, y = t->y;
    const vec_t<fixed_t> at(x, y, m->GetSubsector(x, y)->sector->FloorAt(x, y) + fixed_t(int(t->height)));
    return vec_t<fixed_t>(x, y, BotNav::FloorUnder(m, at));
}

/// A place where a post could be: things lie where players come by, and where there is something to walk on.
struct Place
{
    vec_t<fixed_t> pos;
    int spot;
    int room;
    int nearest; ///< how far it is from the posts there are
};

/// Those that everybody can walk to and away from.  \p start becomes the spot they are looked at from.
static std::vector<Place> Places(Map *m, const BotNav &nav, int &start, bool &elsewhere)
{
    std::vector<const mapthing_t *> begins(m->dmstarts.begin(), m->dmstarts.end());
    for (int side : {sides::BLUE, sides::RED})
        begins.insert(begins.end(), m->teamstarts[side].begin(), m->teamstarts[side].end());
    std::vector<Place> all;
    auto add = [&](const mapthing_t *t) {
        const vec_t<fixed_t> pos = PlaceOf(m, t);
        for (const Place &p : all)
            if (P_XYdist(p.pos, pos) < 48)
                return;
        const int spot = nav.SpotAt(pos);
        if (spot != BotNav::NOWHERE)
            all.push_back(Place{pos, spot, BotNav::Room(m, pos, 64), INT_MAX});
    };
    for (const mapthing_t *t : begins)
        add(t);
    for (int side : {sides::BLUE, sides::RED})
        if (m->flagspots[side])
            add(m->flagspots[side]);
    for (int i = 0; i < m->nummapthings; i++)
        if (m->mapthings[i].ai && (m->mapthings[i].ai->flags & MF_SPECIAL))
            add(&m->mapthings[i]);

    // the part of the level that most can get to, and out of
    std::vector<Place> best;
    size_t most = 0;
    std::vector<bool> seen(nav.NumSpots());
    for (const Place &from : all) // the starts are the first of them
    {
        const int spot = from.spot;
        if (seen[spot])
            continue;
        const std::vector<int> to = nav.Walks(spot, false, elsewhere), back = nav.Walks(spot, true, elsewhere);
        for (size_t i = 0; i < seen.size(); i++)
            if (to[i] != BotNav::FAR_AWAY && back[i] != BotNav::FAR_AWAY)
                seen[i] = true;
        size_t n = 0;
        for (const mapthing_t *b : begins)
        {
            const int s = nav.SpotAt(PlaceOf(m, b));
            n += s != BotNav::NOWHERE && back[s] != BotNav::FAR_AWAY;
        }
        std::vector<Place> here;
        for (const Place &p : all)
            if (to[p.spot] != BotNav::FAR_AWAY && back[p.spot] != BotNav::FAR_AWAY)
                here.push_back(p);
        n *= here.size(); // not a pit that all fall into
        if (n > most)
        {
            most = n;
            best.swap(here);
            start = spot;
        }
    }
    // little of the level is open from the beginning: then with what has to be opened
    if (!elsewhere && best.size() * 2 < all.size())
    {
        elsewhere = true;
        return Places(m, nav, start, elsewhere);
    }
    return best;
}

} // namespace dom

using namespace dom;

void Map::ChoosePosts()
{
    std::vector<const mapthing_t *> marked;
    for (const mapthing_t *t : postspots)
        if (t)
            marked.push_back(t);
    if (marked.size() >= 2)
    {
        // with fewer asked for than the level marks: the ends, and evenly between them
        const int have = marked.size(), want = min(cv_domposts.value, have);
        for (int i = 0; i < want; i++)
        {
            posts.push_back(Post());
            posts.back().pos = PlaceOf(this, marked[(2 * i * (have - 1) + want - 1) / (2 * (want - 1))]);
        }
        return;
    }

    // spread out: each as far from those before it as can be, along the ways one has to walk
    const BotNav nav(this);
    int start = BotNav::NOWHERE;
    bool elsewhere = false;
    std::vector<Place> places = Places(this, nav, start, elsewhere);
    // not where a side starts: who begins there would have the post at once
    std::vector<Place> off;
    for (const Place &p : places)
    {
        bool clear = true;
        for (int side : {sides::BLUE, sides::RED})
            for (const mapthing_t *t : teamstarts[side])
                clear &= P_XYdist(p.pos, PlaceOf(this, t)) >= 2 * RING;
        if (clear)
            off.push_back(p);
    }
    if (int(off.size()) >= 2 * cv_domposts.value)
        places.swap(off);
    // room for a few players if there is a choice
    for (int room : {7, 5, 3})
    {
        std::vector<Place> wide;
        for (const Place &p : places)
            if (p.room >= room)
                wide.push_back(p);
        if (int(wide.size()) >= 2 * cv_domposts.value)
        {
            places.swap(wide);
            break;
        }
    }
    std::vector<Place> chosen;
    for (int n = 0; n <= cv_domposts.value && !places.empty(); n++)
    {
        // the first is only where the farthest one is measured from
        const std::vector<int> away = nav.Walks(n ? chosen.back().spot : start, false, elsewhere);
        size_t far_one = 0;
        for (size_t i = 0; i < places.size(); i++)
        {
            places[i].nearest = n > 1 ? min(places[i].nearest, away[places[i].spot]) : away[places[i].spot];
            if (n && P_XYdist(places[i].pos, chosen.back().pos) < 5 * RING)
                places[i].nearest = 0; // a long way round to the other side of a wall
            if (places[i].nearest > places[far_one].nearest)
                far_one = i;
        }
        if (n == cv_domposts.value || places[far_one].nearest < 3 * RING)
            break;
        chosen.push_back(places[far_one]);
    }
    if (chosen.size() < 2)
    {
        CONS_Printf("There is no room for posts on this level: frags count.\n");
        return;
    }

    // A is the one closest to the blue side, or an end of the level
    const mapthing_t *blue = flagspots[sides::BLUE] ? flagspots[sides::BLUE]
                             : teamstarts[sides::BLUE].empty() ? NULL : teamstarts[sides::BLUE].front();
    const int base = blue ? nav.SpotAt(PlaceOf(this, blue)) : int(BotNav::NOWHERE);
    const std::vector<int> away = nav.Walks(base == BotNav::NOWHERE ? chosen[0].spot : base, false, elsewhere);
    std::stable_sort(chosen.begin(), chosen.end(), [&](const Place &a, const Place &b) { return away[a.spot] < away[b.spot]; });
    for (const Place &p : chosen)
    {
        posts.push_back(Post());
        posts.back().pos = p.pos;
    }
}

void Map::SpawnPosts()
{
    const int ring = match.On() ? int(assault::RING) : int(RING);
    // none behind a wall
    std::vector<int> open;
    for (size_t n = 0; n < posts.size(); n++)
        for (int i = 0; i < LAMPS; i++)
        {
            const vec_t<fixed_t> from = posts.at(n).pos;
            const angle_t a = angle_t(i) * (angle_t(0x80000000u) / (LAMPS / 2));
            vec_t<fixed_t> at(from.x + Cos(a) * ring, from.y + Sin(a) * ring, from.z);
            at.z = BotNav::FloorUnder(this, at);
            open.push_back(!match.On() || BotNav::Reaches(this, from, at));
        }
    size_t lamp = 0;
    for (Post &p : posts)
    {
        p.mo = SpawnDActor(p.pos.x, p.pos.y, p.pos.z, MT_DOMPOST);
        for (int i = 0; i < LAMPS; i++)
        {
            const bool free = open.at(lamp++) != 0;
            const angle_t a = angle_t(i) * (angle_t(0x80000000u) / (LAMPS / 2));
            const fixed_t x = p.pos.x + Cos(a) * ring, y = p.pos.y + Sin(a) * ring;
            // on the floor there, and none where the floor is another storey
            const fixed_t z = BotNav::FloorUnder(this, vec_t<fixed_t>(x, y, p.pos.z));
            const int up = (z - p.pos.z).floor();
            if (up < -LOW || up > LOW || !free)
                continue;
            p.lamp[i] = SpawnDActor(x, y, z, MT_DOMPOST);
            p.lamp[i]->SetState(&states[S_DOMLAMP]);
        }
    }
}

void Map::PostTicker()
{
    if (maptic <= 1 && posts.empty() && On())
    {
        ChoosePosts();
        SpawnPosts();
        for (size_t i = 0; i < posts.size(); i++)
            CONS_Printf("Post %c is at (%d, %d)\n", Letter(i), posts[i].pos.x.floor(), posts[i].pos.y.floor());
    }
    if (maptic <= 1)
        story = Story();
    if (match.On())
        return; // they are its goals
    story.played = !posts.empty();
    story.held.resize(posts.size());
    for (size_t i = 0; i < posts.size(); i++)
    {
        Post &post = posts[i];
        std::vector<std::pair<int, int>> &past = story.held[i];
        if (past.empty() || past.back().first != post.owner)
            past.push_back({post.owner, 0});
        past.back().second++;
        std::vector<PlayerInfo *> in[sides::NUM_SIDES];
        for (PlayerInfo *p : players)
        {
            if (!ctf::Alive(p, this) || !sides::Real(p->team) || P_XYdist(p->pawn->pos, post.pos) > RING)
                continue;
            const int up = (p->pawn->pos.z - post.pos.z).floor();
            if (up >= -LOW && up <= HIGH)
                in[p->team].push_back(p);
        }
        const int whole = Whole(cv_domtake.value), before = post.taker;
        const int side = Work(post, in[sides::BLUE].size(), in[sides::RED].size(), whole);
        Paint(post, whole);
        if (post.owner != sides::EITHER && post.taker != sides::EITHER && before == sides::EITHER)
            ctf::Tell({{std::string(sides::Name(post.taker)) + " is taking post " + Letter(i), -1}}, sfx_keyup);
        if (side != sides::EITHER)
        {
            for (PlayerInfo *p : in[side])
                p->captures++;
            ctf::Tell({ctf::Name(in[side].front()), {std::string(" took post ") + Letter(i), -1}}, sfx_weaponup);
        }
        if (post.owner != sides::EITHER && ++post.pay >= PAY)
        {
            post.pay = 0;
            if (size_t(post.owner) < game.teams.size())
                game.teams[post.owner]->score++;
        }
    }
}
