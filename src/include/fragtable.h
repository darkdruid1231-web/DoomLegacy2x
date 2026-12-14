/// \file
/// \brief The frag tables printed by the `frags` and `teamfrags` console commands, after Doom
/// Legacy 1.48.18 hu_stuff.c:1184 HU_show_team_frag_table, :1215 HU_show_player_frags and
/// d_netcmd.c:883-905.  Pure: callers pass plain data.

#ifndef FRAGTABLE_H
#define FRAGTABLE_H

#include <map>
#include <string>
#include <vector>

namespace fragtable
{

struct Player
{
    int number = 0;
    std::string name;
    int team = 0;
    std::map<int, int> frags; ///< player number -> times this player has fragged him
};

/// `frags`: only in deathmatch; otherwise the two usage lines of d_netcmd.c:887.
inline bool FragsAllowed(bool deathmatch)
{
    return deathmatch;
}

/// `teamfrags`: only in deathmatch teamplay (d_netcmd.c:897).
inline bool TeamFragsAllowed(bool deathmatch, bool teamplay)
{
    return deathmatch && teamplay;
}

namespace detail
{
inline std::string Pad(const std::string &s, size_t width) // printf("%-*s")
{
    return s.size() >= width ? s : s + std::string(width - s.size(), ' ');
}
inline std::string Num3(int v) // printf(" %3d")
{
    std::string n = std::to_string(v);
    return " " + std::string(n.size() < 3 ? 3 - n.size() : 0, ' ') + n;
}
inline int Get(const std::map<int, int> &m, int k)
{
    std::map<int, int>::const_iterator i = m.find(k);
    return i == m.end() ? 0 : i->second;
}
} // namespace detail

/// One line per player: name in 16 columns, then the frags against each player in game.
inline std::vector<std::string> PlayerLines(const std::vector<Player> &players)
{
    std::vector<std::string> out;
    for (size_t i = 0; i < players.size(); i++)
    {
        std::string line = detail::Pad(players[i].name, 16);
        for (size_t j = 0; j < players.size(); j++)
            line += detail::Num3(detail::Get(players[i].frags, players[j].number));
        out.push_back(line);
    }
    return out;
}

/// One line per team that has a player, in team number order: the team name in 8 columns, then
/// the frags of the team against each team that has a player.  `names[t]` is team t's name.
inline std::vector<std::string> TeamLines(const std::vector<Player> &players,
                                          const std::vector<std::string> &names)
{
    std::map<int, std::map<int, int>> table; // team -> team -> frags
    for (size_t i = 0; i < players.size(); i++)
    {
        table[players[i].team]; // the team exists
        for (size_t j = 0; j < players.size(); j++)
            table[players[i].team][players[j].team] += detail::Get(players[i].frags, players[j].number);
    }

    std::vector<std::string> out;
    for (std::map<int, std::map<int, int>>::const_iterator t = table.begin(); t != table.end(); ++t)
    {
        std::string name = (t->first >= 0 && size_t(t->first) < names.size())
                               ? names[t->first]
                               : "team " + std::to_string(t->first);
        std::string line = detail::Pad(name, 8);
        for (std::map<int, std::map<int, int>>::const_iterator u = table.begin(); u != table.end(); ++u)
            line += detail::Num3(detail::Get(t->second, u->first));
        out.push_back(line);
    }
    return out;
}

} // namespace fragtable

#endif
