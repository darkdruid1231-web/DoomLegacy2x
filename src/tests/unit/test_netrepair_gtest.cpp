//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by Doom Legacy Team.
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Characterisation tests for network repair, from Doom Legacy 1.48.18
/// (legacy_one/trunk/src/d_clisrv.c): consistency checksum 5615, fault escalation 4771 with
/// the tables at 401-407, repair messages 2436-2720, player descriptors 1905-2330.

#include <gtest/gtest.h>

#include "netrepair.h"

using namespace netrepair;

TEST(NetRepairLevels, ClampAndTables)
{
    EXPECT_EQ(0, ClampLevel(-4));
    EXPECT_EQ(3, ClampLevel(9));
    // consistency_limit_fatal[4] = { 1, 2, 5, 8 }
    EXPECT_EQ(1, FatalLimit(0));
    EXPECT_EQ(2, FatalLimit(1));
    EXPECT_EQ(5, FatalLimit(2));
    EXPECT_EQ(8, FatalLimit(3));
    // consistency_sg_bit[4] = { 0, 0, 0x04, 0x44 }: bit (n-1) set -> n-th fault asks for a savegame
    for (int n = 1; n <= 8; n++)
    {
        EXPECT_FALSE(FaultSuggestsSavegame(0, n));
        EXPECT_FALSE(FaultSuggestsSavegame(1, n));
        EXPECT_EQ(n == 3, FaultSuggestsSavegame(2, n)) << n;
        EXPECT_EQ(n == 3 || n == 7, FaultSuggestsSavegame(3, n)) << n;
    }
    EXPECT_FALSE(FaultSuggestsSavegame(3, 0));
    EXPECT_FALSE(FaultSuggestsSavegame(3, 9));
}

TEST(NetRepairChecksum, SumsPlayerXAndRandomIndex)
{
    EXPECT_EQ(0, Checksum(NULL, 0, 0));
    EXPECT_EQ(77, Checksum(NULL, 0, 77));
    int32_t x[2] = {0x00010005, 0x00000007}; // 16.16: only the low 16 bits matter
    EXPECT_EQ((int16_t)(5 + 7 + 3), Checksum(x, 2, 3));
    // wraps like 1x's int16_t accumulator
    int32_t big[2] = {0x7FFF, 0x0002};
    EXPECT_EQ((int16_t)0x8001, Checksum(big, 2, 0));
    // same world, same checksum; one player moved, different
    int32_t y[2] = {0x00010005, 0x00000008};
    EXPECT_NE(Checksum(x, 2, 3), Checksum(y, 2, 3));
    EXPECT_NE(Checksum(x, 2, 3), Checksum(x, 2, 4));
}

namespace
{
std::vector<Action> Faults(int level, bool sg, int faults)
{
    FaultTracker t;
    std::vector<Action> a;
    for (int i = 0; i < faults; i++)
        a.push_back(t.Fault(level, sg, false));
    return a;
}
} // namespace

TEST(NetRepairEscalation, LevelNoneKicksAtOnce)
{
    std::vector<Action> a = Faults(0, true, 1);
    EXPECT_EQ(ACT_KICK, a[0]);
}

TEST(NetRepairEscalation, LevelMinimal)
{
    std::vector<Action> a = Faults(1, true, 2);
    EXPECT_EQ(ACT_REPAIR_PLAYER, a[0]); // first fault: cheap, own player (4831)
    EXPECT_EQ(ACT_KICK, a[1]);
}

TEST(NetRepairEscalation, LevelMedium)
{
    std::vector<Action> a = Faults(2, true, 5);
    EXPECT_EQ(ACT_REPAIR_PLAYER, a[0]);
    EXPECT_EQ(ACT_REPAIR_ALL, a[1]);      // second fault: all players (4827)
    EXPECT_EQ(ACT_SUGGEST_SAVEGAME, a[2]); // third: savegame (4819)
    EXPECT_EQ(ACT_REPAIR_ALL, a[3]);
    EXPECT_EQ(ACT_KICK, a[4]);
}

TEST(NetRepairEscalation, NoSavegameWhenDownloadIsOff)
{
    std::vector<Action> a = Faults(2, false, 3);
    EXPECT_EQ(ACT_REPAIR_ALL, a[2]); // sv_download_savegame 0: falls through to player repair
}

