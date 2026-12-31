/* Interim engine. Author: Filliformes. License: MIT.
 *
 * One pedal (three of these lines, one tone, four VCAs on one control voltage):
 *   line i:  dry + feedback -> mixer with two diodes and 470 pF -> V3205 (4096 stages) -> 5.6k/5.6k/4.7nF -> two-pole low-pass
 *   S = d1+d2+d3,  T = tilt(S)
 *   feedback to line i = g/2 * ( (S+T)/2 - d_i )    each line hears only the two others when Tone is flat (T = S)
 *                     or g * ( (S+T)/3 - d_i )      a true Householder reflection (Matrix)
 *   The manual names Householder, but says twice that a line feeds only the others, and that Size, Ratio and modulation move the onset of
 *   oscillation. With Tone in the middle a Householder loop is lossless and
 *   nothing moves it (measured here, within 0.2 dB); the first form does all three.
 *   wet = T -> first-order Hi Cut (outside the loop) -> Mix -> Volume
 * Signals are volts. 1.0 at the interface = FS_V volts at the mixer's output.
 * Tags: [read] on the board, in the manual or a data sheet, [derived] computed from those, [unsure]/[choice] nobody published it.
 */
#include "interim.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

const in_param_t IN_INFO[IN_COUNT] = {
#define X(id,k,l,a,b,d,s,e) {k,l,a,b,d,s,e},
    IN_PARAMS(X)
#undef X
};

#define PI_F      3.14159265358979f
#define LINES     3
#define CTL       16          /* control period in samples: 0.36 ms */
#define FS_V      0.40f       /* V peak at the mixer for a full-scale input [choice]: 0.7 V, a hot instrument, through 27k/47k. Peaks at -6 dBFS stay
                               * near 1 % distortion, full scale reaches the diodes. Lower is cleaner and noisier */
/* Limiter: not in the circuit. The loop is only held by its diodes, so it sings 16 to 25 dB louder than playing. This one sits after the loop,
 * on the reverb alone, and leaves the loop's own sound untouched. It hears like an ear (bass cut, treble lifted) and both sides together */
#define LIM_SLOPE 0.92f       /* 12:1 */
#define LIM_KNEE  6.0f        /* dB, centred on the Limiter knob: nothing at all happens 3 dB under it */
#define LIM_ATT   0.040f      /* s, on the mean square: lets the attack of notes through, singing is sustained */
#define LIM_REL   0.300f
#define BEND      0.90f       /* not in the circuit: the output bends from here to full scale instead of clipping */
/* V3205SD, 5 V figures of its data sheet */
#define CELLS     2048        /* [read] 4096 stages; delay = 2048 / f_clock */
#define BBD_A2    0.045f      /* 1/V [derived]: 0.8 % typical at 0.25 V rms, all second harmonic */
#define BBD_CLIP  1.10f       /* V [unsure]: 2.5 % is guaranteed up to 0.36 V rms; the supply on the board (5 to 8 V) is not known */
#define BBD_NOISE 0.50e-3f    /* V rms per sample [derived]: 60 dB typical under 0.25 V rms, A-weighted at 100 kHz. White at the clock rate */
#define LATENCY   3.5f        /* samples: sampler, BLEP and the feedback's one sample, taken off the delay (up to 11 cents at 12 ms) */
#define TIMER_HZ  35.0e6f     /* [unsure] dsPIC33EV at 70 MIPS, halved by the V3102: the clock period is a whole number of these */
#define MS_MIN    12.0f       /* [read] manual */
#define MS_MAX    160.0f
/* mixer: feedback resistor, film capacitor and two 1N4148-type diodes around one TL074 section */
#define MIX_R     27.0e3f     /* [read] three of them beside D10 to D15; place in the circuit [derived] */
#define MIX_HZ    12542.0f    /* [derived] 27k and 470 pF, both [read] */
#define D_IS      2.52e-9f    /* A, 1N4148 [general knowledge] */
#define D_NVT     0.0453f     /* V, n = 1.752 */
#define MIX_NOISE 6.0e-6f     /* V rms [estimate]: 18 nV/rtHz, gain about 2.3 */
#define OUT_HZ    12094.0f    /* [derived] two 5.6k in parallel and 4.7 nF, all [read]; the same pair as in the data sheet's circuit */
#define FILT_Q    0.60f       /* [derived] equal resistors with the two film values on the board, 680 and 470 pF; which filter uses them [unsure] */
#define RAIL      3.8f        /* V peak, op-amps on about +-4.5 V [unsure] */
#define HP_HZ     20.0f       /* coupling, two per line [unsure] */
#define TILT_HZ   500.0f      /* [read] manual */
#define WET       0.45f       /* [choice] one reflection of all three lines is about as loud as the dry */
/* Decay: linear pot (B10K [read]) into the V2164's exponential port (-33 mV/dB [read]): dB are linear in the knob */
#define DEC_SPAN  48.0f       /* dB over the travel [choice]: one reflection at 0, "well into self-oscillation" at 1 */
#define DEC_UNITY 0.75f       /* [read] onset "between 2 and 3 o'clock" */
/* Ratio at the ends, in octaves for lines 2 and 3 [choice]: 1.5 and 2.2 times, or the inverse */
#define RATIO_2   0.585f
#define RATIO_3   1.138f
/* modulation: rate inversely proportional to the delay [read]; amounts "intentionally subtle" [read], numbers [choice] */
#define MOD_K     0.040f      /* rate = MOD_K / delay: 0.25 Hz at 160 ms, 3.3 Hz at 12 ms */
static const float MOD_AMT[3] = { 0.0f, 0.005f, 0.015f };
static const float HICUT_HZ[3] = { 8000.0f, 4000.0f, 2000.0f };      /* [read] */

