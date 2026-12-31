/* Adapter contract test. It includes the adapter so it can walk its tables.
 *   gcc -O1 -fsanitize=address,undefined tests/adapter.c src/engine/interim.c -lm
 *   ./a.out <dump_dir> && python3 -I tests/check_ui.py <dump_dir> */
#include <math.h>
#include "../src/dsp/interim.c"

static audio_fx_api_v2_t *api;
static int fails, checks;
static int bpm_calls;
static float get_bpm(void) { bpm_calls++; return 100.0f; }

#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char *get(void *in, const char *key) {
    static char bufs[4][16384];
    static int k;
    char *buf = bufs[k = (k + 1) & 3];
    int n = api->get_param(in, key, buf, sizeof bufs[0]);
    if (n < 0) return "<-1>";
    CHECK(n == (int)strlen(buf), "%s: length %d != strlen", key, n);
    return buf;
}
#define IS(in, key, want) CHECK(strcmp(get(in, key), want) == 0, "%s = %s, want %s", key, get(in, key), want)

/* what a fresh Interim starts with, chosen on 2026-12-30 */
static void test_defaults(void *in) {
    IS(in, "channels", "Stereo"); IS(in, "trails", "On"); IS(in, "bypass", "No"); IS(in, "depth", "Slight");
    IS(in, "bias", "0.5000"); IS(in, "noise", "0.5000"); IS(in, "limit", "-8.5000");
}

static void test_params(void *in) {
    for (int id = 0; id < IN_COUNT; id++) {
        const in_param_t *p = &IN_INFO[id];
        char v[64], keep[64];
        if (p->names) {
            const char *o;
            int len, n = 0;
            for (int i = 0; (o = option(p->names, i, &len)) != NULL; i++, n++) {
                char name[32];
                snprintf(name, sizeof name, "%.*s", len, o);
                api->set_param(in, p->key, name);
                IS(in, p->key, name);
                api->set_param(in, p->key, "0");
                snprintf(v, sizeof v, "%d", i);
                api->set_param(in, p->key, v);
                IS(in, p->key, name);
            }
            CHECK(n == (int)p->max + 1, "%s: %d names, max %g", p->key, n, p->max);
        } else {
            const float pts[5] = {p->min, p->max, 0.5f * (p->min + p->max), p->min - 5000, p->max + 5000};
            for (int i = 0; i < 5; i++) {
                float want = pts[i] < p->min ? p->min : pts[i] > p->max ? p->max : pts[i];
                snprintf(v, sizeof v, "%.4f", pts[i]);
                api->set_param(in, p->key, v);
                CHECK(fabsf((float)atof(get(in, p->key)) - want) <= (p->step >= 1 ? 0.5f : 0.001f),
                      "%s: set %s got %s", p->key, v, get(in, p->key));
            }
        }
        strcpy(keep, get(in, p->key));
        static const char *const JUNK[] = {"", " ", "nan", "inf", "-inf", "bogus", "1x", "--1", "1e999", "-", "."};
        for (size_t j = 0; j < sizeof JUNK / sizeof *JUNK; j++) {
            api->set_param(in, p->key, JUNK[j]);
            IS(in, p->key, keep);
        }
        if (p->names) {
            api->set_param(in, p->key, "99");
            api->set_param(in, p->key, "-1");
            IS(in, p->key, keep);
        }
    }
    IS(in, "nope", "<-1>");
    IS(in, "ui_hierarchy", "<-1>");
    IS(in, "name", "Interim");
    api->set_param(in, "nope", "1");
    api->set_param(NULL, "mix", "1");
    api->set_param(in, NULL, "1");
    api->set_param(in, "mix", NULL);
}

