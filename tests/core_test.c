/* SPDX-License-Identifier: GPL-3.0-only */
/* Host tests for the core (core/xchord.c) and the app (core/xc_app.c):
 *   cc -std=c99 -Wall -Wextra -O1 -Icore core/xchord.c core/xc_app.c tests/core_test.c -o build/core_test
 *   build/core_test             (tests/run_tests.sh does this) */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include "xchord.h"
#include "xc_app.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

/* every MIDI message sent, as text */
static char out[8192];
static uint32_t nout;
static void cap(void *ctx, uint32_t st, uint32_t d1, uint32_t d2)
{
    (void)ctx;
    nout++;
    snprintf(out + strlen(out), sizeof out - strlen(out), "%02X %d %d,", st, d1, d2);
}
static void clr(void) { out[0] = 0; nout = 0; }

/* the notes on now (note-on minus note-off over a run), from the capture */
static int on_now[128];
static void track(void *ctx, uint32_t st, uint32_t d1, uint32_t d2)
{
    cap(ctx, st, d1, d2);
    if ((st & 0xF0) == 0x90 && d2) on_now[d1]++;
    else if ((st & 0xF0) == 0x80 || ((st & 0xF0) == 0x90 && !d2)) on_now[d1]--;
    else if ((st & 0xF0) == 0xB0 && d1 == 123) memset(on_now, 0, sizeof on_now);
}
static int count_on(void) { int i, n = 0; for (i = 0; i < 128; i++) n += on_now[i] != 0; return n; }

static const char *chord_name(xc_t *x, uint32_t k)
{
    static xc_chord_t c;
    if (xc_key_chord(x, k, &c))
        return "(none)";
    return c.name;
}

/* key numbers */
enum { F3, Fs3, G3, Gs3, A3, As3, B3, C4, Cs4, D4, Ds4, E4, F4, Fs4, G4, Gs4, A4, As4, B4, C5, Cs5, D5, Ds5,
       E5, F5, Fs5, G5 };

static void test_names(void)
{
    static const char *const EXP[7][XC_NCPLX] = {
        {"C", "C6", "Cmaj7", "Cmaj9", "Cmaj11", "Cadd11"},
        {"Dm", "Dm6", "Dm7", "Dm9", "Dm11", "Dmadd11"},
        {"Em", "Emb6", "Em7", "Em7b9", "Em11b9", "Emadd11"},
        {"F", "F6", "Fmaj7", "Fmaj9", "Fmaj9#11", "Fadd#11"},
        {"G", "G6", "G7", "G9", "G11", "Gadd11"},
        {"Am", "Amb6", "Am7", "Am9", "Am11", "Amadd11"},
        {"Bdim", "Bdimb6", "Bm7b5", "Bm7b5b9", "Bm11b5b9", "Bdimadd11"}};
    static const uint32_t DEG_KEY[7] = {C4, D4, E4, F4, G4, A4, B4};
    xc_t x;
    uint32_t d, c;
    xc_init(&x, cap, 0);
    for (d = 0; d < 7; d++)
        for (c = 0; c < XC_NCPLX; c++) {
            x.s.sk[DEG_KEY[d]].cplx = (uint8_t)c;
            CHECK(!strcmp(chord_name(&x, DEG_KEY[d]), EXP[d][c]), "C major degree %u cplx %u: %s, want %s", d + 1, c,
                  chord_name(&x, DEG_KEY[d]), EXP[d][c]);
        }
    /* sus, other scales */
    xc_init(&x, cap, 0);
    x.s.sk[C4].sus = XC_SUS4;
    CHECK(!strcmp(chord_name(&x, C4), "Csus4"), "Csus4: %s", chord_name(&x, C4));
    x.s.sk[C4].sus = XC_SUS2;
    x.s.sk[C4].cplx = XC_SEVEN;
    CHECK(!strcmp(chord_name(&x, C4), "Cmaj7sus2"), "Cmaj7sus2: %s", chord_name(&x, C4));
    x.s.sk[G4].sus = XC_SUS4;
    x.s.sk[G4].cplx = XC_SEVEN;
    CHECK(!strcmp(chord_name(&x, G4), "G7sus4"), "G7sus4: %s", chord_name(&x, G4));
    xc_set_scale(&x, 7);                              /* harmonic minor, A */
    xc_set_root(&x, 9);
    x.s.sk[E4].cplx = XC_SEVEN;
    x.s.sk[E4].sus = 0;
    CHECK(!strcmp(chord_name(&x, E4), "E7"), "A harmonic minor V7: %s", chord_name(&x, E4));
    x.s.sk[A3].cplx = XC_SEVEN;
    CHECK(!strcmp(chord_name(&x, A3), "AmMaj7"), "A harmonic minor i7: %s", chord_name(&x, A3));
    x.s.sk[C4].cplx = XC_SEVEN;
    x.s.sk[C4].sus = 0;
    CHECK(!strcmp(chord_name(&x, C4), "Cmaj7#5"), "A harmonic minor III7: %s", chord_name(&x, C4));
    x.s.sk[Gs4].cplx = XC_SEVEN;
    CHECK(!strcmp(chord_name(&x, Gs4), "G#dim7"), "A harmonic minor vii7: %s", chord_name(&x, Gs4));
}

/* every scale, every key, every complexity / inversion / octave: notes in the scale's chord scale, low to
 * high, the inversion's lowest note the right chord tone, the octave 12 apart */
static void test_spelling(void)
{
    xc_t x;
    uint32_t sc, k, c, inv, sus, root, total = 0;
    int o;
    xc_init(&x, cap, 0);
    for (sc = 0; sc < xc_nscales(); sc++)
        for (root = 0; root < 12; root += 5) {
            xc_set_scale(&x, sc);
            xc_set_root(&x, root);
            for (k = 0; k < XC_NKEYS; k++) {
                xc_chord_t base, cc;
                x.s.sk[k].cplx = 0; x.s.sk[k].inv = 0; x.s.sk[k].oct = 0; x.s.sk[k].sus = 0;
                if (xc_key_chord(&x, k, &base))
                    continue;
                CHECK(base.note[0] == XC_KEY_BASE + k, "scale %u key %u: root %u", sc, k, base.note[0]);
                for (c = 0; c < XC_NCPLX; c++)
                    for (sus = 0; sus < XC_NSUS; sus++)
                        for (inv = 0; inv < 4; inv++)
                            for (o = -2; o <= 2; o++) {
                                xc_chord_t r;
                                uint32_t i, n;
                                x.s.sk[k].cplx = (uint8_t)c; x.s.sk[k].sus = (uint8_t)sus;
                                x.s.sk[k].inv = 0; x.s.sk[k].oct = 0;
                                xc_key_chord(&x, k, &r);
                                n = r.n;
                                x.s.sk[k].inv = (uint8_t)inv; x.s.sk[k].oct = (int8_t)o;
                                xc_key_chord(&x, k, &cc);
                                total++;
                                CHECK(cc.n == n, "scale %u key %u c %u inv %u: %u notes, want %u", sc, k, c, inv, cc.n, n);
                                for (i = 1; i < cc.n; i++)
                                    CHECK(cc.note[i] > cc.note[i - 1], "scale %u key %u c %u: not low to high", sc, k, c);
                                {   /* the inversion's bass: chord tone min(inv, n-1) of the root position */
                                    uint32_t want = r.note[inv < n ? inv : n - 1] % 12, got = (cc.note[0] + 1200 - 12 * 100) % 12;
                                    CHECK(got == want, "scale %u key %u c %u inv %u: bass %u, want %u", sc, k, c, inv, got, want);
                                }
                                if (inv == 0)
                                    for (i = 0; i < cc.n; i++)
                                        CHECK(cc.note[i] == r.note[i] + 12 * o, "octave %d", o);
                                if (inv == 0 && o == 0 && sus == 0 && c == XC_NINE) {
                                    /* a 9th chord: 5 notes from the root, a third, a fifth, a seventh, a ninth */
                                    CHECK(n == 5 && r.note[4] - r.note[0] >= 13 && r.note[4] - r.note[0] <= 15 &&
                                          r.note[1] - r.note[0] >= 2 && r.note[1] - r.note[0] <= 5,
                                          "scale %u key %u: a 9th", sc, k);
                                }
                            }
                x.s.sk[k].cplx = 0; x.s.sk[k].inv = 0; x.s.sk[k].oct = 0; x.s.sk[k].sus = 0;
            }
        }
    CHECK(total > 10000, "%u chords checked", total);
    printf("  spelling: %u chords (16 scales x 3 roots x lit keys x 6 x 3 sus x 4 inv x 5 oct)\n", total);
}

static void test_gating(void)
{
    xc_t x;
    xc_init(&x, cap, 0);
    clr();
    xc_key(&x, Cs4, 1, 100, 0);
    xc_key(&x, Cs4, 0, 0, 10);
    CHECK(nout == 0, "C major: C#4 sends nothing (%s)", out);
    CHECK(xc_led(&x, Cs4) == XC_LED_OFF && xc_led(&x, F3) == XC_LED_SCALE && xc_led(&x, C4) == XC_LED_BRIGHT &&
          xc_led(&x, C5) == XC_LED_BRIGHT, "LEDs: out dark, in the scale's level, root bright");
    clr();
    xc_key(&x, C4, 1, 90, 0);
    CHECK(!strcmp(out, "90 60 90,90 64 90,90 67 90,"), "C4: C major triad on ch1 (%s)", out);
    CHECK(xc_led(&x, C4) == XC_LED_BRIGHT && xc_led(&x, D4) == XC_LED_SCALE, "held key bright");
    clr();
    xc_key(&x, C4, 0, 0, 5);
    CHECK(!strcmp(out, "80 60 0,80 64 0,80 67 0,"), "release: off (%s)", out);
    /* pentatonic: F not lit; D plays D minor (from the major scale) */
    xc_set_scale(&x, 13);
    CHECK(!xc_playable(&x, F4) && xc_playable(&x, D4) && xc_led(&x, F4) == 0, "major penta: no F");
    CHECK(!strcmp(chord_name(&x, D4), "Dm"), "major penta D: %s", chord_name(&x, D4));
    /* blues on A: the b5 (D#) a diminished chord */
    xc_set_scale(&x, 15);
    xc_set_root(&x, 9);
    CHECK(xc_playable(&x, Ds4) && !strcmp(chord_name(&x, Ds4), "D#dim"), "A blues b5: %s", chord_name(&x, Ds4));
    x.s.sk[Ds4].cplx = XC_SEVEN;
    CHECK(!strcmp(chord_name(&x, Ds4), "D#dim7"), "A blues b5 7: %s", chord_name(&x, Ds4));
    CHECK(!strcmp(chord_name(&x, C4), "C"), "A blues C (natural minor III): %s", chord_name(&x, C4));
    CHECK(!xc_playable(&x, B3) && !xc_playable(&x, Fs4), "A blues: no B, no F#");
}