typedef struct { float b0, b1, b2, a1, a2; } bqc_t;
typedef struct {
    float buf[CELLS];
    int pos;
    float o1, o2, o3, o4;                      /* charge left behind */
    float x1, x2, x3, ph, hold, y0, y1, y2;    /* sampler and 4-point BLEP */
    float mix, hp1, hp2, pole, z1, z2;
    float dt, w0, w1, w2, w3, w4;              /* clock ticks per sample, charge-transfer weights */
    float lclk, clk_hz;                        /* log of the clock, glided */
    float ph_c, ph_r, r0, r1;                  /* cyclic phase, random phase, random targets */
    float d;                                   /* output of the previous sample */
} line_t;
typedef struct { line_t l[LINES]; float tilt, S, T, cut; } unit_t;

struct interim {
    float p[IN_COUNT], fs;
    unit_t u[2];
    bqc_t lp;
    float filt_now, k_ctl, k_sm, k_clk, k_slow, hp_a, out_a, mix_g, tilt_g, ms[LINES];
    float g_dry, g_wet, g_in, on, fb, tone, drive, offset, cut_a, c_s, c_d, st, bend, tail;
    float lim, lim_t, lim_ms, lim_up, lim_dn, ear_h, ear_l, k_lim;                  /* gain, its target, mean square, times */
    float ear[2][2];
    int ctl, live1;
    uint32_t rng;
};

/* ---------- small parts ---------- */
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline int bad(float x) { union { float f; uint32_t u; } v; v.f = x; return (v.u & 0x7f800000u) == 0x7f800000u; }
static inline uint32_t rnd(interim_t *e) { uint32_t r = e->rng; r ^= r << 13; r ^= r >> 17; r ^= r << 5; return e->rng = r; }
/* triangular noise, variance 1 */
static inline float noise1(interim_t *e) {
    uint32_t r = rnd(e);
    return ((float)(int)(r & 0xffff) - (float)(int)(r >> 16)) * (2.449490f / 65536.0f);
}
static inline float bend(float x) {
    float a = x < 0 ? -x : x;
    if (a <= BEND) return x;
    a = BEND + (1.0f - BEND) * tanhf((a - BEND) / (1.0f - BEND));
    return x < 0 ? -a : a;
}
/* order-8 knee: x/(1+(x/c)^8)^(1/8) */
static inline float knee(float x, float c) {
    float a = x < 0 ? -x : x;
    if (a < 0.35f * c) return x;
    if (a > 8.0f * c) return x < 0 ? -c : c;
    float r = x / c; r *= r; r *= r; r *= r;
    return x / sqrtf(sqrtf(sqrtf(1.0f + r)));
}
/* order-16 knee, the chip's window: exact to 2e-5 under 0.6 of it, which the diodes never let the signal pass (0.45 V) */
static inline float window(float x) {
    float a = x < 0 ? -x : x;
    if (a < 0.6f * BBD_CLIP) return x;
    if (a > 6.0f * BBD_CLIP) return x < 0 ? -BBD_CLIP : BBD_CLIP;
    float r = x / BBD_CLIP; r *= r; r *= r; r *= r; r *= r;
    return x / sqrtf(sqrtf(sqrtf(sqrtf(1.0f + r))));
}
/* One TL074 section: feedback resistor, capacitor and two diodes in parallel. x = what the output would be without
 * capacitor and diodes. Trapezoidal; the start is the smaller of two upper bounds. */
