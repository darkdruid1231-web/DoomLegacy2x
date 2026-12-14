// Node patrol rules (1x p_enemy.c A_Chase "Patrolling nodes", t_func.c SetNode*).
#ifndef NODEPATROL_H
#define NODEPATROL_H

namespace nodepatrol
{

/// 1x p_enemy.c:2975: the monster touched the node when within the node's radius.
template <class T> inline bool Reached(T dist, T radius) { return dist <= radius; }

/// FraggleScript stores the script number +1 on the node, so that 0 means none.
inline int StoredScript(int script) { return script + 1; }

struct Result
{
    int run_script; ///< script number to run, or -1 for none
    int wait;       ///< reactiontime to set, 0 to leave it alone
    bool advance;   ///< true: target the next node; false: drop the target
};

/// 1x p_enemy.c:2983-3003.
inline Result OnTouch(int nodescript, int nodewait, bool has_next)
{
    Result r;
    r.run_script = nodescript ? nodescript - 1 : -1;
    r.wait = nodewait;
    r.advance = has_next;
    return r;
}

} // namespace nodepatrol

#endif
