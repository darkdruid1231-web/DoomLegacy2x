/// \file
/// \brief Netgame tics over an unreliable link (see ticstream.h).

#include "ticstream.h"

namespace ticstream
{

// packet: first tic number (4), count (1), events sent so far (4), then for each tic how many of
// those follow it (1), its length (2) and its bytes, packed.
//
// Packed: the bytes are XORed with those of the tic before it in the packet (with nothing for the
// first), which leaves mostly zeros, as most players press the same from one tic to the next.  Then
// runs: so many zeros (1), so many other bytes (1), those bytes; until the length is reached.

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

static void Pack(const Bytes &tic, const Bytes &before, Bytes &out)
{
    const size_t size = tic.size();
    const auto differs = [&](size_t i) { return uint8_t(tic[i] ^ (i < before.size() ? before[i] : 0)); };
    size_t i = 0;
    while (i < size)
    {
        size_t zeros = 0;
        while (zeros < 255 && i < size && !differs(i))
        {
            zeros++;
            i++;
        }
        // one zero on its own is cheaper left among the others than ending the run for it
        const size_t first = i;
        while (i - first < 255 && i < size && (differs(i) || (i + 1 < size && differs(i + 1))))
            i++;
        out.push_back(uint8_t(zeros));
        out.push_back(uint8_t(i - first));
        for (size_t k = first; k < i; k++)
            out.push_back(differs(k));
    }
}

/// `tic` has the length wanted.  False if the data do not make it up.
static bool Unpack(const uint8_t *data, size_t size, size_t &at, const Bytes &before, Bytes &tic)
{
    size_t i = 0;
    while (i < tic.size())
    {
        if (at + 2 > size)
            return false;
        const size_t zeros = data[at], others = data[at + 1];
        at += 2;
        if (!(zeros + others) || zeros + others > tic.size() - i || others > size - at)
            return false;
        for (size_t k = 0; k < zeros + others; k++, i++)
            tic[i] = uint8_t((i < before.size() ? before[i] : 0) ^ (k < zeros ? 0 : data[at++]));
    }
    return true;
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
    Bytes before, packed;
    for (size_t i = tics.size() - (head - ack); i < tics.size() && out[4] < 255; i++)
    {
        const Bytes &t = tics[i];
        packed.clear();
        Pack(t, before, packed);
        if (out[4] && out.size() + 3 + packed.size() > max_bytes)
            break;
        out.push_back(events.Behind(first + out[4]));
        out.push_back(uint8_t(t.size()));
        out.push_back(uint8_t(t.size() >> 8));
        out.insert(out.end(), packed.begin(), packed.end());
        out[4]++;
        before = t;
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
        Bytes tic(len);
        if (!Unpack(data, size, at, read.empty() ? Bytes() : read.back().second.data, tic))
            return false;
        read.push_back(std::make_pair(seq, Tic{events - behind, tic}));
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

bool Receiver::Next(Item &out, bool tics_too)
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
    if (!tics_too)
        return false;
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
