/// \file
/// \brief Netgame tics over an unreliable link (see ticstream.h).

#include "ticstream.h"

namespace ticstream
{

// packet: first tic number (4), count (1), then for each tic its length (2) and bytes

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

bool Sender::Packet(uint32_t ack, size_t max_bytes, Bytes &out) const
{
    out.clear();
    if (ack >= head || Gone(ack))
        return false;
    const uint32_t first = ack + 1;
    for (int i = 0; i < 4; i++)
        out.push_back(uint8_t(first >> (8 * i)));
    out.push_back(0); // count
    for (size_t i = tics.size() - (head - ack); i < tics.size() && out[4] < 255; i++)
    {
        const Bytes &t = tics[i];
        if (out[4] && out.size() + 2 + t.size() > max_bytes)
            break;
        out.push_back(uint8_t(t.size()));
        out.push_back(uint8_t(t.size() >> 8));
        out.insert(out.end(), t.begin(), t.end());
        out[4]++;
    }
    return true;
}

void Receiver::Start(uint32_t after)
{
    Stop();
    active = true;
    applied = after;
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
    if (size < 5)
        return false;
    uint32_t seq = data[0] | (data[1] << 8) | (data[2] << 16) | (uint32_t(data[3]) << 24);
    size_t at = 5;
    std::vector<std::pair<uint32_t, Bytes>> read;
    for (int n = data[4]; n > 0; n--, seq++)
    {
        if (at + 2 > size)
            return false;
        const size_t len = data[at] | (size_t(data[at + 1]) << 8);
        at += 2;
        if (at + len > size)
            return false;
        read.push_back(std::make_pair(seq, Bytes(data + at, data + at + len)));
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
    // one that is due still waits its turn behind others
    if (!active || (!paused && events.empty() && after <= applied))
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
    std::map<uint32_t, Bytes>::iterator t = tics.find(applied + 1);
    if (t == tics.end())
        return false;
    out.is_tic = true;
    out.type = 0;
    out.data.swap(t->second);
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
