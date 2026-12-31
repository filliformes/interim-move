/* Randomize, through the module's own interface: what it must keep, and how 40 sounds per run behave. random SEED */
#include "../src/dsp/interim.c"
#include <math.h>
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); puts(""); } } while (0)
static double db(double x) { return 20 * log10(x + 1e-12); }
int main(int argc, char **argv) {
    static const int KEEP[] = {IN_VOLUME, IN_CHANNELS, IN_BYPASS, IN_TRAILS, IN_LIMIT, IN_MATRIX, IN_NOISE, IN_FILTER, IN_MODTRIM, IN_BIAS};
    static const int MOVES[] = {IN_SIZE, IN_RATIO, IN_DECAY, IN_TONE, IN_MIX, IN_DEPTH, IN_TYPE, IN_HICUT, IN_DRIVE, IN_FLIP};
    enum { NK = sizeof KEEP / sizeof *KEEP, NM = sizeof MOVES / sizeof *MOVES };
    CHECK(NK + NM == IN_COUNT, "a parameter is neither kept nor rolled");
    int arg = argc > 1 ? atoi(argv[1]) : 1;
    audio_fx_api_v2_t *a = move_audio_fx_init_v2(NULL);
    inst_t *s = a->create_instance(".", NULL);
    s->rng = (uint32_t)arg * 2654435761u | 1u;
    char v[4096], w[4096];

    /* what fires it, what does not */
    static const char *const NO[] = {"-", "0", "", "2", "go", "Idle"};
    a->get_param(s, "state", v, sizeof v);
    for (int i = 0; i < 6; i++) { a->set_param(s, "randomize", NO[i]); a->get_param(s, "state", w, sizeof w); CHECK(!strcmp(v, w), "fired on '%s'", NO[i]); }
    a->set_param(s, "randomize", "Go!"); a->get_param(s, "state", w, sizeof w); CHECK(strcmp(v, w), "Go! did nothing");
    a->set_param(s, "randomize", "1"); a->get_param(s, "state", v, sizeof v); CHECK(strcmp(v, w), "1 did nothing");
    CHECK(!strstr(v, "randomize"), "randomize is in the state");
    CHECK(a->get_param(s, "randomize", w, sizeof w) == 1 && w[0] == '-', "reads %s", w);
    a->set_param(s, "_level", "play");
    a->set_param(s, "knob_8_adjust", "0"); a->get_param(s, "state", w, sizeof w); CHECK(!strcmp(v, w), "a turn of 0 fired");
    a->set_param(s, "knob_8_adjust", "1"); a->get_param(s, "state", w, sizeof w); CHECK(strcmp(v, w), "a turn did nothing");
    { inst_t *b = a->create_instance(".", NULL), *c = a->create_instance(".", NULL); a->set_param(b, "randomize", "1"); a->set_param(c, "randomize", "1"); a->get_param(b, "state", v, sizeof v); a->get_param(c, "state", w, sizeof w); CHECK(strcmp(v, w), "two instances roll the same sound"); a->destroy_instance(b); a->destroy_instance(c); }

    /* 40 sounds: a chord for 1 s, then listen for 10 s. Limiter off, so that it cannot hide a runaway; the trims differ from run to run */
    const float KV[NK] = {-3, 0, 0, 1, 0, (float)(arg % 4 != 0), 0, 8000, 1, (float)(arg % 3) * .5f};
    for (int i = 0; i < NK; i++) in_set(s->e, KEEP[i], KV[i]);
    float lo[IN_COUNT], hi[IN_COUNT]; for (int i = 0; i < IN_COUNT; i++) lo[i] = 1e9f, hi[i] = -1e9f;
    double quiet = 99, loud = -99, worst = -99; int full = 0, slow = 0;
    for (int k = 0; k < 40; k++) {
        a->set_param(s, "randomize", "Go!");
        for (int i = 0; i < NK; i++) CHECK(in_get(s->e, KEEP[i]) == KV[i], "%s moved", IN_INFO[KEEP[i]].key);
        for (int i = 0; i < IN_COUNT; i++) { float x = in_get(s->e, i), q = (x - IN_INFO[i].min) / IN_INFO[i].step; if (x < lo[i]) lo[i] = x; if (x > hi[i]) hi[i] = x; CHECK(fabsf(q - roundf(q)) < .02f, "%s = %g is off its steps", IN_INFO[i].key, x); }
        in_reset(s->e);
        int16_t io[256]; double e1 = 0, e2 = 0, dry = 0, wet = 0, gd = (1 - in_get(s->e, IN_MIX)) * pow(10, -3 / 20.) * in_mix_gain(s->e); int pk = 0;
        for (int b = 0; b < 11 * 344; b++) {
            float in[128];
            for (int i = 0; i < 128; i++) { double t = (b * 128 + i) / 44100., g = t < 1 ? .1 * exp(-3 * fmod(t, .25)) : 0, x = g * (sin(1382.3 * t) + sin(2073.5 * t) + sin(2763. * t)); io[2 * i] = io[2 * i + 1] = (int16_t)(32767 * x); in[i] = io[2 * i] / 32768.f; dry += x * x; }
            a->process_block(s, io, 128);
            for (int i = 0; i < 256; i++) { double y = io[i] / 32768.; if (abs(io[i]) > pk) pk = abs(io[i]); if (b >= 20 && b < 3 * 344) { double q = y - gd * in[i / 2]; wet += q * q / 2; } if (b >= 3 * 344 && b < 5 * 344) e1 += y * y; if (b >= 9 * 344) e2 += y * y; }
        }
        double r = db(sqrt(wet / dry) / in_mix_gain(s->e)), decay = db(sqrt(e2 + 1e-9)) - db(sqrt(e1 + 1e-9));
        if (r < quiet) quiet = r;
        if (r > loud) loud = r;
        if (e1 / (2 * 344 * 256) > 1e-8) { if (decay > worst) worst = decay; slow += decay > -20; }
        full += pk > 32000;
        a->get_param(s, "state", w, sizeof w);
        CHECK(decay < 0 || e2 / (2 * 344 * 256) < 1e-7, "does not die away (%.1f dB): %s", decay, w);
        CHECK(r > -26, "reverb hardly heard (%.1f dB): %s", r, w);
        CHECK(r < 6, "reverb far too loud (%.1f dB): %s", r, w);
    }
    CHECK(full == 0, "%d sounds reach full scale", full);
    for (int i = 0; i < NM; i++) { int id = MOVES[i]; CHECK(hi[id] - lo[id] > .2f * (IN_INFO[id].max - IN_INFO[id].min), "%s hardly moves: %g to %g", IN_INFO[id].key, lo[id], hi[id]); }

    /* pressed again and again while it sounds, as the module starts (Stereo, Limiter on) */
    a->destroy_instance(s); s = a->create_instance(".", NULL); s->rng = (uint32_t)arg * 40503u | 1u;
    int pk = 0; for (int b = 0; b < 2000; b++) { int16_t io[256]; for (int i = 0; i < 256; i++) io[i] = (int16_t)(8000 * sin((b * 128 + i / 2) * .05)); if (b % 9 == 0) a->set_param(s, "randomize", "1"); a->process_block(s, io, 128); for (int i = 0; i < 256; i++) if (abs(io[i]) > pk) pk = abs(io[i]); }
    CHECK(pk < 32767, "pressing fast clips");
    a->destroy_instance(s);
    printf("random seed %d: reverb %.1f to %.1f dB re the chord, slowest decay %.1f dB in 6 s, %d of 40 lose under 20 dB, fast presses peak %.2f, %d failed\n", arg, quiet, loud, worst, slow, pk / 32768., fails);
    return fails != 0;
}
