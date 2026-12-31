/* Physical checks of the engine against the manual and the data sheets. gcc -O2 tests/probe.c src/engine/interim.c -lm */
#include "../src/engine/interim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FS 44100
#define FSV 0.40
#define WET 0.45
#define SECTIONS 11
#define PI 3.14159265358979
static int fails, only = -1;
static int sec(int i) { return only < 0 || only == i; }
static void chk(const char *n, double v, double lo, double hi, const char *u) {
    int ok = v >= lo && v <= hi; fails += !ok;
    printf("%s %-62s %10.4g %-5s [%g .. %g]\n", ok ? "ok  " : "FAIL", n, v, u, lo, hi); }
/* the circuit alone, whatever the defaults: one unit, a well trimmed BBD, limiter off except in section 10, and Volume takes off the gain that goes with Mix at 1 */
static interim_t *mk(void) { interim_t *e = in_create(FS); in_set(e, IN_LIMIT, 0); in_set(e, IN_VOLUME, 20 * log10(.6)); in_set(e, IN_CHANNELS, 0); in_set(e, IN_BIAS, 0); in_set(e, IN_DEPTH, 0); in_set(e, IN_TYPE, 0); in_set(e, IN_NOISE, 0); in_set(e, IN_DECAY, 0); in_set(e, IN_MIX, 1); in_set(e, IN_RATIO, .5); return e; }
static float *run(interim_t *e, const float *x, int n, int side) {
    float *o = calloc(n, 4), l[128], r[128];
    for (int i = 0; i < n; i += 128) { int m = n - i < 128 ? n - i : 128;
        for (int k = 0; k < m; k++) l[k] = r[k] = x ? x[i + k] : 0;
        in_render(e, l, r, l, r, m); memcpy(o + i, side ? r : l, m * 4); }
    return o; }
static double tone(const float *x, int a, int n, double f) { double s = 0, c = 0, W = 0; for (int i = 0; i < n; i++) { double w = .5 - .5 * cos(2 * PI * i / n), t = 2 * PI * f * i / FS; s += w * x[a + i] * sin(t); c += w * x[a + i] * cos(t); W += w; } return 2 * sqrt(s * s + c * c) / W; }
static double rms(const float *x, int a, int n) { double s = 0; for (int i = 0; i < n; i++) s += (double)x[a + i] * x[a + i]; return sqrt(s / n); }
static float *sine(double f, double amp, int n) { float *x = malloc(n * 4); for (int i = 0; i < n; i++) x[i] = amp * sin(2 * PI * f * i / FS); return x; }
static double db(double x) { return 20 * log10(x + 1e-30); }
static double sz(double ms) { return log(ms / 12) / log(160. / 12); }
/* one pass of the three equal lines, dB re one line at unity times three */
static double gain(double ms, double f, double vpk, int id, double val) {
    interim_t *e = mk(); in_set(e, IN_SIZE, sz(ms)); if (id >= 0) in_set(e, id, val); in_reset(e);
    int n = FS * 2; float *x = sine(f, vpk / FSV, n), *o = run(e, x, n, 0); double g = tone(o, n - 22050, 22050, f) / (vpk / FSV) / (3 * WET);
    free(x); free(o); in_destroy(e); return db(g); }
/* noise-free burst at 0.1 s; returns output */
static float *burst(interim_t *e, double f, double len, double a, int n) { float *x = calloc(n, 4); int L = len * FS; for (int i = 0; i < L; i++) x[4410 + i] = a * (.5 - .5 * cos(2 * PI * i / L)) * sin(2 * PI * f * i / FS); float *o = run(e, x, n, 0); free(x); return o; }
/* does a small burst grow? Compared 2.5 s apart, and only if it stands above what the loop makes of its own floor (about -180 dBFS at the input) */
static int grows(double decay, double tn, double ms, double ratio, int depth, int matrix) {
    interim_t *e = mk(); in_set(e, IN_SIZE, sz(ms)); in_set(e, IN_RATIO, ratio); in_set(e, IN_DECAY, decay); in_set(e, IN_TONE, tn); in_set(e, IN_DEPTH, depth); in_set(e, IN_TYPE, 1); in_set(e, IN_MATRIX, matrix); in_reset(e);
    int n = FS * 6; float *x = calloc(n, 4); unsigned r = 1; for (int i = 0; i < 4410; i++) { r = r * 1664525u + 1013904223u; x[i] = 1e-3 * ((int)r / 2147483648.); }
    float *o = run(e, x, n, 0); double a = db(rms(o, FS * 2, FS)), b = db(rms(o, FS * 9 / 2, FS)); free(x); free(o); in_destroy(e); return (b > a && b > -130) || b > -20; }   /* above -20 it has long run away and sits in the diodes */