static inline float mixer(float *st, float g, float x) {
    const float D0 = 2.0f * MIX_R * D_IS;                       /* V: R * 2 Is */
    float q = *st + g * x, lin = q / (1.0f + g), a = lin < 0 ? -lin : lin, v;
    if (a < 0.12f) v = q / (1.0f + g + g * D0 / D_NVT);        /* under 0.5 % from the full solution */
    else {
        float qa = q < 0 ? -q : q, z = qa / (g * D0);
        v = D_NVT * logf(z + sqrtf(z * z + 1.0f));
        if (v > a) v = a;
        const float A = 0.5f * g * D0, B = A / D_NVT;
        for (int i = 0; i < 2; i++) {                       /* Halley: two steps do the work of four of Newton's */
            float ex = expf(v * (1.0f / D_NVT)), ie = 1.0f / ex;
            float f = v * (1.0f + g) + A * (ex - ie) - qa, f1 = 1.0f + g + B * (ex + ie), f2 = B / D_NVT * (ex - ie);
            v -= 2.0f * f * f1 / (2.0f * f1 * f1 - f * f2);
        }
        if (q < 0) v = -v;
    }
    *st = 2.0f * v - *st;
    return v;
}
/* The three low-passes of a line are warped at one common frequency: each at its own corner, their errors below it add up
 * to +0.8 dB per pass at 6 kHz. This way the line is within 0.15 dB up to 6 kHz, and falls faster above 8 */
static float warp(float hz, float fs) { const float f0 = 6000.0f; return tanf(PI_F * f0 / fs) * hz / f0; }
static void lowpass(bqc_t *c, float hz, float fs) {
    float k = warp(hz, fs), n0 = 1.0f / (1.0f + k / FILT_Q + k * k);
    c->b0 = c->b2 = k * k * n0; c->b1 = 2.0f * c->b0;
    c->a1 = 2.0f * (k * k - 1.0f) * n0;
    c->a2 = (1.0f - k / FILT_Q + k * k) * n0;
}
/* one-pole low-pass, trapezoidal */
static inline float tpt(float *s, float G, float x) { float v = (x - *s) * G, y = v + *s; *s = y + v; return y; }
static float tpt_g(float hz, float fs) { float k = warp(hz, fs); return k / (1.0f + k); }

/* Charge-transfer loss a of exp(-a(1-cos w)). The sheet guarantees 6 kHz at -3 dB for a 40 kHz clock, so a <= 0.75 there; the MN3005,
 * its larger cousin, measures 0.159. Geometric middle at 40 kHz, the MN3005's shape elsewhere [derived, unsure] */
static float cti(float hz) {
    const float K = 2.17f;
    if (hz <= 10e3f) return K * 0.067f;
    if (hz <= 40e3f) return K * (0.067f + 0.092f * log2f(hz / 10e3f) * 0.5f);
    if (hz <= 100e3f) return K * (0.159f - 0.079f * log2f(hz / 40e3f) / 1.321928f);
    return K * 0.080f;
}

/* what the limiter hears: under 60 Hz cut, above 1.5 kHz up by 4 dB */
static inline float ear(const interim_t *e, float s[2], float x) {
    s[0] += e->ear_h * (x - s[0]); x -= s[0];
    s[1] += e->ear_l * (x - s[1]);
    return x + 0.6f * (x - s[1]);
}
static float limit_gain(float ms, float ceil_db) {
    if (ceil_db > -0.01f) return 1.0f;                                       /* 0 dB = off */
    float over = 10.0f * log10f(ms + 1e-20f) + 3.01f - ceil_db;              /* dB of a sine's peak: 0 = full scale */
    if (over <= -0.5f * LIM_KNEE) return 1.0f;
    if (over < 0.5f * LIM_KNEE) { over += 0.5f * LIM_KNEE; over = over * over / (2.0f * LIM_KNEE); }
    return powf(10.0f, -LIM_SLOPE * over * 0.05f);
}