static void test_channel_velocity(void)
{
    xc_t x;
    xc_init(&x, cap, 0);
    xc_set_chan(&x, 4);
    clr();
    xc_key(&x, G4, 1, 0, 0);
    CHECK(!strcmp(out, "94 67 100,94 71 100,94 74 100,"), "ch5, KEYS, a key without velocity: the fixed 100 (%s)", out);
    xc_key(&x, G4, 0, 0, 1);
    clr();
    xc_key(&x, G4, 1, 37, 2);
    CHECK(x.s.vmode == XC_VEL_KEYS && !strcmp(out, "94 67 37,94 71 37,94 74 37,"), "KEYS: the key's own 37 (%s)", out);
    xc_key(&x, G4, 0, 0, 3);
    xc_set_vel(&x, 64);
    xc_set_vmode(&x, XC_VEL_FIXED);
    clr();
    xc_key(&x, G4, 1, 127, 4);
    CHECK(!strcmp(out, "94 67 64,94 71 64,94 74 64,"), "FIXED 64 (%s)", out);
    clr();
    xc_set_chan(&x, 0);                               /* a channel change: off on the old channel */
    CHECK(strstr(out, "84 67 0") && strstr(out, "B4 123 0"), "channel change ends notes on ch5 (%s)", out);
    xc_key(&x, G4, 0, 0, 5);
    xc_set_vel(&x, 0);
    CHECK(x.s.vel == 1, "fixed velocity at least 1");
    xc_set_vel(&x, 500);
    CHECK(x.s.vel == 127, "fixed velocity at most 127");
    {   /* RANDOM: every press within min..max, both ends reached; the range kept 1..127, min <= max */
        uint32_t i, lo = 999, hi = 0, inside = 1, sum = 0;
        xc_set_vmode(&x, XC_VEL_RANDOM);
        xc_set_vrange(&x, 30, 40);
        for (i = 0; i < 2000; i++) {
            uint32_t v = xc_velocity(&x, 127);
            inside &= v >= 30 && v <= 40;
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
            sum += v;
        }
        CHECK(inside && lo == 30 && hi == 40 && sum / 2000 >= 33 && sum / 2000 <= 37,
              "RANDOM 30..40: %u..%u, mean %u", lo, hi, sum / 2000);
        xc_set_vrange(&x, 90, 20);
        CHECK(x.s.vlo == 90 && x.s.vhi == 90, "min above max: max follows (%u..%u)", x.s.vlo, x.s.vhi);
        xc_set_vrange(&x, 0, 300);
        CHECK(x.s.vlo == 1 && x.s.vhi == 127, "range clamped 1..127 (%u..%u)", x.s.vlo, x.s.vhi);
        for (i = 0, inside = 1, lo = 999, hi = 0; i < 20000; i++) {
            uint32_t v = xc_velocity(&x, 0);
            inside &= v >= 1 && v <= 127;
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
        CHECK(inside && lo == 1 && hi == 127, "RANDOM 1..127: %u..%u", lo, hi);
        xc_set_vrange(&x, 77, 77);
        clr();
        xc_key(&x, G4, 1, 10, 6);
        CHECK(!strcmp(out, "90 67 77,90 71 77,90 74 77,"), "RANDOM 77..77 played: 77 (%s)", out);
        xc_key(&x, G4, 0, 0, 7);
    }
    {   /* the settings keep the velocity; 0.1's record (version 1) loads, its vel 0 = KEYS, else FIXED */
        xc_t y;
        xc_settings_t s = x.s;
        xc_init(&y, cap, 0);
        CHECK(xc_load(&y, &s, sizeof s) == 0 && y.s.vmode == XC_VEL_RANDOM && y.s.vlo == 77 && y.s.vhi == 77,
              "version 2 loads");
        s.version = 1;
        s.size = XC_SETTINGS_V1;
        s.vel = 0;
        s.sk[D4].cplx = XC_NINE;
        CHECK(xc_load(&y, &s, XC_SETTINGS_V1) == 1 && y.s.vmode == XC_VEL_KEYS && y.s.vel == 100 &&
              y.s.light == 3 && y.s.vlo == 64 && y.s.vhi == 110 && y.s.sk[D4].cplx == XC_NINE,
              "0.1's record: KEYS, 0.2's defaults for the rest, its chords kept");
        s.vel = 50;
        CHECK(xc_load(&y, &s, XC_SETTINGS_V1) == 1 && y.s.vmode == XC_VEL_FIXED && y.s.vel == 50, "0.1's fixed 50");
        CHECK(xc_load(&y, &s, sizeof s) < 0 && xc_load(&y, &s, XC_SETTINGS_V1 - 4) < 0, "wrong sizes refused");
    }
}

/* scale degrees: the owner's examples, every scale's degrees against the white-key mode's (degree d there is
 * white key F3 + d), the case from the triad's own third and fifth */
static void test_degrees(void)
{
    static const char *const ROMAN[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
    xc_t x;
    xc_chord_t c;
    uint32_t sc, root, d, k, n = 0;
    xc_init(&x, cap, 0);
    xc_set_scale(&x, 1);                              /* D minor */
    xc_set_root(&x, 2);
    x.s.sk[D4].cplx = XC_SEVEN;
    xc_key_chord(&x, D4, &c);
    CHECK(!strcmp(c.label, "Dm7 (i)"), "D minor: %s", c.label);
    xc_key_chord(&x, G4, &c);
    CHECK(!strcmp(c.label, "Gm (iv)"), "D minor: %s", c.label);
    xc_key_chord(&x, E4, &c);
    CHECK(!strcmp(c.label, "Edim (ii" XC_DEG_DIM ")"), "D minor: %s", c.label);
    xc_key_chord(&x, F4, &c);
    CHECK(!strcmp(c.label, "F (III)") && !strcmp(c.deg, "III"), "D minor: %s", c.label);
    xc_key_chord(&x, As4, &c);
    CHECK(!strcmp(c.label, "A# (VI)"), "D minor: %s", c.label);
    xc_set_scale(&x, 7);                              /* A harmonic minor: III+ and V */
    xc_set_root(&x, 9);
    xc_key_chord(&x, C4, &c);
    CHECK(!strcmp(c.label, "Caug (III+)"), "A harmonic minor: %s", c.label);
    xc_key_chord(&x, E4, &c);
    CHECK(!strcmp(c.label, "E (V)"), "A harmonic minor: %s", c.label);
    xc_set_scale(&x, 15);                             /* A blues: the b5 */
    xc_key_chord(&x, Ds4, &c);
    CHECK(!strcmp(c.label, "D#dim (bv" XC_DEG_DIM ")"), "A blues b5: %s", c.label);
    xc_set_mode(&x, XC_MODE_NOTES);
    xc_key_chord(&x, Ds4, &c);
    CHECK(!strcmp(c.label, "D# (b5)"), "A blues, notes: %s", c.label);
    xc_set_scale(&x, 1);
    xc_set_root(&x, 2);
    xc_key_chord(&x, F4, &c);
    CHECK(!strcmp(c.label, "F (3)") && !strcmp(c.deg, "3"), "D minor, notes: %s", c.label);
    xc_key_chord(&x, D4, &c);
    CHECK(!strcmp(c.label, "D (1)"), "D minor, notes: %s", c.label);
    xc_set_mode(&x, XC_MODE_WHITE);
    xc_key_chord(&x, A3, &c);                         /* D minor's iii on the white keys (F3 = i): F */
    CHECK(!strcmp(c.label, "F (III)"), "white keys, D minor A3: %s", c.label);
    xc_key_chord(&x, B3, &c);
    CHECK(!strcmp(c.label, "Gm (iv)"), "white keys, D minor B3: %s", c.label);
    xc_key_chord(&x, F3, &c);
    CHECK(!strcmp(c.label, "Dm (i)") && c.note[0] == 62, "white keys, D minor F3: %s at %u", c.label, c.note[0]);
    for (sc = 0; sc < xc_nscales(); sc++)
        for (root = 0; root < 12; root++) {
            xc_init(&x, cap, 0);
            xc_set_scale(&x, sc);
            xc_set_root(&x, root);
            for (k = 0; k < XC_NKEYS; k++) {          /* every lit key: a numeral, cased by its triad */
                xc_chord_t t;
                const char *r;
                int third, fifth, up, i, num = -1;
                if (xc_key_chord(&x, k, &t))
                    continue;
                third = t.note[1] - t.note[0];
                fifth = t.note[2] - t.note[0];
                up = third >= 4;
                r = t.deg + (t.deg[0] == 'b');
                for (i = 6; i >= 0 && num < 0; i--) {  /* (longest first: VII before VI before V) */
                    size_t L = strlen(ROMAN[i]), j;
                    int ok = strncasecmp(r, ROMAN[i], L) == 0;
                    for (j = 0; ok && j < L; j++)
                        ok = up ? (r[j] == 'I' || r[j] == 'V') : (r[j] == 'i' || r[j] == 'v');
                    if (ok)
                        num = i, r += L;
                }
                CHECK(num >= 0, "scale %u root %u key %u: degree %s", sc, root, k, t.deg);
                CHECK(!strcmp(r, !up && fifth < 7 ? XC_DEG_DIM : up && fifth > 7 ? "+" : ""),
                      "scale %u root %u key %u: %s (third %d, fifth %d)", sc, root, k, t.deg, third, fifth);
                CHECK(strlen(t.label) == strlen(t.name) + strlen(t.deg) + 3, "label %s", t.label);
                n++;
            }
            for (d = 0; d < 7; d++) {                 /* the same degree as on the white keys */
                xc_chord_t w, s;
                static const uint32_t WK[7] = {F3, G3, A3, B3, C4, D4, E4};
                int pk;
                xc_set_mode(&x, XC_MODE_WHITE);
                xc_key_chord(&x, WK[d], &w);
                xc_set_mode(&x, XC_MODE_SCALE);
                pk = (int)w.note[0] - XC_KEY_BASE;
                while (pk >= XC_NKEYS) pk -= 12;
                while (pk < 0) pk += 12;
                if (xc_key_chord(&x, (uint32_t)pk, &s))
                    continue;                         /* (a pentatonic's missing degree) */
                CHECK(!strcmp(w.deg, s.deg) && !strcmp(w.name, s.name), "scale %u root %u degree %u: white %s, scale %s",
                      sc, root, d + 1, w.label, s.label);
                CHECK(strncasecmp(w.deg, ROMAN[d], strlen(ROMAN[d])) == 0, "white degree %u: %s", d + 1, w.deg);
            }
        }
    printf("  degrees: %u keys (16 scales x 12 roots)\n", n);
}

/* NOTES mode: the scale lit, one note a key (its own, plus the global octave), keys outside silent, no
 * modifiers, no per-key chords */
static void test_notes(void)
{
    xc_t x;
    xc_init(&x, track, 0);
    memset(on_now, 0, sizeof on_now);
    xc_set_mode(&x, XC_MODE_NOTES);
    x.s.sk[C4].cplx = XC_NINE;                        /* (SCALE mode's: not used here) */
    x.s.sk[C4].oct = 1;
    clr();
    xc_key(&x, C4, 1, 90, 0);
    CHECK(!strcmp(out, "90 60 90,"), "C4: C4 alone (%s)", out);
    clr();
    xc_key(&x, C4, 0, 0, 1);
    CHECK(!strcmp(out, "80 60 0,"), "C4 off (%s)", out);
    clr();
    xc_key(&x, Cs4, 1, 90, 2);                        /* outside C major: nothing (no modifier either) */
    xc_key(&x, Cs4, 0, 0, 3);
    xc_key(&x, Fs5, 1, 90, 4);
    xc_key(&x, Fs5, 0, 0, 5);
    CHECK(nout == 0 && !x.armed, "C#4, F#5: silent, nothing armed (%s)", out);
    CHECK(xc_led(&x, Cs4) == XC_LED_OFF && xc_led(&x, D4) == XC_LED_SCALE && xc_led(&x, C4) == XC_LED_BRIGHT,
          "NOTES: lit as SCALE");
    xc_set_goct(&x, -1);
    clr();
    xc_key(&x, E4, 1, 90, 6);
    xc_key(&x, G4, 1, 90, 6);
    CHECK(!strcmp(out, "90 52 90,90 55 90,") && count_on() == 2, "global octave -1: E3, G3 (%s)", out);
    xc_key(&x, E4, 0, 0, 7);
    xc_key(&x, G4, 0, 0, 7);
    CHECK(count_on() == 0 && xc_keyset(&x, C4) == 0, "all off; no per-key settings in NOTES");
    xc_select(&x, D4);
    xc_edit(&x, XE_CPLX, 2);
    CHECK(x.s.sk[D4].cplx == XC_TRIAD, "knobs edit nothing in NOTES");
    xc_set_scale(&x, 1);                              /* D minor: A# is in it, and plays (not a modifier) */
    xc_set_root(&x, 2);
    xc_set_goct(&x, 0);
    clr();
    xc_key(&x, As4, 1, 90, 8);
    CHECK(!strcmp(out, "90 70 90,"), "D minor, A#4: its note (%s)", out);
    xc_key(&x, As4, 0, 0, 9);
    xc_set_hold(&x, 1);                               /* HOLD as in SCALE */
    xc_key(&x, D4, 1, 90, 10);
    xc_key(&x, D4, 0, 0, 11);
    CHECK(count_on() == 1, "HOLD keeps a note");
    xc_key(&x, F4, 1, 90, 12);
    CHECK(count_on() == 1 && on_now[65], "HOLD: the next replaces it");
}

static void test_shared_notes(void)
{
    xc_t x;
    xc_init(&x, track, 0);
    memset(on_now, 0, sizeof on_now);
    clr();
    xc_key(&x, C4, 1, 100, 0);                        /* C E G */
    xc_key(&x, E4, 1, 100, 0);                        /* E G B: E, G already on */
    CHECK(count_on() == 4 && nout == 4, "C + Em: 4 notes, 4 messages (%s)", out);
    clr();
    xc_key(&x, C4, 0, 0, 1);
    CHECK(!strcmp(out, "80 60 0,"), "C let go: only C ends (%s)", out);
    xc_key(&x, E4, 0, 0, 2);
    CHECK(count_on() == 0, "all off");
}

static void test_hold(void)
{
    xc_t x;
    xc_init(&x, track, 0);
    memset(on_now, 0, sizeof on_now);
    xc_set_hold(&x, 1);
    xc_key(&x, C4, 1, 100, 0);
    xc_key(&x, C4, 0, 0, 10);
    CHECK(count_on() == 3 && (x.sounding >> C4 & 1), "HOLD: C stays after the key is let go");
    clr();
    xc_key(&x, F4, 1, 100, 20);
    CHECK(count_on() == 3 && !(x.sounding >> C4 & 1) && (x.sounding >> F4 & 1) && strstr(out, "80 60 0"),
          "HOLD: a new chord alone replaces it (%s)", out);
    xc_key(&x, G4, 1, 100, 30);                       /* with F still held: both */
    CHECK((x.sounding >> F4 & 1) && (x.sounding >> G4 & 1), "HOLD: pressed together, both stay");
    xc_key(&x, F4, 0, 0, 40);
    xc_key(&x, G4, 0, 0, 40);
    CHECK((x.sounding >> F4 & 1) && (x.sounding >> G4 & 1), "HOLD: both kept");
    xc_set_hold(&x, 0);
    CHECK(count_on() == 0 && !x.sounding, "HOLD off: the kept chords end");
    xc_set_hold(&x, 1);
    xc_key(&x, A4, 1, 100, 50);
    xc_key(&x, A4, 0, 0, 60);
    clr();
    xc_set_scale(&x, 1);
    CHECK(count_on() == 0 && strstr(out, "B0 123 0"), "scale change: all notes off (%s)", out);
    xc_key(&x, A4, 1, 100, 70);
    clr();
    xc_set_mode(&x, XC_MODE_WHITE);
    CHECK(count_on() == 0 && strstr(out, "B0 123 0"), "mode change: all notes off (%s)", out);
    clr();
    xc_set_root(&x, 2);
    CHECK(strstr(out, "B0 123 0") != 0, "root change: all notes off");
}

static void test_strum(void)
{
    xc_t x;
    xc_init(&x, cap, 0);
    xc_set_strum(&x, 20, XC_UP);
    clr();
    xc_key(&x, C4, 1, 100, 1000);
    CHECK(!strcmp(out, "90 60 100,"), "strum: the first note at once (%s)", out);
    xc_poll(&x, 1019);
    CHECK(nout == 1, "strum: nothing before 20 ms");
    xc_poll(&x, 1020);
    CHECK(!strcmp(out, "90 60 100,90 64 100,"), "strum: the second at 20 ms (%s)", out);
    clr();
    xc_key(&x, C4, 0, 0, 1030);                      /* let go before the third: it never sounds */
    xc_poll(&x, 1100);
    CHECK(!strcmp(out, "80 60 0,80 64 0,"), "strum: let go early, the rest dropped (%s)", out);
    xc_set_strum(&x, 10, XC_DOWN);
    clr();
    xc_key(&x, C4, 1, 100, 2000);
    xc_poll(&x, 2010);
    xc_poll(&x, 2020);
    CHECK(!strcmp(out, "90 67 100,90 64 100,90 60 100,"), "strum down (%s)", out);
}

static void test_white(void)
{
    xc_t x;
    xc_chord_t c;
    xc_init(&x, track, 0);
    memset(on_now, 0, sizeof on_now);
    xc_set_mode(&x, XC_MODE_WHITE);
    /* owner's map (0.2): F3 = I, G3 = ii, ..., E4 = vii, F4 = I an octave up, F5 two, G5 = ii two up; F3's
     * chord where 0.1's C4 = I was (C major: C4) */
    {
        static const char *const W[XC_NWHITE] = {"C", "Dm", "Em", "F", "G", "Am", "Bdim", "C", "Dm", "Em", "F", "G",
                                                 "Am", "Bdim", "C", "Dm"};
        static const uint8_t WK[XC_NWHITE] = {F3, G3, A3, B3, C4, D4, E4, F4, G4, A4, B4, C5, D5, E5, F5, G5};
        uint32_t w, okn = 1;
        for (w = 0; w < XC_NWHITE; w++) {
            xc_key_chord(&x, WK[w], &c);
            okn &= !strcmp(c.name, W[w]) && c.note[0] == 60 + (int[]){0, 2, 4, 5, 7, 9, 11}[w % 7] + 12 * (w / 7);
        }
        CHECK(okn, "white keys: the diatonic chords from F3 = C4's C, an octave up every 7");
        xc_key_chord(&x, G5, &c);
        CHECK(c.note[0] == 86 && !strcmp(c.label, "Dm (ii)"), "G5 = ii two octaves up (%u, %s)", c.note[0], c.label);
        CHECK(xc_led(&x, F3) == XC_LED_BRIGHT && xc_led(&x, F4) == XC_LED_BRIGHT && xc_led(&x, F5) == XC_LED_BRIGHT &&
              xc_led(&x, C4) == XC_LED_SCALE, "the I keys (F3 F4 F5) bright");
    }
    /* the scale moves the chords, the white keys stay degrees */
    xc_set_scale(&x, 1);
    xc_set_root(&x, 9);                               /* A minor: F3 = Am (A3), G3 = Bdim */
    CHECK(!strcmp(chord_name(&x, F3), "Am") && !strcmp(chord_name(&x, G3), "Bdim") && !strcmp(chord_name(&x, D4), "F"),
          "A minor on the white keys: %s %s %s", chord_name(&x, F3), chord_name(&x, G3), chord_name(&x, D4));
    xc_key_chord(&x, F3, &c);
    CHECK(c.note[0] == 57, "A minor: F3 plays A3 (%u)", c.note[0]);
    xc_set_scale(&x, 0);
    xc_set_root(&x, 0);
    /* black keys never sound */
    clr();
    xc_key(&x, Cs4, 1, 100, 0);
    xc_key(&x, Cs4, 0, 0, 1);
    CHECK(count_on() == 0 && nout == 0, "a black key alone sends nothing (%s)", out);
    xc_key(&x, Fs5, 1, 100, 2);                       /* (the CLEAR armed by C#4's ELEVEN tap: undone) */
    xc_key(&x, Fs5, 0, 0, 3);
    CHECK(!x.armed, "CLEAR alone disarms");
    /* owner's example: C + octave down + M9: C keeps "M9, oct -1" (0.2's map: OCT- on C#5) */
    CHECK(xc_mod_of(Fs4) == XM_INV1 && xc_mod_of(Gs4) == XM_INV2 && xc_mod_of(As4) == XM_INV3 &&
          xc_mod_of(Cs5) == XM_OCT_DN && xc_mod_of(Ds5) == XM_OCT_UP && xc_mod_of(Fs5) == XM_CLEAR &&
          xc_mod_of(Fs3) == XM_TRIAD && xc_mod_of(Gs3) == XM_SEVEN && xc_mod_of(As3) == XM_NINE &&
          xc_mod_of(Cs4) == XM_ELEVEN && xc_mod_of(Ds4) == XM_ADD11, "the owner's black-key map");
    clr();
    xc_key(&x, F3, 1, 100, 10);
    xc_key(&x, Cs5, 1, 100, 11);                      /* OCT- */
    xc_key(&x, Cs5, 0, 0, 12);
    xc_key(&x, As3, 1, 100, 13);                      /* 9 */
    xc_key(&x, As3, 0, 0, 14);
    CHECK(x.s.wk[0].cplx == XC_NINE && x.s.wk[0].oct == -1, "C held + OCT- + 9: stored on C");
    CHECK(on_now[48] && on_now[52] && on_now[55] && on_now[59] && on_now[62] && count_on() == 5,
          "the sounding C retakes its new shape: Cmaj9 an octave down (%s)", out);
    xc_key(&x, F3, 0, 0, 20);
    CHECK(count_on() == 0, "C let go: off");
    clr();
    xc_key(&x, F3, 1, 100, 30);
    CHECK(!strcmp(out, "90 48 100,90 52 100,90 55 100,90 59 100,90 62 100,"), "C again: Cmaj9 -1 (%s)", out);
    xc_key_chord(&x, F3, &c);
    CHECK(!strcmp(c.full, "Cmaj9 -1"), "its name: %s", c.full);
    xc_key(&x, F3, 0, 0, 40);
    /* tapped alone: armed for the next white key, then kept by it */
    xc_key(&x, Gs3, 1, 100, 50);                      /* 7 */
    xc_key(&x, Gs3, 0, 0, 51);
    xc_key(&x, Fs4, 1, 100, 52);                      /* INV1 */
    xc_key(&x, Fs4, 0, 0, 53);
    CHECK(x.armed && xc_led(&x, Gs3) == XC_LED_BRIGHT && xc_led(&x, Fs4) == XC_LED_BRIGHT &&
          xc_led(&x, Gs4) != XC_LED_BRIGHT, "armed: 7 and INV1 lit");
    {
        char b[40];
        xc_armed_text(&x, b, sizeof b);
        CHECK(!strcmp(b, "NEXT: 7 INV1"), "armed text: %s", b);
    }
    clr();
    xc_key(&x, G3, 1, 100, 60);
    CHECK(!x.armed && x.s.wk[1].cplx == XC_SEVEN && x.s.wk[1].inv == 1, "G3 took 7 /1");
    CHECK(!strcmp(out, "90 65 100,90 69 100,90 72 100,90 74 100,"), "Dm7 /1: F A C D (%s)", out);
    xc_key(&x, G3, 0, 0, 70);
    clr();
    xc_key(&x, G3, 1, 100, 80);
    CHECK(!strcmp(out, "90 65 100,90 69 100,90 72 100,90 74 100,"), "G3 again: still Dm7 /1 (%s)", out);
    xc_key(&x, G3, 0, 0, 90);
    xc_key(&x, A3, 1, 100, 100);
    xc_key_chord(&x, A3, &c);
    CHECK(!strcmp(c.name, "Em"), "A3 untouched: %s", c.name);
    xc_key(&x, A3, 0, 0, 101);
    /* modifiers held first, then the white key */
    xc_key(&x, Gs4, 1, 100, 110);                     /* INV2 */
    xc_key(&x, C4, 1, 100, 111);
    xc_key(&x, Gs4, 0, 0, 112);
    xc_key(&x, C4, 0, 0, 113);
    CHECK(x.s.wk[4].inv == 2, "INV2 held, then C4: G /2 (%u)", x.s.wk[4].inv);
    /* inversions are direct: held C4 + A#4 = 3rd (a triad plays its 2nd), + F#4 = 1st, F#4 again: root */
    xc_key(&x, C4, 1, 100, 114);
    xc_key(&x, As4, 1, 100, 115);
    xc_key(&x, As4, 0, 0, 116);
    CHECK(x.s.wk[4].inv == 3, "C4 + INV3: /3 (%u)", x.s.wk[4].inv);
    xc_key(&x, Fs4, 1, 100, 117);
    xc_key(&x, Fs4, 0, 0, 118);
    CHECK(x.s.wk[4].inv == 1 && on_now[71] && on_now[67 + 12] && on_now[74] && count_on() == 3,
          "C4 + INV1: /1, the sounding G retakes it: B D G (%u)", x.s.wk[4].inv);
    xc_key(&x, Fs4, 1, 100, 119);
    xc_key(&x, Fs4, 0, 0, 120);
    CHECK(x.s.wk[4].inv == 0, "INV1 again: root position (%u)", x.s.wk[4].inv);
    xc_key(&x, Ds5, 1, 100, 121);                     /* OCT+ */
    xc_key(&x, Ds5, 0, 0, 122);
    xc_key(&x, C4, 0, 0, 123);
    CHECK(x.s.wk[4].oct == 1 && x.s.wk[4].sus == 0, "C4 + D#5: octave +1, sus untouched");
    /* armed twice: root position; taken by a key with an inversion: root */
    xc_key(&x, Gs4, 1, 100, 124);
    xc_key(&x, Gs4, 0, 0, 125);
    xc_key(&x, Gs4, 1, 100, 126);
    xc_key(&x, Gs4, 0, 0, 127);
    {
        char b[40];
        xc_armed_text(&x, b, sizeof b);
        CHECK(x.arm_inv == 0 && !strcmp(b, "NEXT: ROOT"), "INV2 tapped twice: root armed (%s)", b);
    }
    x.s.wk[2].inv = 2;                                /* A3 /2 */
    xc_key(&x, A3, 1, 100, 128);
    xc_key(&x, A3, 0, 0, 129);
    CHECK(x.s.wk[2].inv == 0 && !x.armed, "armed root: A3 back to root position");
    xc_key(&x, Gs4, 1, 100, 130);                     /* INV2 armed onto a key that has /2: root */
    xc_key(&x, Gs4, 0, 0, 131);
    x.s.wk[2].inv = 2;
    xc_key(&x, A3, 1, 100, 132);
    xc_key(&x, A3, 0, 0, 133);
    CHECK(x.s.wk[2].inv == 0, "armed INV2 onto /2: root");
    xc_key(&x, Gs4, 1, 100, 134);                     /* INV2 armed onto a key in root position: /2 */
    xc_key(&x, Gs4, 0, 0, 135);
    xc_key(&x, A3, 1, 100, 136);
    xc_key(&x, A3, 0, 0, 137);
    CHECK(x.s.wk[2].inv == 2, "armed INV2 onto root: /2");
    /* sus: only in the key's own edit (SEL + key, K4), in both chord modes */
    xc_select(&x, C4);
    xc_edit(&x, XE_SUS, 1);
    CHECK(x.s.wk[4].sus == XC_SUS2 && !strncmp(chord_name(&x, C4), "Gsus2", 5), "white mode: SEL + C4, K4: %s",
          chord_name(&x, C4));
    /* CLEAR with G3 held */
    xc_key(&x, G3, 1, 100, 120);
    xc_key(&x, Fs5, 1, 100, 121);
    xc_key(&x, Fs5, 0, 0, 122);
    xc_key(&x, G3, 0, 0, 123);
    CHECK(x.s.wk[1].cplx == XC_TRIAD && x.s.wk[1].inv == 0 && x.s.wk[1].oct == 0, "CLEAR with G3 held: plain Dm");
    /* triad again: the 6 */
    xc_key(&x, D4, 1, 100, 130);
    xc_key(&x, Fs3, 1, 100, 131);
    xc_key(&x, Fs3, 0, 0, 132);
    xc_key(&x, D4, 0, 0, 133);
    CHECK(x.s.wk[5].cplx == XC_SIX && !strcmp(chord_name(&x, D4), "Amb6"), "TRIAD on a triad: the 6 (%s)", chord_name(&x, D4));
    /* the last white key's settings show on its modifiers (dim) */
    xc_key(&x, F3, 1, 100, 140);
    CHECK(xc_led(&x, As3) == XC_LED_INFO && xc_led(&x, Cs5) == XC_LED_INFO && xc_led(&x, Ds5) == XC_LED_OFF &&
          xc_led(&x, Fs4) == XC_LED_OFF, "C's modifiers: 9 and OCT- dim");
    xc_key(&x, F3, 0, 0, 141);
    xc_key(&x, C4, 1, 100, 142);                      /* C4: /0, oct +1, sus2 */
    CHECK(xc_led(&x, Ds5) == XC_LED_INFO && xc_led(&x, Fs3) == XC_LED_INFO, "G's modifiers: OCT+, triad");
    xc_key(&x, C4, 0, 0, 143);
    xc_key(&x, A3, 1, 100, 144);                      /* A3 /2 */
    CHECK(xc_led(&x, Gs4) == XC_LED_INFO && xc_led(&x, Fs4) == XC_LED_OFF, "A3's modifiers: INV2");
    xc_key(&x, A3, 0, 0, 145);
    xc_key(&x, F3, 1, 100, 146);
    xc_key(&x, F3, 0, 0, 141);
    CHECK(count_on() == 0, "nothing left on");
}

/* the app: SEL + key selects silently, the knobs edit, autosave, pages */
static int saves;
static uint8_t saved[256];
static uint32_t saved_n;
static void p_midi(uint32_t st, uint32_t d1, uint32_t d2) { cap(0, st, d1, d2); }
static int p_save(const void *p, uint32_t n) { memcpy(saved, p, n); saved_n = n; saves++; return 0; }
static void p_cv_begin(int32_t w, int32_t h, uint16_t bg) { (void)w; (void)h; (void)bg; }
static void p_cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
static char screen[2048];
static void p_cv_text(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t c)
{
    (void)x; (void)y; (void)big; (void)c;
    snprintf(screen + strlen(screen), sizeof screen - strlen(screen), "%s|", s);
}
static int32_t p_text_w(uint32_t big, const char *s) { return (int32_t)strlen(s) * (big ? 16 : 8); }
static void p_cv_blit(int32_t x, int32_t y) { (void)x; (void)y; }
static uint8_t lk[XC_NKEYS], lb[XB_N];
static uint32_t llight, nleds;
static void p_leds(const uint8_t *k, const uint8_t *b, uint32_t light)
{
    memcpy(lk, k, sizeof lk);
    memcpy(lb, b, sizeof lb);
    llight = light;
    nleds++;
}
static int psaves;
static uint8_t psaved[sizeof(xc_preset_t) * XC_NPRESETS];
static uint32_t psaved_n;
static int p_save_presets(const void *p, uint32_t n)
{
    memcpy(psaved, p, n);
    psaved_n = n;
    psaves++;
    return 0;
}
static const xc_plat_t PL = {p_cv_begin, p_cv_rect, p_cv_text, p_text_w, p_cv_blit, p_leds, p_midi, p_save,
                             p_save_presets, 0, 0, "TEST", 0, 0};

static void test_app(void)
{
    static xc_app_t a;
    uint32_t t = 0, i;
    xc_app_init(&a, &PL, 0, 0, 0, 0, 0);
    xc_app_tick(&a, t);
    xc_app_draw(&a, 1);
    CHECK(strstr(screen, "C MAJOR") != 0, "screen: C MAJOR (%s)", screen);
    CHECK(lk[C4] == XL_LIT && lk[Cs4] == XL_OFF && lk[D4] == XL_SCALE && lb[XB_HOME] == XL_GLOW && llight == 3,
          "LEDs from the app (the in-scale level 3 by default)");
    CHECK(a.page == XP_PERF, "start: PERFORMANCE");
    clr();
    xc_app_enc(&a, XK_K1, 1);                         /* PERFORMANCE: bank A's CC 1 */
    CHECK(!strcmp(out, "B0 1 1,") && a.x.s.sk[C4].cplx == XC_TRIAD, "PERFORMANCE K1: CC 1 = 1, no edit (%s)", out);
    clr();
    xc_app_button(&a, XB_SEL, 1);                     /* EDIT (a press, not a hold) */
    xc_app_button(&a, XB_SEL, 0);
    xc_app_key(&a, D4, 1, 100);
    CHECK(a.page == XP_EDIT && xc_selected_key(&a.x) == D4 && !strcmp(out, "90 62 100,90 65 100,90 69 100,"),
          "EDIT + D4: selected, and it sounds (%s)", out);
    clr();
    xc_app_key(&a, D4, 0, 0);
    CHECK(!strcmp(out, "80 62 0,80 65 0,80 69 0,"), "its release ends it (%s)", out);
    xc_app_key(&a, Cs4, 1, 100);                      /* (outside the scale: no selection) */
    xc_app_key(&a, Cs4, 0, 0);
    CHECK(xc_selected_key(&a.x) == D4, "C#4 does not take the selection");
    xc_app_enc(&a, XK_K1, 3);                         /* triad -> 9 */
    xc_app_enc(&a, XK_K2, 1);                         /* /1 */
    xc_app_enc(&a, XK_K3, -1);                        /* -1 */
    CHECK(a.x.s.sk[D4].cplx == XC_NINE && a.x.s.sk[D4].inv == 1 && a.x.s.sk[D4].oct == -1, "knobs edit D4");
    screen[0] = 0;
    xc_app_tick(&a, t += 100);
    xc_app_draw(&a, 0);
    CHECK(strstr(screen, "/1  OCT -1  F3 A3 C4 D4 E4") != 0, "screen shows Dm9 /1 -1's notes (%s)", screen);
    {
        xc_chord_t c;
        xc_key_chord(&a.x, D4, &c);
        CHECK(!strcmp(c.label, "Dm9 (ii)"), "the big name with its degree: %s", c.label);
    }
    {
        xc_chord_t c;
        xc_key_chord(&a.x, D4, &c);
        CHECK(!strcmp(c.full, "Dm9 /1 -1"), "owner's name format: %s", c.full);
    }
    CHECK(saves == 0, "no save yet");
    xc_app_tick(&a, t += 2100);
    CHECK(saves == 1 && saved_n == sizeof(xc_settings_t) && saved_n <= 240, "autosave 2 s after (%u B)", saved_n);
    /* a new app from the save: D4 still Dm9 /1 -1 */
    {
        static xc_app_t b;
        xc_app_init(&b, &PL, saved, saved_n, 0, 0, 0);
        CHECK(b.x.s.sk[D4].cplx == XC_NINE && b.x.s.sk[D4].inv == 1 && b.x.s.sk[D4].oct == -1, "settings load back");
    }
    clr();
    xc_app_key(&a, D4, 1, 100);
    CHECK(strstr(out, "90 ") != 0, "D4 plays (%s)", out);
    xc_app_key(&a, D4, 0, 0);
    /* ALGORITHM = root, PRESETS = scale, ARP = mode, PLAY = hold, SEQ = setup, OCT+ */
    xc_app_enc(&a, XK_ALGORITHM, 2);
    xc_app_enc(&a, XK_PRESETS, -1);
    CHECK(a.x.s.root == 2 && a.x.s.scale == xc_nscales() - 1, "root D, scale wraps to BLUES");
    xc_app_button(&a, XB_ARP, 1);
    CHECK(a.x.s.mode == XC_MODE_WHITE && !strcmp(a.toast, "WHITE KEY MODE"), "ARP: white key mode");
    xc_app_button(&a, XB_ARP, 1);
    CHECK(a.x.s.mode == XC_MODE_NOTES && !strcmp(a.toast, "NOTES MODE"), "ARP again: notes mode");
    screen[0] = 0;
    xc_app_key(&a, F4, 1, 100);                       /* D blues: F, the b3 */
    xc_app_tick(&a, t += 100);
    xc_app_draw(&a, 1);
    CHECK(strstr(screen, "NOTES") != 0 && strstr(screen, "F4") != 0, "NOTES on the screen, F4 (%s)", screen);
    xc_app_key(&a, F4, 0, 0);
    xc_app_button(&a, XB_ARP, 1);
    CHECK(a.x.s.mode == XC_MODE_SCALE, "ARP a third time: scale mode");
    xc_app_button(&a, XB_ARP, 1);
    xc_app_button(&a, XB_LFO, 1);
    CHECK(a.x.s.hold == 1 && lb[XB_LFO] != XL_LIT, "LFO: hold (0.4; PLAY before)");
    xc_app_tick(&a, t += 10);
    CHECK(lb[XB_LFO] == XL_LIT && lb[XB_PLAY] == XL_GLOW, "LFO lit, PLAY (the sequencer, stopped) the glow");
    xc_app_button(&a, XB_OCT_UP, 1);
    CHECK(a.x.s.goct == 1, "OCT+");
    xc_app_button(&a, XB_FX, 1);
    xc_app_enc(&a, XK_K1, 2);
    xc_app_enc(&a, XK_K3, 5);
    CHECK(a.page == XP_SETUP && a.x.s.chan == 2 && a.x.s.strum == 10, "setup: channel 3, strum 10 ms");
    xc_app_enc(&a, XK_K3, -10);                       /* past 0: down */
    CHECK(a.x.s.strum == 10 && a.x.s.strum_dir == XC_DOWN, "K3 left of 0: strum 10 ms down");
    xc_app_enc(&a, XK_K3, 10);
    CHECK(a.x.s.strum == 10 && a.x.s.strum_dir == XC_UP, "K3 back: 10 ms up");
    xc_app_enc(&a, XK_K4, 1);
    CHECK(a.x.s.scheme == 1, "K4: the soft screen");
    xc_app_enc(&a, XK_K4, -1);
    CHECK(a.x.s.scheme == 0, "K4 back: high contrast");
    clr();
    xc_app_button(&a, XB_GLO, 1);                     /* channel 3 -> 4 */
    CHECK(a.x.s.chan == 3 && !strcmp(a.toast, "CH 4") && a.toast_big && strstr(out, "B2 123 0"),
          "GLO: channel 4, the old one's notes ended (%s)", out);
    xc_app_button(&a, XB_EDIT, 1);
    xc_app_button(&a, XB_EDIT, 1);
    CHECK(a.x.s.chan == 1 && !strcmp(a.toast, "CH 2"), "EDIT twice: channel 2");
    for (i = 0; i < 20; i++)
        xc_app_button(&a, XB_EDIT, 1);
    CHECK(a.x.s.chan == 0, "EDIT stops at 1 (no wrap)");
    for (i = 0; i < 20; i++)
        xc_app_button(&a, XB_GLO, 1);
    CHECK(a.x.s.chan == 15 && !strcmp(a.toast, "CH 16"), "GLO stops at 16");
    xc_app_enc(&a, XK_K1, -13);                       /* (back to channel 3 for the CC test) */
    CHECK(a.x.s.chan == 2, "K1: channel 3 again");
    nleds = 0;
    xc_app_enc(&a, XK_K2, 1);
    xc_app_tick(&a, t += 10);
    CHECK(a.x.s.light == 4 && llight == 4 && nleds == 1, "setup K2: the in-scale light 4, the LEDs again");
    for (i = 0; i < 6; i++)
        xc_app_enc(&a, XK_K2, -1);
    CHECK(a.x.s.light == 1, "light at least 1");
    xc_app_enc(&a, XK_K2, 1);
    xc_app_button(&a, XB_FX, 1);                      /* VELOCITY */
    CHECK(a.page == XP_VELO, "FX again: the velocity page");
    xc_app_enc(&a, XK_K1, 1);
    xc_app_enc(&a, XK_K2, -1);
    CHECK(a.x.s.vmode == XC_VEL_FIXED && a.x.s.vel == 99, "K1 FIXED, K2 99");
    xc_app_enc(&a, XK_K1, 5);
    xc_app_enc(&a, XK_K3, 12);                        /* min 64 + 12 x 4 = 112: max follows */
    CHECK(a.x.s.vmode == XC_VEL_RANDOM && a.x.s.vlo == 112 && a.x.s.vhi == 112, "K1 RANDOM, K3 min 112 (max %u)",
          a.x.s.vhi);
    xc_app_enc(&a, XK_K4, -30);                       /* max down: min follows */
    CHECK(a.x.s.vhi == 1 && a.x.s.vlo == 1, "K4 max 1: min 1 (%u..%u)", a.x.s.vlo, a.x.s.vhi);
    xc_app_enc(&a, XK_K4, 10);
    xc_app_enc(&a, XK_K1, -1);
    CHECK(a.x.s.vmode == XC_VEL_FIXED, "K1 one step a turn: FIXED");
    xc_app_enc(&a, XK_K1, -1);
    xc_app_enc(&a, XK_K1, -1);
    CHECK(a.x.s.vmode == XC_VEL_KEYS && a.x.s.vhi == 41, "K1 back to KEYS, max 41");
    xc_app_button(&a, XB_FX, 1);                      /* SOUND */
    CHECK(a.page == XP_SOUND, "FX a third time: SOUND");
    xc_app_enc(&a, XK_K1, 2);
    xc_app_enc(&a, XK_K3, -5);                        /* (fast: 4 a click) */
    xc_app_enc(&a, XK_K4, 6);
    xc_app_enc(&a, XK_K2, 1);
    CHECK(a.x.s.sound == XC_SND_EPIANO && a.x.s.bpm == 100 && a.x.s.seqcc == 7 && a.x.s.sync == XC_SYNC_EXT,
          "SOUND: EPIANO (one a turn), bpm 100, seq CC 7, EXT (%u %u %u %u)", a.x.s.sound, a.x.s.bpm, a.x.s.seqcc,
          a.x.s.sync);
    screen[0] = 0;
    xc_app_tick(&a, t += 100);
    xc_app_draw(&a, 1);
    CHECK(strstr(screen, "EPIANO|") && strstr(screen, "EXT|") && strstr(screen, "100|"), "SOUND's screen (%s)", screen);
    xc_app_enc(&a, XK_K2, -1);
    xc_app_enc(&a, XK_K1, -1);
    CHECK(a.x.s.sync == XC_SYNC_INT && a.x.s.sound == XC_SND_OFF, "INT again, sound OFF");
    xc_app_button(&a, XB_FX, 1);                      /* SEQ SETUP (0.4.2): K1 AUDITION */
    CHECK(a.page == XP_SEQSET && a.x.s.aud_off == 0, "FX a fourth time: SEQ SETUP, AUDITION on by default");
    xc_app_enc(&a, XK_K1, -1);
    CHECK(a.x.s.aud_off == 1, "K1 left: AUDITION off");
    screen[0] = 0;
    xc_app_tick(&a, t += 100);
    xc_app_draw(&a, 1);
    CHECK(strstr(screen, "AUDITION|OFF|") != 0, "SEQ SETUP's screen (%s)", screen);
    xc_app_enc(&a, XK_K1, 1);
    CHECK(a.x.s.aud_off == 0, "K1 right: on again");
    xc_app_button(&a, XB_FX, 1);                      /* (no Bluetooth here): back to PERFORMANCE */
    CHECK(a.page == XP_PERF, "FX a fifth time without Bluetooth: PERFORMANCE");
    clr();
    xc_app_enc(&a, XK_K2, 5);
    CHECK(!strcmp(out, "B2 74 74,"), "PERFORMANCE: CC 74 on ch3, 64 + 5 fast clicks x 2 (%s)", out);
    /* HOME (a tap) there: bank B (7, 10, 91, 93); a long hold (the dock's list) does nothing */
    xc_app_button(&a, XB_HOME, 1);
    xc_app_button(&a, XB_HOME, 0);
    clr();
    xc_app_enc(&a, XK_K1, -1);
    CHECK(a.x.s.ccbank == 1 && !strcmp(out, "B2 7 99,"), "HOME: bank B, K1 = CC 7 (%s)", out);
    a.now += 100;
    xc_app_button(&a, XB_HOME, 1);
    a.now += 1600;
    xc_app_button(&a, XB_HOME, 0);
    CHECK(a.x.s.ccbank == 1, "HOME held 1.6 s: nothing");
    /* ENV: CC EDIT bank A, again B, again A; the numbers change, nothing is sent */
    xc_app_button(&a, XB_ENV, 1);
    clr();
    xc_app_enc(&a, XK_K1, 20);
    CHECK(a.page == XP_CC && a.ccedit == 0 && a.x.s.ccnum[0] == 21 && nout == 0, "CC EDIT A: K1's number 21");
    xc_app_button(&a, XB_ENV, 1);
    xc_app_enc(&a, XK_K4, -3);
    CHECK(a.ccedit == 1 && a.x.s.ccnum[7] == 90 && nout == 0, "ENV again: bank B, K4's number 90");
    screen[0] = 0;
    xc_app_tick(&a, t += 100);
    xc_app_draw(&a, 1);
    CHECK(strstr(screen, "CC EDIT  BANK B") && strstr(screen, "90|"), "CC EDIT's screen (%s)", screen);
    xc_app_button(&a, XB_ENV, 1);
    CHECK(a.ccedit == 0, "ENV a third time: bank A");
    xc_app_button(&a, XB_HOME, 1);                    /* HOME: PERFORMANCE, the bank as it was (B) */
    xc_app_button(&a, XB_HOME, 0);
    CHECK(a.page == XP_PERF && a.x.s.ccbank == 1, "HOME from CC EDIT: PERFORMANCE, bank B kept");
    xc_app_button(&a, XB_HOME, 1);
    xc_app_button(&a, XB_HOME, 0);
    clr();
    xc_app_enc(&a, XK_K1, 1);
    CHECK(a.x.s.ccbank == 0 && !strcmp(out, "B2 21 2,"), "HOME again: bank A, K1 = CC 21 now (%s)", out);
    {   /* the CC numbers are the preset's */
        xc_preset_t pr;
        xc_preset_take(&a.x, &pr);
        CHECK(pr.ccnum[0] == 21 && pr.ccnum[7] == 90, "the CC numbers in the preset");
        a.x.s.ccnum[0] = 5;
        xc_preset_load(&a.x, &pr);
        CHECK(a.x.s.ccnum[0] == 21, "and back from it");
    }
    clr();
    xc_app_button(&a, XB_REC, 1);
    CHECK(strstr(out, "B2 123 0") != 0, "REC: all notes off (%s)", out);
    xc_app_button(&a, XB_SAVE, 1);
    CHECK(saves >= 2, "SAVE");
}

/* the app started from 0.1's record: taken, and saved again (as version 2) by the autosave */
static void test_app_migrate(void)
{
    static xc_app_t a;
    xc_settings_t s;
    xc_defaults(&s);
    s.version = 1;
    s.size = XC_SETTINGS_V1;
    s.vel = 0;
    s.sk[E4].cplx = XC_SEVEN;
    saves = 0;
    psaves = 0;
    xc_app_init(&a, &PL, &s, XC_SETTINGS_V1, 0, 0, 0);
    CHECK(a.x.s.sk[E4].cplx == XC_SEVEN && a.x.s.vmode == XC_VEL_KEYS, "0.1's settings taken");
    CHECK(a.x.s.preset == 0 && a.pre[0].used && a.pre[0].sk[E4].cplx == XC_SEVEN && !a.pre[1].used,
          "0.1's state is preset 1");
    xc_app_tick(&a, 1000);
    CHECK(saves == 0, "not at once");
    xc_app_tick(&a, 2100);
    CHECK(saves == 1 && saved_n == sizeof(xc_settings_t) && ((xc_settings_t *)saved)->version == XC_VERSION &&
          psaves == 1 && psaved_n == XC_STORE_SIZE, "saved again as version 3 (%u B), the presets with it", saved_n);
}

/* presets: SELECT picks the slot, SAVE stores the state in the current slot only, a slot brings its state
 * back (white-key modifiers too); an empty slot keeps the state; the slots load back from what was saved */
static void test_presets(void)
{
    static xc_app_t a, b;
    uint32_t t = 0;
    psaves = saves = 0;
    xc_app_init(&a, &PL, 0, 0, 0, 0, 0);
    CHECK(a.x.s.preset == 0 && !a.pre[0].used, "start: preset 1, empty");
    a.x.s.sk[D4].cplx = XC_NINE;                      /* slot 1: C major, D4 = Dm9 */
    xc_app_button(&a, XB_SAVE, 1);
    CHECK(psaves == 1 && a.pre[0].used && a.pre[0].sk[D4].cplx == XC_NINE && !a.pre[1].used &&
          !strcmp(a.toast, "SAVED: PRESET 1"), "SAVE: slot 1 only (%s)", a.toast);
    xc_app_enc(&a, XK_SELECT, 1);                     /* slot 2: empty, the state stays */
    CHECK(a.x.s.preset == 1 && a.x.s.sk[D4].cplx == XC_NINE && !strcmp(a.toast, "PRESET 2: EMPTY"),
          "SELECT: preset 2, empty, state kept (%s)", a.toast);
    xc_set_mode(&a.x, XC_MODE_WHITE);                 /* slot 2: A minor, white keys, F3 + C#5 + A#3 */
    xc_set_scale(&a.x, 1);
    xc_set_root(&a.x, 9);
    xc_app_key(&a, F3, 1, 100);
    xc_app_key(&a, Cs5, 1, 100);
    xc_app_key(&a, Cs5, 0, 0);
    xc_app_key(&a, As3, 1, 100);
    xc_app_key(&a, As3, 0, 0);
    xc_app_key(&a, F3, 0, 0);
    CHECK(a.x.s.wk[0].cplx == XC_NINE && a.x.s.wk[0].oct == -1, "slot 2's F3: 9, OCT-");
    xc_app_button(&a, XB_SAVE, 1);
    CHECK(psaves == 2 && a.pre[1].used && a.pre[1].mode == XC_MODE_WHITE && a.pre[1].wk[0].cplx == XC_NINE &&
          a.pre[0].mode == XC_MODE_SCALE, "SAVE: slot 2, slot 1 untouched");
    a.x.s.wk[0].oct = 2;                              /* a change not saved */
    clr();
    xc_app_key(&a, F3, 1, 100);
    xc_app_enc(&a, XK_SELECT, -1);                    /* back to slot 1: every note off, its state */
    CHECK(strstr(out, "B0 123 0") && a.x.s.preset == 0 && a.x.s.mode == XC_MODE_SCALE && a.x.s.root == 0 &&
          a.x.s.sk[D4].cplx == XC_NINE && !strcmp(a.toast, "PRESET 1: C MAJOR"), "preset 1 again (%s)", a.toast);
    xc_app_key(&a, F3, 0, 0);
    xc_app_enc(&a, XK_SELECT, 1);
    CHECK(a.x.s.mode == XC_MODE_WHITE && a.x.s.root == 9 && a.x.s.wk[0].cplx == XC_NINE && a.x.s.wk[0].oct == -1,
          "preset 2 again: its modifiers as saved (not the change after)");
    xc_app_enc(&a, XK_SELECT, -2);                    /* wraps: 2 -> 16 (empty) */
    CHECK(a.x.s.preset == XC_NPRESETS - 1 && a.x.s.mode == XC_MODE_WHITE, "SELECT wraps to 16, empty: state kept");
    screen[0] = 0;
    xc_app_tick(&a, t += 100);
    xc_app_draw(&a, 1);
    CHECK(strstr(screen, "P16  WHITE KEYS") != 0, "the slot on the play page (%s)", screen);
    xc_app_enc(&a, XK_SELECT, -14);                   /* slot 2; a change shows "*" */
    a.x.s.wk[3].inv = 1;
    screen[0] = 0;
    xc_app_tick(&a, t += 100);
    xc_app_draw(&a, 1);
    CHECK(a.x.s.preset == 1 && strstr(screen, "P2* WHITE KEYS") != 0, "P2* when changed (%s)", screen);
    xc_app_tick(&a, t += 2100);                       /* autosave: the settings and the state, not the slots */
    /* (0.4: the sequence played is saved with the slots, so the autosave writes them too, unchanged) */
    CHECK(saves >= 3 && ((xc_settings_t *)saved)->preset == 1, "autosave: the settings");
    /* a new app from both saves: slot 2 current, its state as played, the slots as saved */
    xc_app_init(&b, &PL, saved, saved_n, psaved, psaved_n, 0);
    CHECK(b.x.s.preset == 1 && b.x.s.wk[3].inv == 1 && b.pre[1].wk[3].inv == 0 && b.pre[0].sk[D4].cplx == XC_NINE &&
          !b.pre[2].used, "the slots load back");
    xc_app_enc(&b, XK_SELECT, -1);
    CHECK(b.x.s.mode == XC_MODE_SCALE && b.x.s.sk[D4].cplx == XC_NINE, "and play back");
    xc_app_init(&b, &PL, saved, saved_n, psaved, psaved_n - 1, 0);
    CHECK(!b.pre[0].used, "a wrong size: no slots");
}

/* NOTES mode's chord detection (0.3): xc_detect / xc_notes_chord */
static const char *det(xc_t *x, uint32_t scale, uint32_t root, const uint8_t *nt, uint32_t n)
{
    static xc_chord_t c;
    x->s.scale = (uint8_t)scale;
    x->s.root = (uint8_t)root;
    if (xc_detect(x, nt, n, &c))
        return "(none)";
    return c.label;
}
#define DET(x, sc, rt, ...) det(x, sc, rt, (const uint8_t[]){__VA_ARGS__}, \
                                sizeof((const uint8_t[]){__VA_ARGS__}))

static void test_detect(void)
{
    /* every quality in every inversion on all 12 roots: the slash name, except where an inversion is another
     * chord in root position (the bass as the root wins): alt = that chord's suffix, alt_off its root above
     * the original's */
    static const struct { const char *suf; uint8_t n, iv[6]; const char *alt[6]; int8_t off[6]; } Q[] = {
        {"", 3, {0, 4, 7}, {0}, {0}}, {"m", 3, {0, 3, 7}, {0}, {0}}, {"dim", 3, {0, 3, 6}, {0}, {0}},
        {"aug", 3, {0, 4, 8}, {0, "aug", "aug"}, {0, 4, 8}},
        {"sus4", 3, {0, 5, 7}, {0, "sus2"}, {0, 5}}, {"sus2", 3, {0, 2, 7}, {0, "sus4", "sus4"}, {0, 7, 7}},
        {"5", 2, {0, 7}, {0}, {0}}, {"(b5)", 3, {0, 4, 6}, {0}, {0}},
        {"7", 4, {0, 4, 7, 10}, {0}, {0}}, {"maj7", 4, {0, 4, 7, 11}, {0}, {0}},
        {"m7", 4, {0, 3, 7, 10}, {0, "6"}, {0, 3}}, {"m7b5", 4, {0, 3, 6, 10}, {0, "m6"}, {0, 3}},
        {"dim7", 4, {0, 3, 6, 9}, {0, "dim7", "dim7", "dim7"}, {0, 3, 6, 9}},
        {"mMaj7", 4, {0, 3, 7, 11}, {0}, {0}}, {"7sus4", 4, {0, 5, 7, 10}, {0}, {0}},
        {"6", 4, {0, 4, 7, 9}, {0, "m7", "m7", "m7"}, {0, 9, 9, 9}},
        {"m6", 4, {0, 3, 7, 9}, {0, "m7b5", "m7b5", "m7b5"}, {0, 9, 9, 9}},
        {"add9", 4, {0, 2, 4, 7}, {0}, {0}}, {"madd9", 4, {0, 2, 3, 7}, {0}, {0}},
        {"add11", 4, {0, 4, 5, 7}, {0}, {0}}, {"madd11", 4, {0, 3, 5, 7}, {0}, {0}},
        {"7#5", 4, {0, 4, 8, 10}, {0}, {0}}, {"maj7#5", 4, {0, 4, 8, 11}, {0}, {0}},
        {"7b5", 4, {0, 4, 6, 10}, {0, "7b5", "7b5"}, {0, 6, 6}},   /* (symmetric: the root nearest above the bass) */
        {"9", 5, {0, 2, 4, 7, 10}, {0}, {0}}, {"maj9", 5, {0, 2, 4, 7, 11}, {0}, {0}},
        {"m9", 5, {0, 2, 3, 7, 10}, {0}, {0}}, {"9sus4", 5, {0, 2, 5, 7, 10}, {0, 0, 0, "m11", "6add9"}, {0, 0, 0, 7, 10}},
        {"m11", 5, {0, 3, 5, 7, 10}, {0, "6add9", "9sus4", "9sus4", "9sus4"}, {0, 3, 5, 5, 5}},   /* (the pentatonic's three names) */
        {"7b9", 5, {0, 1, 4, 7, 10}, {0}, {0}}, {"7#9", 5, {0, 3, 4, 7, 10}, {0}, {0}},
        {"6add9", 5, {0, 2, 4, 7, 9}, {0, "9sus4", "9sus4", "9sus4", "m11"}, {0, 2, 2, 2, 9}},
        {"11", 6, {0, 2, 4, 5, 7, 10}, {0}, {0}}, {"m11", 6, {0, 2, 3, 5, 7, 10}, {0}, {0}},
        {"maj11", 6, {0, 2, 4, 5, 7, 11}, {0}, {0}},
        {"7", 3, {0, 4, 10}, {0}, {0}}, {"maj7", 3, {0, 4, 11}, {0}, {0}}, {"m7", 3, {0, 3, 10}, {0}, {0}},
    };
    xc_t x;
    xc_chord_t c;
    uint32_t q, r, i, j, sc, k, bad = 0;
    char want[40];
    xc_init(&x, cap, 0);
    for (q = 0; q < sizeof Q / sizeof Q[0]; q++)
        for (r = 0; r < 12u; r++)
            for (i = 0; i < Q[q].n; i++) {
                uint8_t nt[6];
                uint32_t bass = (r + Q[q].iv[i]) % 12u;
                for (j = 0; j < Q[q].n; j++)              /* tone i in the bass, the ones below it up an octave */
                    nt[j] = (uint8_t)(48 + r + Q[q].iv[j] + (j < i ? 12 : 0));
                if (Q[q].alt[i] && (r + (uint32_t)Q[q].off[i]) % 12u == bass)
                    snprintf(want, sizeof want, "%s%s", XC_NOTE[bass], Q[q].alt[i]);
                else if (Q[q].alt[i])
                    snprintf(want, sizeof want, "%s%s/%s", XC_NOTE[(r + (uint32_t)Q[q].off[i]) % 12u], Q[q].alt[i],
                             XC_NOTE[bass]);
                else if (i)
                    snprintf(want, sizeof want, "%s%s/%s", XC_NOTE[r], Q[q].suf, XC_NOTE[bass]);
                else
                    snprintf(want, sizeof want, "%s%s", XC_NOTE[r], Q[q].suf);
                xc_detect(&x, nt, Q[q].n, &c);
                if (strcmp(c.name, want) && bad++ < 20)
                    printf("  detect: %s%s inv %u: %s, not %s\n", XC_NOTE[r], Q[q].suf, i, c.name, want);
                CHECK(!strcmp(c.name, want), "detect %s", want);
                /* doubled (the bass an octave down too, the top an octave up) and unsorted: the same */
                {
                    uint8_t d[8];
                    uint32_t n = Q[q].n;
                    for (j = 0; j < n; j++)
                        d[j] = nt[n - 1u - j];
                    d[n] = (uint8_t)(nt[i] - 12);               /* (nt[i]: the bass) */
                    d[n + 1u] = (uint8_t)(nt[i ? i - 1u : n - 1u] + 12);
                    xc_detect(&x, d, n + 2u, &c);
                    CHECK(!strcmp(c.name, want), "doubled %s: %s", want, c.name);
                }
            }
    /* the owner's examples (D minor), dyads, one note in octaves, clusters */
    CHECK(!strcmp(DET(&x, 1, 2, 62, 65, 69), "Dm (i)"), "D F A: %s", DET(&x, 1, 2, 62, 65, 69));
    CHECK(!strcmp(DET(&x, 1, 2, 65, 69, 72, 76), "Fmaj7 (III)"), "F A C E");
    CHECK(!strcmp(DET(&x, 1, 2, 60, 64, 69), "Am/C (v)"), "C E A: %s", DET(&x, 1, 2, 60, 64, 69));
    CHECK(!strcmp(DET(&x, 1, 2, 50, 62, 65, 69, 74, 81), "Dm (i)"), "doubled Dm");
    CHECK(!strcmp(DET(&x, 1, 2, 62, 69), "D5 (i)"), "D A: %s", DET(&x, 1, 2, 62, 69));
    CHECK(!strcmp(DET(&x, 1, 2, 57, 62), "D5/A (i)"), "A D: a fourth, D5/A");
    CHECK(!strcmp(DET(&x, 1, 2, 62, 65), "D F"), "D F: %s", DET(&x, 1, 2, 62, 65));
    CHECK(!strcmp(DET(&x, 1, 2, 62, 64), "D E"), "a second: names");
    CHECK(!strcmp(DET(&x, 1, 2, 62, 68), "D G#"), "a tritone: names");
    CHECK(!strcmp(DET(&x, 1, 2, 65, 62), "D F"), "unsorted dyad: from the bass");
    CHECK(!strcmp(DET(&x, 1, 2, 50, 62, 74), "D (1)"), "D in octaves: %s", DET(&x, 1, 2, 50, 62, 74));
    CHECK(!strcmp(DET(&x, 1, 2, 65), "F (3)"), "one note");
    CHECK(!strcmp(DET(&x, 0, 0, 60, 61, 62), "C C# D"), "cluster: %s", DET(&x, 0, 0, 60, 61, 62));
    CHECK(!strcmp(DET(&x, 0, 0, 62, 60, 61), "C C# D"), "cluster, unsorted");
    CHECK(!strcmp(DET(&x, 0, 0, 60, 62, 64, 65, 67, 69, 71), "C D E F G A B"), "seven notes: names");
    CHECK(!strcmp(DET(&x, 0, 0, 64, 72, 62, 65, 67), "D E F G C"), "from the bass up: %s",
          DET(&x, 0, 0, 64, 72, 62, 65, 67));
    CHECK(!strcmp(DET(&x, 1, 2, 59, 63, 66), "B (#VI)"), "D minor B major: #VI");
    CHECK(!strcmp(DET(&x, 4, 0, 65, 69, 72), "F (bIV)"), "C lydian F: bIV");
    /* degrees: case from the chord's own third, the degree sign / +, accidentals outside the scale */
    CHECK(!strcmp(DET(&x, 0, 0, 59, 62, 65, 69), "Bm7b5 (vii\xB0)"), "C major Bm7b5");
    CHECK(!strcmp(DET(&x, 0, 0, 67, 71, 74, 77), "G7 (V)"), "C major G7");
    CHECK(!strcmp(DET(&x, 0, 0, 62, 65, 69), "Dm (ii)"), "C major Dm");
    CHECK(!strcmp(DET(&x, 0, 0, 62, 66, 69), "D (II)"), "C major D major: II (its own third)");
    CHECK(!strcmp(DET(&x, 0, 0, 58, 62, 65), "A# (bVII)"), "C major Bb: %s", DET(&x, 0, 0, 58, 62, 65));
    CHECK(!strcmp(DET(&x, 0, 0, 63, 67, 70), "D# (bIII)"), "C major Eb");
    CHECK(!strcmp(DET(&x, 0, 0, 56, 60, 63), "G# (bVI)"), "C major Ab");
    CHECK(!strcmp(DET(&x, 0, 0, 61, 65, 68), "C# (bII)"), "C major Db (Neapolitan)");
    CHECK(!strcmp(DET(&x, 0, 0, 66, 69, 72), "F#dim (bv\xB0)"), "C major F#dim: %s", DET(&x, 0, 0, 66, 69, 72));
    CHECK(!strcmp(DET(&x, 0, 0, 62, 67, 69), "Dsus4 (ii)"), "sus: the scale's case");
    CHECK(!strcmp(DET(&x, 0, 0, 58, 65), "A#5 (bVII)"), "power chord outside: upper");
    CHECK(!strcmp(DET(&x, 0, 0, 60, 64, 68), "Caug (I+)"), "aug: +");
    CHECK(!strcmp(DET(&x, 1, 2, 60, 64, 67), "C (VII)"), "D minor C: VII");
    CHECK(!strcmp(DET(&x, 1, 2, 64, 67, 71), "Em (ii)"), "D minor Em: ii (no degree sign: its own fifth)");
    CHECK(!strcmp(DET(&x, 7, 9, 66, 69, 73), "F#m (#vi)"), "A harmonic minor F#m: #vi (the gap)");
    CHECK(!strcmp(DET(&x, 7, 9, 64, 68, 71), "E (V)"), "A harmonic minor E: V");
    CHECK(!strcmp(DET(&x, 1, 2, 61, 64, 67, 70), "C#dim7 (#vii\xB0)"), "D minor C#dim7: %s",
          DET(&x, 1, 2, 61, 64, 67, 70));
    CHECK(!strcmp(DET(&x, 14, 9, 57, 64), "A5 (i)"), "A minor penta: A5 (i)");
    CHECK(!strcmp(DET(&x, 15, 0, 66, 69), "F# A"), "blues F# A: names");
    CHECK(!strcmp(DET(&x, 15, 0, 54, 66), "F# (b5)"), "blues b5 in octaves: F# (b5)");
    /* the diatonic chords SCALE mode plays (triad, 6, 7, 9, 11) detected back: same name and degree */
    for (sc = 0; sc < xc_nscales(); sc++)
        for (r = 0; r < 12u; r++)
            for (q = XC_TRIAD; q <= XC_ELEVEN; q++) {
                xc_t s;
                xc_init(&s, cap, 0);
                xc_set_scale(&s, sc);
                xc_set_root(&s, r);
                for (k = 0; k < XC_NKEYS; k++) {
                    xc_chord_t a;
                    s.s.sk[k].cplx = (uint8_t)q;
                    if (xc_key_chord(&s, k, &a))
                        continue;
                    xc_detect(&s, a.note, a.n, &c);
                    if (!strcmp(c.name, a.name))
                        CHECK(!strcmp(c.deg, a.deg), "%s %s: %s deg %s, not %s", xc_scale_name(sc), XC_NOTE[r],
                              a.name, c.deg, a.deg);
                    else if (q <= XC_SEVEN && !strchr(a.name, '?') && !strchr(a.name, '(') && !strstr(a.name, "b6")
                             && !strstr(a.name, "dim6") && !strstr(a.name, "aug6") && !strstr(a.name, "bb") && bad++ < 40)   /* (b6: the 6 on a minor sixth, a 7th chord's inversion here) */
                        printf("  scale %s %s: %s detected %s\n", xc_scale_name(sc), XC_NOTE[r], a.name, c.name);
                }
            }
    CHECK(bad == 0, "detection mismatches (%u, listed above)", bad);
    /* every pitch-class set with every member in the bass: a label, short enough, no degree on note names */
    for (q = 1; q < 4096u; q++)
        for (r = 0; r < 12u; r++) {
            uint8_t nt[12];
            uint32_t n = 0;
            if (!(q >> r & 1u))
                continue;
            nt[n++] = (uint8_t)(48 + r);
            for (i = 0; i < 12u; i++)
                if ((q >> i & 1u) && i != r)
                    nt[n++] = (uint8_t)(60 + i);
            CHECK(xc_detect(&x, nt, n, &c) == 0 && c.label[0] && strlen(c.label) < sizeof c.label &&
                  c.n == (n < XC_MAXN ? n : XC_MAXN), "set %03X bass %u", q, r);
            for (i = 1; i < c.n; i++)
                CHECK(c.note[i] > c.note[i - 1], "notes low to high");
        }
    CHECK(xc_detect(&x, 0, 0, &c) == -1, "no notes: nothing");
    /* NOTES mode: the keys pressed together, kept after the release; one key: today's display; MIDI as before */
    xc_init(&x, track, 0);
    memset(on_now, 0, sizeof on_now);
    xc_set_mode(&x, XC_MODE_NOTES);
    xc_set_scale(&x, 1);
    xc_set_root(&x, 2);
    clr();
    xc_key(&x, D4, 1, 90, 0);
    CHECK(xc_notes_chord(&x, &c) == -1, "one key: no chord (the note's own display)");
    xc_key(&x, F4, 1, 90, 0);
    xc_key(&x, A4, 1, 90, 0);
    CHECK(xc_notes_chord(&x, &c) == 0 && !strcmp(c.label, "Dm (i)") && c.n == 3, "D4 F4 A4: %s", c.label);
    CHECK(!strcmp(out, "90 62 90,90 65 90,90 69 90,"), "MIDI: the notes alone (%s)", out);
    xc_key(&x, A4, 0, 0, 1);
    xc_key(&x, D4, 0, 0, 1);
    CHECK(xc_notes_chord(&x, &c) == 0 && !strcmp(c.label, "Dm (i)"), "release: still shown");
    xc_key(&x, F4, 0, 0, 1);
    CHECK(count_on() == 0, "all off");
    xc_key(&x, C4, 1, 90, 2);
    xc_key(&x, A3, 1, 90, 2);
    CHECK(xc_notes_chord(&x, &c) == 0 && !strcmp(c.label, "A C"), "A3 C4: %s", c.label);
    xc_key(&x, E4, 1, 90, 2);
    CHECK(xc_notes_chord(&x, &c) == 0 && !strcmp(c.label, "Am (v)"), "A3 C4 E4: %s", c.label);
    xc_key(&x, A3, 0, 0, 3);
    xc_key(&x, C4, 0, 0, 3);
    xc_key(&x, E4, 0, 0, 3);
    xc_key(&x, F4, 1, 90, 4);
    CHECK(xc_notes_chord(&x, &c) == -1, "a new single key: the single display again");
    xc_key(&x, F4, 0, 0, 5);
    xc_set_goct(&x, 1);
    xc_key(&x, D4, 1, 90, 6);
    xc_key(&x, D5, 1, 90, 6);
    CHECK(xc_notes_chord(&x, &c) == 0 && !strcmp(c.label, "D (1)") && c.note[0] == 74, "D4 D5 (+1 oct): %s",
          c.label);
    xc_set_mode(&x, XC_MODE_SCALE);
    CHECK(xc_notes_chord(&x, &c) == -1, "SCALE mode: none");
}

/* ------------------------------------------------------------------------------------- 0.4: the sequencer --- */
/* MIDI with the time it went out (cur_t: the test's clock) */
static uint32_t cur_t;
static struct { uint32_t t; uint8_t st, d1, d2; } ev[4096];
static uint32_t nev;
static void track_t(void *ctx, uint32_t st, uint32_t d1, uint32_t d2)
{
    track(ctx, st, d1, d2);
    if (nev < sizeof ev / sizeof ev[0]) {
        ev[nev].t = cur_t;
        ev[nev].st = (uint8_t)st;
        ev[nev].d1 = (uint8_t)d1;
        ev[nev].d2 = (uint8_t)d2;
        nev++;
    }
}
static void ev_clr(void) { nev = 0; clr(); memset(on_now, 0, sizeof on_now); }
/* the times note n went on (on = 1) or off (0), as "1000 3000" */
static const char *times(uint32_t n, int on)
{
    static char b[256];
    uint32_t i;
    b[0] = 0;
    for (i = 0; i < nev; i++) {
        int is_on = (ev[i].st & 0xF0) == 0x90 && ev[i].d2, is_off = (ev[i].st & 0xF0) == 0x80;
        if (ev[i].d1 == n && ((on && is_on) || (!on && is_off)))
            snprintf(b + strlen(b), sizeof b - strlen(b), "%s%u", b[0] ? " " : "", ev[i].t);
    }
    return b;
}
static void run_to(xc_t *x, uint32_t t1)
{
    for (; cur_t < t1; cur_t++)
        xc_poll(x, cur_t);
}
static const char *step_label(xc_t *x, uint32_t s)
{
    static xc_chord_t c;
    return xc_step_chord(x, s, &c) ? "(none)" : c.label;
}
static uint32_t step_note(xc_t *x, uint32_t s, uint32_t i)
{
    xc_chord_t c;
    return xc_step_chord(x, s, &c) || i >= c.n ? 0u : c.note[i];
}

static void test_seq_list(void)
{
    static xc_t x;
    uint32_t i;
    xc_init(&x, cap, 0);
    CHECK(xc_seq_nitems(&x) == 22, "C major: 7 chords + 15 notes (%u)", xc_seq_nitems(&x));
    CHECK(!strcmp(step_label(&x, 0), "C (I)") && step_note(&x, 0, 0) == 60 && step_note(&x, 0, 2) == 67,
          "item 0: C (I), C4 E4 G4 (WHITE mode's F3 key) (%s)", step_label(&x, 0));
    {
        static const char *const W[7] = {"C (I)", "Dm (ii)", "Em (iii)", "F (IV)", "G (V)", "Am (vi)", "Bdim (vii\xB0)"};
        for (i = 0; i < 7; i++) {
            x.seq[0].idx = (uint8_t)i;
            CHECK(!strcmp(step_label(&x, 0), W[i]), "item %u: %s (%s)", i, W[i], step_label(&x, 0));
        }
    }
    x.seq[0].idx = 7;
    CHECK(!strcmp(step_label(&x, 0), "C (1)") && step_note(&x, 0, 0) == 60, "item 7: the note C4 (%s)",
          step_label(&x, 0));
    x.seq[0].idx = 8;
    CHECK(!strcmp(step_label(&x, 0), "D (2)") && step_note(&x, 0, 0) == 62, "item 8: D4");
    x.seq[0].idx = 21;
    CHECK(step_note(&x, 0, 0) == 84, "item 21: C6, two octaves up (%u)", step_note(&x, 0, 0));
    for (i = 0; i < 40; i++)
        xc_step_edit(&x, 1, 0, 1);
    CHECK(x.seq[1].idx == 21 && x.seq[1].on, "K1 stops at the list's end; the step turns on");
    xc_set_scale(&x, 14);                             /* minor pentatonic: 7 chords + 11 notes */
    CHECK(xc_seq_nitems(&x) == 18 && step_note(&x, 0, 0) == 84, "minor penta: 18 items, item 21 plays the last (%u)",
          step_note(&x, 0, 0));
    x.seq[0].idx = 12;
    CHECK(step_note(&x, 0, 0) == 72, "minor penta item 12: C5 (%u)", step_note(&x, 0, 0));
    x.seq[0].idx = 9;
    CHECK(!strcmp(step_label(&x, 0), "F (4)") && step_note(&x, 0, 0) == 65, "minor penta item 9: F4 (%s)",
          step_label(&x, 0));
    x.seq[0].idx = 0;
    CHECK(!strcmp(step_label(&x, 0), "Cm (i)"), "minor penta's chords: natural minor's (%s)", step_label(&x, 0));
    xc_set_scale(&x, 1);                              /* A minor: from A3 */
    xc_set_root(&x, 9);
    CHECK(!strcmp(step_label(&x, 0), "Am (i)") && step_note(&x, 0, 0) == 57, "A minor item 0: Am (i) from A3");
    x.seq[0].idx = 4;
    CHECK(!strcmp(step_label(&x, 0), "Em (v)"), "A minor item 4: Em (v) (%s)", step_label(&x, 0));
    x.seq[0].idx = 7;
    CHECK(!strcmp(step_label(&x, 0), "A (1)") && step_note(&x, 0, 0) == 57, "A minor item 7: A3");
    xc_set_scale(&x, 7);                              /* A harmonic minor: E (V), G#dim */
    x.seq[0].idx = 4;
    CHECK(!strcmp(step_label(&x, 0), "E (V)"), "A harmonic minor item 4: E (V) (%s)", step_label(&x, 0));
    x.seq[0].idx = 6;
    CHECK(!strcmp(step_label(&x, 0), "G#dim (vii\xB0)"), "item 6: G#dim (%s)", step_label(&x, 0));
    xc_set_scale(&x, 4);                              /* A lydian: B (II) */
    x.seq[0].idx = 1;
    CHECK(!strcmp(step_label(&x, 0), "B (II)"), "A lydian item 1: B (II) (%s)", step_label(&x, 0));
    /* the modifiers, as WHITE mode's black keys */
    xc_set_scale(&x, 0);
    xc_set_root(&x, 0);
    x.seq[2].idx = 0;
    xc_step_mod(&x, 2, XM_SEVEN);
    CHECK(!strcmp(step_label(&x, 2), "Cmaj7 (I)") && x.seq[2].on, "7: Cmaj7, on (%s)", step_label(&x, 2));
    xc_step_mod(&x, 2, XM_INV1);
    CHECK(step_note(&x, 2, 0) == 64 && x.seq[2].ks.inv == 1, "INV1: E in the bass (%u)", step_note(&x, 2, 0));
    xc_step_mod(&x, 2, XM_OCT_UP);
    CHECK(step_note(&x, 2, 0) == 76, "OCT+: an octave up (%u)", step_note(&x, 2, 0));
    xc_step_mod(&x, 2, XM_TRIAD);
    xc_step_mod(&x, 2, XM_TRIAD);
    CHECK(x.seq[2].ks.cplx == XC_SIX, "TRIAD twice: the 6");
    xc_step_mod(&x, 2, XM_CLEAR);
    CHECK(!strcmp(step_label(&x, 2), "C (I)") && step_note(&x, 2, 0) == 60, "CLEAR: C (I) again");
    x.seq[2].idx = 9;                                 /* a note: the octave applies */
    xc_step_mod(&x, 2, XM_OCT_DN);
    CHECK(step_note(&x, 2, 0) == 52, "a note step, OCT-: E3 (%u)", step_note(&x, 2, 0));
    /* K2: 1..16, INF; K3 1..127; K4 off, 0..127 */
    xc_step_edit(&x, 3, 1, 30);
    CHECK(x.seq[3].len == XC_LEN_INF, "K2 past 16: INF");
    xc_step_edit(&x, 3, 1, -1);
    CHECK(x.seq[3].len == 16, "K2 back: 16");
    xc_step_edit(&x, 3, 1, -40);
    CHECK(x.seq[3].len == 1, "K2 stops at 1");
    xc_step_edit(&x, 3, 2, 100);
    CHECK(x.seq[3].vel == 127, "K3 stops at 127");
    xc_step_edit(&x, 3, 2, -300);
    CHECK(x.seq[3].vel == 1, "K3 stops at 1");
    xc_step_edit(&x, 3, 3, 1);
    CHECK(x.seq[3].cc == 0, "K4 from off: 0");
    xc_step_edit(&x, 3, 3, -1);
    CHECK(x.seq[3].cc == XC_CC_OFF, "K4 left of 0: off");
    xc_step_edit(&x, 3, 3, 500);
    CHECK(x.seq[3].cc == 127, "K4 stops at 127");
}

static void test_seq_play(void)
{
    static xc_t x;
    xc_init(&x, track_t, 0);
    ev_clr();
    cur_t = 0;
    /* step 1: C4 (item 7) 1 step; step 5: E4 2 steps at 90 with CC 64; step 9: G4 16 steps (ties into the next
     * pass); step 16: C5 INF; 120 bpm: a step 125 ms */
    x.seq[0] = (xc_step_t){1, 7, 1, 100, XC_CC_OFF, {0, 0, 0, 0}};
    x.seq[4] = (xc_step_t){1, 9, 2, 90, 64, {0, 0, 0, 0}};
    x.seq[8] = (xc_step_t){1, 11, 16, 100, XC_CC_OFF, {0, 0, 0, 0}};
    x.seq[15] = (xc_step_t){1, 14, XC_LEN_INF, 100, XC_CC_OFF, {0, 0, 0, 0}};
    x.seq[12] = (xc_step_t){0, 0, 4, 100, XC_CC_OFF, {0, 0, 0, 0}};   /* (off: nothing) */
    run_to(&x, 1000);
    xc_seq_play(&x, cur_t);
    CHECK(x.seq_run && !strcmp(times(60, 1), "1000"), "PLAY: step 1 at once (%s)", times(60, 1));
    run_to(&x, 5000);
    CHECK(!strcmp(times(60, 1), "1000 3000") && !strcmp(times(60, 0), "1125 3125"),
          "C4: 1 step (125 ms at 120 bpm), each pass (on %s, off %s)", times(60, 1), times(60, 0));
    CHECK(!strcmp(times(64, 1), "1500 3500") && !strcmp(times(64, 0), "1750 3750"), "E4: 2 steps (on %s, off %s)",
          times(64, 1), times(64, 0));
    CHECK(strstr(out, "B0 1 64,90 64 90,") != 0, "step 5: CC 1 = 64 before its note, velocity 90");
    CHECK(!strcmp(times(67, 1), "2000 4000") && !strcmp(times(67, 0), "4000"), "G4: 16 steps, tied into the next pass "
          "(on %s, off %s)", times(67, 1), times(67, 0));
    CHECK(strstr(out, "80 67 0,90 67 100,") != 0, "the tie: off before the new on, the same tick");
    CHECK(!strcmp(times(72, 1), "2875") && !strcmp(times(72, 0), ""), "C5 INF: on its first pass only, never off (%s)",
          times(72, 1));
    CHECK(!strcmp(times(48, 1), "") && x.seq_pos == 15, "an off step plays nothing; at 4,999 ms step 16 (%d)",
          x.seq_pos);
    xc_seq_play(&x, cur_t);                           /* stop */
    CHECK(!x.seq_run && count_on() == 0 && !strcmp(times(72, 0), "5000") && !xc_any_sounding(&x),
          "PLAY again: stopped, every note off (C5 off at %s)", times(72, 0));
    /* 133 bpm: the tempo kept over many steps (no drift: 16 steps x 15000 / 133 ms) */
    ev_clr();
    xc_set_bpm(&x, 133);
    xc_seq_play(&x, cur_t);
    {
        uint32_t t0 = cur_t;
        run_to(&x, t0 + 4u * 16u * 15000u / 133u + 10u);
        {   /* (pass k at the first ms when ms x 133 >= k x 96 ticks x 2,500) */
            char want[64];
            snprintf(want, sizeof want, "%u %u %u %u %u", t0, t0 + 1805, t0 + 3610, t0 + 5414, t0 + 7219);
            CHECK(!strcmp(times(60, 1), want), "133 bpm: a pass every 1,804.5 ms, to the ms (%s, want %s)",
                  times(60, 1), want);
        }
    }
    xc_seq_stop(&x);
    /* panic (REC): every voice off, INF starts again on its next pass */
    ev_clr();
    xc_set_bpm(&x, 120);
    xc_seq_play(&x, cur_t);
    run_to(&x, cur_t + 16 * 125);
    xc_panic(&x);
    CHECK(count_on() == 0 && x.seq_run, "REC (panic): all off, still running");
    run_to(&x, cur_t + 16 * 125);
    CHECK(on_now[72] == 1, "INF again after a panic");
    xc_seq_stop(&x);
    CHECK(count_on() == 0, "stop: all off");
    /* the audition: stopped, a step held sounds; edits sound at once; let go: off */
    ev_clr();
    xc_step_audition(&x, 4, 1, cur_t);
    CHECK(on_now[64] == 1, "audition: E4 sounds");
    xc_step_edit(&x, 4, 0, 1);
    CHECK(on_now[64] == 0 && on_now[65] == 1, "K1 while held: F4 now");
    xc_step_audition(&x, 4, 0, cur_t);
    CHECK(count_on() == 0, "let go: off");
    /* the strum applies to a step's chord */
    ev_clr();
    xc_set_strum(&x, 20, XC_UP);
    x.seq[0] = (xc_step_t){1, 0, 1, 100, XC_CC_OFF, {0, 0, 0, 0}};
    xc_seq_play(&x, cur_t);
    {
        uint32_t t0 = cur_t;
        run_to(&x, t0 + 60);
        CHECK(nev >= 3 && ev[0].t == t0 && ev[1].t == t0 + 20 && ev[2].t == t0 + 40 && ev[2].d1 == 67,
              "a chord step strummed 20 ms (%u %u %u)", ev[0].t - t0, ev[1].t - t0, ev[2].t - t0);
    }
    xc_seq_stop(&x);
    xc_set_strum(&x, 0, XC_UP);
}

static void test_seq_ext(void)
{
    static xc_t x;
    uint32_t i;
    xc_init(&x, track_t, 0);
    ev_clr();
    cur_t = 100;
    x.seq[0] = (xc_step_t){1, 7, 1, 100, XC_CC_OFF, {0, 0, 0, 0}};
    x.seq[4] = (xc_step_t){1, 9, 3, 100, XC_CC_OFF, {0, 0, 0, 0}};
    x.seq[2] = (xc_step_t){1, 8, XC_LEN_INF, 100, XC_CC_OFF, {0, 0, 0, 0}};
    xc_set_sync(&x, XC_SYNC_EXT);
    for (i = 0; i < 30; i++)
        xc_clock(&x, 0xF8, cur_t++);
    xc_clock(&x, 0xFA, cur_t++);
    for (i = 0; i < 30; i++)
        xc_clock(&x, 0xF8, cur_t++);
    CHECK(nev == 0 && !x.seq_run, "EXT, not armed: clock and Start do nothing");
    xc_seq_play(&x, cur_t);
    CHECK(x.seq_armed && !x.seq_run, "PLAY in EXT: armed, waiting");
    for (i = 0; i < 30; i++)
        xc_clock(&x, 0xF8, cur_t++);
    CHECK(nev == 0, "armed: the clock alone does not start it");
    ev_clr();
    xc_clock(&x, 0xFA, cur_t = 1000);
    CHECK(x.seq_run && nev == 0, "Start: running, nothing until the first clock");
    for (i = 0; i < 48; i++) {                        /* clock k at 1000 + 10 k ms (a fast 250 bpm) */
        cur_t = 1000 + 10 * i;
        xc_clock(&x, 0xF8, cur_t);
    }
    CHECK(!strcmp(times(60, 1), "1000") && !strcmp(times(60, 0), "1060"), "step 1 on the first clock, off 6 "
          "clocks later (%s / %s)", times(60, 1), times(60, 0));
    CHECK(!strcmp(times(64, 1), "1240") && !strcmp(times(64, 0), "1420"), "step 5 on clock 24 (%s), 3 steps long "
          "(off %s)", times(64, 1), times(64, 0));
    CHECK(!strcmp(times(62, 1), "1120"), "step 3 (INF) on clock 12 (%s)", times(62, 1));
    xc_clock(&x, 0xFC, cur_t += 10);
    CHECK(!x.seq_run && x.seq_armed && count_on() == 0, "Stop: stopped, every note off, still armed");
    ev_clr();
    xc_clock(&x, 0xFB, cur_t += 10);
    for (i = 0; i < 18; i++)
        xc_clock(&x, 0xF8, cur_t += 10);
    CHECK(x.seq_run && x.seq_pos == 10, "Continue: on from where it stopped (clock 48: step 9; 18 clocks on: "
          "step 11, %d)", x.seq_pos + 1);
    xc_seq_play(&x, cur_t);
    CHECK(!x.seq_armed && !x.seq_run && count_on() == 0, "PLAY again: disarmed, stopped, all off");
    xc_seq_play(&x, cur_t);
    xc_clock(&x, 0xFA, cur_t);
    xc_set_sync(&x, XC_SYNC_INT);
    CHECK(!x.seq_run && !x.seq_armed && count_on() == 0, "INT again: stopped, disarmed");
    for (i = 0; i < 12; i++)
        xc_clock(&x, 0xF8, cur_t++);
    CHECK(!x.seq_run, "INT ignores the clock");
}

static void draw_all(xc_app_t *a, uint32_t t)
{
    screen[0] = 0;
    xc_app_tick(a, t);
    a->toast[0] = 0;
    xc_app_draw(a, 1);
}

/* 0.4.2: the steps are the 16 white keys, the black keys modifiers; every value turned shows big; an end step
 * sets the length (round the loop; tapped twice: INF); the held step's length lit on the keys and the columns */
static void test_seq_app(void)
{
    static xc_app_t a, b;
    static const uint8_t W[16] = {F3, G3, A3, B3, C4, D4, E4, F4, G4, A4, B4, C5, D5, E5, F5, G5};
    uint32_t t = 0, i;
    psaves = saves = 0;
    xc_app_init(&a, &PL, 0, 0, 0, 0, 0);
    xc_app_key(&a, C4, 1, 100);                       /* (held from PERFORMANCE: its note-off still goes out) */
    xc_app_button(&a, XB_SEQ, 1);
    clr();
    xc_app_key(&a, C4, 0, 0);
    CHECK(!strcmp(out, "80 60 0,80 64 0,80 67 0,") && !a.x.seq[4].on, "a key held before the page ends as usual (%s)",
          out);
    xc_app_tick(&a, t += 10);
    CHECK(a.page == XP_SEQ && lb[XB_SEQ] == XL_LIT && lk[F3] == XL_OFF && lk[G5] == XL_OFF && lk[Fs3] == XL_OFF &&
          lk[As4] == XL_OFF, "SEQ: the 16 white keys are the steps (empty: dark), the black keys dark");
    clr();
    xc_app_key(&a, F3, 1, 100);                       /* a tap: step 1 on (it sounds while held: stopped) */
    CHECK(!strcmp(out, "90 60 100,90 64 100,90 67 100,"), "a step held sounds while stopped (%s)", out);
    xc_app_key(&a, F3, 0, 0);
    xc_app_tick(&a, t += 10);
    CHECK(a.x.seq[0].on && lk[F3] == XL_SCALE && count_on() == 0, "tap: step 1 on, lit at the in-scale level");
    xc_app_key(&a, F3, 1, 100);
    xc_app_key(&a, F3, 0, 0);
    CHECK(!a.x.seq[0].on, "tap again: off");
    xc_app_key(&a, F3, 1, 100);
    xc_app_key(&a, F3, 0, 0);
    clr();
    xc_app_key(&a, G5, 1, 100);                       /* G5: step 16 (the top white key) */
    xc_app_key(&a, G5, 0, 0);
    xc_app_key(&a, Cs5, 1, 100);                      /* a black key, nothing held: nothing */
    xc_app_key(&a, Cs5, 0, 0);
    CHECK(a.x.seq[15].on && !strcmp(out, "90 60 100,90 64 100,90 67 100,80 60 0,80 64 0,80 67 0,"),
          "G5 is step 16; a black key alone does nothing (%s)", out);
    xc_app_key(&a, G5, 1, 100);
    xc_app_key(&a, G5, 0, 0);
    /* step 2 (G3) held: every knob shows its value big, the columns too; K1 sounds the new chord (AUDITION) */
    xc_app_key(&a, G3, 1, 100);
    clr();
    xc_app_enc(&a, XK_K1, 1);
    draw_all(&a, t += 10);
    CHECK(!strcmp(xc_app_big, "Dm (ii)") && strstr(screen, "STEP 2: D4 F4 A4") && strstr(out, "80 60 0") &&
          strstr(out, "90 62 100"), "K1: Dm (ii), big, and it sounds (%s; %s)", xc_app_big, out);
    xc_app_enc(&a, XK_K2, 3);
    draw_all(&a, t += 10);
    CHECK(a.x.seq[1].len == 4 && !strcmp(xc_app_big, "LENGTH: 4") && strstr(screen, "STEP 2: Dm"),
          "K2: LENGTH: 4 (%s)", xc_app_big);
    CHECK(lk[G3] == XL_LIT && lk[A3] == XL_LIT && lk[B3] == XL_LIT && lk[C4] == XL_LIT && lk[D4] == XL_OFF &&
          lk[F3] == XL_SCALE, "its length lit on the keys: steps 2..5");
    xc_app_enc(&a, XK_K3, -2);                        /* (fast: 4 a click) */
    draw_all(&a, t += 10);
    CHECK(a.x.seq[1].vel == 92 && !strcmp(xc_app_big, "VEL: 92"), "K3: VEL: 92 (%s)", xc_app_big);
    xc_app_enc(&a, XK_K4, 16);                        /* (fast: off + 16 x 4 = 63) */
    draw_all(&a, t += 10);
    CHECK(a.x.seq[1].cc == 63 && !strcmp(xc_app_big, "CC 1: 63"), "K4: CC 1: 63 (%s)", xc_app_big);
    xc_app_enc(&a, XK_K4, -70);
    draw_all(&a, t += 10);
    CHECK(a.x.seq[1].cc == XC_CC_OFF && !strcmp(xc_app_big, "CC: OFF"), "K4 left of 0: CC: OFF (%s)", xc_app_big);
    xc_app_key(&a, As3, 1, 100);                      /* black keys: the held step's modifiers (9, INV2) */
    xc_app_key(&a, As3, 0, 0);
    xc_app_key(&a, Gs4, 1, 100);
    xc_app_key(&a, Gs4, 0, 0);
    draw_all(&a, t += 10);
    CHECK(a.x.seq[1].ks.cplx == XC_NINE && a.x.seq[1].ks.inv == 2 && !strcmp(xc_app_big, "Dm9 (ii)") &&
          lk[As3] == XL_GLOW && lk[Gs4] == XL_GLOW && lk[Gs3] == XL_OFF,
          "black keys: 9 and INV2 on the held step, shown dim on their keys (%s)", xc_app_big);
    xc_app_key(&a, G3, 0, 0);
    draw_all(&a, t += 10);
    CHECK(a.x.seq[1].on && count_on() == 0 && lk[A3] == XL_OFF, "let go: no toggle, the audition ends, the span "
          "dark again");
    /* the length by an end step: step 1 held, F4 (step 8): 8; F4 again at once: INF; wrap: 13 held, G3 (2): 6 */
    xc_app_key(&a, F3, 1, 100);
    a.now += 100;
    xc_app_key(&a, F4, 1, 100);
    xc_app_key(&a, F4, 0, 0);
    draw_all(&a, t += 10);
    CHECK(a.x.seq[0].len == 8 && !a.x.seq[7].on && !strcmp(xc_app_big, "LENGTH: 8"), "step 1 held, F4 pressed: "
          "LENGTH: 8, step 8 not toggled (%s)", xc_app_big);
    for (i = 0; i < 16; i++)
        if ((lk[W[i]] == XL_LIT) != (i < 8))
            break;
    CHECK(i == 16, "steps 1..8 lit while step 1 is held (key %u)", i + 1);
    a.now = t + 200;
    xc_app_key(&a, F4, 1, 100);                       /* again within 400 ms: INF */
    xc_app_key(&a, F4, 0, 0);
    draw_all(&a, t += 10);
    for (i = 0; i < 16 && lk[W[i]] == XL_LIT; i++)
        ;
    CHECK(a.x.seq[0].len == XC_LEN_INF && !strcmp(xc_app_big, "LENGTH: INF") && i == 16, "F4 tapped twice: INF, all "
          "16 lit (%s)", xc_app_big);
    a.now = t += 1000;
    xc_app_key(&a, F4, 1, 100);                       /* (late: a plain end step again) */
    xc_app_key(&a, F4, 0, 0);
    CHECK(a.x.seq[0].len == 8, "F4 pressed later: 8 again");
    xc_app_key(&a, F3, 0, 0);
    CHECK(a.x.seq[0].on, "step 1 let go: still on (no toggle)");
    xc_app_key(&a, D5, 1, 100);
    a.now += 100;
    xc_app_key(&a, G3, 1, 100);
    xc_app_key(&a, G3, 0, 0);
    xc_app_key(&a, D5, 0, 0);
    CHECK(a.x.seq[12].len == 6 && a.x.seq[12].on && a.x.seq[1].len == 4, "13 held, 2 pressed: round the loop, 6");
    /* two steps pressed together: held together, both edited */
    a.now = t += 500;
    xc_app_key(&a, B3, 1, 100);
    xc_app_key(&a, C4, 1, 100);
    xc_app_enc(&a, XK_K3, -1);
    xc_app_key(&a, B3, 0, 0);
    xc_app_key(&a, C4, 0, 0);
    CHECK(a.x.seq[3].vel == 99 && a.x.seq[4].vel == 99 && a.x.seq[3].on && a.x.seq[4].on && a.x.seq[3].len == 1,
          "B3 and C4 pressed together: both edited, no length");
    /* AUDITION: a K1 change sounds for the step's length at most (1 step: 125 ms), held or not; off: silent */
    xc_app_key(&a, F3, 1, 100);
    a.now += 100;
    xc_app_key(&a, G3, 1, 100);                       /* (step 1: length 2) */
    xc_app_key(&a, G3, 0, 0);
    clr();
    xc_app_enc(&a, XK_K1, 1);
    CHECK(strstr(out, "90 62 100") != 0, "K1: the new chord sounds (%s)", out);
    for (i = 0; i < 260; i++)
        xc_app_tick(&a, ++t);
    CHECK(count_on() == 0, "held, it ends after the step's length (2 steps, 250 ms)");
    xc_app_key(&a, F3, 0, 0);
    xc_set_audition(&a.x, 0);
    xc_app_key(&a, F3, 1, 100);
    clr();
    xc_app_enc(&a, XK_K1, -1);
    CHECK(nout == 0 && a.x.seq[0].idx == 0, "AUDITION off: a step and K1 silent (%s)", out);
    xc_app_key(&a, F3, 0, 0);
    xc_set_audition(&a.x, 1);
    /* PLAY: running; the playing step lit; K1 on a held step sounds beside the running notes */
    xc_app_tick(&a, t += 2100);
    saves = psaves = 0;
    xc_app_button(&a, XB_PLAY, 1);
    xc_app_tick(&a, t);
    CHECK(a.x.seq_run && lb[XB_PLAY] == XL_LIT && lk[F3] == XL_LIT && !strcmp(a.toast, "SEQ: PLAY"),
          "PLAY: running, PLAY lit, step 1 lit");
    for (i = 0; i < 300; i++)
        xc_app_tick(&a, ++t);
    CHECK(a.x.seq_pos == 2 && lk[A3] == XL_LIT && lk[F3] == XL_SCALE, "at 300 ms: step 3 (%d)", a.x.seq_pos + 1);
    clr();
    xc_app_key(&a, E5, 1, 100);                       /* step 14 held while running: no sound */
    CHECK(nout == 0, "a step pressed while running: silent");
    xc_app_enc(&a, XK_K1, 4);
    CHECK(strstr(out, "90 67 100") != 0 && a.x.seq_run, "K1 while running: G (V) sounds, it runs on (%s)", out);
    xc_app_key(&a, E5, 0, 0);
    for (i = 0; i < 3000; i++)
        xc_app_tick(&a, ++t);
    CHECK(saves == 0 && psaves == 0, "no autosave while it runs");
    xc_app_button(&a, XB_PLAY, 1);
    xc_app_tick(&a, t += 10);
    CHECK(!a.x.seq_run && lb[XB_PLAY] == XL_GLOW && count_on() == 0, "PLAY again: stopped, all off");
    xc_app_tick(&a, t += 2100);
    CHECK(psaves == 1 && psaved_n == XC_STORE_SIZE, "stopped: the sequence saved with the slots (%d)", psaves);
    xc_app_init(&b, &PL, saved, saved_n, psaved, psaved_n, 0);
    CHECK(b.x.seq[1].ks.cplx == XC_NINE && b.x.seq[1].idx == 1 && b.x.seq[0].len == 2 && b.x.seq[12].len == 6 &&
          b.x.seq[13].on && !b.x.seq[7].on, "a new app from the save: the sequence back");
    xc_app_button(&a, XB_SAVE, 1);
    CHECK(a.pre[0].used && a.pre[0].seq[1].ks.cplx == XC_NINE, "SAVE: the sequence in the slot");
    xc_app_enc(&a, XK_SELECT, 1);
    xc_app_button(&a, XB_SAVE, 1);
    a.x.seq[0].on = 0;
    xc_app_enc(&a, XK_SELECT, -1);
    CHECK(a.x.seq[0].on && a.x.seq[1].ks.cplx == XC_NINE, "slot 1 again: its sequence");
    a.x.seq[3].vel = 5;
    CHECK(!xc_preset_same(&a.x, &a.pre[0]), "a step changed: the slot differs (*)");
    /* EXT: PLAY arms; the PLAY light dimmer while waiting; MIDI Start / clock run it */
    xc_set_sync(&a.x, XC_SYNC_EXT);
    xc_app_button(&a, XB_PLAY, 1);
    xc_app_tick(&a, t += 10);
    CHECK(a.x.seq_armed && lb[XB_PLAY] == XL_SCALE && !strcmp(a.toast, "SEQ: EXT ARMED"), "EXT: PLAY arms");
    clr();
    xc_app_midi_in(&a, 0xFA, 0, 0);
    xc_app_midi_in(&a, 0xF8, 0, 0);
    CHECK(a.x.seq_run && strstr(out, "90 60 100") != 0, "MIDI Start + clock: step 1 (%s)", out);
    xc_app_button(&a, XB_SEQ, 1);
    CHECK(a.page == XP_PERF && a.x.seq_run, "SEQ again: PERFORMANCE, the sequencer runs on");
    xc_app_release(&a);
    CHECK(!a.x.seq_run && !a.x.seq_armed, "release (switched away): stopped");
}

/* 0.3's flash (settings version 2 + 16 unpacked slots) taken; the packed record round trip; the sizes */
static void test_store(void)
{
    static xc_app_t a;
    static xc_preset_t pr[XC_NPRESETS], p2[XC_NPRESETS];
    static uint8_t raw[XC_PRESET_V3 * XC_NPRESETS], st[XC_STORE_SIZE];
    static xc_t x, y;
    xc_settings_t s;
    uint32_t i, j;
    CHECK(sizeof(xc_settings_t) == 220 && XC_SETTINGS_V2 + 4u == sizeof(xc_settings_t), "settings 220 B (v2: 216)");
    CHECK(sizeof(xc_preset_t) == XC_PRESET_V3 + XC_NSTEPS * sizeof(xc_step_t), "a slot: 0.3's + the sequence");
    CHECK(XC_STORE_SIZE == 2936 && sizeof(xc_settings_t) + XC_STORE_SIZE <= 3840u,
          "the standalone's record (settings + packed slots, %u B) fits its sector's 3,840",
          (unsigned)(sizeof(xc_settings_t) + XC_STORE_SIZE));
    CHECK(XC_STORE_SIZE <= 8176u, "the dock's bank takes it");
    xc_defaults(&s);
    s.version = 2;
    s.size = XC_SETTINGS_V2;
    s.sk[E4].cplx = XC_SEVEN;
    s.preset = 2;
    s.sound = 9;                                      /* (past v2's end: never read) */
    memset(raw, 0, sizeof raw);
    for (i = 0; i < XC_NPRESETS; i++) {
        xc_preset_t q;
        memset(&q, 0, sizeof q);
        q.used = i == 2 || i == 5;
        q.root = (uint8_t)i % 12;
        q.wk[1].cplx = XC_NINE;
        memcpy(raw + XC_PRESET_V3 * i, &q, XC_PRESET_V3);
    }
    saves = psaves = 0;
    xc_app_init(&a, &PL, &s, XC_SETTINGS_V2, raw, sizeof raw, 0);
    CHECK(a.x.s.sk[E4].cplx == XC_SEVEN && a.x.s.preset == 2 && a.x.s.sound == XC_SND_OFF && a.x.s.bpm == 120 &&
          a.x.s.seqcc == 1 && a.x.s.sync == XC_SYNC_INT, "0.3's settings: taken, the new ones default");
    CHECK(a.pre[2].used && a.pre[5].used && !a.pre[0].used && a.pre[5].root == 5 && a.pre[2].wk[1].cplx == XC_NINE &&
          !a.pre[2].seq[0].on && a.pre[2].seq[0].len == 1 && a.pre[2].seq[0].vel == 100 &&
          a.pre[2].seq[0].cc == XC_CC_OFF, "0.3's slots: taken, their sequences empty");
    xc_app_tick(&a, 2100);
    CHECK(saves == 1 && saved_n == sizeof(xc_settings_t) && ((xc_settings_t *)saved)->version == 3 && psaves == 1 &&
          psaved_n == XC_STORE_SIZE, "saved again: settings v3, the slots packed");
    xc_app_init(&a, &PL, &s, XC_SETTINGS_V2, raw, sizeof raw - 1, 0);
    CHECK(!a.pre[2].used, "a wrong size: no slots");
    /* round trip: every field */
    xc_init(&x, 0, 0);
    xc_init(&y, 0, 0);
    for (i = 0; i < XC_NPRESETS; i++) {
        memset(&pr[i], 0, sizeof pr[i]);
        pr[i].used = i & 1;
        pr[i].mode = (uint8_t)(i % 3);
        pr[i].scale = (uint8_t)i;
        pr[i].root = (uint8_t)(i % 12);
        for (j = 0; j < XC_NKEYS; j++)
            pr[i].sk[j] = (xc_keyset_t){(uint8_t)((i + j) % 6), (uint8_t)(j % 4), (uint8_t)(j % 3), (int8_t)(j % 5) - 2};
        for (j = 0; j < XC_NWHITE; j++)
            pr[i].wk[j] = (xc_keyset_t){(uint8_t)(j % 6), (uint8_t)((i + j) % 4), (uint8_t)(i % 3), (int8_t)(i % 5) - 2};
        for (j = 0; j < 8; j++)
            pr[i].ccnum[j] = (uint8_t)(i * 8 + j);
        for (j = 0; j < XC_NSTEPS; j++)
            pr[i].seq[j] = (xc_step_t){(uint8_t)(j & 1), (uint8_t)(i + j), (uint8_t)(1 + (i + j) % 17),
                                       (uint8_t)(1 + i * j % 127), (uint8_t)(j == 3 ? XC_CC_OFF : i + j),
                                       {(uint8_t)(j % 6), (uint8_t)(j % 4), (uint8_t)(j % 3), (int8_t)(j % 5) - 2}};
    }
    for (j = 0; j < XC_NSTEPS; j++)
        x.seq[j] = pr[3].seq[XC_NSTEPS - 1 - j];
    xc_store_pack(&x, pr, st);
    CHECK(xc_store_unpack(&y, p2, st, sizeof st) == 0 && !memcmp(pr, p2, sizeof pr) && !memcmp(x.seq, y.seq, sizeof x.seq),
          "packed and back: the same slots and sequence");
    st[0] ^= 1;
    CHECK(xc_store_unpack(&y, p2, st, sizeof st) < 0 && xc_store_unpack(&y, p2, st + 1, sizeof st - 1) < 0,
          "a bad magic or size: not taken");
}

/* the preview sound: every patch sounds, 8 voices at full velocity stay under full scale, they end after the
 * release, the oldest is stolen; OFF is silent; the app feeds it what it sends */
/* 0.4.1: the platform's timer ISR runs the sequencer (isr_poll; the main loop's busy calls hold it off), the screen
 * a band a call (draw_slices) */
static void test_isr_slices(void)
{
    static xc_app_t a;
    static xc_plat_t P2;
    uint32_t t = 0, i, calls;
    P2 = PL;
    P2.isr_poll = 1;
    P2.draw_slices = 1;
    xc_app_init(&a, &P2, 0, 0, 0, 0, 0);
    xc_app_button(&a, XB_SEQ, 1);
    for (i = 0; i < 4; i++) {                         /* steps 1..4 on */
        xc_app_key(&a, F3 + 2 * i - (i == 3), 1, 100);
        xc_app_key(&a, F3 + 2 * i - (i == 3), 0, 0);
    }
    xc_app_button(&a, XB_PLAY, 1);
    for (i = 0; i < 300; i++)
        xc_app_tick(&a, ++t);
    CHECK(a.x.seq_run && a.x.seq_pos == 0, "isr_poll: the main loop's tick leaves the sequencer alone (%d)", a.x.seq_pos);
    for (i = 0; i < 300; i++)
        xc_app_isr(&a, ++t);
    CHECK(a.x.seq_pos == 4, "xc_app_isr runs it: the 600 ms played (step %d)", a.x.seq_pos + 1);
    a.busy = 1;
    for (i = 0; i < 100; i++)
        xc_app_isr(&a, ++t);
    CHECK(a.x.seq_pos == 4 && !xc_app_isr_clock(&a, 0xF8, t), "busy: the ISR waits (clock refused)");
    a.busy = 0;
    xc_app_isr(&a, ++t);
    CHECK(a.x.seq_pos == 5, "not busy: it catches up (step %d)", a.x.seq_pos + 1);
    CHECK(xc_app_isr_clock(&a, 0xF8, t) == 1, "a clock taken (INT: ignored)");
    /* a band a call: the SEQUENCER page's frame in 4 calls (top, the head, the columns' two halves) */
    xc_app_draw(&a, 1);
    xc_app_enc(&a, XK_ALGORITHM, 1);                  /* (everything dirty) */
    a.now = t += 100;
    a.toast[0] = 0;
    screen[0] = 0;
    for (calls = 0; calls < 10; calls++) {
        xc_app_draw(&a, 0);
        if (!a.drawing)
            break;
    }
    CHECK(calls == 3 && strstr(screen, "C# MAJOR") && strstr(screen, "INT 120 BPM  PLAYING"),
          "draw_slices: a full frame in 4 calls (%u)", calls + 1);
    xc_app_release(&a);
}

/* 0.4.2: every octave -3..+3; past MIDI's range a chord drops its notes, a single note folds back by octaves */
static void test_octaves(void)
{
    static xc_t x;
    static xc_preset_t pr[XC_NPRESETS], p2[XC_NPRESETS];
    static uint8_t st[XC_STORE_SIZE];
    xc_chord_t c;
    uint32_t i;
    xc_init(&x, cap, 0);
    xc_set_goct(&x, 5);
    CHECK(x.s.goct == 3, "OCT+ up to +3");
    xc_set_goct(&x, -7);
    CHECK(x.s.goct == -3, "OCT- down to -3");
    xc_set_goct(&x, 0);
    xc_select(&x, C4);
    for (i = 0; i < 5; i++)
        xc_edit(&x, XE_OCT, 1);
    CHECK(x.s.sk[C4].oct == 3, "EDIT K3: +3");
    xc_set_mode(&x, XC_MODE_WHITE);                   /* D#5 (OCT+) four times on F3: +3 */
    xc_key(&x, F3, 1, 100, 0);
    for (i = 0; i < 4; i++) {
        xc_key(&x, Ds5, 1, 100, 0);
        xc_key(&x, Ds5, 0, 0, 0);
    }
    xc_key(&x, F3, 0, 0, 0);
    CHECK(x.s.wk[0].oct == 3, "white keys' OCT+: +3 (%d)", x.s.wk[0].oct);
    for (i = 0; i < 8; i++)
        xc_step_mod(&x, 0, XM_OCT_DN);
    CHECK(x.seq[0].ks.oct == -3, "a step's OCT-: -3");
    x.seq[0].idx = 21;                                /* C6 + 3 octaves + OCT +3: 156, folded to 120 */
    x.seq[0].ks.oct = 3;
    xc_set_goct(&x, 3);
    CHECK(xc_step_chord(&x, 0, &c) == 0 && c.n == 1 && c.note[0] == 120, "a note past 127 folds back (%u)", c.note[0]);
    xc_set_mode(&x, XC_MODE_SCALE);                   /* G5's chord 6 octaves up: past 127, its notes dropped */
    x.s.sk[G5].oct = 3;
    CHECK(xc_key_chord(&x, G5, &c) == 0 && c.n == 0, "a chord past 127 drops its notes (%u left)", c.n);
    x.s.sk[F3].oct = -3;
    xc_set_goct(&x, 0);
    CHECK(xc_key_chord(&x, F3, &c) == 0 && c.n == 3 && c.note[0] == 17, "F3's chord 3 octaves down: F0 (%u)",
          c.note[0]);
    xc_set_goct(&x, -3);
    CHECK(xc_key_chord(&x, F3, &c) == 0 && c.n == 0, "6 octaves down: below 0, dropped (%u left)", c.n);
    /* the packed record keeps -3..+3; 0.4 / 0.4.1's (version 1: + 2) still reads */
    memset(pr, 0, sizeof pr);
    for (i = 0; i < XC_NPRESETS; i++) {
        pr[i].used = 1;
        pr[i].sk[0].oct = 3;
        pr[i].wk[1].oct = -3;
    }
    xc_steps_default(x.seq);
    x.seq[2].ks.oct = -3;
    for (i = 0; i < XC_NPRESETS; i++)
        xc_steps_default(pr[i].seq);
    xc_store_pack(&x, pr, st);
    CHECK(xc_store_unpack(&x, p2, st, sizeof st) == 0 && p2[4].sk[0].oct == 3 && p2[4].wk[1].oct == -3 &&
          x.seq[2].ks.oct == -3, "packed: -3 / +3 kept");
    st[4] = 1;
    CHECK(xc_store_unpack(&x, p2, st, sizeof st) == 0 && p2[4].sk[0].oct == 3 && p2[4].wk[0].oct == 1 &&
          x.seq[0].ks.oct == 1, "0.4.1's record (octave 0 stored as 2) read with its own offset");
}

static void test_synth(void)
{
    static xc_synth_t sy;
    static int32_t buf[512];
    static const char *const N[XC_NSND] = {"OFF", "EPIANO", "DUBSTAB", "PAD"};
    uint32_t snd, i, k;
    for (snd = 1; snd < XC_NSND; snd++) {
        int32_t peak = 0, peak_end = 0, prev = 0, cpk = 0;
        uint32_t changes = 0;
        xc_syn_init(&sy);                             /* one chord, C4 E4 G4 at 127: around -6 dBFS (0.4.1) */
        xc_syn_sound(&sy, snd);
        xc_syn_post(&sy, 0x90, 60, 127);
        xc_syn_post(&sy, 0x90, 64, 127);
        xc_syn_post(&sy, 0x90, 67, 127);
        for (k = 0; k < 44100 * 2 / 256; k++) {
            memset(buf, 0, sizeof buf);
            xc_syn_render(&sy, buf, 256);
            for (i = 0; i < 512; i++)
                cpk = (buf[i] < 0 ? -buf[i] : buf[i]) > cpk ? (buf[i] < 0 ? -buf[i] : buf[i]) : cpk;
        }
        printf("  synth %s: one chord at 127, peak %d (%.1f dBFS)\n", N[snd], cpk, 20.0 * log10(cpk / 32767.0));
        CHECK(cpk > 13000 && cpk < 21000, "%s: one chord near -6 dBFS (%d)", N[snd], cpk);
        xc_syn_init(&sy);
        xc_syn_sound(&sy, snd);
        for (i = 0; i < 8; i++)                       /* a big chord: C2 .. C6, as loud as it goes */
            xc_syn_post(&sy, 0x90, 36 + 7 * i, 127);
        for (k = 0; k < 44100 * 3 / 256; k++) {       /* 3 s */
            memset(buf, 0, sizeof buf);
            xc_syn_render(&sy, buf, 256);
            for (i = 0; i < 512; i++) {
                int32_t v = buf[i] < 0 ? -buf[i] : buf[i];
                peak = v > peak ? v : peak;
                changes += buf[i] != prev;
                prev = buf[i];
            }
        }
        CHECK(xc_syn_active(&sy) == 8 || snd != XC_SND_PAD, "%s: 8 voices held", N[snd]);
        CHECK(peak > 3000 && peak < 32767 && changes > 10000, "%s: sounds, under full scale (peak %d)", N[snd], peak);
        printf("  synth %s: 8 voices at 127, peak %d (%.1f dBFS: the limiter)\n", N[snd], peak,
               20.0 * log10(peak / 32767.0));
        for (i = 0; i < 8; i++)
            xc_syn_post(&sy, 0x80, 36 + 7 * i, 0);
        for (k = 0; k < 44100 * 12 / 256; k++) {      /* 12 s: the release, the echo */
            memset(buf, 0, sizeof buf);
            xc_syn_render(&sy, buf, 256);
        }
        for (i = 0; i < 512; i++)
            peak_end = (buf[i] < 0 ? -buf[i] : buf[i]) > peak_end ? (buf[i] < 0 ? -buf[i] : buf[i]) : peak_end;
        CHECK(xc_syn_active(&sy) == 0 && peak_end <= 2, "%s: silent after the release (%u voices, peak %d)", N[snd],
              xc_syn_active(&sy), peak_end);
        for (i = 0; i < 10; i++)
            xc_syn_post(&sy, 0x90, 60 + i, 100);
        memset(buf, 0, sizeof buf);
        xc_syn_render(&sy, buf, 256);
        CHECK(xc_syn_active(&sy) == 8 && sy.v[0].note == 68 && sy.v[1].note == 69, "%s: 10 notes, 8 voices, the "
              "oldest stolen (%u %u)", N[snd], sy.v[0].note, sy.v[1].note);
        xc_syn_post(&sy, 0xB0, 123, 0);
        for (k = 0; k < 44100 * 12 / 256; k++) {
            memset(buf, 0, sizeof buf);
            xc_syn_render(&sy, buf, 256);
        }
        CHECK(xc_syn_active(&sy) == 0, "%s: CC 123 ends them", N[snd]);
    }
    {   /* the app: OFF sends nothing to it; EPIANO: a key sounds */
        static xc_app_t a;
        int32_t peak = 0;
        xc_app_init(&a, &PL, 0, 0, 0, 0, 0);
        xc_app_key(&a, C4, 1, 100);
        memset(buf, 0, sizeof buf);
        xc_app_audio(&a, buf, 256);
        for (i = 0; i < 512; i++)
            peak |= buf[i];
        CHECK(peak == 0 && xc_syn_active(&a.syn) == 0, "SOUND OFF: silent");
        xc_app_key(&a, C4, 0, 0);
        xc_app_button(&a, XB_FX, 1);
        xc_app_button(&a, XB_FX, 1);
        xc_app_button(&a, XB_FX, 1);
        xc_app_enc(&a, XK_K1, 1);
        xc_app_key(&a, C4, 1, 100);
        for (k = 0; k < 20; k++) {
            memset(buf, 0, sizeof buf);
            xc_app_audio(&a, buf, 256);
        }
        for (i = 0; i < 512; i++)
            peak = buf[i] > peak ? buf[i] : peak;
        CHECK(a.x.s.sound == XC_SND_EPIANO && xc_syn_active(&a.syn) == 3 && peak > 500,
              "SOUND EPIANO: C4's chord sounds (3 voices, peak %d)", peak);
        xc_app_key(&a, C4, 0, 0);
        for (k = 0; k < 400; k++) {
            memset(buf, 0, sizeof buf);
            xc_app_audio(&a, buf, 256);
        }
        CHECK(xc_syn_active(&a.syn) == 0, "let go: it ends");
    }
}

int main(void)
{
    printf("xchord core tests (settings %u B)\n", (unsigned)sizeof(xc_settings_t));
    CHECK(sizeof(xc_settings_t) <= 240, "settings fit the dock's record");
    test_names();
    test_spelling();
    test_gating();
    test_channel_velocity();
    test_shared_notes();
    test_hold();
    test_strum();
    test_white();
    test_degrees();
    test_notes();
    test_detect();
    test_app();
    test_app_migrate();
    test_presets();
    test_seq_list();
    test_seq_play();
    test_seq_ext();
    test_seq_app();
    test_store();
    test_synth();
    test_isr_slices();
    test_octaves();
    printf("%s: %d checks, %d failed\n", fails ? "FAILED" : "PASS", checks, fails);
    return fails != 0;
}
