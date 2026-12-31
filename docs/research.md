# Facts, and where each comes from

An equivalent circuit of the Fairfield Circuitry Placeholder (three-line bucket-brigade reverb). No schematic is published. Nobody measured a unit for this model yet.
Tags: [read] seen in a source, [derived] computed from [read] values, [unsure], [choice].

Sources: maker's manual `EB_Specifications.pdf` (5 pages, ignored by git) and product page; Scaling Pedals teardown, 20 slides, 14 May 2026
(instagram.com/scalingpedals/p/DYU9O_mlK_Q); data sheets coolAudio V3205D/SD and V2164M/D. Pictures were viewed, not copied here.

## Structure

| Fact | Value | Tag |
|---|---|---|
| Lines | 3 in parallel, dry into each, each with its own feedback out of phase | [read] manual p. 3 |
| Fourth path | sum of the three outputs **plus** the tone's output, in phase, to all three inputs; Insert sits in it | [read] diagram |
| Four VCAs, one control voltage | Decay, summed with CV D | [read] |
| Wet | the tone's output, then Hi Cut, Mix, Volume. Hi Cut is **outside** the loop | [read] diagram |
| Companding | none | [read] |
| Tone | low-pass and high-pass on the two ends of a pot, about 500 Hz, flat in the middle | [read]; exactly 6 dB of lift at the ends if the middle is flat [derived] |
| Hi Cut | first order, 8, 4, 2 kHz | [read] |
| Delay | 12 to 160 ms | [read] |
| Ratio | centre = equal; right lengthens lines 2 and 3, left shortens | [read]; by how much [choice] |
| Modulation | cyclical, random or both; cycle rate inversely proportional to the delay; each line its own randomness; "intentionally subtle" | [read]; numbers [choice] |
| Mod type switch | also rotates the lines, "heard as a pluck" | [read] |
| CV S | flips the lengths, short becomes long | [read] = Flip |
| Onset of oscillation | between 2 and 3 o'clock; earlier at both ends of Tone; later with modulation; depends on Size and Ratio | [read] |

## The feedback matrix: two readings

The manual names a Householder reflection and draws the general form, gain -2/N. With three lines that is d_i - 2/3 S: a line still hears one third of itself.
The text says twice that a line feeds back **only** to the two others: S - d_i. They are not the same.

The text is the main argument: pages 1 and 3 say each line's own feedback "gets cancelled" and what is left is "only the other two".

A second one, weaker. With Tone in the middle a Householder loop is lossless at its threshold, whatever the delays. Onset on this engine, 84 settings of Size (15 to 100 ms), Ratio and modulation, **Tone centred**:

| Matrix | Onset, dB re the knob's nominal point |
|---|---|
| Householder | 0.0 to +0.2 everywhere |
| Only the others | 0.0 to +0.3 without modulation, +0.1 to +0.6 with Slight, +0.1 to +1.3 with More |

The manual says "TONE in the middle and Modulation maxed out" asks for more Decay: only the second does that. Off centre both move (independent review: at Tone 0.7
modulation raises the Householder onset by 0.6 to 1.7 dB), so the general remarks about Size and Ratio do not separate them. Default: Others [derived, medium]. Householder is kept on the Matrix switch.
Unequal parts in a real unit would also move the onset of a Householder loop a little, so this is an argument, not a proof. **What would settle it**: a click through a unit
with Ratio off centre and Decay near 1 o'clock. An echo at twice the first line's delay means Householder; none means Others.

## Parts and what follows

| Seen | Consequence |
|---|---|
| 3 x V3205SD, 3 x V3102D, dsPIC33EV256GM102 | 2048 / f = delay: clocks of 12.8 to 171 kHz. The top is above the sheet's 100 kHz. Period = whole timer counts, 35 MHz [unsure] |
| V3205 sheet, 5 V | 6 kHz at -3 dB with a 40 kHz clock (**minimum**), 2.5 % THD at 0.36 V rms (**minimum**), 0.8 % typical at 0.25 V rms, noise 0.35 mV A-weighted (**maximum**), S/N 60 dB typical, insertion loss 0 dB typical, +-4 dB |
| Per chip: 100k, 100k, 5.6k, 5.6k and 4.7 nF (C8, C9, C15) | the sheet's own output circuit: pole at 1/(2 pi 2.8k 4.7n) = 12.1 kHz |
| D10 to D15, six 1N4148-like diodes beside IC3 (TL074), three 27k, three 47k, three WIMA FKP2 470 pF | one mixer per line with a diode pair [derived]. The manual does not mention it, and a loop that runs away needs a limiter. 27k with 470 pF = 12.5 kHz |
| WIMA FKP2 680 pF among some fourteen red film capacitors | the two-pole filters after the chips. With 470 pF: 10.4 kHz (27k) or 6.0 kHz (47k). 8 kHz taken, Q 0.60 [unsure], on the Filter knob. The digital filters follow this circuit within 0.3 dB up to 6 kHz (`tests/probe.c`, section 9) and are darker above 8 |
| 22 nF beside Tone | with 15k, 482 Hz: agrees with "around 500 Hz" |
| V2164D | -33 mV/dB; Decay is a B10K linear pot, so decibels are linear in the knob. 0.16 % THD |
| Pots: Size, Ratio, Decay, Tone, Mix B10K; Volume A100K | |
| "733" handwritten by Q1 | the input JFET is selected; its value is not known |

## Constants nobody published, by how much they matter

1. Volts at full scale (0.40) and the diodes' place: how early the sound thickens. Drive moves it.
2. Filters after the chips (8 kHz, Q 0.6): brightness of the tail. Filter moves it.
3. Decay: 48 dB over the travel. The onset is where the manual puts it; the slope below it is a guess.
4. Ratio at the ends: 1.5 and 2.2 times.
5. Modulation: +-0.5 % and +-1.5 % of the delay, one cycle per 25 delays. Mod Trim moves it.
6. Charge loss of the V3205: between the MN3005's and the sheet's worst case.
7. Coupling capacitors: 20 Hz, twice per line.

A direct recording of a unit with known knobs would fix 1 to 5. No downloadable one was found on 2026-12-30.