/* ---------- control ---------- */
/* position 0..1 on the log range 12..160 ms, for each of the three lengths; Flip is the pedal's S input */
static void lengths(const float *p, float ms[LINES]) {
    const float oct = log2f(MS_MAX / MS_MIN), r = 2.0f * p[IN_RATIO] - 1.0f, f = p[IN_FLIP];
    const float ex[LINES] = { 0.0f, RATIO_2 * r, RATIO_3 * r };
    for (int k = 0; k < LINES; k++) {
        float q = clampf(p[IN_SIZE] + ex[k] / oct, 0.0f, 1.0f);
        q = q * (1.0f - f) + (1.0f - q) * f;
        ms[k] = MS_MIN * exp2f(q * oct);
    }
}
static void set_clock(line_t *s, float hz, float fs) {
    float count = floorf(TIMER_HZ / clampf(hz, 8.0e3f, 200.0e3f) + 0.5f);
    hz = TIMER_HZ / count;
    s->clk_hz = hz; s->dt = hz / fs;
    float a = cti(hz), g = 1.0f / (1.0f + a * (1.0f + a * (0.5f + a * (1 / 6.f + a * (1 / 24.f)))));
    s->w0 = g; s->w1 = a * g; s->w2 = 0.5f * a * s->w1; s->w3 = a * (1 / 3.f) * s->w2; s->w4 = a * 0.25f * s->w3;
}
static void control(interim_t *e, int snap) {
    const float *p = e->p;
    e->lim_t = limit_gain(e->lim_ms, p[IN_LIMIT]);
    if (p[IN_FILTER] != e->filt_now) {
        float d = p[IN_FILTER] - e->filt_now;
        e->filt_now = snap || (d < 1.0f && d > -1.0f) ? p[IN_FILTER] : e->filt_now + d * e->k_ctl;
        lowpass(&e->lp, e->filt_now, e->fs);
    }
    float len[LINES];
    lengths(p, len);
    const int type = (int)p[IN_TYPE];
    const float amt = MOD_AMT[(int)p[IN_DEPTH]] * p[IN_MODTRIM];
    const float gc = type == 0 ? 0.0f : type == 1 ? 0.7f : 1.0f, gr = type == 2 ? 0.0f : type == 1 ? 0.7f : 1.0f;
    const int units = e->live1 ? 2 : 1;
    for (int k = 0; k < LINES; k++) e->ms[k] = len[(k + type) % LINES];       /* [read] the switch rotates the lines: heard as a pluck */
    for (int j = 0; j < units; j++) for (int k = 0; k < LINES; k++) {
        line_t *s = &e->u[j].l[k];
        float ms = e->ms[k], inc = MOD_K * 1000.0f / ms * CTL / e->fs;
        s->ph_c += inc; if (s->ph_c >= 1.0f) s->ph_c -= 1.0f;
        s->ph_r += inc;
        if (s->ph_r >= 1.0f) { s->ph_r -= 1.0f; s->r0 = s->r1; s->r1 = (float)(int32_t)rnd(e) * (1.0f / 2147483648.0f); }
        float t = s->ph_r * s->ph_r * (3.0f - 2.0f * s->ph_r);
        float m = amt * (gc * sinf(2.0f * PI_F * s->ph_c) + gr * (s->r0 + (s->r1 - s->r0) * t));
        float target = logf(CELLS / (ms * 0.001f - LATENCY / e->fs));
        if (snap) s->lclk = target;
        s->lclk += (target - s->lclk) * e->k_clk;
        set_clock(s, expf(s->lclk) / (1.0f + m), e->fs);
    }
}

