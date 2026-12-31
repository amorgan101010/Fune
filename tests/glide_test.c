/* SPDX-License-Identifier: MPL-2.0
 * The VOICE page's GLIDE, measured in the sound: a note after another starts in its place in every voice mode, and an octave
 * takes the time the page shows, with no steps to hear. */
#include "kreisel_audio.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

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

/* One slide in Legato, from note a to note b, on Retro with a single sine. Returns the time until the sound is within 0.03
 * semitones of b, in ms. steepest gets the largest change of pitch from one wave to the next, in semitones. */
static double slide(int glide, int a, int b, double *steepest)
{
    enum { DTN = 2, WAVE1 = 4, LVL2 = 7, CUT = 12, SINE_WAVE = 3 };
    KVal *p = app.params[0][K_PAGE_SOUND] + SOUND_SLOT(0);
    float block[2 * K_AUDIO_BLOCK], last = 0;
    double before = -1, pitch = -1;
    setup(K_UID('K', 'A', 'N', 'L'), LEGATO, glide);
    p[DTN] = 0;
    p[WAVE1] = SINE_WAVE;
    p[LVL2] = 0;
    p[CUT] = 127;
    app.params[0][K_PAGE_ENV1][2] = 100;
    k_audio_sync(&audio, &app);
    play(a, 1);
    crossings(SECONDS(0.5), NULL);
    play(b, 1);
    *steepest = 0;
    for (int n = 0; n < SECONDS(30); n += K_AUDIO_BLOCK) {
        k_audio_render(&audio, block, K_AUDIO_BLOCK);
        for (int i = 0; i < K_AUDIO_BLOCK; i++) {
            const float x = block[2 * i];
            if (last < 0 && x >= 0) {
                const double at = n + i - x / (x - last);
                if (before >= 0) {
                    const double now = 69 + 12 * log2(K_AUDIO_FS / (at - before) / 440);
                    if (pitch >= 0 && fabs(now - pitch) > *steepest) *steepest = fabs(now - pitch);
                    pitch = now;
                    if (fabs(now - b) < 0.03) return at * 1000 / K_AUDIO_FS;
                }
                before = at;
            }
            last = x;
        }
    }
    return INFINITY;
}

static void times(void)
{
    static const struct { int glide, from, to; } SLIDES[] = {
        {48, 60, 72}, {64, 60, 72}, {80, 60, 72}, {96, 60, 72}, {104, 60, 72}, {112, 60, 72}, {119, 60, 72}, {120, 60, 72}, {127, 60, 72},
        {96, 72, 60}, {127, 72, 60}, {112, 60, 61}, {127, 60, 61}, {96, 48, 72},
    };
    for (unsigned i = 0; i < sizeof SLIDES / sizeof *SLIDES; i++) {
        const int glide = SLIDES[i].glide, from = SLIDES[i].from, to = SLIDES[i].to;
        const double shown = pow(10000, glide / 127.0), want = shown * abs(to - from) / 12;
        /* How far the pitch moves during the longest wave, that of the lower note. */
        const double wave = 12 / shown * 1000 / (440 * pow(2, ((from < to ? from : to) - 69) / 12.0));
        double steepest;
        const double took = slide(glide, from, to, &steepest);
        printf("GLIDE %d (%.0f ms), note %d to %d: %.0f ms, %.3f semitones at most from wave to wave\n", glide, shown, from, to, took, steepest);
        assert(fabs(took - want) < want * 0.03 + 5);
        /* A slide in steps of 1/16 semitone (0.0625) would jump by more than this. */
        assert(steepest < wave + 0.02);
    }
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
    times();
    puts("VOICE GLIDE: every engine and mode starts in its place, an octave takes the time shown OK");
    return 0;
}