TEST(NetRepairEscalation, LevelAggressive)
{
    std::vector<Action> a = Faults(3, true, 8);
    Action want[8] = {ACT_REPAIR_PLAYER, ACT_REPAIR_ALL, ACT_SUGGEST_SAVEGAME, ACT_REPAIR_ALL,
                      ACT_REPAIR_ALL, ACT_REPAIR_ALL, ACT_SUGGEST_SAVEGAME, ACT_KICK};
    for (int i = 0; i < 8; i++)
        EXPECT_EQ(want[i], a[i]) << "fault " << i + 1;
}

// The reports a node had already sent when its repair set out say nothing about the repair.
// (A 2x deviation from 1x, which counts them: its client stops sending while it downloads.)
TEST(NetRepairEscalation, AFaultThatComesBackEscalates)
{
    FaultTracker t;
    EXPECT_EQ(ACT_REPAIR_PLAYER, t.Fault(2, true, false));
    for (int i = 0; i < FaultTracker::FORGIVE_AFTER / 2; i++)
        t.Ok();
    EXPECT_EQ(ACT_REPAIR_ALL, t.Fault(2, true, false));
    for (int i = 0; i < FaultTracker::FORGIVE_AFTER - 1; i++)
        t.Ok(); // the run starts over after each fault
    EXPECT_EQ(ACT_SUGGEST_SAVEGAME, t.Fault(2, true, false));
}

TEST(NetRepairEscalation, ReportsDuringARepairAreNotCounted)
{
    FaultTracker t;
    EXPECT_FALSE(t.Repairing(100));
    t.RepairSent(100, 70);
    EXPECT_TRUE(t.Repairing(101));
    EXPECT_TRUE(t.Repairing(169));
    t.Closed();
    EXPECT_FALSE(t.Repairing(101));
}

TEST(NetRepairEscalation, ARepairNeverAnsweredRunsOut)
{
    FaultTracker t;
    t.RepairSent(100, 70);
    EXPECT_FALSE(t.Repairing(170)); // no close: count again, so the node can be kicked
    EXPECT_FALSE(t.Repairing(171));
}

TEST(NetRepairEscalation, GoodTicsForgiveFaults)
{
    FaultTracker t;
    EXPECT_EQ(ACT_REPAIR_PLAYER, t.Fault(2, true, false));
    // 1x lowers the count with every consistent tic (4958).  A repair of the players alone
    // gives a few of those while the worlds still differ, so 2x asks for a run of them.
    for (int i = 1; i < FaultTracker::FORGIVE_AFTER; i++)
        t.Ok();
    EXPECT_EQ(1, t.count);
    t.Ok();
    EXPECT_EQ(0, t.count);
    for (int i = 0; i < FaultTracker::FORGIVE_AFTER; i++)
        t.Ok();
    EXPECT_EQ(0, t.count); // never below zero
    EXPECT_EQ(ACT_REPAIR_PLAYER, t.Fault(2, true, false)); // first again
}

TEST(NetRepairEscalation, IntermissionCountsButDoesNotRepair)
{
    FaultTracker t;
    EXPECT_EQ(ACT_NONE, t.Fault(2, true, true)); // 4776
    EXPECT_EQ(1, t.count);
    EXPECT_EQ(ACT_REPAIR_ALL, t.Fault(2, true, false)); // already the second fault
}

TEST(NetRepairMessages, HeaderRoundTrip)
{
    RepairHeader h;
    h.type = RQ_SUG_SAVEGAME;
    h.gametic = 0x01020304;
    h.p_rand_index = 200;
    uint8_t b[16];
    ASSERT_EQ((size_t)REPAIR_HEADER_SIZE, EncodeRepairHeader(h, b, sizeof(b)));
    RepairHeader r;
    ASSERT_TRUE(DecodeRepairHeader(b, REPAIR_HEADER_SIZE, r));
    EXPECT_EQ(RQ_SUG_SAVEGAME, r.type);
    EXPECT_EQ(0x01020304u, r.gametic);
    EXPECT_EQ(200, r.p_rand_index);
    EXPECT_FALSE(DecodeRepairHeader(b, REPAIR_HEADER_SIZE - 1, r));
    EXPECT_EQ(0u, EncodeRepairHeader(h, b, 3));
}

TEST(NetRepairMessages, ClientAnswersSuggestion)
{
    // d_clisrv.c:2572
    EXPECT_EQ(RQ_REQ_SAVEGAME, ClientOnSuggestion(true, 2));
    EXPECT_EQ(RQ_REQ_SAVEGAME, ClientOnSuggestion(true, 3));
    EXPECT_EQ(RQ_REQ_PLAYER, ClientOnSuggestion(false, 3)); // download_savegame 0
    EXPECT_EQ(RQ_REQ_PLAYER, ClientOnSuggestion(true, 1));  // netrepair < 2
    EXPECT_EQ(RQ_REQ_PLAYER, ClientOnSuggestion(true, 0));
}

