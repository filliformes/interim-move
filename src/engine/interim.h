/* Interim: circuit model of a three-line bucket-brigade reverb (3 x V3205SD, V2164 VCAs, diode limiters).
 * Host-independent core, in volts. Author: Filliformes. License: MIT.
 * What is read, derived or guessed: docs/research.md, docs/components.md. */
#ifndef INTERIM_H
#define INTERIM_H
#ifdef __cplusplus
extern "C" {
#endif

/* X(ID, key, label, min, max, default, step, enum names or 0). Keys are append-only once released. */
#define IN_PARAMS(X) \
 X(SIZE,    "size",     "Size",      0, 1, 0.55f, 0.01f,  0) \
 X(RATIO,   "ratio",    "Ratio",     0, 1, 0.68f, 0.01f,  0) \
 X(DECAY,   "decay",    "Decay",     0, 1, 0.68f, 0.005f, 0) \
 X(TONE,    "tone",     "Tone",      0, 1, 0.50f, 0.01f,  0) \
 X(MIX,     "mix",      "Mix",       0, 1, 0.45f, 0.01f,  0) \
 X(DEPTH,   "depth",    "Mod Depth", 0, 2, 1, 1,          "None|Slight|More") \
 X(TYPE,    "type",     "Mod Type",  0, 2, 1, 1,          "Random|Both|Cyclical") \
 X(HICUT,   "hicut",    "Hi Cut",    0, 2, 0, 1,          "8 kHz|4 kHz|2 kHz") \
 X(VOLUME,  "volume",   "Volume", -24, 12, 0, 0.5f,    0) \
 X(DRIVE,   "drive",    "Drive",  -12, 18, 0, 0.5f,    0) \
 X(FLIP,    "flip",     "Flip",      0, 1, 0, 0.01f,      0) \
 X(CHANNELS,"channels", "Channels",  0, 1, 1, 1,          "Mono|Stereo") \
 X(BYPASS,  "bypass",   "Bypass",    0, 1, 0, 1,          "No|Yes") \
 X(TRAILS,  "trails",   "Trails",    0, 1, 1, 1,          "Off|On") \
 X(MATRIX,  "matrix",   "Matrix",    0, 1, 1, 1,          "Householder|Others") \
 X(NOISE,   "noise",    "Noise",     0, 2, 0.5f, 0.01f,      0) \
 X(FILTER,  "filter",   "Filter", 4000, 12000, 8000, 50, 0) \
 X(MODTRIM, "mod_trim", "Mod Trim",  0, 4, 1, 0.05f,      0) \
 X(BIAS,    "bias",     "BBD Bias",  0, 1, 0.5f, 0.01f,      0) \
 X(LIMIT,   "limit",    "Limiter",   -30, 0, -8.5f, 0.5f,   0)

enum {
#define X(id,k,l,a,b,d,s,e) IN_##id,
    IN_PARAMS(X)
#undef X
    IN_COUNT
};
typedef struct { const char *key, *label; float min, max, def, step; const char *names; } in_param_t;
extern const in_param_t IN_INFO[IN_COUNT];

typedef struct interim interim_t;
interim_t *in_create(float sample_rate);                 /* the only allocation */
void  in_destroy(interim_t *e);
void  in_reset(interim_t *e);                            /* empties the delay lines */
void  in_set(interim_t *e, int id, float v);             /* clamped, enums rounded; realtime safe */
float in_get(const interim_t *e, int id);
void  in_render(interim_t *e, const float *in_l, const float *in_r, float *out_l, float *out_r, int n); /* +-1 = full scale; may be in place */
float in_delay_ms(const interim_t *e, int line);         /* nominal delay of line 0..2, before modulation */
float in_clock_hz(const interim_t *e, int line);         /* BBD clock now, for tests */
float in_mix_gain(const interim_t *e);                   /* makes up for what Mix takes away, dry and reverb alike */
float in_limit_gain(const interim_t *e);                 /* 1 = the limiter rests */
float in_decay_db(const interim_t *e);                   /* loop gain set by the Decay knob */
#ifdef __cplusplus
}
#endif
#endif
