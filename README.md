# Interim

A bucket-brigade reverb for [Ableton Move](https://www.ableton.com/move/), as an audio effect for
[Schwung](https://github.com/charlesvestal/schwung).

Interim is a circuit model of an analog pedal in which three bucket-brigade delay lines feed each other: a small, dark, moving reverb that
can also sing. Its structure was read from the pedal's manual and from photos of the board, its chips from their data sheets.

- **12 to 160 ms** per line, darker as the lines get longer, because the chips' clock slows down
- Three lines, equal or spread apart, with a **Flip** that swaps the short and the long ones
- **Tone** inside the loop, so it shapes the tail and not only the sound
- Diode limiting in each line: past three quarters of Decay it sings, and stays bounded
- Modulation of the chips' clock: random, cyclical or both
- A **Limiter** after the loop, so that singing is not much louder than playing
- **Randomize** for a new reverb on every turn, never one that runs away

## Install

From Schwung Manager once it is listed there, or with the archive of the
[latest release](https://github.com/filliformes/interim-move/releases/latest). Requires Schwung 1.12.0 or later. It uses about 5 % of the
Move's audio time in Mono, 10 to 14 % in Stereo.

After an update, restart the Move: it keeps the version it has already loaded.

## Controls

**Interim**: Size, Ratio (centre = three equal lines), Decay, Tone (tilt), Mix, Flip, Drive, Volume.

**Play**: Mod Depth, Mod Type, Hi Cut, Channels (Mono = one unit, Stereo = two), Bypass, Trails, Limiter, Randomize.

**Trims**, what a technician would set inside: Matrix, Noise, Filter, Mod Trim, BBD Bias.

Good to know:

- The tail builds up from about 75 % of Decay, and earlier with Tone near its ends.
- Interim starts a little rougher than a freshly calibrated unit: BBD Bias at 50 %, Noise at half. For the circuit as designed, set BBD Bias to 0 and Noise to 1.
- Mix changes the balance, not the level: what comes out is about as loud as what goes in, also on Master FX.
- Limiter at 0 is off: feedback is then as loud as the circuit makes it, which is very loud.
- Randomize keeps Volume, Channels, Bypass, Trails, Limiter and the Trims page. There is no undo: save what you like first.

## How it was made

`docs/research.md` lists every fact with its source and how sure it is, and what is still a guess; `docs/components.md` says where each part
of the board is in the code. No schematic is published and no unit was measured, so this is an equivalent circuit, not a copy.
Interim is independent work, not affiliated with or endorsed by the maker of the original pedal, and contains none of its code, samples or documents.

Clocked delay lines after L. Gabrielli, S. D'Angelo and S. Squartini, *Antialiasing in BBD Chips Using BLEP* (DAFx25).

## Build

    python -I scripts/gen_ui.py   # after a change to the parameter table
    tests/run.sh                  # needs Docker
    scripts/build.sh              # dist/interim-module.tar.gz
    scripts/install.sh            # to move.local

MIT, Filliformes.
