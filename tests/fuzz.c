/* Random knobs, loud and broken input: output stays finite and bounded, and the engine recovers.
 *   fuzz [seed [blocks]] */
#include "../src/engine/interim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned s = 7; static unsigned r(void) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
static float u(void) { return (r() & 0xffffff) / 16777216.0f; }
static int bad(float x) { union { float f; unsigned u; } v; v.f = x; return (v.u & 0x7f800000u) == 0x7f800000u; }
static float word(unsigned w) { union { unsigned u; float f; } n; n.u = w; return n.f; }
int main(int c, char **v) {
    if (c > 1) s = atoi(v[1]) * 2654435761u + 1;
    interim_t *e = in_create(44100); float l[128], q[128], ol[128], oq[128], pk = 0; long blocks = c > 2 ? atol(v[2]) : 150000;
    long stereo = 0, poisoned = 0;
    for (long b = 0; b < blocks; b++) {
        if (r() % 20 == 0) { int id = r() % IN_COUNT; const in_param_t *p = &IN_INFO[id]; in_set(e, id, r() % 4 == 0 ? (r() & 1 ? p->min : p->max) : p->min + u() * (p->max - p->min)); }
        if (r() % 700 == 0) in_set(e, IN_CHANNELS, (float)(r() & 1));                  /* both settings, often */
        if (r() % 3000 == 0) in_set(e, r() % IN_COUNT, word(r() & 1 ? 0x7fc00000u : 0x7f800000u)); /* ignored */
        if (r() % 50000 == 0) in_reset(e);
        int n = r() % 4 ? 128 : 1 + (int)(r() % 128), kind = r() % 6;
        for (int i = 0; i < n; i++) {
            float sq = r() & 1 ? 1.0f : -1.0f;
            switch (kind) {
            case 0:  l[i] = q[i] = 0; break;
            case 1:  l[i] = 2 * u() - 1; q[i] = sq; break;
            case 2:  l[i] = q[i] = (b & 4) ? 1.0f : -1.0f; break;                      /* slow full-scale square */
            case 3:  l[i] = q[i] = 1.0f; break;                                        /* DC */
            case 4:  l[i] = 1e-40f * sq; q[i] = 0; break;                              /* denormals */
            default: l[i] = 2 * u() - 1; q[i] = 2 * u() - 1; break;
            }
        }
        if (r() % 20000 == 0) { (r() & 1 ? l : q)[r() % n] = word(r() & 1 ? 0x7fc00000u : 0xff800000u); poisoned++; }
        int in_place = r() & 1;
        float *a = in_place ? l : ol, *z = in_place ? q : oq;
        in_render(e, l, q, a, z, n);
        stereo += in_get(e, IN_CHANNELS) > 0.5f;
        for (int i = 0; i < n; i++) {
            if (bad(a[i]) || bad(z[i])) { printf("not finite, block %ld sample %d: %g %g\n", b, i, a[i], z[i]); return 1; }
            float x = a[i] < 0 ? -a[i] : a[i], y = z[i] < 0 ? -z[i] : z[i];
            if (y > x) x = y;
            if (x > pk) pk = x;
            if (x > 1.01f) { printf("too loud %f, block %ld sample %d\n", x, b, i); return 1; }
        }
    }
    /* after all that: reset, no feedback, silence in gives silence out, in both Channels settings */
    float m = 0;
    for (int ch = 0; ch < 2; ch++) {
        in_set(e, IN_CHANNELS, (float)ch); in_set(e, IN_NOISE, 0); in_set(e, IN_DECAY, 0); in_set(e, IN_BIAS, 0); in_reset(e);
        for (int b = 0; b < 4000; b++) { memset(l, 0, sizeof l); memset(q, 0, sizeof q); in_render(e, l, q, l, q, 128); }
        for (int i = 0; i < 128; i++) { float x = l[i] < 0 ? -l[i] : l[i], y = q[i] < 0 ? -q[i] : q[i]; if (x > m) m = x; if (y > m) m = y; }
    }
    int ok = m <= 1e-4f && !bad(m) && stereo > 0 && stereo < blocks;
    printf("fuzz %s, %ld blocks (%ld stereo, %ld poisoned), peak %.3f, silence %g\n", ok ? "ok" : "FAILED", blocks, stereo, poisoned, pk, m);
    in_destroy(e); return !ok; }
