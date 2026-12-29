/// \file
/// \brief Netgame tics over an unreliable link (see ticstream.h).

#include "ticstream.h"

namespace ticstream
{

// packet: first tic number (4), count (1), events sent so far (4), then for each tic how many of
// those follow it (1), its length (2) and bytes

void Sender::Push(const Bytes &tic)
{
    tics.push_back(tic);
    head++;
    if (tics.size() > HISTORY)
        tics.pop_front();
}

bool Sender::Gone(uint32_t ack) const
{
    return ack < head - tics.size();
}

bool Sender::Packet(uint32_t ack, const Barriers &events, size_t max_bytes, Bytes &out) const
{
    out.clear();
    if (ack >= head || Gone(ack))
        return false;
    const uint32_t first = ack + 1;
    for (int i = 0; i < 4; i++)
        out.push_back(uint8_t(first >> (8 * i)));
    out.push_back(0); // count
    for (int i = 0; i < 4; i++)
        out.push_back(uint8_t(events.total >> (8 * i)));
    for (size_t i = tics.size() - (head - ack); i < tics.size() && out[4] < 255; i++)
    {
        const Bytes &t = tics[i];
        if (out[4] && out.size() + 3 + t.size() > max_bytes)
            break;
        out.push_back(events.Behind(first + out[4]));
        out.push_back(uint8_t(t.size()));
        out.push_back(uint8_t(t.size() >> 8));
        out.insert(out.end(), t.begin(), t.end());
        out[4]++;
    }
    return true;
}

void Receiver::Start(uint32_t after)
{
    // Tics newer than the start may have overtaken what restarts a running stream (a repair),
    // and have been acknowledged.
    std::map<uint32_t, Tic> later;
    if (active)
        later.insert(tics.upper_bound(after), tics.end());
    Stop();
    active = true;
    applied = after;
    tics.swap(later);
}

void Receiver::Stop()
{
    tics.clear();
    events.clear();
    applied = 0;
    active = paused = false;
}

bool Receiver::Add(const uint8_t *data, size_t size)
{
    if (size < 9)
        return false;
    uint32_t seq = data[0] | (data[1] << 8) | (data[2] << 16) | (uint32_t(data[3]) << 24);
    const uint32_t events = data[5] | (data[6] << 8) | (data[7] << 16) | (uint32_t(data[8]) << 24);
    size_t at = 9;
    std::vector<std::pair<uint32_t, Tic>> read;
    for (int n = data[4]; n > 0; n--, seq++)
    {
        if (at + 3 > size)
            return false;
        const uint32_t behind = data[at++];
        if (behind > events)
            return false;
        const size_t len = data[at] | (size_t(data[at + 1]) << 8);
        at += 2;
        if (at + len > size)
            return false;
        read.push_back(
            std::make_pair(seq, Tic{events - behind, Bytes(data + at, data + at + len)}));
        at += len;
    }
    if (active)
        for (size_t i = 0; i < read.size(); i++)
            if (read[i].first > applied)
                tics.insert(read[i]);
    return true;
}

bool Receiver::Hold(uint32_t after, int type, const Bytes &data)
{
    // one that is due still waits its turn behind others, and goes first if tics wait for it
    if (!active || (!paused && events.empty() && after <= applied && !tics.count(applied + 1)))
        return false;
    events.push_back(Event{after, type, data});
    return true;
}

bool Receiver::Next(Item &out)
{
    if (!active || paused)
        return false;
    if (!events.empty() && events.front().after <= applied)
    {
        out.is_tic = false;
        out.type = events.front().type;
        out.data.swap(events.front().data);
        events.pop_front();
        return true;
    }
    std::map<uint32_t, Tic>::iterator t = tics.find(applied + 1);
    if (t == tics.end() || t->second.needs > arrived)
        return false;
    out.is_tic = true;
    out.type = 0;
    out.data.swap(t->second.data);
    tics.erase(t);
    applied++;
    return true;
}

uint32_t Receiver::Received() const
{
    uint32_t n = applied;
    while (tics.count(n + 1))
        n++;
    return n;
}

} // namespace ticstream
