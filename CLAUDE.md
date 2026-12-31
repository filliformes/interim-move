# Interim (Schwung audio_fx, id `interim`)

## Layout
- `src/engine/interim.{c,h}`: host-independent engine, in volts. The `IN_PARAMS` table in the header is the only source of parameter keys, ranges, defaults and enum names.
- `src/dsp/interim.c`: thin Schwung adapter (audio_fx_api_v2). `ui_tables.h` is generated.
- `scripts/gen_ui.py`: writes `module.json`, `src/module.json`, `src/dsp/ui_tables.h`; pages are defined there.
- `src/help.json`: on-device help, lines of 20 characters at most.
- `tests/`: `adapter.c` + `check_ui.py` (adapter), `probe.c` and `fuzz.c` (engine), run by `run.sh`; `device_bench.c` loads and times the built .so on the Move, outside the audio; `render.c` makes listening examples.
- `docs/research.md` and `docs/components.md` hold the facts: what is read, derived or guessed.

## Rules
- Follow Schwung 1.12: every number has a `unit` (else the host shows 0.45), every choice longer than 5 letters has `short_options`, on/off is `No|Yes` or `Off|On` with `viz: switch`, `abbrev` is 3 to 6 letters. `tests/check_ui.py` checks it.
- Keys are append-only once released. Never edit generated files by hand.
- No malloc, lock, file or log in process_block, set_param, get_param.
- No brand or product name of the original pedal or its maker in module.json or help.json.
- Audio FX binary is `interim.so`. Never install by copying over a loaded .so. After an install, restart the Move: with the old code still loaded, a new key such as `randomize` shows as a plain dead knob.

- `randomize` (Play, K8) is a button in the adapter, not an engine parameter: `access: "write"`, fires on `Go!` or `1` only, never saved. It keeps Volume, Channels, Bypass, Trails, Limiter and the Trims, and takes Decay from `decay_ceiling()`, the measured onset: if the loop, the filters or the tone change, measure `ONSET` again (`tests/random.c` catches a runaway).
- Defaults were chosen by ear (2026-12-30): Stereo, Trails On, Slight, Bias 0.5, Noise 0.5. The probe sets the designed circuit itself, never rely on defaults there.

## Build and tests
`python -I scripts/gen_ui.py --check`, `tests/run.sh`, `scripts/build.sh`, `scripts/install.sh`.

## Status (2026-12-30)
0.1.1 heard on 2026-12-30: **"sounds good"**, that sound is the reference; but feedback got far too loud. 0.2.0 adds the Limiter (after the loop, reverb only). `Limiter` = 0 is 0.1.1 bit for bit. Load there, own process, loud noise and Decay at full: Mono 4.0 % of a block at 160 ms; Stereo 8.8 % at the default Size, 11.7 % at 12 ms, 14.2 % at most.
0.3.0 (same day): Flip, Drive, Volume on the main page; Depth, Type, Hi Cut and Randomize on Play; new defaults; Limiter -11 to -8.5 dB. Bias 0.5 takes about 1 dB off the singing, so -8.5 gives +1.3 dB (+15 %) against 0.2.0. The engine code is unchanged. Load there: Mono 4.6 %, Stereo 9.6 % at the default Size, 13.6 % at 12 ms, 15.8 % at most.
0.4.0 (2026-12-30): on Master FX a whole mix came out 4 to 6 dB quieter (heard on the device). `in_mix_gain()` lifts dry and reverb together with Mix; with Volume lowered by the same gain it is 0.3.0 bit for bit up to Mix 0.65 and -141 dB at 1. `tests/level.c` guards it. Confirmed by ear on Master FX and released the same day.
Independent review done: six findings, all fixed, each with a test in `tests/probe.c` section 9 (they fail on the engine before the fixes). No recording of a real unit was used: `docs/research.md` lists what is guessed, by importance.
Public repository: filliformes/interim-move, branch `main`; a tag `v*` builds the release and rewrites `release.json`. v0.3.0 and v0.4.0 released on 2026-12-30; catalog request: charlesvestal/schwung#802 (`min_host_version` there must stay equal to `module.json`).
