// Actor events for the parity trace. Formatting runs only while the window is hot.

#include "parity_trace_game.h"

#include <cstdio>
#include <map>

#include "g_actor.h"
#include "g_map.h"
#include "g_pawn.h"
#include "g_player.h"
#include "p_maputl.h"

namespace
{

// First time an actor is named in this run. Pointers are not stable across runs;
// the order they show up in a trace is, until the runs diverge.
std::map<const void *, int> *ids = NULL;
int next_id = 1;

int ActorId(const void *a)
{
    if (!ids)
        ids = new std::map<const void *, int>();
    std::map<const void *, int>::iterator it = ids->find(a);
    if (it != ids->end())
        return it->second;
    int id = next_id++;
    (*ids)[a] = id;
    return id;
}

void Tag(Actor *a, char *buf, size_t n)
{
    if (!a)
    {
        snprintf(buf, n, "-");
        return;
    }
    if (PlayerPawn *p = a->Inherits<PlayerPawn>())
    {
        snprintf(buf, n, "player:%d", p->player ? p->player->number : -1);
        return;
    }
    const int id = ActorId(a);
    if (DActor *d = a->Inherits<DActor>())
    {
        const int dn = d->info ? d->info->doomednum : -1;
        if (dn >= 0)
            snprintf(buf, n, "%d:%d", dn, id);
        else if (d->info && d->info->GetName()[0])
            snprintf(buf, n, "%s:%d", d->info->GetName(), id);
        else
            snprintf(buf, n, "t%d:%d", (int)d->type, id);
        return;
    }
    snprintf(buf, n, "actor:%d", id);
}

int LineId(const Actor *a, const line_t *ld)
{
    if (!a || !a->mp || !ld || !a->mp->lines)
        return -1;
    const ptrdiff_t i = ld - a->mp->lines;
    if (i < 0 || i >= a->mp->numlines)
        return -1;
    return (int)i;
}

void FmtLine(char *buf, size_t n, int id)
{
    if (id < 0)
        snprintf(buf, n, "-");
    else
        snprintf(buf, n, "%d", id);
}

} // namespace

void ParityTrace_Forget(const void *actor)
{
    if (!parity_trace_armed || !ids || !actor)
        return;
    ids->erase(actor);
}

bool PT_WantMove(Actor *a)
{
    if (!a)
        return false;
    if (a->Inherits<PlayerPawn>())
        return true;
    return parity_trace_monsters && (a->flags & MF_MONSTER);
}

void PT_Damage(Actor *target, Actor *inflictor, Actor *source, int damage, int health)
{
    if (!parity_trace_hot)
        return;
    char tgt[80], src[80], inf[80];
    Tag(target, tgt, sizeof tgt);
    Tag(source, src, sizeof src);
    Tag(inflictor, inf, sizeof inf);
    ParityTrace_Write("DMG %u %s %s %s %d %d", ParityTrace_Tic(), tgt, src, inf, damage, health);
}

void PT_Aim(Actor *shooter, float slope, float sine, Actor *hit)
{
    if (!parity_trace_hot)
        return;
    char who[80], what[80];
    Tag(shooter, who, sizeof who);
    if (hit)
        Tag(hit, what, sizeof what);
    else
        snprintf(what, sizeof what, "miss");
    ParityTrace_Write("AIM %u %s %.5f %.5f %s", ParityTrace_Tic(), who, slope, sine, what);
}

void PT_LineAttack(Actor *shooter, float sine, Actor *hit, const line_t *wall, bool sky, int damage)
{
    if (!parity_trace_hot)
        return;
    char who[80], what[80];
    Tag(shooter, who, sizeof who);
    if (sky)
        snprintf(what, sizeof what, "sky");
    else if (hit)
        Tag(hit, what, sizeof what);
    else if (wall)
        snprintf(what, sizeof what, "line:%d", LineId(shooter, wall));
    else
        snprintf(what, sizeof what, "miss");
    ParityTrace_Write("LATK %u %s %.5f %s %d", ParityTrace_Tic(), who, sine, what, damage);
}

void PT_TryMove(Actor *self, fixed_t x0, fixed_t y0, fixed_t x1, fixed_t y1, bool ok,
                const position_check_t *ccc)
{
    if (!parity_trace_hot || !PT_WantMove(self))
        return;
    char who[80], thing[80], line[16];
    Tag(self, who, sizeof who);
    if (ccc && ccc->block_thing)
        Tag(ccc->block_thing, thing, sizeof thing);
    else
        snprintf(thing, sizeof thing, "-");
    FmtLine(line, sizeof line, ccc ? LineId(self, ccc->block_line) : -1);
    ParityTrace_Write("MOVE %u %s %.4f %.4f %.4f %.4f %d %s %s", ParityTrace_Tic(), who, x0.Float(),
                      y0.Float(), x1.Float(), y1.Float(), ok ? 1 : 0, line, thing);
}

void PT_Slide(Actor *self, fixed_t x0, fixed_t y0, fixed_t x1, fixed_t y1, bool ok, const line_t *wall)
{
    if (!parity_trace_hot || !PT_WantMove(self))
        return;
    char who[80], line[16];
    Tag(self, who, sizeof who);
    FmtLine(line, sizeof line, LineId(self, wall));
    ParityTrace_Write("SLIDE %u %s %.4f %.4f %.4f %.4f %d %s -", ParityTrace_Tic(), who, x0.Float(),
                      y0.Float(), x1.Float(), y1.Float(), ok ? 1 : 0, line);
}
