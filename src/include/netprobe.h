/// \file
/// \brief Can a player be reached? Asked before they are named as the next host (docs/NETPLAY.md).

#ifndef netprobe_h
#define netprobe_h

#include <stdint.h>
#include <vector>

#include <enet/enet.h>

/// Small datagrams on sockets of their own.  Listen() answers on the port we would host on;
/// Ask() tries someone else's, and Tick() says how that went.
class NetProbe
{
  public:
    struct Result
    {
        int number;   ///< as given to Ask
        bool reached; ///< an answer came
    };

    static const unsigned RETRY_MS = 500; ///< between tries
    static const unsigned TRIES = 8;

    ~NetProbe() { Close(); }

    bool Listen(uint16_t port); ///< false if the port is taken
    void Close();               ///< both sockets, and forget what was asked
    void Ask(int number, uint32_t host, uint16_t port); ///< host in host byte order
    /// Call often, with a millisecond clock: answers others, and returns what has been settled.
    std::vector<Result> Tick(unsigned now);

    bool deaf = false; ///< tests: answer nobody, like a closed router port

  private:
    struct Pending
    {
        int number;
        ENetAddress to;
        uint32_t nonce;
        unsigned sent, tries;
    };
    ENetSocket listener = ENET_SOCKET_NULL;
    ENetSocket asker = ENET_SOCKET_NULL;
    std::vector<Pending> pending;
    uint32_t next_nonce = 0;
};

#endif