static double onset(double tn, double ms, double ratio, int depth, int matrix) { double lo = .45, hi = .95; for (int i = 0; i < 7; i++) { double m = .5 * (lo + hi); if (grows(m, tn, ms, ratio, depth, matrix)) hi = m; else lo = m; } return .5 * (lo + hi); }

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "count")) { printf("%d\n", SECTIONS); return 0; }
    if (argc > 1) only = atoi(argv[1]);
    if (sec(0)) { puts("-- delays (manual: 12 to 160 ms) and clocks");
        double M[] = { 12, 40, 160 }; for (int i = 0; i < 3; i++) { interim_t *e = mk(); in_set(e, IN_SIZE, sz(M[i])); in_reset(e); int n = FS; double A = .1; float *o = burst(e, 700, .02, A, n);
            double best = 0; int bi = 0; for (int d = 0; d < 20000; d++) { double c = 0; for (int j = 0; j < 882; j++) c += o[4410 + j + d] * (.5 - .5 * cos(2 * PI * j / 882)) * sin(2 * PI * 700 * j / FS); if (c > best) best = c, bi = d; }
            char s[64]; snprintf(s, 64, "delay at %g ms (filters add a little)", M[i]); chk(s, bi * 1000. / FS, M[i] - .1, M[i] + .5, "ms"); if (i != 1) chk("  clock", in_clock_hz(e, 0), i ? 12790 : 170000, i ? 12820 : 172500, "Hz"); free(o); in_destroy(e); }
        interim_t *e = mk(); for (int i = 0; i < 5; i++) { in_set(e, IN_SIZE, .5); in_set(e, IN_RATIO, i * .25); printf("     ratio %.2f: %.1f %.1f %.1f ms\n", i * .25, in_delay_ms(e, 0), in_delay_ms(e, 1), in_delay_ms(e, 2)); }
        in_set(e, IN_RATIO, .5); chk("ratio centre: three equal lines", fabs(in_delay_ms(e, 0) - in_delay_ms(e, 2)), 0, 1e-3, "ms"); in_set(e, IN_SIZE, 0); in_set(e, IN_FLIP, 1); chk("flip turns the shortest into the longest", in_delay_ms(e, 0), 159.9, 160.1, "ms"); in_destroy(e); }
    if (sec(1)) { puts("-- one pass, 0.05 V, dB"); double F[] = { 30, 60, 100, 300, 1000, 2000, 3000, 4000, 6000, 8000 }, M[] = { 12, 51.2, 100, 160 };
        for (int m = 0; m < 4; m++) { printf("     %5.1f ms |", M[m]); for (int i = 0; i < 10; i++) printf(" %g:%+.1f", F[i], gain(M[m], F[i], .05, -1, 0)); puts(""); }
        chk("unity at 500 Hz, 51 ms", gain(51.2, 500, .05, -1, 0), -.6, .6, "dB");
        puts("-- tone (tilt at 500 Hz, flat in the middle)"); for (int t = 0; t < 5; t++) { printf("     tone %.2f |", t * .25); for (int i = 1; i < 8; i++) printf(" %g:%+.1f", F[i], gain(20, F[i], .05, IN_TONE, t * .25) - gain(20, F[i], .05, -1, 0)); puts(""); }
        chk("tone right cuts 60 Hz", gain(20, 60, .05, IN_TONE, 1) - gain(20, 60, .05, -1, 0), -14, -10, "dB"); chk("tone right lifts 4 kHz", gain(20, 4000, .05, IN_TONE, 1) - gain(20, 4000, .05, -1, 0), 5, 6.1, "dB"); chk("tone left cuts 4 kHz", gain(20, 4000, .05, IN_TONE, 0) - gain(20, 4000, .05, -1, 0), -16, -11, "dB");
        chk("hi cut 2 kHz at 2 kHz, re open", gain(20, 2000, .05, IN_HICUT, 2) - gain(20, 2000, .05, -1, 0), -3.1, -2.4, "dB"); }
    if (sec(2)) { puts("-- distortion of one pass, 51 ms"); double V[] = { .05, .15, .354, .57, 1, 2 }; for (int i = 0; i < 6; i++) { interim_t *e = mk(); in_set(e, IN_SIZE, sz(51.2)); in_set(e, IN_VOLUME, -15 + 20 * log10(.6)); in_reset(e); int n = FS * 2; float *x = sine(400, V[i] / FSV, n), *o = run(e, x, n, 0); double h[8], s = 0; for (int k = 1; k < 8; k++) { h[k] = tone(o, FS, FS, 400 * k); if (k > 1) s += h[k] * h[k]; } double t = 100 * sqrt(s) / h[1];
            printf("     %.3f V peak at the mixer: gain %+.2f dB, THD %.2f %% (H2 %.2f H3 %.2f)\n", V[i], db(h[1] / (V[i] / FSV) / (3 * WET)) + 15, t, 100 * h[2] / h[1], 100 * h[3] / h[1]);
            if (i == 1) chk("THD at 0.15 V: BBD's second harmonic", t, .2, .8, "%"); 
            if (i == 5) chk("diodes: 2 V becomes 0.453 V, nearly square (by hand: -11.4)", db(h[1] / (V[i] / FSV) / (3 * WET)) + 15, -12, -10.8, "dB"); free(x); free(o); in_destroy(e); } }
    if (sec(3)) { puts("-- noise at rest, Mix wet, Volume 0"); double M[] = { 12, 51.2, 160 }, q[3]; for (int i = 0; i < 3; i++) { interim_t *e = mk(); in_set(e, IN_NOISE, 1); in_set(e, IN_SIZE, sz(M[i])); in_reset(e); float *o = run(e, 0, FS * 2, 0); q[i] = db(rms(o, FS, FS)); printf("     %5.1f ms: %.1f dBFS\n", M[i], q[i]); free(o); in_destroy(e); }
        chk("longer delays hiss more (manual)", q[2] - q[0], 1, 15, "dB"); }
    if (sec(4)) { puts("-- onset of self-oscillation, knob (manual: 0.70 to 0.80, earlier at both ends of Tone, later with modulation)");
        static const double T[4] = { .5, 0, 1, .5 }; double q[4];
        #pragma omp parallel for schedule(dynamic)
        for (int i = 0; i < 4; i++) q[i] = onset(T[i], 100, .30, i == 3 ? 2 : 0, 1);
        double a = q[0], l = q[1], r = q[2], m = q[3]; printf("     centre %.3f, tone left %.3f, right %.3f, mod More %.3f\n", a, l, r, m);
        chk("tone centre", a, .70, .82, ""); chk("tone left is earlier by", a - l, .005, .3, ""); chk("tone right is earlier by", a - r, .005, .3, ""); chk("modulation More is later by", m - a, .008, .1, ""); }
    if (sec(5)) { puts("-- onset over Size and Ratio, both matrices"); static const double S[] = { 15, 60, 150 }; double q[30];
        #pragma omp parallel for schedule(dynamic)
        for (int i = 0; i < 30; i++) q[i] = onset(.5, S[i / 5 % 3], i % 5 * .25, 0, i / 15);
        for (int i = 0; i < 30; i++) { if (i % 5 == 0) printf("     %s %5.0f ms |", i / 15 ? "Others     " : "Householder", S[i / 5 % 3]); printf(" r%.2f:%.3f%s", i % 5 * .25, q[i], i % 5 == 4 ? "\n" : ""); }
        double lo = 1, hi = 0; for (int i = 0; i < 15; i++) { if (q[i] < lo) lo = q[i]; if (q[i] > hi) hi = q[i]; } chk("Householder is lossless: one onset for all, earliest", lo, .70, .80, ""); chk("  latest", hi, lo, lo + .005, ""); }
    if (sec(6)) { puts("-- runaway is bounded, and goes away"); interim_t *e = mk(); in_set(e, IN_SIZE, sz(60)); in_set(e, IN_RATIO, .68); in_set(e, IN_DECAY, 1); in_set(e, IN_NOISE, 1); float *o = run(e, 0, FS * 10, 0); double q = db(rms(o, 9 * FS, FS)), pk = 0; for (int i = 9 * FS; i < 10 * FS; i++) if (fabs(o[i]) > pk) pk = fabs(o[i]); chk("Decay at full sings from its own noise", q, -14, 0, "dBFS"); chk("  peak", pk, 0, 1, ""); free(o); in_set(e, IN_DECAY, 0); in_set(e, IN_NOISE, 0); o = run(e, 0, FS * 4, 0); chk("Decay at 0 silences it", db(rms(o, 3 * FS, FS)), -400, -90, "dBFS"); free(o); in_destroy(e); }
    if (sec(7)) { puts("-- matrix: echo of one line into itself, lines 40 / 63 / 95 ms or so"); for (int x = 0; x < 2; x++) { interim_t *e = mk(); in_set(e, IN_SIZE, sz(30)); in_set(e, IN_RATIO, .9); in_set(e, IN_DECAY, .625); in_set(e, IN_MATRIX, x); in_reset(e); double d0 = in_delay_ms(e, 0), d1 = in_delay_ms(e, 1); float *o = burst(e, 1500, .004, .2, FS); int w = 176; double a = rms(o, 4410 + (int)(d0 * 44.1) + 10, w), s = rms(o, 4410 + (int)(2 * d0 * 44.1) + 15, w), c = rms(o, 4410 + (int)((d0 + d1) * 44.1) + 15, w); printf("     %s: first %.1f, itself twice %.1f, crossed %.1f dB (%.1f %.1f ms)\n", x ? "Others" : "Householder", db(a), db(s / a), db(c / a), d0, d1);
            if (x) chk("Others: no echo of a line into itself", db(s / a), -200, -35, "dB"); else chk("Householder: -1/3 into itself, +2/3 twice across", db(c / s), 11, 13, "dB"); free(o); in_destroy(e); } }
    if (sec(8)) { puts("-- modulation, dry, stereo"); { interim_t *e = mk(); in_set(e, IN_MIX, 0); in_set(e, IN_VOLUME, 0); in_set(e, IN_NOISE, 1); int n = 4096; float *x = sine(440, .99, n), *o = run(e, x, n, 0); double m = 0; for (int i = 2048; i < n; i++) if (fabs(o[i] - x[i]) > m) m = fabs(o[i] - x[i]); chk("Mix 0 is the dry exactly", m, 0, 1e-6, ""); free(x); free(o); in_destroy(e); }
        for (int d = 0; d < 3; d++) { interim_t *e = mk(); in_set(e, IN_SIZE, sz(60)); in_set(e, IN_TYPE, 2); in_set(e, IN_DEPTH, d); in_reset(e); double lo = 1e9, hi = 0; float l[128] = { 0 }, r[128] = { 0 }; for (int b = 0; b < 2000; b++) { in_render(e, l, r, l, r, 128); double c = in_clock_hz(e, 0); if (c < lo) lo = c; if (c > hi) hi = c; } double sw = 100 * (hi - lo) / (hi + lo); printf("     depth %d: clock +-%.2f %%, detune of an echo about +-%.1f cents\n", d, sw, 1200 / log(2) * 2 * PI * .04 * sw / 100); if (d == 2) chk("More", sw, 1.3, 1.7, "%"); in_destroy(e); }
        interim_t *e = mk(); in_set(e, IN_CHANNELS, 1); in_set(e, IN_DECAY, .7); in_set(e, IN_RATIO, .7); in_reset(e); int n = FS * 4; float l[128], r[128]; double sl = 0, sr = 0; unsigned q = 1; for (int i = 0; i < n; i += 128) { for (int k = 0; k < 128; k++) { q = q * 1664525u + 1013904223u; l[k] = .1 * ((int)q / 2147483648.); r[k] = 0; } in_render(e, l, r, l, r, 128); if (i > FS) for (int k = 0; k < 128; k++) { sl += l[k] * l[k]; sr += r[k] * r[k]; } } chk("Stereo: left input stays left", 10 * log10(sr / sl + 1e-30), -300, -80, "dB"); in_destroy(e); }
    if (sec(9)) { puts("-- found by the independent review");
        double F[] = { 2000, 3000, 4000, 5000, 6000 }, w = 0; for (int i = 0; i < 5; i++) { double f = F[i], r = f / 8000, a = 2.17 * .159, fc = 2048 / .0512, z = PI * f / fc;
            double t = -10 * log10(1 + pow(f / 12542, 2)) - 10 * log10(1 + pow(f / 12094, 2)) - 10 * log10(pow(1 - r * r, 2) + r * r / .36) - 10 * log10(1 + r * r) - 8.686 * a * (1 - cos(2 * z)) + db(sin(z) / z);
            double g = .5 * (gain(51.2, f, .05, -1, 0) + gain(51.2, f + 9.77, .05, -1, 0) - gain(51.2, 300, .05, -1, 0) - gain(51.2, 309.77, .05, -1, 0));   /* averaged over the comb that Decay 0 still leaves */
            printf("     %5.0f Hz: %+.2f dB, circuit %+.2f\n", f, g, t); if (fabs(g - t) > w) w = fabs(g - t); }
        chk("one pass against the circuit's own response, 2 to 6 kHz", w, 0, .3, "dB");
        { interim_t *e = mk(); in_set(e, IN_DECAY, .74); in_set(e, IN_SIZE, .5); in_set(e, IN_RATIO, .68); in_reset(e); float l[128], r[128]; double sl = 0, sr = 0; for (int b = 0; b < 1000; b++) { for (int k = 0; k < 128; k++) l[k] = r[k] = b < 345 ? .2 * sin(2 * PI * 330 * (b * 128 + k) / FS) : 0; if (b == 380) in_set(e, IN_CHANNELS, 1); in_render(e, l, r, l, r, 128); if (b > 420 && b < 600) for (int k = 0; k < 128; k++) { sl += l[k] * l[k]; sr += r[k] * r[k]; } } chk("Mono to Stereo in a tail: right against left", 10 * log10(sr / sl), -2, 2, "dB"); in_destroy(e); }
        { interim_t *e = mk(); in_set(e, IN_SIZE, .55); in_set(e, IN_RATIO, .68); in_set(e, IN_DECAY, .68); in_set(e, IN_DRIVE, 18); in_reset(e); float l[128], r[128]; double a = 0, b1 = 0, z = 0; for (int b = 0; b < 1600; b++) { for (int k = 0; k < 128; k++) l[k] = r[k] = .35 * sin(2 * PI * 220 * (b * 128 + k) / FS); if (b == 500) in_set(e, IN_DRIVE, -12); in_render(e, l, r, l, r, 128); for (int k = 0; k < 128; k++) { double v = fabs(l[k]); if (b > 300 && b < 500 && v > a) a = v; if (b >= 500 && v > b1) b1 = v; if (b >= 1400 && v > z) z = v; } } chk("Drive from +18 to -12 at once: peak, against the louder of before and settled", b1 / fmax(a, z), .9, 1.4, "x"); printf("     (before %.3f, peak %.3f, settled %.3f)\n", a, b1, z); in_destroy(e); }
        double B[] = { 0, .1, .25, .5, .75, 1 }, h2[6]; for (int i = 0; i < 6; i++) { interim_t *e = mk(); in_set(e, IN_BIAS, B[i]); in_reset(e); int n = FS * 2; float *x = sine(400, .5, n), *o = run(e, x, n, 0); double h = tone(o, FS, FS, 400), s = 0; for (int k = 2; k < 8; k++) { double v = tone(o, FS, FS, 400 * k); s += v * v; } h2[i] = 100 * sqrt(s) / h; printf("     bias %.2f: THD %.2f %%, gain %+.2f dB\n", B[i], h2[i], db(h / .5 / (3 * WET))); free(x); free(o); in_destroy(e); }
        chk("BBD Bias is heard from a quarter of its travel", h2[2] / h2[0], 1.3, 100, "x");
        double T[4]; 
        #pragma omp parallel for
        for (int i = 0; i < 4; i++) T[i] = onset(.7, i & 1 ? 100 : 30, i & 1 ? .3 : .68, i & 2 ? 2 : 0, 0);
        printf("     Householder with Tone at 0.7: %.3f %.3f, with modulation %.3f %.3f (it does move, off centre)\n", T[0], T[1], T[2], T[3]); }
    if (sec(10)) { puts("-- limiter: feedback must not be much louder than playing (heard on 0.1.1), playing must not change");
        static const float C[5][3] = { { .8f, .5f, .55f }, { 1, .5f, .55f }, { 1, 1, .1f }, { 1, 0, 1 }, { .85f, .85f, .3f } }; double on[5], off[5];
        #pragma omp parallel for schedule(dynamic)
        for (int i = 0; i < 10; i++) { interim_t *e = mk(); in_set(e, IN_RATIO, .68); in_set(e, IN_NOISE, 1); in_set(e, IN_DEPTH, 1); in_set(e, IN_DECAY, C[i / 2][0]); in_set(e, IN_TONE, C[i / 2][1]); in_set(e, IN_SIZE, C[i / 2][2]); if (i & 1) in_set(e, IN_LIMIT, IN_INFO[IN_LIMIT].def); in_reset(e);
            float *o = burst(e, 330, .5, .3, FS * 8); (i & 1 ? on : off)[i / 2] = db(rms(o, 6 * FS, 2 * FS)); free(o); in_destroy(e); }
        double top = -99, lo = 0; for (int i = 0; i < 5; i++) { printf("     decay %.2f tone %.2f size %.2f: singing %.1f dBFS, was %.1f\n", C[i][0], C[i][1], C[i][2], on[i], off[i]); if (on[i] > top) top = on[i]; if (on[i] < lo) lo = on[i]; }
        chk("loudest singing at Mix 100", top, -18, -10, "dBFS"); chk("all settings within", top - lo, 0, 6, "dB");
        for (int h = 0; h < 2; h++) { interim_t *e = in_create(FS); in_set(e, IN_MIX, 1); if (h) in_set(e, IN_LIMIT, 0), in_set(e, IN_DECAY, 1); float l[128], r[128]; double g = 1; unsigned q = 1; for (int b = 0; b < 1500; b++) { for (int k = 0; k < 128; k++) { q = q * 1664525u + 1013904223u; l[k] = r[k] = (h ? 1 : .20) * ((int)q / 2147483648.); } in_render(e, l, r, l, r, 128); if (in_limit_gain(e) < g) g = in_limit_gain(e); }
            chk(h ? "Limiter at 0 is off, even at full feedback: gain" : "steady noise at -19 dBFS rms, default Decay: gain", g, 1, 1, ""); in_destroy(e); }
        { interim_t *e = in_create(FS); in_set(e, IN_CHANNELS, 1); in_set(e, IN_DECAY, 1); in_set(e, IN_MIX, 1); float l[128], r[128]; for (int b = 0; b < 1500; b++) { memset(l, 0, sizeof l); memset(r, 0, sizeof r); if (b < 40) l[0] = .5f; in_render(e, l, r, l, r, 128); } double g0 = in_limit_gain(e); in_set(e, IN_DECAY, 0); for (int b = 0; b < 1400; b++) { memset(l, 0, sizeof l); memset(r, 0, sizeof r); in_render(e, l, r, l, r, 128); } chk("stereo singing is held", g0, .05, .5, "x"); chk("4 s after Decay goes to 0 the limiter rests again", in_limit_gain(e), 1, 1, "x"); in_destroy(e); } }
    printf("%s\n", fails ? "PROBE FAILED" : "probe ok"); return fails != 0; }
