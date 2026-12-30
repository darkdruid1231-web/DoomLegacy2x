//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by Doom Legacy Team.
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Which sound gives way when all channels are taken.

#include "s_sound.h"
#include <gtest/gtest.h>

static soundchannel_t Playing(int priority, float volume)
{
    soundchannel_t c = soundchannel_t();
    c.priority = priority;
    c.volume = volume;
    return c;
}

TEST(SoundChannels, QuietestOfTheLeastImportantGivesWay)
{
    vector<soundchannel_t> c = {Playing(64, 0.1f), Playing(32, 0.9f), Playing(32, 0.3f), Playing(32, 0.5f)};
    EXPECT_EQ(2, S_ChannelToReplace(c, 64, 0.2f));
    EXPECT_EQ(2, S_ChannelToReplace(c, 32, 0.4f));
}

TEST(SoundChannels, NearSoundReplacesFarOneOfTheSameImportance)
{
    vector<soundchannel_t> c = {Playing(64, 1.0f), Playing(64, 0.1f)};
    EXPECT_EQ(1, S_ChannelToReplace(c, 64, 0.8f));
}

TEST(SoundChannels, NewSoundIsLeftOut)
{
    vector<soundchannel_t> c = {Playing(64, 0.5f), Playing(64, 0.6f)};
    EXPECT_EQ(-1, S_ChannelToReplace(c, 64, 0.5f)); // no louder than any
    EXPECT_EQ(-1, S_ChannelToReplace(c, 32, 1.0f)); // less important than all
    EXPECT_EQ(-1, S_ChannelToReplace(vector<soundchannel_t>(), 64, 1.0f));
}
