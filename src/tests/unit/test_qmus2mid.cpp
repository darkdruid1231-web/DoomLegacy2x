/// \file
/// \brief MUS to MIDI options (1x midi_compress, midi_create_program) on D_E1M1 of a Doom WAD.
/// 1x: qmus2mid.c MidiEvent (EN_midi_compress), WriteFirstTrack (EN_create_program, 4 + 22 more
/// bytes in the first track).

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <SDL.h>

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
        return out;
    fseek(f, hdr[2], SEEK_SET);
    for (uint32_t i = 0; i < hdr[1]; i++)
    {
        uint32_t e[2];
        char n[9] = {0};
        fread(e, 4, 2, f);
        fread(n, 1, 8, f);
        if (!strcmp(n, name))
        {
            out.resize(e[1]);
            fseek(f, e[0], SEEK_SET);
            fread(&out[0], 1, e[1], f);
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
    return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 77;
    std::vector<byte> mus = LoadLump(argv[1], "D_E1M1");
    if (mus.empty())
        return 77;

    // defaults of 1x: compress on, create program off
    CHECK(qmus_midi_compress && !qmus_create_program);

    std::vector<byte> a = Convert(mus, true, false);
    std::vector<byte> b = Convert(mus, true, true);
    std::vector<byte> c = Convert(mus, false, false);

    CHECK(!memcmp(&a[0], "MThd", 4));
    // the first track follows the 14 byte header: 17 bytes, or 17 + 4 + 22 with the program
    CHECK(!memcmp(&a[14], "MTrk", 4) && Be32(&a[18]) == 17);
    CHECK(!memcmp(&b[14], "MTrk", 4) && Be32(&b[18]) == 43);
    CHECK(b.size() == a.size() + 26);
    // without compression every event byte is written
    CHECK(c.size() > a.size());
    // the music data itself does not change with the program event
    CHECK(!memcmp(&a[14 + 8 + 17], &b[14 + 8 + 43], a.size() - (14 + 8 + 17)));

    if (failures)
        return 1;
    printf("test_qmus2mid: ok (compressed %zu, uncompressed %zu bytes)\n", a.size(), c.size());
    return 0;
}
