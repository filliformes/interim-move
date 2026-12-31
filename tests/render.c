/* Listening examples: a plucked phrase through several settings. render OUTDIR -> 16-bit stereo WAV files */
#include "../src/engine/interim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FS 44100
#define N (FS * 14)
static float dry[N];
static void pluck(double t, double f, float a) {            /* Karplus-Strong, a neutral dry source */
    int p = (int)(FS / f), s = (int)(t * FS); float *d = malloc(p * 4); unsigned r = 99 + s; float lp = 0;
    for (int i = 0; i < p; i++) { r = r * 1664525u + 1013904223u; lp += .5f * ((int)r / 2147483648.f - lp); d[i] = lp; }
    for (int i = s, k = 0; i < N && i < s + FS * 2; i++) { float x = d[k], y = d[(k + 1) % p]; dry[i] += a * x; d[k] = .4985f * (x + y); k = (k + 1) % p; } free(d); }
static void wav(const char *dir, const char *name, const float *l, const float *r) {
    char p[512]; snprintf(p, sizeof p, "%s/%s.wav", dir, name); FILE *f = fopen(p, "wb"); if (!f) exit(1);
    unsigned h[11] = { 0x46464952, 36 + N * 4, 0x45564157, 0x20746d66, 16, 0x00020001, FS, FS * 4, 0x00100004, 0x61746164, N * 4 }; fwrite(h, 4, 11, f);
    float pk = 0; for (int i = 0; i < N; i++) { short o[2]; float v[2] = { l[i], r[i] }; for (int k = 0; k < 2; k++) { float x = v[k] > 1 ? 1 : v[k] < -1 ? -1 : v[k]; if (fabsf(v[k]) > pk) pk = fabsf(v[k]); o[k] = (short)lrintf(x * 32767); } fwrite(o, 2, 2, f); } fclose(f); printf("%-14s peak %.2f\n", name, pk); }
typedef struct { const char *name; int id[8]; float v[8]; int n; } ex_t;
int main(int c, char **v) {
    static float l[N], r[N]; const char *dir = c > 1 ? v[1] : ".";
    static const double nt[] = { 110, 164.8, 220, 261.6, 329.6, 246.9, 196, 146.8 };
    for (int i = 0; i < 8; i++) pluck(.2 + i * .5, nt[i], .55f);
    static const ex_t e[] = {
        { "1_dry",          { IN_MIX }, { 0 }, 1 },
        { "2_small_room",   { IN_SIZE, IN_RATIO, IN_MIX }, { .15f, .7f, .5f }, 3 },
        { "3_hall",         { IN_SIZE, IN_RATIO, IN_DECAY, IN_MIX }, { .85f, .3f, .72f, .55f }, 4 },
        { "4_spring_like",  { IN_SIZE, IN_RATIO, IN_TONE, IN_MIX }, { .35f, .9f, .8f, .55f }, 4 },
        { "5_singing",      { IN_DECAY, IN_MIX }, { .8f, .55f }, 2 },
        { "6_equal_lines",  { IN_RATIO, IN_MIX }, { .5f, .55f }, 2 },
        { "7_stereo_more",  { IN_CHANNELS, IN_DEPTH, IN_MIX }, { 1, 2, .6f }, 3 },
    };
    for (unsigned k = 0; k < sizeof e / sizeof *e; k++) {
        interim_t *d = in_create(FS);
        for (int i = 0; i < e[k].n; i++) in_set(d, e[k].id[i], e[k].v[i]);
        in_reset(d); memcpy(l, dry, sizeof l); memcpy(r, dry, sizeof r);
        for (int i = 0; i < N; i += 128) in_render(d, l + i, r + i, l + i, r + i, N - i < 128 ? N - i : 128);
        wav(dir, e[k].name, l, r); in_destroy(d); }
    return 0; }
