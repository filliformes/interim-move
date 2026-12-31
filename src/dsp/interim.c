/* Interim: Schwung audio FX adapter. Author: Filliformes. License: MIT.
 * Thin layer only: parameters, state and int16 audio. All the sound is
 * in ../engine/interim.c.
 * No malloc, lock, file or log in process_block, set_param or get_param. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio_fx_api_v2.h"
#include "../engine/interim.h"
#include "ui_tables.h"          /* generated: CHAIN_PARAMS, pages, knobs */

_Static_assert(UI_PARAM_COUNT == IN_COUNT, "IN_PARAMS changed: run scripts/gen_ui.py");

#define SAMPLE_RATE 44100.0f
#define BLOCK       128

typedef struct {
    interim_t *e;
    int page;                   /* knob page shown, for the knob_N_* keys */
    uint32_t rng;               /* Randomize */
} inst_t;

/* ---------- lifecycle ---------- */
static void *create_instance(const char *module_dir, const char *config_json) {
    (void)module_dir; (void)config_json;
    inst_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->e = in_create(SAMPLE_RATE);
    if (!s->e) { free(s); return NULL; }
    struct timespec now = {0, 0};
    clock_gettime(CLOCK_REALTIME, &now);            /* other sounds each time, and in each slot */
    s->rng = ((uint32_t)now.tv_nsec ^ (uint32_t)now.tv_sec * 2654435761u ^ (uint32_t)(uintptr_t)s) | 1u;
    return s;
}

static void destroy_instance(void *instance) {
    inst_t *s = instance;
    if (!s) return;
    in_destroy(s->e);
    free(s);
}

/* ---------- audio ---------- */
static inline int16_t to_i16(float x) {
    x *= 32768.0f;
    x = x > -32768.0f ? (x < 32767.0f ? x : 32767.0f) : -32768.0f;
    return (int16_t)(x < 0.0f ? x - 0.5f : x + 0.5f);
}

static void process_block(void *instance, int16_t *io, int frames) {
    inst_t *s = instance;
    float l[BLOCK], r[BLOCK];
    if (!s || !io || frames <= 0) return;
    while (frames > 0) {
        int n = frames < BLOCK ? frames : BLOCK;
        for (int i = 0; i < n; i++) {
            l[i] = (float)io[2 * i] * (1.0f / 32768.0f);
            r[i] = (float)io[2 * i + 1] * (1.0f / 32768.0f);
        }
        in_render(s->e, l, r, l, r, n);
        for (int i = 0; i < n; i++) {
            io[2 * i] = to_i16(l[i]);
            io[2 * i + 1] = to_i16(r[i]);
        }
        io += 2 * n;
        frames -= n;
    }
}

/* ---------- values ---------- */
static int find_key(const char *key) {
    for (int i = 0; i < IN_COUNT; i++)
        if (strcmp(key, IN_INFO[i].key) == 0) return i;
    return -1;
}

/* a plain decimal number and nothing else (no "nan" or "inf") */
static int parse_num(const char *val, float *out) {
    const char *p = val;
    while (*p == ' ') p++;
    if (*p == '-' || *p == '+') p++;
    if (*p == '.') p++;
    if (*p < '0' || *p > '9') return 0;
    char *end;
    float f = strtof(val, &end);
    while (*end == ' ') end++;
    if (*end || f < -1e6f || f > 1e6f) return 0;
    *out = f;
    return 1;
}

/* option i of "A|B|C": start and length, or NULL past the end */
static const char *option(const char *names, int i, int *len) {
    for (;;) {
        const char *bar = strchr(names, '|');
        if (i <= 0) {
            *len = bar ? (int)(bar - names) : (int)strlen(names);
            return i == 0 ? names : NULL;
        }
        if (!bar) return NULL;
        names = bar + 1;
        i--;
    }
}

