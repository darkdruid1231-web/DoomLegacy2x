// Can SDL_mixer play MIDI with the soundfont the game falls back to?
//
// On Windows that is gm.dls, the instrument file the system comes with: without
// another soundfont it is all the game has for MIDI and MUS music.  Elsewhere the
// test uses an installed General MIDI soundfont, and skips (77) if there is none.
//
// A melodic note and a drum hit are rendered to memory, no audio device needed.
// Usage: test_midi_soundfont [soundfont]

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

#include <stdio.h>
#include <stdlib.h>
#include <vector>

// Ubuntu's FluidSynth sets up libinstpatch once and never takes it down, which the
// sanitizer build reports as leaks.  Only allocations that pass through it are ignored.
extern "C" const char *__lsan_default_suppressions()
{
    return "leak:libinstpatch\n";
}

// Peak level of a second of one note, or -1 if the song could not be played at all.
static int PlayNote(const char *font, unsigned char channel, unsigned char note)
{
    const unsigned char smf[] = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96, // one track, 96 ticks a beat
        'M', 'T', 'r', 'k', 0, 0, 0, 12,
        0x00, static_cast<unsigned char>(0x90 | channel), note, 127, // note on
        0x81, 0x40, static_cast<unsigned char>(0x80 | channel), note, 0, // off after 192 ticks
        0x00, 0xFF, 0x2F, 0x00 // end of track
    };

    const SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 44100};
    MIX_Mixer *mixer = MIX_CreateMixer(&spec);
    if (!mixer)
    {
        printf("no mixer: %s\n", SDL_GetError());
        return -1;
    }

    int peak = -1;
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, MIX_PROP_AUDIO_LOAD_IOSTREAM_POINTER, SDL_IOFromConstMem(smf, sizeof(smf)));
    SDL_SetBooleanProperty(props, MIX_PROP_AUDIO_LOAD_CLOSEIO_BOOLEAN, true);
    SDL_SetPointerProperty(props, MIX_PROP_AUDIO_LOAD_PREFERRED_MIXER_POINTER, mixer);
    // FluidSynth and nothing else, so that another decoder cannot hide its failure
    SDL_SetStringProperty(props, MIX_PROP_AUDIO_DECODER_STRING, "FLUIDSYNTH");
    SDL_SetStringProperty(props, "SDL_mixer.decoder.fluidsynth.soundfont_path", font);
    MIX_Audio *song = MIX_LoadAudioWithProperties(props);
    SDL_DestroyProperties(props);

    MIX_Track *track = MIX_CreateTrack(mixer);
    if (song && track && MIX_SetTrackAudio(track, song) && MIX_PlayTrack(track, 0))
    {
        std::vector<Sint16> buffer(44100 * 2);
        const int bytes = MIX_Generate(mixer, buffer.data(), static_cast<int>(buffer.size() * sizeof(Sint16)));
        peak = 0;
        for (int i = 0; i < bytes / 2; i++)
            peak = SDL_max(peak, abs(static_cast<int>(buffer[i])));
    }
    else
        printf("not played: %s\n", SDL_GetError());

    MIX_DestroyMixer(mixer); // takes the track with it
    if (song)
        MIX_DestroyAudio(song);
    return peak;
}

int main(int argc, char **argv)
{
    const char *font = argc > 1 ? argv[1] : NULL;
#ifdef _WIN32
    if (!font)
        font = "C:\\Windows\\System32\\drivers\\gm.dls";
#else
    static const char *const usual[] = {"/usr/share/sounds/sf2/FluidR3_GM.sf2",
                                        "/usr/share/soundfonts/FluidR3_GM.sf2",
                                        "/usr/share/sounds/sf2/default-GM.sf2",
                                        "/usr/share/soundfonts/default.sf2"};
    for (const char *path : usual)
        if (!font && SDL_GetPathInfo(path, NULL))
            font = path;
    if (!font)
    {
        printf("skip: no soundfont installed\n");
        return 77;
    }
#endif

    if (!SDL_GetPathInfo(font, NULL))
    {
        printf("FAIL: %s does not exist\n", font);
        return 1;
    }
    if (!MIX_Init())
    {
        printf("FAIL: MIX_Init: %s\n", SDL_GetError());
        return 1;
    }

    const int piano = PlayNote(font, 0, 60);
    const int snare = PlayNote(font, 9, 38); // channel 10 holds the drums
    // A file that is no soundfont must not play, or the checks above prove nothing.  (A
    // missing file will not do: on Unix SDL_mixer then looks for one of its own.)
    SDL_SaveFile("not-a-soundfont.sf2", "junk", 4);
    const int junk = PlayNote("not-a-soundfont.sf2", 0, 60);
    SDL_RemovePath("not-a-soundfont.sf2");
    MIX_Quit();

    printf("soundfont %s\npeak: piano %d, snare %d, junk file %d\n", font, piano, snare, junk);
    if (piano < 500 || snare < 500 || junk > 0)
    {
        printf("FAIL\n");
        return 1;
    }
    printf("ok\n");
    return 0;
}