static void test_state(void) {
    void *a = api->create_instance(".", NULL), *b = api->create_instance(".", NULL);
    for (int id = 0; id < IN_COUNT; id++) {
        const in_param_t *p = &IN_INFO[id];
        char v[64];
        float x = p->names ? p->max : p->min + 0.3f * (p->max - p->min);
        if (p->names && p->def == p->max) x = p->min;
        snprintf(v, sizeof v, "%.4f", x);
        api->set_param(a, p->key, v);
        CHECK(in_get(((inst_t *)a)->e, id) != p->def, "%s still at its default", p->key);
    }
    api->set_param(a, "decay", "0.805");            /* a half step needs its third decimal */
    IS(a, "decay", "0.8050");
    static char st[4096], st2[4096], pretty[8192];
    int n = api->get_param(a, "state", st, sizeof st);
    CHECK(n > 0 && n == (int)strlen(st) && st[0] == '{' && st[n - 1] == '}', "state %d %s", n, st);
    api->set_param(b, "state", st);
    for (int id = 0; id < IN_COUNT; id++) {
        char q[48];
        snprintf(q, sizeof q, "\"%s\":", IN_INFO[id].key);
        CHECK(strstr(st, q) != NULL, "%s is not in the state", IN_INFO[id].key);
        IS(b, IN_INFO[id].key, get(a, IN_INFO[id].key));
    }
    api->get_param(b, "state", st2, sizeof st2);
    CHECK(strcmp(st, st2) == 0, "state differs: %s / %s", st, st2);

    /* as the host saves it again: spaces and new lines (not inside names such as "8 kHz") */
    int w = 0;
    for (int i = 0; i < n; i++) {
        pretty[w++] = st[i];
        if (st[i] == ',' || st[i] == '{') { pretty[w++] = '\n'; pretty[w++] = ' '; }
        if (st[i] == ':') pretty[w++] = ' ';
    }
    pretty[w] = 0;
    void *c = api->create_instance(".", NULL);
    api->set_param(c, "state", pretty);
    api->get_param(c, "state", st2, sizeof st2);
    CHECK(strcmp(st, st2) == 0, "pretty state differs");
    api->set_param(c, "state", "{\"mix\":0.25,\"hicut\":2,\"type\":\"Cyclical\"}");
    IS(c, "mix", "0.2500"); IS(c, "hicut", "2 kHz"); IS(c, "type", "Cyclical");
    static const char *const BAD[] = {"", "{", "{\"mix\"", "{\"mix\":", "{\"mix\":\"", "mix", "{\"mix\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"}"};
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++) api->set_param(c, "state", BAD[i]);
    IS(c, "mix", "0.2500");
    api->destroy_instance(a); api->destroy_instance(b); api->destroy_instance(c);
}

/* every answer in every buffer size: exact heap buffers so ASan sees an overrun */
static void test_tiny(void *in) {
    static const char *const EXTRA[] = {"state", "chain_params", "name", "knob_1_name", "knob_1_value", "knob_7_value"};
    static char full[16384];
    for (int k = 0; k < IN_COUNT + 6; k++) {
        const char *key = k < IN_COUNT ? IN_INFO[k].key : EXTRA[k - IN_COUNT];
        int n = api->get_param(in, key, full, sizeof full);
        CHECK(n > 0, "%s: %d", key, n);
        for (int len = 0; len <= n + 2; len++) {
            char *buf = malloc(len ? len : 1);
            int r = api->get_param(in, key, buf, len);
            CHECK(len > n ? r == n : r == -1, "%s len %d returned %d", key, len, r);
            free(buf);
        }
    }
}