/* option name first, then index; anything else changes nothing */
static void set_value(inst_t *s, int id, const char *val) {
    const in_param_t *p = &IN_INFO[id];
    float f;
    /* 0.1.0 said "On" (the effect is on) and "Bypassed": sounds saved with it keep their meaning */
    if (id == IN_BYPASS) val = strcmp(val, "On") == 0 ? "No" : strcmp(val, "Bypassed") == 0 ? "Yes" : val;
    if (p->names) {
        const char *o;
        int len;
        for (int i = 0; (o = option(p->names, i, &len)) != NULL; i++)
            if ((int)strlen(val) == len && memcmp(val, o, (size_t)len) == 0) {
                in_set(s->e, id, (float)i);
                return;
            }
        if (!parse_num(val, &f) || f < 0.0f || f > p->max) return;
    } else {
        if (!parse_num(val, &f)) return;
        if (p->step >= 1.0f) f = (float)(int)(f < 0.0f ? f - 0.5f : f + 0.5f);
    }
    in_set(s->e, id, f);                    /* the engine clamps and rounds enums */
}

/* never hand back a truncated answer */
static int serve(char *buf, int buf_len, const char *str, int n) {
    if (n < 0 || n >= buf_len) return -1;
    memcpy(buf, str, (size_t)n);
    buf[n] = 0;
    return n;
}
static int serve_str(char *buf, int buf_len, const char *str) {
    return serve(buf, buf_len, str, (int)strlen(str));
}

/* the value as get_param and state give it */
static int get_value(const inst_t *s, int id, char *buf, int buf_len) {
    const in_param_t *p = &IN_INFO[id];
    float f = in_get(s->e, id);
    if (p->names) {
        int len;
        const char *o = option(p->names, (int)(f + 0.5f), &len);
        return o ? serve(buf, buf_len, o, len) : -1;
    }
    char tmp[32];
    if (p->step >= 1.0f) snprintf(tmp, sizeof tmp, "%d", (int)(f < 0.0f ? f - 0.5f : f + 0.5f));
    else                 snprintf(tmp, sizeof tmp, "%.4f", f);
    return serve_str(buf, buf_len, tmp);
}

/* the value as the knob overlay shows it, with its unit */
static int knob_text(const inst_t *s, int id, char *buf, int buf_len) {
    float f = in_get(s->e, id);
    char tmp[48];
    if (IN_INFO[id].names) return get_value(s, id, buf, buf_len);
    switch (id) {
    case IN_SIZE:   snprintf(tmp, sizeof tmp, "%.0f ms", in_delay_ms(s->e, 0)); break;
    case IN_RATIO:  snprintf(tmp, sizeof tmp, "%.0f/%.0f/%.0f", in_delay_ms(s->e, 0),
                             in_delay_ms(s->e, 1), in_delay_ms(s->e, 2)); break;
    case IN_DECAY:  snprintf(tmp, sizeof tmp, "%+.1f dB", in_decay_db(s->e)); break;
    case IN_TONE: {                                 /* 0 % at the centre */
        float x = (f - 0.5f) * 200.0f;
        int pc = (int)(x < 0.0f ? x - 0.5f : x + 0.5f);
        snprintf(tmp, sizeof tmp, pc ? "%+d%%" : "%d%%", pc);
        break;
    }
    case IN_VOLUME:
    case IN_DRIVE:  snprintf(tmp, sizeof tmp, "%+.1f dB", f); break;
    case IN_LIMIT:  snprintf(tmp, sizeof tmp, f > -0.01f ? "Off" : "%.1f dB", f); break;
    case IN_FILTER: snprintf(tmp, sizeof tmp, "%.0f Hz", f); break;
    case IN_NOISE:
    case IN_MODTRIM: snprintf(tmp, sizeof tmp, "%.2f x", f); break;
    default:        snprintf(tmp, sizeof tmp, "%.0f%%", f * 100.0f); break;
    }
    return serve_str(buf, buf_len, tmp);
}

