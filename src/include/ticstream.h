/// \file
/// \brief Netgame tics over an unreliable link.
///
/// The server numbers the tics it sends.  Every packet repeats all those the client has not
/// acknowledged, oldest first, so a lost packet is made good by the next one without waiting for
/// a resend.  Events that change the game (joins, kicks, map changes) still travel reliably, each
/// stamped with the number of the tic it follows, and the receiver puts the two back in order.
/// Tics travel on their own, so one can arrive while an earlier event is being resent: each tic
/// says how many events it comes after, and waits until that many have arrived.

#ifndef ticstream_h
#define ticstream_h 1

#include <stddef.h>
#include <stdint.h>

#include <deque>
#include <map>
#include <vector>

namespace ticstream
{

typedef std::vector<uint8_t> Bytes;

/// Server: the events sent to one client, as far as a tic may have to wait for them.
struct Barriers
{
    enum
    {
        KEPT = 255 ///< what one byte of a packet can say
    };

    /// an event goes out now, to be applied after tic number `head`
    void Add(uint32_t head)
    {
        total++;
        after.push_back(head);
        if (after.size() > KEPT)
            after.pop_front();
    }
    /// how many of the events come after tic number `tic`, or follow it (at most KEPT)
    uint8_t Behind(uint32_t tic) const
    {
        size_t n = 0;
        while (n < after.size() && after[after.size() - 1 - n] >= tic)
            n++;
        return uint8_t(n);
    }

    uint32_t total = 0;
    std::deque<uint32_t> after; ///< of the latest events
};

/// Server: the tics sent lately.
class Sender
{
  public:
    enum
    {
        HISTORY = 4096 ///< about two minutes
    };

    void Push(const Bytes &tic);
    /// number of the last tic pushed, 0 before the first
    uint32_t Head() const
    {
        return head;
    }
    /// The tics after `ack`, oldest first, at most `max_bytes` (but always one), for a client that
    /// has been sent `events`.  False if none.
    bool Packet(uint32_t ack, const Barriers &events, size_t max_bytes, Bytes &out) const;
    /// is the tic after `ack` no longer kept?
    bool Gone(uint32_t ack) const;

  private:
    std::vector<Bytes> tics;
    uint32_t head = 0;
};

struct Item
{
    bool is_tic;
    int type; ///< events: the packet type
    Bytes data;
};

/// Client: puts tics and events in the server's order.
class Receiver
{
  public:
    /// the stream starts after tic number `after`; later tics of a running one are kept
    void Start(uint32_t after);
    void Stop();
    /// keep everything (while a savegame is loading)
    void Pause(bool on)
    {
        paused = on;
    }
    bool Active() const
    {
        return active;
    }
    /// A Sender::Packet.  False if damaged.
    bool Add(const uint8_t *data, size_t size);
    /// An event has arrived, one the server counted in its Barriers.  Call before Hold.
    void Arrived()
    {
        arrived++;
    }
    /// An event that follows tic `after`.  False if it is due now and should just be applied.
    bool Hold(uint32_t after, int type, const Bytes &data);
    /// The next thing to apply.  Without `tics`, only an event that is due before the next tic.
    bool Next(Item &out, bool tics = true);
    /// number of the last tic applied
    uint32_t Applied() const
    {
        return applied;
    }
    /// every tic up to this one has arrived: what to acknowledge
    uint32_t Received() const;

  private:
    struct Event
    {
        uint32_t after;
        int type;
        Bytes data;
    };
    struct Tic
    {
        uint32_t needs; ///< events that must have arrived first
        Bytes data;
    };
    std::map<uint32_t, Tic> tics;
    uint32_t arrived = 0; ///< events, over the whole connection
    std::vector<Event> events;
    uint32_t applied = 0;
    bool active = false;
    bool paused = false;
};

} // namespace ticstream

#endif