TEST(NetRepairMessages, ClientSavegameFailure)
{
    uint8_t st = 0;
    EXPECT_EQ(CL_RESET, ClientOnSavegameFailed(2, &st)); // 2620: below aggressive, give up
    EXPECT_EQ(0, st);
    EXPECT_EQ(CL_RETRY, ClientOnSavegameFailed(3, &st)); // aggressive: one retry
    EXPECT_EQ(3, st);
    EXPECT_EQ(CL_RESET, ClientOnSavegameFailed(3, &st)); // 2622: cl_error_status > 2
    st = 1;
    EXPECT_EQ(CL_RETRY, ClientOnSavegameFailed(3, &st));
}

TEST(NetRepairMessages, ServerAnswersRequests)
{
    // d_clisrv.c:2681-2720
    EXPECT_EQ(SR_SEND_SAVEGAME, ServerOnRequest(RQ_REQ_SAVEGAME, true, 2, true));
    EXPECT_EQ(SR_REJECT_SAVEGAME, ServerOnRequest(RQ_REQ_SAVEGAME, false, 2, true));
    EXPECT_EQ(SR_REJECT_SAVEGAME, ServerOnRequest(RQ_REQ_SAVEGAME, true, 1, true));
    EXPECT_EQ(SR_REJECT_SAVEGAME, ServerOnRequest(RQ_REQ_SAVEGAME, true, 3, false)); // not GS_LEVEL
    EXPECT_EQ(SR_SEND_PLAYER, ServerOnRequest(RQ_REQ_PLAYER, false, 0, false));
    EXPECT_EQ(SR_SEND_ALLPLAYER, ServerOnRequest(RQ_REQ_ALLPLAYER, false, 0, false));
    EXPECT_EQ(SR_CLOSE, ServerOnRequest(RQ_CLOSE_ACK, false, 0, false));
    EXPECT_EQ(SR_IGNORE, ServerOnRequest(RQ_PLAYER, true, 3, true)); // client cannot send these
    EXPECT_EQ(SR_IGNORE, ServerOnRequest(200, true, 3, true));
}

namespace
{
PlayerDesc Desc(int pid, int seed, bool inv)
{
    PlayerDesc d;
    d.pid = pid;
    d.playerstate = seed & 3;
    d.flags = 5;
    d.readyweapon = seed % 9;
    d.pos.angle = 0x40000000u + seed;
    d.pos.x = -seed * 65536 - 3;
    d.pos.y = seed * 77;
    d.pos.z = 0x00100000 + seed;
    d.pos.momx = -1 - seed;
    d.pos.momy = seed;
    d.pos.momz = -65536;
    d.health = 100 + seed;
    d.armor = 50;
    d.weaponowned = 0x1FF ^ seed;
    for (int i = 0; i < 4; i++)
    {
        d.ammo.push_back(10 * i + seed);
        d.maxammo.push_back(200 + i);
    }
    d.armortype = 2;
    if (inv)
    {
        d.inventoryslotnum = 1;
        d.inv_type.push_back(3);
        d.inv_count.push_back(4);
        d.inv_type.push_back(9);
        d.inv_count.push_back(1);
    }
    return d;
}

void ExpectSame(const PlayerDesc &a, const PlayerDesc &b, bool inv)
{
    EXPECT_EQ(a.pid, b.pid);
    EXPECT_EQ(a.playerstate, b.playerstate);
    EXPECT_EQ(a.flags, b.flags);
    EXPECT_EQ(a.readyweapon, b.readyweapon);
    EXPECT_EQ(a.pos.angle, b.pos.angle);
    EXPECT_EQ(a.pos.x, b.pos.x);
    EXPECT_EQ(a.pos.y, b.pos.y);
    EXPECT_EQ(a.pos.z, b.pos.z);
    EXPECT_EQ(a.pos.momx, b.pos.momx);
    EXPECT_EQ(a.pos.momy, b.pos.momy);
    EXPECT_EQ(a.pos.momz, b.pos.momz);
    EXPECT_EQ(a.health, b.health);
    EXPECT_EQ(a.armor, b.armor);
    EXPECT_EQ(a.weaponowned, b.weaponowned);
    EXPECT_EQ(a.ammo, b.ammo);
    EXPECT_EQ(a.maxammo, b.maxammo);
    EXPECT_EQ(a.armortype, b.armortype);
    if (inv)
    {
        EXPECT_EQ(a.inventoryslotnum, b.inventoryslotnum);
        EXPECT_EQ(a.inv_type, b.inv_type);
        EXPECT_EQ(a.inv_count, b.inv_count);
    }
}
} // namespace

