/* SPDX-License-Identifier: MPL-2.0
 * The VOICE page's GLIDE, measured in the sound: a note after another starts in its place in every voice mode. */
#include "kreisel_audio.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

enum { POLY, MONO, LEGATO, UNISON };
/* Slots on the SOUND page. GLIDE is Retro's, Phase's and Digital's own glide, not the VOICE page's. */
enum { RETRO_GLIDE = 1, PHASE_GLIDE = 1, DIGITAL_GLIDE = 3 };
#define SOUND_SLOT(k) (4 + (k))
#define SECONDS(s) ((int)((s) * K_AUDIO_FS))

static KApp app;
static KAudio audio;

static void setup(uint32_t uid, int mode, int glide)
{
    const int e = k_engine_find(uid);
    assert(e >= 0);
    k_init(&app);
    app.sound[0] = e;
    for (int i = 0; i < k_engine_at(e)->nparams; i++) app.params[0][K_PAGE_SOUND][SOUND_SLOT(i)] = k_engine_at(e)->edit[i].def;
    app.params[0][K_PAGE_VOICE][0] = mode;
    app.params[0][K_PAGE_VOICE][1] = glide;
    k_audio_init(&audio, K_AUDIO_FS);
    k_audio_sync(&audio, &app);
}

/* Renders n samples. Returns how many times the left channel rises through zero. If low is given, it gets the share of the
 * sound's energy below about 100 Hz. */
static int crossings(int n, double *low)
{
    float block[2 * K_AUDIO_BLOCK], last = 0;
    const double k = 1 - exp(-2 * 3.14159265358979 * 100 / K_AUDIO_FS);
    double slow1 = 0, slow = 0, energy = 0, slow_energy = 0;
    int count = 0;
    for (int done = 0; done < n; done += K_AUDIO_BLOCK) {
        k_audio_render(&audio, block, K_AUDIO_BLOCK);
        for (int i = 0; i < K_AUDIO_BLOCK; i++) {
            const float x = block[2 * i];
            if (last < 0 && x >= 0) count++;
            last = x;
            slow1 += k * (x - slow1);
            slow += k * (slow1 - slow);
            energy += (double)x * x;
            slow_energy += slow * slow;
        }
    }
    if (low) *low = slow_energy / energy;
    return count;
}

static void play(int note, int on) { k_audio_note(&audio, 0, note, 100, on); }

/* C5 after C4, 0.3 s in: the pitch it has settled on. */
static int second_note(uint32_t uid, int mode, int glide)
{
    setup(uid, mode, glide);
    play(60, 1);
    crossings(SECONDS(0.3), NULL);
    play(60, 0);
    crossings(SECONDS(1), NULL);
    play(72, 1);
    crossings(SECONDS(0.3), NULL);
    return crossings(SECONDS(0.1), NULL);
}

int main(void)
{
    static const struct { const char *name; uint32_t uid; int glide; } ENGINES[] = {
        {"Retro", K_UID('K', 'A', 'N', 'L'), RETRO_GLIDE},
        {"Phase", K_UID('K', 'P', 'H', 'S'), PHASE_GLIDE},
        {"Digital", K_UID('K', 'F', 'M', '2'), DIGITAL_GLIDE},
        {"Lofi", K_UID('K', 'L', 'O', 'F'), -1},
    };
    for (unsigned e = 0; e < sizeof ENGINES / sizeof *ENGINES; e++) {
        for (int mode = POLY; mode <= UNISON; mode++) {
            const int dry = second_note(ENGINES[e].uid, mode, 0), wet = second_note(ENGINES[e].uid, mode, 64);
            printf("%s, mode %d: %d crossings without glide, %d with\n", ENGINES[e].name, mode, dry, wet);
            assert(wet < dry * 3 / 2);
        }
        if (ENGINES[e].glide >= 0) {
            /* The engine's own glide on a chord. Every voice starts from C4 or above, so next to nothing sounds below 100 Hz.
             * A voice that started far too low would be on its way up there by now. */
            double low;
            setup(ENGINES[e].uid, POLY, 0);
            app.params[0][K_PAGE_SOUND][SOUND_SLOT(ENGINES[e].glide)] = 100;
            k_audio_sync(&audio, &app);
            play(60, 1);
            crossings(SECONDS(0.5), NULL);
            play(60, 0);
            crossings(SECONDS(1), NULL);
            play(60, 1);
            play(64, 1);
            play(67, 1);
            crossings(SECONDS(0.6), NULL);
            crossings(SECONDS(0.3), &low);
            printf("%s, its own glide on a chord: %.1f %% of the sound is below 100 Hz\n", ENGINES[e].name, low * 100);
            assert(low < 0.1);
        }
    }
    puts("VOICE GLIDE: every engine and mode starts in its place OK");
    return 0;
}