static void test_knobs(void) {
    void *in = api->create_instance(".", NULL);
    for (int page = 0; page < UI_PAGES; page++) {
        api->set_param(in, "_level", page & 1 ? UI_PAGE_NAME[page] : UI_PAGE_KEY[page]);
        for (int k = 0; k < 8; k++) {
            char name[32], value[32], adjust[32];
            snprintf(name, sizeof name, "knob_%d_name", k + 1);
            snprintf(value, sizeof value, "knob_%d_value", k + 1);
            snprintf(adjust, sizeof adjust, "knob_%d_adjust", k + 1);
            int id = UI_KNOBS[page][k];
            if (id < 0) { IS(in, name, "<-1>"); IS(in, value, "<-1>"); api->set_param(in, adjust, "1"); continue; }
            if (id == IN_BUTTON) { IS(in, name, "Randomize"); IS(in, value, "-"); continue; }      /* tests/random.c does the rest */
            IS(in, name, IN_INFO[id].label);
            for (int i = 0; i < 400; i++) api->set_param(in, adjust, "-1");
            CHECK(fabsf(in_get(((inst_t *)in)->e, id) - IN_INFO[id].min) < 1e-4f, "%s not at min", IN_INFO[id].key);
            api->set_param(in, adjust, "+1");
            CHECK(fabsf(in_get(((inst_t *)in)->e, id) - IN_INFO[id].min - IN_INFO[id].step) < 1e-4f, "%s step", IN_INFO[id].key);
            api->set_param(in, adjust, "junk");
            api->set_param(in, adjust, "1000000");
            CHECK(fabsf(in_get(((inst_t *)in)->e, id) - IN_INFO[id].max) < 1e-4f, "%s not at max", IN_INFO[id].key);
            CHECK(get(in, value)[0] != '<', "%s: no value", IN_INFO[id].key);
        }
    }
    static const char *const ODD[] = {"knob_", "knob_0_name", "knob_9_value", "knob_1", "knob_10_name", "knob_1_min"};
    for (size_t i = 0; i < sizeof ODD / sizeof *ODD; i++) { IS(in, ODD[i], "<-1>"); api->set_param(in, ODD[i], "1"); }
    api->set_param(in, "_level", "root");
    api->set_param(in, "flip", "0");              /* the sweep left every knob at max */
    api->set_param(in, "size", "0.5");
    api->set_param(in, "ratio", "0.5");
    IS(in, "knob_1_value", "44 ms");
    IS(in, "knob_2_value", "44/44/44");
    api->set_param(in, "ratio", "1");
    IS(in, "knob_2_value", "44/66/96");
    api->set_param(in, "decay", "0.75");
    IS(in, "knob_3_value", "+0.0 dB");
    api->set_param(in, "decay", "0.5");
    IS(in, "knob_3_value", "-12.0 dB");
    api->set_param(in, "tone", "0.5");
    IS(in, "knob_4_value", "0%");
    api->set_param(in, "tone", "0.65");
    IS(in, "knob_4_value", "+30%");
    api->set_param(in, "tone", "0.2");
    IS(in, "knob_4_value", "-60%");
    api->set_param(in, "mix", "0.45");
    IS(in, "knob_5_value", "45%");
    /* the page asked for on 2026-12-30: K6 Flip, K7 Drive, K8 Volume */
    api->set_param(in, "flip", "0.3");
    api->set_param(in, "volume", "3");
    api->set_param(in, "drive", "-3.5");
    IS(in, "knob_6_value", "30%");
    IS(in, "knob_7_value", "-3.5 dB");
    IS(in, "knob_8_value", "+3.0 dB");
    api->set_param(in, "_level", "Play");
    IS(in, "knob_1_name", "Mod Depth"); IS(in, "knob_2_name", "Mod Type");
    IS(in, "knob_3_value", "2 kHz");
    IS(in, "knob_4_name", "Channels"); IS(in, "knob_6_name", "Trails"); IS(in, "knob_7_name", "Limiter"); IS(in, "knob_8_name", "Randomize");
    api->set_param(in, "_level", "Trims");
    api->set_param(in, "noise", "1");
    api->set_param(in, "filter", "4000");
    api->set_param(in, "mod_trim", "2.5");
    IS(in, "knob_2_value", "1.00 x");
    IS(in, "knob_3_value", "4000 Hz");
    IS(in, "knob_4_value", "2.50 x");
    api->destroy_instance(in);
}