TEST(NetRepairDesc, InventoryRules)
{
    EXPECT_TRUE(RepairHasInventory(3, 2));  // d_clisrv.c:2459
    EXPECT_TRUE(RepairHasInventory(2, 3));
    EXPECT_FALSE(RepairHasInventory(1, 3)); // severity < 2
    EXPECT_FALSE(RepairHasInventory(3, 1)); // netrepair < 2
}

TEST(NetRepairDesc, RoundTripWithAndWithoutInventory)
{
    for (int inv = 0; inv < 2; inv++)
    {
        std::vector<PlayerDesc> in;
        in.push_back(Desc(0, 1, inv));
        in.push_back(Desc(3, 2, inv));
        std::vector<std::vector<uint8_t> > pk = EncodeDescs(in, inv, 1000);
        ASSERT_EQ(1u, pk.size());
        EXPECT_EQ(0, pk[0][0] & PDI_MORE);
        EXPECT_EQ(inv != 0, (pk[0][0] & PDI_INVENTORY) != 0);
        EXPECT_EQ(2, pk[0][1]);
        DescReceiver r;
        r.Begin();
        ASSERT_TRUE(r.Add(&pk[0][0], pk[0].size()));
        EXPECT_TRUE(r.Complete());
        ASSERT_EQ(2u, r.players.size());
        ExpectSame(in[0], r.players[0], inv);
        ExpectSame(in[1], r.players[1], inv);
    }
}

TEST(NetRepairDesc, SplitsIntoSequencedPackets)
{
    std::vector<PlayerDesc> in;
    for (int i = 0; i < 6; i++)
        in.push_back(Desc(i, i + 1, true));
    std::vector<std::vector<uint8_t> > pk = EncodeDescs(in, true, 150); // about 2 players each
    ASSERT_GT(pk.size(), 1u);
    DescReceiver r;
    r.Begin();
    for (size_t i = 0; i < pk.size(); i++)
    {
        EXPECT_LE(pk[i].size(), 150u);
        EXPECT_EQ((int)i, pk[i][0] & PDI_SEQ);
        EXPECT_EQ(i + 1 < pk.size(), (pk[i][0] & PDI_MORE) != 0);
        EXPECT_FALSE(r.Complete());
        ASSERT_TRUE(r.Add(&pk[i][0], pk[i].size()));
    }
    EXPECT_TRUE(r.Complete());
    ASSERT_EQ(6u, r.players.size());
    for (int i = 0; i < 6; i++)
        ExpectSame(in[i], r.players[i], true);
}

TEST(NetRepairDesc, OutOfOrderAndHostilePacketsRejected)
{
    std::vector<PlayerDesc> in;
    for (int i = 0; i < 4; i++)
        in.push_back(Desc(i, i, false));
    std::vector<std::vector<uint8_t> > pk = EncodeDescs(in, false, 100);
    ASSERT_GT(pk.size(), 1u);

    DescReceiver r;
    r.Begin();
    EXPECT_FALSE(r.Add(&pk[1][0], pk[1].size())); // second part first
    ASSERT_TRUE(r.Add(&pk[0][0], pk[0].size()));
    EXPECT_FALSE(r.Add(&pk[0][0], pk[0].size())); // repeated

    DescReceiver t;
    t.Begin();
    EXPECT_FALSE(t.Add(&pk[0][0], pk[0].size() - 5)); // truncated entry
    EXPECT_TRUE(t.players.empty());                   // and nothing half-applied

    std::vector<uint8_t> bad = pk[0];
    bad[1] = 200;                                     // claims 200 entries
    DescReceiver u;
    u.Begin();
    EXPECT_FALSE(u.Add(&bad[0], bad.size()));

    uint8_t tiny[1] = {0};
    EXPECT_FALSE(u.Add(tiny, 1));
}

TEST(NetRepairDesc, AmmoCountIsLimited)
{
    std::vector<PlayerDesc> in(1, Desc(0, 1, false));
    std::vector<std::vector<uint8_t> > pk = EncodeDescs(in, false, 1000);
    // find the ammo count byte: after 2 header + 4 + 4 + 24 + 4 + 4 bytes
    pk[0][2 + 4 + 4 + 24 + 2 + 2 + 4] = 250;
    pk[0].resize(pk[0].size() + 2000, 0); // plenty of bytes: only the limit may reject it
    DescReceiver r;
    r.Begin();
    EXPECT_FALSE(r.Add(&pk[0][0], pk[0].size()));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
