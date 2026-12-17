// Engine-side parity trace events. Include from .cpp files only.
// Every function returns immediately when parity_trace_hot is false.

#ifndef parity_trace_game_h
#define parity_trace_game_h 1

#include "m_fixed.h"
#include "parity_trace.h"

class Actor;
struct position_check_t;
struct line_t;

void PT_Damage(Actor *target, Actor *inflictor, Actor *source, int damage, int health);
void PT_Aim(Actor *shooter, float slope, float sine, Actor *hit);
void PT_LineAttack(Actor *shooter, float sine, Actor *hit, const line_t *wall, bool sky, int damage);
void PT_TryMove(Actor *self, fixed_t x0, fixed_t y0, fixed_t x1, fixed_t y1, bool ok,
                const position_check_t *ccc);
void PT_Slide(Actor *self, fixed_t x0, fixed_t y0, fixed_t x1, fixed_t y1, bool ok, const line_t *line);

/// Player always; monsters only when -tracemonsters was given.
bool PT_WantMove(Actor *a);

#endif
