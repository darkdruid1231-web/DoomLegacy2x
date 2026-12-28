/// \file
/// \brief MUS to MIDI options (1x midi_compress, midi_create_program) and a strict SMF walk.
/// 1x: qmus2mid.c MidiEvent (EN_midi_compress), WriteFirstTrack (EN_create_program, 4 + 22 more
/// bytes in the first track). The first music track starts with an empty track-name meta event.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <SDL3/SDL.h>

#include "doomtype.h"
#include "doomdef.h"
#include "qmus2mid.h"

void I_Error(const char *, ...)
{
    printf("I_Error\n");
    exit(1);
}

static int failures = 0;
#define CHECK(cond)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static std::vector<byte> LoadLump(const char *wad, const char *name)
{
    std::vector<byte> out;
    FILE *f = fopen(wad, "rb");
    if (!f)
        return out;
    uint32_t hdr[3];
    if (fread(hdr, 4, 3, f) != 3)
    {
        fclose(f);
        return out;
    }
    fseek(f, hdr[2], SEEK_SET);
    for (uint32_t i = 0; i < hdr[1]; i++)
    {
        uint32_t e[2];
        char n[9] = {0};
        if (fread(e, 4, 2, f) != 2 || fread(n, 1, 8, f) != 8)
            break;
        if (!strcmp(n, name))
        {
            out.resize(e[1]);
            fseek(f, e[0], SEEK_SET);
            if (fread(&out[0], 1, e[1], f) != e[1])
                out.clear();
            break;
        }
    }
    fclose(f);
    return out;
}

static std::vector<byte> Convert(std::vector<byte> &mus, bool compress, bool program)
{
    qmus_midi_compress = compress;
    qmus_create_program = program;
    std::vector<byte> mid(1 << 20);
    Uint32 len = 0;
    int err = qmus2mid(&mus[0], &mid[0], 89, 64, 0, mus.size(), mid.size(), &len);
    CHECK(err == 0);
    mid.resize(len);
    return mid;
}

