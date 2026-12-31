# Every visible part, and where it is

Verdicts: **yes** = computed (function in `src/engine/interim.c`), **lumped** = inside a named constant, **none** = no effect, with the number, **left out** = said so.
Read off photos of two stacked boards: traces cannot be followed, so the job of a part is [derived] from its value, neighbours and number.

| Parts | Job | Verdict |
|---|---|---|
| 3 x V3205SD | delay lines | **yes** `bbd_run`, `bbd_tick`: clocked cells, held output, charge loss, second harmonic, window, noise |
| 3 x V3102D, dsPIC33EV | clocks, modulation, Size, Ratio | **yes** `control`, `set_clock` |
| Bias 1, 2, 3 trims | centre of each chip's window | **yes** BBD Bias, one offset for the three; 0 = trimmed. At the end of the knob each pass also loses level, so Decay builds up later |
| 100k, 5.6k, 4.7 nF at each output | mixes the two outputs, first pole | **yes** `OUT_HZ` |
| IC3 TL074, D10 to D15, 27k, 47k, 470 pF | line mixers with diodes | **yes** `mixer`, solved with its capacitor |
| red film capacitors (680, 470 pF), TL074 sections | low-pass after the chips | **yes** `lowpass`, corner [unsure] |
| V2164D | four VCAs | gain **yes** `in_decay_db`; its 0.16 % distortion **none**, against 0.8 % from the chip; its noise **none**, about 45 uV against 500 |
| 22 nF, 15k (?) and the Tone pot | tilt | **yes** `unit_run` |
| F switch, C25 and others | Hi Cut | **yes** `cut_a` |
| Q1 (JFET, selected), D1 | input stage | **lumped** in `FS_V`; distortion of a follower at 0.3 V about 0.05 % [estimate], below the chip's |
| D2 to D7, three more pairs near IC1, IC2 | not traced | **open**: clamps of the summing, insert or output stages. Would lower the loudest oscillation |
| D9, IC5 TL072, CV jacks | CV inputs | S = **yes** Flip; D = the Decay knob itself |
| TR100, TR101 (25k, 25 turns) | not traced; probably Decay's range and the balance between the fourth path and the three others | **lumped** in `DEC_UNITY` and the Matrix |
| Volume A100K, output buffer | | **yes** Volume in dB |
| Insert jack | outside effect in the fourth path | **left out**: a Schwung module has no loop to another one |
| Pad jumper | -6 dB | Drive at -6 |
| ferrites, 78L05, large electrolytics, footswitch relay board, LED | supply and switching | **none** on the sound; the rail is `RAIL` [unsure]; bypass fades in 5 ms |
| clock leak | 12.8 kHz at the longest delay | **none** modelled: the balance of the two outputs is not known [unsure] |

Added, not in the pedal: a gain that makes up for what the linear Mix pot takes away (`in_mix_gain`, since 0.4.0: a whole mix lost 4 to 6 dB), Limiter (on the reverb, after the loop, 12:1 above -8.5 dB as an ear hears it (0.2.0: -11); 0 = off gives the pedal's own level, 16 to 25 dB louder than playing when it sings), Channels = Stereo (two units, the default since 0.3.0), Trails, Drive, the output's bend above 0.9 of full scale.

Defaults that are not the pedal's, chosen by ear on 2026-12-30: BBD Bias 0.5 (a badly trimmed chip; the circuit as designed is 0), Noise 0.5 (the circuit is 1). `tests/probe.c` sets both itself, to test the circuit as designed.
