/* Loads the built interim.so in its own process, on the Move, and times it. device_bench path/interim.so */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/dsp/audio_fx_api_v2.h"
static float bpm(void) { return 120; }
static int cmp(const void *a, const void *b) { double x = *(double *)a - *(double *)b; return x < 0 ? -1 : x > 0; }
int main(int c, char **v) {
    cpu_set_t s; CPU_ZERO(&s); CPU_SET(1, &s); sched_setaffinity(0, sizeof s, &s);      /* never core 3, the audio one */
    void *h = dlopen(v[c - 1], RTLD_NOW); if (!h) { puts(dlerror()); return 1; }
    audio_fx_init_v2_fn init = (audio_fx_init_v2_fn)dlsym(h, AUDIO_FX_INIT_V2_SYMBOL); if (!init) return 2;
    static host_api_v1_t host; host.api_version = 1; host.sample_rate = 44100; host.frames_per_block = 128; host.get_bpm = bpm;
    audio_fx_api_v2_t *a = init(&host); const char *set[3][2] = { { "1", "Mono" }, { "0.55", "Stereo" }, { "0", "Stereo" } }; static double t[3000], w[3000];   /* t: processor time of this thread; w: wall clock, which includes interruptions */
    for (int k = 0; k < 3; k++) {
        void *i = a->create_instance(".", NULL); if (!i) return 3; a->set_param(i, "size", set[k][0]); a->set_param(i, "channels", set[k][1]);
        a->set_param(i, "decay", "1"); a->set_param(i, "depth", "More"); a->set_param(i, "type", "Both"); unsigned r = 1; short b[256]; int pk = 0; double sum = 0;
        for (int n = 0; n < 3000; n++) { for (int j = 0; j < 256; j++) { r = r * 1664525u + 1013904223u; b[j] = (short)((int)r >> 18); }
            struct timespec x, y, p, q; clock_gettime(CLOCK_MONOTONIC, &p); clock_gettime(CLOCK_THREAD_CPUTIME_ID, &x); a->process_block(i, b, 128); clock_gettime(CLOCK_THREAD_CPUTIME_ID, &y); clock_gettime(CLOCK_MONOTONIC, &q); w[n] = (q.tv_sec - p.tv_sec) * 1e6 + (q.tv_nsec - p.tv_nsec) / 1e3;
            t[n] = (y.tv_sec - x.tv_sec) * 1e6 + (y.tv_nsec - x.tv_nsec) / 1e3; sum += t[n]; for (int j = 0; j < 256; j++) if (abs(b[j]) > pk) pk = abs(b[j]); }
        qsort(t, 3000, sizeof *t, cmp); qsort(w, 3000, sizeof *w, cmp); printf("size %s %s: mean %.0f us = %.1f %% of a block, p99 %.1f %%, max %.1f %%, wall-clock p99 %.1f %%, peak out %d\n", set[k][0], set[k][1], sum / 3000, sum / 3000 / 29.025, t[2970] / 29.025, t[2999] / 29.025, w[2970] / 29.025, pk); a->destroy_instance(i); }
    char q[8192]; void *i = a->create_instance(".", NULL); printf("chain_params %d bytes, state %d bytes\n", a->get_param(i, "chain_params", q, sizeof q), a->get_param(i, "state", q, sizeof q)); a->destroy_instance(i); return dlclose(h); }