/* ---------- state ---------- */
/* value of "key" in a JSON object, quoted or bare; tolerant of white space */
static int state_get(const char *json, const char *key, char *out, int n) {
    char q[40];
    int ql = snprintf(q, sizeof q, "\"%s\"", key);
    for (const char *p = strstr(json, q); p; p = strstr(p, q)) {
        p += ql;
        const char *v = p;
        while (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n') v++;
        if (*v++ != ':') continue;                  /* matched a value, not a key */
        while (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n') v++;
        int quoted = *v == '"', i = 0;
        if (quoted) v++;
        while (*v && i < n - 1 &&
               (quoted ? *v != '"' : !strchr(",} \t\r\n", *v))) out[i++] = *v++;
        out[i] = 0;
        return i > 0;
    }
    return 0;
}

static void set_state(inst_t *s, const char *json) {
    char v[32];
    for (int id = 0; id < IN_COUNT; id++)
        if (state_get(json, IN_INFO[id].key, v, sizeof v))
            set_value(s, id, v);
}

static int get_state(const inst_t *s, char *buf, int buf_len) {
    int n = 0;
    for (int id = 0; id < IN_COUNT; id++) {
        char v[32];
        if (get_value(s, id, v, sizeof v) < 0) continue;
        int w = snprintf(buf + n, (size_t)(buf_len - n), "%c\"%s\":\"%s\"",
                         n ? ',' : '{', IN_INFO[id].key, v);
        if (w < 0 || w >= buf_len - n) return -1;
        n += w;
    }
    if (n >= buf_len - 1) return -1;
    buf[n++] = '}';
    buf[n] = 0;
    return n;
}

/* ---------- randomize ---------- */
#define RANDOMIZE_OFF "-"
#define RANDOMIZE_GO  "Go!"

static float rnd(inst_t *s, float lo, float hi) {
    uint32_t x = s->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    s->rng = x;
    return lo + (hi - lo) * (float)(x >> 8) * (1.0f / 16777216.0f);
}
static int chance(inst_t *s, float p) { return rnd(s, 0.0f, 1.0f) < p; }
static void put(inst_t *s, int id, float v) {                 /* on the knob's own steps */
    float st = IN_INFO[id].step;
    in_set(s->e, id, st * (float)(int)(v / st + (v < 0.0f ? -0.5f : 0.5f)));
}

/* The highest Decay whose tail still dies away, whatever Size, Ratio and Flip. Tone sits in the loop and moves it.
 * Measured with the engine; tests/random.c checks it. */
static float decay_ceiling(const inst_t *s) {
    static const float ONSET[5] = {0.634f, 0.684f, 0.750f, 0.694f, 0.644f};       /* Tone 0, 1/4, 1/2, 3/4, 1 */
    float t = in_get(s->e, IN_TONE) * 4.0f;
    int i = t >= 4.0f ? 3 : (int)t;
    return ONSET[i] + (t - (float)i) * (ONSET[i + 1] - ONSET[i]);
}

/* Everything that shapes the reverb. Left alone, on purpose: Volume, Channels, Bypass, Trails, Limiter and the Trims page. */
static void randomize(inst_t *s) {
    interim_t *e = s->e;
    float u;
    put(s, IN_SIZE, rnd(s, 0.10f, 1.0f));
    put(s, IN_RATIO, rnd(s, 0.0f, 1.0f));
    put(s, IN_FLIP, chance(s, 0.6f) ? 0.0f : rnd(s, 0.0f, 1.0f));
    put(s, IN_TONE, rnd(s, 0.20f, 0.80f));
    put(s, IN_MIX, rnd(s, 0.35f, 0.65f));
    put(s, IN_DRIVE, rnd(s, -6.0f, 9.0f));
    in_set(e, IN_DEPTH, chance(s, 0.2f) ? 0.0f : chance(s, 0.6f) ? 1.0f : 2.0f);
    in_set(e, IN_TYPE, (float)(int)rnd(s, 0.0f, 2.999f));
    in_set(e, IN_HICUT, chance(s, 0.5f) ? 0.0f : chance(s, 0.6f) ? 1.0f : 2.0f);
    u = rnd(s, 0.0f, 1.0f);                                   /* after Tone: more long tails than short ones */
    put(s, IN_DECAY, decay_ceiling(s) - 0.012f - 0.20f * u * u);
}

/* ---------- parameters ---------- */
/* "knob_3_value": returns 2 (the knob, 0-based) and leaves "value" in *what */
static int parse_knob(const char *key, const char **what) {
    if (strncmp(key, "knob_", 5) != 0) return -1;
    if (key[5] < '1' || key[5] > '8' || key[6] != '_') return -1;
    *what = key + 7;
    return key[5] - '1';
}

static void set_param(void *instance, const char *key, const char *val) {
    inst_t *s = instance;
    if (!s || !key || !val) return;
    if (strcmp(key, "state") == 0) { set_state(s, val); return; }
    if (strcmp(key, "_level") == 0) {               /* page shown, by level key or name */
        s->page = 0;
        for (int i = 1; i < UI_PAGES; i++)
            if (strcmp(val, UI_PAGE_KEY[i]) == 0 || strcmp(val, UI_PAGE_NAME[i]) == 0) s->page = i;
        return;
    }
    const char *what;
    int knob = parse_knob(key, &what);
    if (knob >= 0) {
        int id = UI_KNOBS[s->page][knob];
        float d;
        if (id < 0 || strcmp(what, "adjust") != 0 || !parse_num(val, &d)) return;
        if (id == IN_BUTTON) { if (d != 0.0f) randomize(s); return; }
        in_set(s->e, id, in_get(s->e, id) + d * IN_INFO[id].step);
        return;
    }
    if (strcmp(key, "randomize") == 0) {            /* the name or the index of the second option, nothing else */
        if (strcmp(val, RANDOMIZE_GO) == 0 || strcmp(val, "1") == 0) randomize(s);
        return;
    }
    int id = find_key(key);
    if (id >= 0) set_value(s, id, val);
}

static int get_param(void *instance, const char *key, char *buf, int buf_len) {
    inst_t *s = instance;
    if (!s || !key || !buf || buf_len < 1) return -1;

    const char *what;
    int knob = parse_knob(key, &what);
    if (knob >= 0) {
        int id = UI_KNOBS[s->page][knob];
        if (id < 0) return -1;
        if (id == IN_BUTTON) return strcmp(what, "name") == 0 ? serve_str(buf, buf_len, "Randomize")
                                  : strcmp(what, "value") == 0 ? serve_str(buf, buf_len, RANDOMIZE_OFF) : -1;
        if (strcmp(what, "name") == 0)  return serve_str(buf, buf_len, IN_INFO[id].label);
        if (strcmp(what, "value") == 0) return knob_text(s, id, buf, buf_len);
        return -1;
    }
    if (strcmp(key, "chain_params") == 0) return serve_str(buf, buf_len, CHAIN_PARAMS);
    if (strcmp(key, "randomize") == 0)    return serve_str(buf, buf_len, RANDOMIZE_OFF);
    if (strcmp(key, "name") == 0)         return serve_str(buf, buf_len, "Interim");
    if (strcmp(key, "state") == 0)        return get_state(s, buf, buf_len);

    int id = find_key(key);
    /* unknown keys must answer -1 (0 breaks Master FX editing) */
    return id >= 0 ? get_value(s, id, buf, buf_len) : -1;
}

/* ---------- export ---------- */
audio_fx_api_v2_t *move_audio_fx_init_v2(const host_api_v1_t *host) {
    static audio_fx_api_v2_t api = {
        .api_version      = AUDIO_FX_API_VERSION_2,
        .create_instance  = create_instance,
        .destroy_instance = destroy_instance,
        .process_block    = process_block,
        .set_param        = set_param,
        .get_param        = get_param,
        .on_midi          = NULL,
    };
    (void)host;                                     /* no tempo, nothing else needed */
    return &api;
}