static uint32_t Be32(const byte *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t Be16(const byte *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

static bool ReadVarLen(const byte *data, size_t len, size_t &pos, uint32_t &value)
{
    value = 0;
    for (int i = 0; i < 4; i++)
    {
        if (pos >= len)
            return false;
        byte b = data[pos++];
        value = (value << 7) | (b & 0x7F);
        if ((b & 0x80) == 0)
            return true;
    }
    return false;
}

static int ChannelDataBytes(byte status)
{
    switch (status & 0xF0)
    {
        case 0xC0:
        case 0xD0:
            return 1;
        case 0x80:
        case 0x90:
        case 0xA0:
        case 0xB0:
        case 0xE0:
            return 2;
        default:
            return -1;
    }
}

// Walk one MTrk payload. Every event needs a valid status or a valid running status.
// The track must end in FF 2F 00, and the walk must consume exactly `len` bytes.
static bool WalkTrack(const byte *data, size_t len, const char *label)
{
    size_t pos = 0;
    int running = -1;
    bool saw_eot = false;

    while (pos < len)
    {
        uint32_t delta = 0;
        if (!ReadVarLen(data, len, pos, delta))
        {
            printf("FAIL %s: truncated delta at %zu\n", label, pos);
            return false;
        }
        if (pos >= len)
        {
            printf("FAIL %s: missing status after delta\n", label);
            return false;
        }

        byte status = data[pos];
        if (status & 0x80)
        {
            pos++;
        }
        else
        {
            if (running < 0)
            {
                printf("FAIL %s: data byte 0x%02X with no running status at %zu\n", label, status,
                       pos);
                return false;
            }
            status = (byte)running;
        }

        if (status == 0xFF)
        {
            running = -1;
            if (pos >= len)
            {
                printf("FAIL %s: truncated meta type\n", label);
                return false;
            }
            byte type = data[pos++];
            uint32_t mlen = 0;
            if (!ReadVarLen(data, len, pos, mlen) || pos + mlen > len)
            {
                printf("FAIL %s: truncated meta length\n", label);
                return false;
            }
            pos += mlen;
            if (type == 0x2F)
            {
                if (mlen != 0)
                {
                    printf("FAIL %s: end-of-track length %u\n", label, mlen);
                    return false;
                }
                saw_eot = true;
                if (pos != len)
                {
                    printf("FAIL %s: %zu bytes after end of track\n", label, len - pos);
                    return false;
                }
                break;
            }
        }
        else if (status == 0xF0 || status == 0xF7)
        {
            running = -1;
            uint32_t slen = 0;
            if (!ReadVarLen(data, len, pos, slen) || pos + slen > len)
            {
                printf("FAIL %s: truncated sysex\n", label);
                return false;
            }
            pos += slen;
        }
        else if (status >= 0x80 && status <= 0xEF)
        {
            int n = ChannelDataBytes(status);
            if (n < 0 || pos + (size_t)n > len)
            {
                printf("FAIL %s: truncated channel event 0x%02X\n", label, status);
                return false;
            }
            for (int i = 0; i < n; i++)
            {
                if (data[pos] & 0x80)
                {
                    printf("FAIL %s: status byte in data for 0x%02X\n", label, status);
                    return false;
                }
                pos++;
            }
            running = status;
        }
        else
        {
            printf("FAIL %s: invalid status 0x%02X\n", label, status);
            return false;
        }
    }

    if (!saw_eot)
    {
        printf("FAIL %s: track does not end in FF 2F 00\n", label);
        return false;
    }
    return true;
}

static bool WalkMidi(const std::vector<byte> &mid, const char *label)
{
    if (mid.size() < 14 || memcmp(&mid[0], "MThd", 4) || Be32(&mid[4]) != 6)
    {
        printf("FAIL %s: bad MThd\n", label);
        return false;
    }
    uint16_t ntrks = Be16(&mid[10]);
    size_t off = 14;
    for (uint16_t t = 0; t < ntrks; t++)
    {
        if (off + 8 > mid.size() || memcmp(&mid[off], "MTrk", 4))
        {
            printf("FAIL %s: missing MTrk %u\n", label, t);
            return false;
        }
        uint32_t tlen = Be32(&mid[off + 4]);
        if (off + 8 + tlen > mid.size())
        {
            printf("FAIL %s: track %u length %u overruns file\n", label, t, tlen);
            return false;
        }
        char tlabel[64];
        snprintf(tlabel, sizeof(tlabel), "%s track %u", label, t);
        if (!WalkTrack(&mid[off + 8], tlen, tlabel))
            return false;
        off += 8 + tlen;
    }
    if (off != mid.size())
    {
        printf("FAIL %s: %zu leftover bytes after %u tracks\n", label, mid.size() - off, ntrks);
        return false;
    }
    return true;
}

static bool CheckTrackName(const std::vector<byte> &mid, const char *label)
{
    // MIDI track 0 is the tempo track. The first music track is MIDI track 1.
    if (mid.size() < 14 + 8)
        return false;
    uint32_t first_len = Be32(&mid[18]);
    size_t music = 14 + 8 + first_len;
    if (music + 8 + 33 > mid.size() || memcmp(&mid[music], "MTrk", 4))
    {
        printf("FAIL %s: missing first music track\n", label);
        return false;
    }
    const byte *payload = &mid[music + 8];
    static const byte magic[4] = {0x00, 0xFF, 0x03, 0x1D};
    if (memcmp(payload, magic, 4))
    {
        printf("FAIL %s: track-name header %02X %02X %02X %02X\n", label, payload[0], payload[1],
               payload[2], payload[3]);
        return false;
    }
    for (int i = 4; i < 33; i++)
    {
        if (payload[i] != 0)
        {
            printf("FAIL %s: track-name byte %d is 0x%02X\n", label, i, payload[i]);
            return false;
        }
    }
    return true;
}

static void CheckConverted(std::vector<byte> &mus, bool compress, bool program, const char *label)
{
    std::vector<byte> mid = Convert(mus, compress, program);
    CHECK(WalkMidi(mid, label));
    CHECK(CheckTrackName(mid, label));
}

// One-channel MUS: program 0, note on, note off, score end. No instruments.
static std::vector<byte> SyntheticMus()
{
    std::vector<byte> mus(16, 0);
    memcpy(&mus[0], "MUS\032", 4);
    mus[4] = 8; // scoreLength
    mus[6] = 16; // scoreStart
    mus[8] = 1; // channels
    const byte score[] = {
        0x40, 0x00, 0x00, // program change, controller 0, program 0
        0x10, 0x3C,       // play note 60
        0x00, 0x3C,       // release note 60
        0x60              // score end
    };
    mus.insert(mus.end(), score, score + sizeof(score));
    mus[4] = (byte)sizeof(score);
    return mus;
}

// Enough note events that the first music track is close to 64 KB, so the MTrk
// length must be written as a 32-bit value.
static std::vector<byte> LargeMus()
{
    const int notes = 8188;
    std::vector<byte> score;
    score.reserve((size_t)notes * 3 + 1);
    score.push_back(0x40);
    score.push_back(0x00);
    score.push_back(0x00);
    for (int i = 0; i < notes; i++)
    {
        score.push_back(0x90); // play note, last=1 so a delay byte follows
        score.push_back(0x3C);
        score.push_back(0x00); // delay 0
        score.push_back(0x80); // release, last=1
        score.push_back(0x3C);
        score.push_back(0x01); // delay 1
    }
    score.push_back(0x60);

    std::vector<byte> mus(16, 0);
    memcpy(&mus[0], "MUS\032", 4);
    uint16_t slen = (uint16_t)score.size();
    mus[4] = (byte)(slen & 0xFF);
    mus[5] = (byte)(slen >> 8);
    mus[6] = 16;
    mus[8] = 1;
    mus.insert(mus.end(), score.begin(), score.end());
    return mus;
}

int main(int argc, char **argv)
{
    CHECK(qmus_midi_compress && !qmus_create_program);

    std::vector<byte> syn = SyntheticMus();
    CheckConverted(syn, true, false, "synthetic compress=1 program=0");
    CheckConverted(syn, true, true, "synthetic compress=1 program=1");
    CheckConverted(syn, false, false, "synthetic compress=0 program=0");
    CheckConverted(syn, false, true, "synthetic compress=0 program=1");

    std::vector<byte> large = LargeMus();
    qmus_midi_compress = false;
    qmus_create_program = false;
    std::vector<byte> bigmid(1 << 20);
    Uint32 biglen = 0;
    int bigerr = qmus2mid(&large[0], &bigmid[0], 89, 64, 0, large.size(), bigmid.size(), &biglen);
    CHECK(bigerr == 0);
    bigmid.resize(biglen);
    CHECK(WalkMidi(bigmid, "large"));
    CHECK(CheckTrackName(bigmid, "large"));
    if (bigmid.size() > 14 + 8)
    {
        uint32_t first_len = Be32(&bigmid[18]);
        size_t music = 14 + 8 + first_len;
        if (music + 8 <= bigmid.size())
        {
            uint32_t music_len = Be32(&bigmid[music + 4]);
            CHECK(music_len > 65535);
            CHECK(music + 8 + music_len <= bigmid.size());
        }
        else
            CHECK(false);
    }

    if (argc >= 2)
    {
        std::vector<byte> mus = LoadLump(argv[1], "D_E1M1");
        // only an IWAD with MUS music: Freedoom's is MIDI already
        if (mus.size() > 4 && !memcmp(&mus[0], "MUS\032", 4))
        {
            std::vector<byte> a = Convert(mus, true, false);
            std::vector<byte> b = Convert(mus, true, true);
            std::vector<byte> c = Convert(mus, false, false);

            CHECK(!memcmp(&a[0], "MThd", 4));
            CHECK(!memcmp(&a[14], "MTrk", 4) && Be32(&a[18]) == 17);
            CHECK(!memcmp(&b[14], "MTrk", 4) && Be32(&b[18]) == 43);
            CHECK(b.size() == a.size() + 26);
            CHECK(c.size() > a.size());
            CHECK(!memcmp(&a[14 + 8 + 17], &b[14 + 8 + 43], a.size() - (14 + 8 + 17)));
            CHECK(WalkMidi(a, "D_E1M1 compress"));
            CHECK(WalkMidi(b, "D_E1M1 program"));
            CHECK(WalkMidi(c, "D_E1M1 uncompressed"));
            CHECK(CheckTrackName(a, "D_E1M1 compress"));
            CHECK(CheckTrackName(b, "D_E1M1 program"));
            CHECK(CheckTrackName(c, "D_E1M1 uncompressed"));
        }
    }

    if (failures)
        return 1;
    printf("test_qmus2mid: ok\n");
    return 0;
}
