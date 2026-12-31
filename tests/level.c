/* A whole mix (drums, bass, chord) through the module as Master FX calls it: it must come out about as loud as it went in, at any Mix,
 * and never silent. Long lines or a dark Tone may be louder: that is the reverb those knobs ask for. Before 0.4.0 it lost 4 to 6 dB, which was heard at once on Master FX. */
#include "../src/dsp/interim.c"
#include <math.h>
#define PI 3.14159265358979
enum { N = 44100 * 6, F = 44100 * 2 };
static int16_t in[2 * N], out[2 * N];
typedef struct { double b0, b1, b2, a1, a2, x1, x2, y1, y2; } bq;
static double bqr(bq *s, double x) { double y = s->b0 * x + s->b1 * s->x1 + s->b2 * s->x2 - s->a1 * s->y1 - s->a2 * s->y2; s->x2 = s->x1; s->x1 = x; s->y2 = s->y1; s->y1 = y; return y; }
/* BS.1770 weighting (its 48 kHz filters: close enough to compare two signals) */
static double lufs(const int16_t *x, int n) { double e = 0; for (int c = 0; c < 2; c++) { bq s = {1.53512486, -2.69169619, 1.19839281, -1.69065929, .73248077}, h = {1, -2, 1, -1.99004745, .99007225}; for (int i = 0; i < n; i++) { double y = bqr(&h, bqr(&s, x[2 * i + c] / 32768.)); e += y * y; } } return 10 * log10(e / n + 1e-20) - .69; }
static void mix(double amp) { unsigned r = 5; for (int i = 0; i < N; i++) { double t = i / 44100., b = fmod(t, .5), h = fmod(t, .25), s = fmod(t + .5, 1); r = r * 1664525u + 1013904223u; double n = (int)r / 2147483648.;
    double x = .55 * sin(2 * PI * (50 * b + 4 * (1 - exp(-b * 30)))) * exp(-b * 7) + .12 * n * exp(-h * 45) + .28 * n * exp(-s * 16) + .18 * sin(2 * PI * 82.4 * t) + .07 * (sin(2 * PI * 329.6 * t) + sin(2 * PI * 415.3 * t) + sin(2 * PI * 493.9 * t)), y = x + .05 * sin(2 * PI * 660 * t);
    in[2 * i] = (int16_t)(32767 * fmax(-1, fmin(1, amp * x))); in[2 * i + 1] = (int16_t)(32767 * fmax(-1, fmin(1, amp * y))); } }
int main(void) {
    static const char *const SET[][2] = {{0, 0}, {"channels", "Mono"}, {"size", "0.1"}, {"size", "1"}, {"decay", "0.4"}, {"decay", "0.73"}, {"tone", "0.25"}, {"tone", "0.75"}, {"drive", "-9"}, {"drive", "9"}, {"hicut", "2 kHz"}, {"bias", "0"}};
    static const char *const MIX[] = {"0", "0.2", "0.45", "0.65", "1"};
    int fails = 0; audio_fx_api_v2_t *a = move_audio_fx_init_v2(NULL);
    for (int lv = 0; lv < 2; lv++) { mix(lv ? .9 : .25); double was = lufs(in + 2 * F, N - F); printf("mix at %.1f LUFS\n", was);
        for (unsigned k = 0; k < sizeof SET / sizeof *SET; k++) { printf("  %-9s%-6s", SET[k][0] ? SET[k][0] : "defaults", SET[k][1] ? SET[k][1] : "");
            for (int m = 0; m < 5; m++) { void *s = a->create_instance(".", NULL); a->set_param(s, "mix", MIX[m]); if (SET[k][0]) a->set_param(s, SET[k][0], SET[k][1]);
                memcpy(out, in, sizeof in); int silent = 0; for (int i = 0; i + 128 <= N; i += 128) { a->process_block(s, out + 2 * i, 128); int z = 1; for (int j = 0; j < 256; j++) if (abs(out[2 * i + j]) > 8) z = 0; silent += z && i > F; }
                double d = lufs(out + 2 * F, N - F) - was, lo = k ? -4 : -1.5, hi = k ? 7.5 : 1.5; int bad = !(d >= lo && d <= hi) || silent; fails += bad; printf("  Mix %-4s %+5.1f dB%s", MIX[m], d, bad ? " FAIL" : ""); a->destroy_instance(s); }
            puts(""); } }
    printf("level: %d failed\n", fails); return fails != 0; }
