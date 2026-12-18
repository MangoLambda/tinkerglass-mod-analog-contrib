# N3 receiver evaluation

What was measured for the Goggles N3 (01.00.0900) and why the port does what it does.

## The radio's own DC correction

The radio corrects the offset itself: a quick way that sets a new value every
millisecond, and a slow one. For the first 32 samples of each millisecond the
quick one leaves its correction out, so the signal is there with the
receiver's raw offset (500 to 1120 steps, several times a weak carrier), and
each new value is a step of 0.16 to 0.20 of the carrier's radius. In the
picture that was a short dark dash every millisecond and stripes between them.

The switch in the calibration tables, which turns it off on the Goggles 3,
does not reach the receivers on the N3. One word of the radio's program does
(`quick_dc` in contract.json). Measured with a transmitter on 01.00.0900
(2026-12-19, 3 captures before, 2 after): the offset in those 32 samples went
from 500 to 1120 steps to below 5, the steps to 0.01 to 0.02 of the radius.
With the slow one off too there is no gap either, but a steady offset of up
to 1210 that takes away from the range.

What the slow correction leaves is a few percent of the signal, as on the
Goggles 3 (median 2.2 to 3.0 steps in noise of 26 to 29 at the highest gain),
and the goggles take it out there too (`view/offset.c`). The radio follows no
offset any more. Error of the phase steps in 1/256 turn, from 43 ms of real
signal with real noise of the receiver added, through the radio's code:

| Carrier to noise, each antenna | None, as now | The tracker before | OpenN3Display's | No offset at all |
| ---: | ---: | ---: | ---: | ---: |
| 4 dB | 16.41 | 17.76 | 16.50 | 16.34 |
| 8 dB | 9.37 | 9.75 | 9.39 | 9.34 |
| 14 dB | 4.58 | 4.71 | 4.56 | 4.55 |
| 26 dB | 1.32 | 1.29 | 1.26 | 1.26 |
| no noise added | 0.69 | 0.58 | 0.57 | 0.57 |

## Path alignment

The radio writes every sample twice (the 16-byte DUAL format) when its two
antennas have different delays. `hook/n3_path_align.h` brings them to one
delay before tuning; the hook refuses to stream if that did not help.
The mode conversion folds the final tap
into its neighbor, so it only applies to small final taps. On our goggles (01.00.0900, 2026-12-18) it was
needed in about half of the starts and always worked. Not tested: restoring
it after a failed tune or an interrupted stream.

## One path with the Goggles 3

The radio sends both goggles the same thing: its antennas combined into 8-bit
I/Q. The channel filter, the phase and everything after it run on the
goggles. Only the combining differs: the N3 has two antennas of 16 bits, the
Goggles 3 four of 8 bits.

Measured on the N3 without a transmitter (2026-12-18, 10 MHz, 60 s): no sample
lost, 30.3 of 40.6 core cycles a sample on the second core, 33.6 on the first
with its waits, USB 6.9. Channel changes took 0.9 to 1.8 s without loading the
radio again. The earlier stream, which demodulated on the radio, never slept:
after 5 s of it the L1 core stopped and every change needed a fresh load.
With a transmitter at -54 dB (2026-12-19, 60 s): every field synced, 0 %
lost, a clear picture 1.3 s after a channel change.