/* ---------- audio ---------- */
static inline float bbd_tick(interim_t *e, line_t *s, float x, float off, float dc, float iq, float nz) {
    float v = x + off, o = s->buf[s->pos];
    s->buf[s->pos] = (window(v + BBD_A2 * v * v) - dc) * iq;
    s->pos = (s->pos + 1) & (CELLS - 1);
    float y = s->w0 * o + s->w1 * s->o1 + s->w2 * s->o2 + s->w3 * s->o3 + s->w4 * s->o4;
    s->o4 = s->o3; s->o3 = s->o2; s->o2 = s->o1; s->o1 = o;
    return y + nz * noise1(e);
}
/* continuous-time side of the BBD: cubic sampling at each tick, held output with a 4-point BLEP (Gabrielli 2025) */
static inline float bbd_run(interim_t *e, line_t *s, float x, float off, float dc, float iq, float nz) {
    float c0 = 0, c1 = 0, c2 = 0, c3 = 0, inv = 1.0f / s->dt;
    const float a = s->x3, b = s->x2, c = s->x1, d = x;
    s->ph += s->dt;
    while (s->ph >= 1.0f) {
        float q = (s->ph - 1.0f) * inv, t = 1.0f - q;
        float t1 = t + 1.0f, u = t - 1.0f, u2 = t - 2.0f;
        float xi = -a * t * u * u2 * (1 / 6.f) + b * t1 * u * u2 * 0.5f - c * t1 * t * u2 * 0.5f + d * t1 * t * u * (1 / 6.f);
        float o = bbd_tick(e, s, xi, off, dc, iq, nz), h = o - s->hold, q2 = q * q;
        s->hold = o;
        c0 += h * (q2 * (q2 * (1 / 24.f) - 1 / 12.f));
        c1 += h * (q2 * (-q2 * 0.125f + q * (1 / 6.f) + 0.5f) - 1 / 24.f);
        c2 += h * (q2 * (q2 * 0.125f - q * (1 / 3.f) - 0.25f) + q - 0.5f);
        c3 += h * (q2 * (-q2 * (1 / 24.f) + q * (1 / 6.f) - 1 / 6.f) + 1 / 24.f);
        s->ph -= 1.0f;
    }
    s->x3 = b; s->x2 = c; s->x1 = x;
    float out = s->y0 + c0;
    s->y0 = s->y1 + c1; s->y1 = s->hold + c2 + s->y2; s->y2 = c3;
    return out;
}
static inline void line_run(interim_t *e, line_t *s, float x, float off, float dc, float iq, float nm, float nb) {
    x = mixer(&s->mix, e->mix_g, x + nm * noise1(e));
    s->hp1 += e->hp_a * (x - s->hp1); x -= s->hp1;
    x = bbd_run(e, s, x, off, dc, iq, nb);
    x = tpt(&s->pole, e->out_a, x);
    const bqc_t *c = &e->lp;
    float y = c->b0 * x + s->z1;
    s->z1 = c->b1 * x - c->a1 * y + s->z2;
    s->z2 = c->b2 * x - c->a2 * y;
    s->hp2 += e->hp_a * (y - s->hp2);
    s->d = y - s->hp2;
}
static inline float unit_run(interim_t *e, unit_t *u, float in, float off, float dc, float iq, float nm, float nb) {
    const float P = e->c_s * (u->S + u->T);                        /* the fourth path: sum of the lines plus the tone's output */
    for (int k = 0; k < LINES; k++) line_run(e, &u->l[k], in + e->fb * (P - e->c_d * u->l[k].d), off, dc, iq, nm, nb);
    u->S = knee(u->l[0].d + u->l[1].d + u->l[2].d, RAIL);
    float lo = tpt(&u->tilt, e->tilt_g, u->S), hi = u->S - lo;
    u->T = knee(2.0f * ((1.0f - e->tone) * lo + e->tone * hi), RAIL);   /* pot between a low-pass and a high-pass; flat in the middle */
    return tpt(&u->cut, e->cut_a, u->T);
}

