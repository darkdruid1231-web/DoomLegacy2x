// Which player takes over when the host leaves (include/successor.h).
#include <gtest/gtest.h>

#include <algorithm>
#include <deque>
#include <map>
#include <random>
#include <set>
#include <string>

#include "successor.h"

using successor::Choose;

TEST(Successor, NobodyToChoose)
{
    EXPECT_EQ(-1, Choose({}, -1));
}

TEST(Successor, LowestPingWins)
{
    EXPECT_EQ(3, Choose({{2, 120, false}, {3, 40, false}}, -1));
}

TEST(Successor, SimilarPingsGoByNumber)
{
    EXPECT_EQ(2, Choose({{3, 20, false}, {2, 45, false}}, -1));
}

TEST(Successor, SmallChangesKeepTheChoice)
{
    EXPECT_EQ(3, Choose({{2, 20, false}, {3, 45, false}}, 3));
}

TEST(Successor, AClearlyBetterPingTakesItsPlace)
{
    EXPECT_EQ(2, Choose({{2, 20, false}, {3, 50, false}}, 3));
}

TEST(Successor, ThePreferredOneWinsWhateverThePing)
{
    EXPECT_EQ(4, Choose({{2, 10, false}, {4, 300, true}}, 2));
}

TEST(Successor, OneWhomOthersCannotReachIsPassedOver)
{
    EXPECT_EQ(3, Choose({{2, 10, true, 1}, {3, 200, false, 0}}, 2));
}

TEST(Successor, IfNobodyCanBeReachedByAllTheFewestFailuresWin)
{
    EXPECT_EQ(3, Choose({{2, 10, false, 2}, {3, 200, false, 1}}, -1));
}

TEST(Successor, AChoiceWhoHasGoneIsReplaced)
{
    EXPECT_EQ(2, Choose({{2, 50, false}}, 3));
}

// The telling of who is next, played with messages that are slow to arrive, answers that are
// slow to come back, changes of mind, and a host that vanishes at any moment.
namespace
{
using successor::Handover;

struct Client
{
    bool told_anything = false;
    Handover::Word plan{};
    std::deque<std::pair<Handover::Word, uint8_t>> to_read; // in order, as the network has them
    std::deque<uint8_t> answers;
};

struct Game
{
    Handover host;
    std::map<int, Client> clients;
    std::vector<int> present;
    int first = -1; // the first one ever named
    std::string history;

    void Send(const Handover::Words &words)
    {
        for (const Handover::Word &w : words)
            clients[w.to].to_read.push_back({w, host.serial});
    }

    // who hosts once the host is gone
    std::set<int> Hosts()
    {
        std::set<int> hosts;
        for (int c : present)
            if (clients[c].told_anything && clients[c].plan.hosts && clients[c].plan.alt < 0)
                hosts.insert(c);
        // those who first try another host only if it is not one (two waiting for each other both do)
        std::set<int> late;
        for (int c : present)
        {
            const Client &who = clients[c];
            if (who.told_anything && who.plan.hosts && who.plan.alt >= 0 && !hosts.count(who.plan.alt))
                late.insert(c);
        }
        hosts.insert(late.begin(), late.end());
        return hosts;
    }
};
} // namespace

namespace
{
/// Random play.  With `leaving`, players other than the last two also drop out now and then.
void Play(Game &g, std::mt19937 &rng, bool leaving)
{
    auto dice = [&](int n) { return int(rng() % unsigned(n)); };
    const int players = 2 + dice(3);
    for (int n = 1; n <= players; n++)
    {
        g.present.push_back(n);
        g.clients[n];
    }

    for (int step = 3 + dice(40); step > 0; step--)
    {
        const int c = g.present[dice(int(g.present.size()))];
        Client &who = g.clients[c];
        switch (dice(leaving ? 6 : 5))
        {
            case 0: // a change of mind (or of pings, or no answer in time)
                if (dice(3) == 0)
                {
                    if (g.first < 0)
                        g.first = c;
                    g.history += " name" + std::to_string(c);
                    g.Send(g.host.Name(c, g.present));
                }
                break;
            case 1:
            case 2:
                if (!who.to_read.empty())
                {
                    who.plan = who.to_read.front().first;
                    who.told_anything = true;
                    who.answers.push_back(who.to_read.front().second);
                    who.to_read.pop_front();
                    g.history += " read" + std::to_string(c);
                }
                break;
            case 5:
                if (g.present.size() > 2 && dice(4) == 0)
                {
                    g.present.erase(std::find(g.present.begin(), g.present.end(), c));
                    g.history += " leaves" + std::to_string(c);
                    g.Send(g.host.Name(g.present[dice(int(g.present.size()))], g.present));
                }
                break;
            default:
                if (!who.answers.empty())
                {
                    g.history += " heard" + std::to_string(c);
                    g.Send(g.host.Heard(c, who.answers.front(), g.present));
                    who.answers.pop_front();
                }
                break;
        }
    }
}
} // namespace

TEST(Handover, OneTakesOverAndTheOthersFindIt)
{
    for (unsigned seed = 0; seed < 200000; seed++)
    {
        std::mt19937 rng(seed);
        Game g;
        Play(g, rng, false);

        // nothing is promised if the first one named never heard of it
        if (g.first < 0 || !g.clients[g.first].told_anything)
            continue;
        const std::set<int> hosts = g.Hosts();
        ASSERT_EQ(1u, hosts.size()) << "seed " << seed << ":" << g.history;
        for (int c : g.present)
        {
            const Client &who = g.clients[c];
            if (who.told_anything && !hosts.count(c))
                ASSERT_TRUE(hosts.count(who.plan.first) || hosts.count(who.plan.alt))
                    << "player " << c << " never finds the host, seed " << seed << ":" << g.history;
        }
    }
}

TEST(Handover, AChoiceGetsThroughOnceEverybodyAnswers)
{
    for (unsigned seed = 0; seed < 200000; seed++)
    {
        std::mt19937 rng(seed);
        Game g;
        Play(g, rng, seed % 2 != 0);

        for (bool busy = true; busy;)
        {
            busy = false;
            for (int c : g.present)
            {
                Client &who = g.clients[c];
                if (!who.to_read.empty())
                {
                    who.answers.push_back(who.to_read.front().second);
                    who.to_read.pop_front();
                    busy = true;
                }
                else if (!who.answers.empty())
                {
                    g.Send(g.host.Heard(c, who.answers.front(), g.present));
                    who.answers.pop_front();
                    busy = true;
                }
            }
        }
        if (g.host.named >= 0 && Handover::Here(g.present, g.host.named))
            ASSERT_EQ(g.host.named, g.host.heir) << "seed " << seed << ":" << g.history;
    }
}

TEST(Handover, PlayersLeavingNeverMakesTwoHosts)
{
    for (unsigned seed = 0; seed < 200000; seed++)
    {
        std::mt19937 rng(seed);
        Game g;
        Play(g, rng, true);
        ASSERT_LE(g.Hosts().size(), 1u) << "seed " << seed << ":" << g.history;
    }
}

// One who is seconds behind would take everybody back in time when it takes over.
TEST(Successor, OneFarBehindIsPassedOverWhateverThePing)
{
    EXPECT_EQ(3, Choose({{2, 10, true, 0, true}, {3, 200, false, 0, false}}, 2));
}

TEST(Successor, IfAllAreBehindOneOfThemIsStillChosen)
{
    EXPECT_EQ(2, Choose({{2, 10, false, 0, true}, {3, 200, false, 0, true}}, -1));
}