static void test_audio(void) {
    enum { N = 44100 };
    static int16_t io[2 * N], src[2 * N];
    void *in = api->create_instance(".", NULL);
    CHECK(api->on_midi == NULL, "on_midi");
    for (int i = 0; i < 2 * N; i++) src[i] = (int16_t)(8000.0 * sin(i * 0.031));

    /* bypassed: the dry signal comes through unchanged */
    {   /* names used by 0.1.0 keep their meaning; the new ones and the index work too */
        static const char *const IN_OUT[][2] = {{"Yes", "Yes"}, {"No", "No"}, {"1", "Yes"}, {"0", "No"}, {"Bypassed", "Yes"}, {"On", "No"}};
        char v[16];
        for (size_t i = 0; i < sizeof IN_OUT / sizeof *IN_OUT; i++) {
            api->set_param(in, "bypass", IN_OUT[i][0]);
            api->get_param(in, "bypass", v, sizeof v);
            CHECK(strcmp(v, IN_OUT[i][1]) == 0, "bypass %s gives %s", IN_OUT[i][0], v);
        }
    }
    api->set_param(in, "bypass", "Yes");
    api->set_param(in, "trails", "Off");
    api->set_param(in, "noise", "0");
    memcpy(io, src, sizeof io);
    api->process_block(in, io, N);                  /* larger than one chunk */
    int worst = 0;
    for (int i = N; i < 2 * N; i++) worst = abs(io[i] - src[i]) > worst ? abs(io[i] - src[i]) : worst;
    CHECK(worst <= 1, "bypass differs by %d", worst);

    /* wet: with three equal 160 ms lines a burst comes back after about 7056 samples */
    api->set_param(in, "bypass", "On");
    api->set_param(in, "mix", "1");
    api->set_param(in, "size", "1");
    api->set_param(in, "ratio", "0.5");
    api->set_param(in, "depth", "None");
    api->set_param(in, "type", "Random");
    memset(io, 0, sizeof io);
    api->process_block(in, io, N);
    memset(io, 0, sizeof io);
    memcpy(io, src, 441 * 2 * sizeof *io);
    for (int at = 0; at < N; at += 128)
        api->process_block(in, io + 2 * at, N - at < 128 ? N - at : 128);
    long early = 0, late = 0;
    for (int i = 2 * 1500; i < 2 * 6000; i += 2) early += abs(io[i]);
    for (int i = 2 * 7000; i < 2 * 8000; i += 2) late += abs(io[i]);
    CHECK(late / 1000 > 100 && late / 1000 > 20 * (early / 4500), "echo: early %ld late %ld", early, late);
    CHECK(bpm_calls == 0, "there is no tempo: get_bpm called %d times", bpm_calls);

    /* channels: left only in. Mono feeds one unit, heard on both sides; Stereo leaves the right silent */
    static const char *const CH[2] = {"Mono", "Stereo"};
    for (int c = 0; c < 2; c++) {
        void *x = api->create_instance(".", NULL);
        api->set_param(x, "channels", CH[c]);
        api->set_param(x, "mix", "1");
        api->set_param(x, "noise", "0");
        memset(io, 0, sizeof io);
        api->process_block(x, io, N);
        for (int i = 0; i < N; i++) { io[2 * i] = src[2 * i]; io[2 * i + 1] = 0; }
        api->process_block(x, io, N);
        long sl = 0, sr = 0;
        for (int i = N; i < 2 * N; i += 2) { sl += abs(io[i]); sr += abs(io[i + 1]); }
        CHECK(sl > 100000, "%s: left %ld", CH[c], sl);
        CHECK(c ? sr < sl / 1000 : sr == sl, "%s: left %ld right %ld", CH[c], sl, sr);
        api->destroy_instance(x);
    }

    /* full scale and every extreme: no crash */
    for (int i = 0; i < 2 * N; i++) io[i] = (i & 64) ? 32767 : -32768;
    for (int id = 0; id < IN_COUNT; id++) {
        char v[32];
        snprintf(v, sizeof v, "%g", IN_INFO[id].max);
        if (id != IN_BYPASS) api->set_param(in, IN_INFO[id].key, v);
    }
    api->process_block(in, io, N);
    api->process_block(in, io, 0);
    api->process_block(in, io, -5);
    api->process_block(in, NULL, 128);
    api->process_block(NULL, io, 128);
    api->destroy_instance(in);
    api->destroy_instance(NULL);
}

int main(int argc, char **argv) {
    static host_api_v1_t host;
    host.get_bpm = get_bpm;
    api = move_audio_fx_init_v2(&host);
    CHECK(api && api->api_version == 2, "api");
    void *in = api->create_instance(".", NULL);
    test_defaults(in);
    test_params(in);
    test_tiny(in);
    test_state();
    test_knobs();
    test_audio();
    if (argc > 1) {
        char path[512];
        snprintf(path, sizeof path, "%s/chain_params.json", argv[1]);
        FILE *f = fopen(path, "w");
        if (f) { fputs(get(in, "chain_params"), f); fclose(f); }
    }
    api->destroy_instance(in);
    printf("adapter: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