void in_render(interim_t *e, const float *il, const float *ir, float *ol, float *or_, int n) {
    const float *p = e->p;
    const float ks = e->k_sm;
    const int byp = p[IN_BYPASS] > 0.5f, trails = p[IN_TRAILS] > 0.5f, stereo = p[IN_CHANNELS] > 0.5f, others = p[IN_MATRIX] > 0.5f;
    const float vol = powf(10.0f, p[IN_VOLUME] * 0.05f) * in_mix_gain(e), m = p[IN_MIX];
    const float t_dry = byp ? 1.0f : (1.0f - m) * vol, t_wet = byp && !trails ? 0.0f : m * vol, t_in = byp ? 0.0f : 1.0f;
    const float t_fb = powf(10.0f, in_decay_db(e) * 0.05f), t_drv = powf(10.0f, p[IN_DRIVE] * 0.05f);
    /* Householder: (S+T)/3 - d. "Others": each line hears only the two others, halved so that Decay keeps its range */
    const float t_cs = others ? 0.25f : 1.0f / 3.0f, t_cd = others ? 0.5f : 1.0f;
    const float b = p[IN_BIAS], t_off = (b < 0.1f ? 10.0f * b : 1.0f) * (0.72f + 0.25f * b),   /* V: where ordinary signals reach the window */
                 t_cut = tpt_g(HICUT_HZ[(int)p[IN_HICUT]], e->fs);
    const float nz = p[IN_NOISE] > 1e-6f ? p[IN_NOISE] : 1e-6f, nm = nz * MIX_NOISE, nb = nz * BBD_NOISE;   /* never exactly 0: keeps denormals away */

    if (stereo && !e->live1) {                                    /* the second pedal starts as a copy, so a tail goes on; its modulation is its own */
        e->u[1] = e->u[0];
        for (int k = 0; k < LINES; k++) {
            line_t *a = &e->u[1].l[k];
            a->ph_c += 0.5f; if (a->ph_c >= 1.0f) a->ph_c -= 1.0f;
        }
        e->live1 = 1; e->ctl = 0;
    }
    for (int i = 0; i < n; i++) {
        if (e->ctl-- <= 0) { control(e, 0); e->ctl = CTL - 1; }
#define SM(v,t) (v) += ks * ((t) - (v))
        SM(e->g_dry, t_dry); SM(e->g_wet, t_wet); SM(e->g_in, t_in); SM(e->fb, t_fb); SM(e->tone, p[IN_TONE]); 
        if (t_drv < e->drive * e->k_slow) e->drive *= e->k_slow;              /* down by 30 dB a second at most: the lines still hold the louder sound */
        else SM(e->drive, t_drv);
        SM(e->offset, t_off); SM(e->cut_a, t_cut); SM(e->c_s, t_cs); SM(e->c_d, t_cd); SM(e->st, stereo ? 1.0f : 0.0f);
        const float dl = il[i], dr = ir[i], v = FS_V * e->drive * e->g_in, st = e->st, off = e->offset;
        const float dc = window(off + BBD_A2 * off * off), iq = 1.0f / (1.0f + 2.0f * BBD_A2 * off);
        const float mono = 0.5f * (dl + dr), ov = WET / (FS_V * e->drive);
        float w0 = ov * unit_run(e, &e->u[0], v * (mono + st * (dl - mono)), off, dc, iq, nm, nb), w1 = w0;
        if (e->live1) w1 = w0 + st * (ov * unit_run(e, &e->u[1], v * dr, off, dc, iq, nm, nb) - w0);
        float h = ear(e, e->ear[0], w0), h2 = h * h;
        if (e->live1) { h = ear(e, e->ear[1], w1); if (h * h > h2) h2 = h * h; }
        e->lim_ms += (h2 > e->lim_ms ? e->lim_up : e->lim_dn) * (h2 - e->lim_ms);
        e->lim += e->k_lim * (e->lim_t - e->lim);
        if (e->lim_t == 1.0f && e->lim > 0.99999f) e->lim = 1.0f;                /* at rest it is exactly out of the way */
        w0 *= e->lim; w1 *= e->lim;
        const float pl = e->g_wet * w0, pr = e->g_wet * w1, yl = e->g_dry * dl + pl, yr = e->g_dry * dr + pr;
        /* bend instead of clip while the reverb is heard or the dry is raised; the dry alone stays exact */
        const float al = fabsf(pl), ar = fabsf(pr), am = al > ar ? al : ar;
        e->tail = am > e->tail ? am : e->tail * 0.9998f;
        if (e->tail > 0.003f || e->g_dry > 1.0001f) e->bend = 1.0f; else SM(e->bend, 0.0f);
        ol[i] = yl + e->bend * (bend(yl) - yl);
        or_[i] = yr + e->bend * (bend(yr) - yr);
    }
    if (!stereo && e->st < 1e-4f) { e->live1 = 0; e->st = 0.0f; }

    int hit = bad(e->tail) || bad(e->bend) || bad(e->lim) || bad(e->lim_ms) || bad(e->ear[0][0]) || bad(e->ear[0][1]) || bad(e->ear[1][0]) || bad(e->ear[1][1]);
    for (int j = 0; j <= e->live1; j++) {
        const unit_t *u = &e->u[j];
        hit |= bad(u->S) || bad(u->T) || bad(u->tilt) || bad(u->cut);
        for (int k = 0; k < LINES; k++) {
            const line_t *s = &u->l[k];
            hit |= bad(s->mix) || bad(s->hp1) || bad(s->hp2) || bad(s->pole) || bad(s->z1) || bad(s->z2) || bad(s->d) || bad(s->hold)
                || bad(s->o1) || bad(s->x1) || bad(s->x2) || bad(s->x3) || bad(s->y0) || bad(s->y1) || bad(s->y2) || bad(s->ph) || bad(s->lclk);
        }
    }
    if (hit) {
        in_reset(e);
        memset(ol, 0, (size_t)n * sizeof *ol); memset(or_, 0, (size_t)n * sizeof *or_);
    }
}

