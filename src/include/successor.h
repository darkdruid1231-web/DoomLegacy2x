/// \file
/// \brief Host migration: which player takes over (docs/NETPLAY.md).

#ifndef successor_h
#define successor_h

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <set>
#include <vector>

namespace successor
{

/// A player who could take over: in the game and able to host.
struct Candidate
{
    int number;     ///< player number
    unsigned ping;  ///< round trip to the present host, ms
    bool preferred; ///< named by sv_nexthost
    unsigned unreached; ///< other players who could not reach this one
    bool behind;        ///< seconds behind the present host
};

/// Pings closer than this count as the same, so that their jitter does not move the choice about.
static const unsigned PING_MARGIN = 30;

/// Those far behind are passed over while anybody keeps up: they would take everybody back in
/// time.  Of the rest only those whom the fewest cannot reach are considered.  Of them
/// the preferred one if there is one.  Else `current` as long as nobody's ping is better by the
/// margin, else the lowest number among the best pings.  -1 if there is nobody.
/// `current` is -1 to choose afresh.
inline int Choose(const std::vector<Candidate> &c, int current)
{
    unsigned best = ~0u, unreached = ~0u;
    bool behind = true;
    for (const Candidate &p : c)
        behind &= p.behind;
    for (const Candidate &p : c)
        if (p.behind <= behind && p.unreached < unreached)
            unreached = p.unreached;
    for (const Candidate &p : c)
    {
        if (p.behind > behind || p.unreached > unreached)
            continue;
        if (p.preferred)
            return p.number;
        if (p.ping < best)
            best = p.ping;
    }
    int lowest = -1;
    for (const Candidate &p : c)
    {
        if (p.behind > behind || p.unreached > unreached || p.ping >= best + PING_MARGIN)
            continue;
        if (p.number == current)
            return current;
        if (lowest < 0 || p.number < lowest)
            lowest = p.number;
    }
    return lowest;
}

/*
  What the host tells whom about who is next, so that no two machines ever both think it is
  them, however far one has fallen behind, and so that one of them always does.  Players are
  known by number; `present` are those still connected.

  One of them holds the place: the one everybody knows as next, or before there is one, the first
  told.  It is not taken from them until somebody else is confirmed, since the host could go at any
  moment.  A change goes:

  0. Anybody else who was ever told "you" and has not answered a later word hears that it is not
     them, and answers.
  1. Everybody but the new one hears that a change is coming, and answers.  The holder learns to
     call on the new one first and to host only if nobody is there; the others learn both places.
  2. Only then is the new one told, and answers.
  3. Then everybody hears that it is the new one.
*/
struct Handover
{
    /// One message of the host: call on `first`, then on `alt` (-1: none).  `hosts`: the one told
    /// is the host itself if there is no `alt`, or if nobody answers there.
    struct Word
    {
        int to, first, alt;
        bool hosts;
    };
    typedef std::vector<Word> Words;

    int named = -1;  ///< the player chosen
    int heir = -1;   ///< the last one everybody was told of as next
    int holder = -1; ///< whose word it is that they host, until somebody else is confirmed
    uint8_t serial = 0;
    bool waiting = false;  ///< for the answer of the one chosen
    bool revoking = false; ///< for answers of those told that it is not them
    std::set<int> owed;    ///< who has yet to answer the word of a change
    /// Those who may think they host: player, and the serial of the last word to them that says
    /// otherwise (-1: none sent).  Answering that one ends it.
    std::map<int, int> claims;

    static bool Here(const std::vector<int> &present, int number)
    {
        return std::find(present.begin(), present.end(), number) != present.end();
    }

    /// The host has chosen `next` (-1: there is nobody).
    Words Name(int next, const std::vector<int> &present)
    {
        owed.clear();
        waiting = false;
        revoking = false;
        named = next;
        // forget those who have gone: their numbers go to newcomers
        for (std::map<int, int>::iterator c = claims.begin(); c != claims.end();)
            c = Here(present, c->first) ? std::next(c) : claims.erase(c);
        if (!Here(present, heir))
            heir = -1;

        // if the holder has gone, one who may already have been told "you" has the place now
        if (!Here(present, holder))
            holder = claims.empty() ? -1 : claims.begin()->first;
        if (next < 0)
            return Words();

        const int held = holder;
        if (held < 0)
            return Tell(next, present);

        Words out;
        for (int c : present)
            if (c != held && claims.count(c))
                out.push_back({c, held, -1, false});
        if (!out.empty())
        {
            revoking = true;
            serial++;
            return Sent(out);
        }
        if (held == next)
            return Tell(next, present);

        serial++;
        for (int c : present)
            if (c != next)
            {
                owed.insert(c);
                out.push_back({c, held, next, c == held});
            }
        return Sent(out);
    }

    /// `from` has answered the message with this serial number.
    Words Heard(int from, uint8_t got, const std::vector<int> &present)
    {
        const std::map<int, int>::iterator claim = claims.find(from);
        if (claim != claims.end() && claim->second == got)
            claims.erase(claim);

        if (revoking)
        {
            for (int c : present)
                if (c != holder && claims.count(c))
                    return Words();
            return Name(named, present);
        }
        if (got != serial || !Here(present, named))
            return Words();
        if (owed.erase(from))
        {
            for (int c : present)
                if (owed.count(c))
                    return Words();
            return Tell(named, present);
        }
        Words out;
        if (from == named && waiting)
        {
            waiting = false;
            heir = holder = named;
            claims.erase(named); // the holder's claim is the good one
            for (int c : present)
                if (c != named)
                    out.push_back({c, named, -1, false});
        }
        return Sent(out);
    }

    /// The player who would take over if the host left now and no change is under way, else -1.
    int Settled() const
    {
        return heir == named && heir == holder && !waiting && !revoking && owed.empty() ? heir : -1;
    }

    /// The one chosen has not answered in time.
    void Unheard()
    {
        waiting = false;
        named = -1;
    }

  private:
    Words Tell(int next, const std::vector<int> &present)
    {
        if (!Here(present, holder))
            holder = next;
        waiting = true;
        serial++;
        return Sent(Words(1, {next, next, -1, true}));
    }

    Words Sent(const Words &words)
    {
        for (const Word &w : words)
            if (w.hosts)
                claims[w.to] = -1;
            else if (claims.count(w.to))
                claims[w.to] = serial;
        return words;
    }
};

} // namespace successor

#endif