/* ---------- life cycle ---------- */
void in_reset(interim_t *e) {
    memset(e->u, 0, sizeof e->u);
    e->rng = 0x1234567u; e->ctl = 0; e->live1 = 0; e->st = 0;
    for (int k = 0; k < LINES; k++) { e->u[0].l[k].ph_c = (float)k / LINES; e->u[0].l[k].ph_r = (float)k / LINES; }
    e->g_dry = 1; e->g_wet = 0; e->g_in = 1; e->bend = 0; e->tail = 0; e->fb = 0; e->offset = 0;
    e->lim = e->lim_t = 1; e->lim_ms = 0; memset(e->ear, 0, sizeof e->ear);
    e->tone = e->p[IN_TONE]; e->drive = powf(10.0f, e->p[IN_DRIVE] * 0.05f); e->cut_a = tpt_g(HICUT_HZ[(int)e->p[IN_HICUT]], e->fs);
    e->c_s = e->p[IN_MATRIX] > 0.5f ? 0.25f : 1.0f / 3.0f; e->c_d = e->p[IN_MATRIX] > 0.5f ? 0.5f : 1.0f;
    control(e, 1);
}
interim_t *in_create(float fs) {
    interim_t *e = (interim_t *)calloc(1, sizeof *e);
    if (!e) return 0;
    e->fs = fs;
    for (int i = 0; i < IN_COUNT; i++) e->p[i] = IN_INFO[i].def;
    e->hp_a = 1.0f - expf(-2.0f * PI_F * HP_HZ / fs);
    e->out_a = tpt_g(OUT_HZ, fs);
    e->mix_g = warp(MIX_HZ, fs);
    e->tilt_g = tpt_g(TILT_HZ, fs);
    e->k_ctl = 1.0f - expf(-CTL / (0.015f * fs));
    e->k_clk = 1.0f - expf(-CTL / (0.030f * fs));             /* [choice] the knob is read by a converter, so a turn glides */
    e->k_sm = 1.0f - expf(-1.0f / (0.005f * fs));
    e->lim_up = 1.0f - expf(-1.0f / (LIM_ATT * fs)); e->lim_dn = 1.0f - expf(-1.0f / (LIM_REL * fs));
    e->ear_h = 1.0f - expf(-2.0f * PI_F * 60.0f / fs); e->ear_l = 1.0f - expf(-2.0f * PI_F * 1500.0f / fs);
    e->k_lim = 1.0f - expf(-1.0f / (0.004f * fs));
    e->k_slow = powf(10.0f, -30.0f / 20.0f / fs);
    in_reset(e);
    return e;
}
void in_destroy(interim_t *e) { free(e); }
void in_set(interim_t *e, int id, float v) {
    if (id < 0 || id >= IN_COUNT || bad(v)) return;
    v = clampf(v, IN_INFO[id].min, IN_INFO[id].max);
    if (IN_INFO[id].names) v = floorf(v + 0.5f);
    e->p[id] = v;
}
float in_get(const interim_t *e, int id) { return id < 0 || id >= IN_COUNT ? 0.0f : e->p[id]; }
float in_delay_ms(const interim_t *e, int k) {
    float ms[LINES];
    if (k < 0 || k >= LINES) return 0.0f;
    lengths(e->p, ms);
    return ms[k];
}
float in_clock_hz(const interim_t *e, int k) { return k < 0 || k >= LINES ? 0.0f : e->u[0].l[k].clk_hz; }
/* The Mix pot is linear: half way the dry has lost 6 dB, and the reverb is about 4.4 dB under what goes in, so a full mix came out 4 to 6 dB
 * quieter. One gain for both keeps their balance and the level: 1 at Mix 0, and the dry never above 1. */
float in_mix_gain(const interim_t *e) {
    const float W = 0.6f, m = e->p[IN_MIX];
    return 1.0f / sqrtf((1.0f - m) * (1.0f - m) + W * W * m * m);
}
float in_limit_gain(const interim_t *e) { return e->lim; }
float in_decay_db(const interim_t *e) { return DEC_SPAN * (e->p[IN_DECAY] - DEC_UNITY); }
