# N3 receiver evaluation

Host comparison against OpenN3Display v0.4.2 (38f6c0d) for the N3 port
at 3923a13. The sources and tests for both candidates under
`device/analog-sdr/sdr/` carry GPL-3.0-or-later headers.

## DC tracking

The tracker runs on the radio's second core, in front of the combining
(`hook/cp_mrc2.h`), and defaults to the existing pulse-aware one. For a comparison
build, set `-DN3_CHORD_DCF=1` in the radio image's `cflags`. This selects the
OpenN3Display 5/8-sample chord fit for both antennas. It weights low-radius
sync samples separately and uses fixed segments without the default tracker's
pulse cuts. The CP interface and its image are unchanged.

`test/n3_dc_test.c` replays synthetic input through the same frame
segmentation and reset code as the viewer's receiver. Each run starts with
zero DC, uses 7680-sample frames with 504-sample segments and skips the first
1024 samples when scoring. The table gives the 95th percentile of centre
error divided by the local radius. Lower is better.

| Fixture | Noise | Step | Default | Chord fit |
| --- | ---: | ---: | ---: | ---: |
| PICTURE | 0.02 | 0.5 | 0.2214 | 0.0830 |
| VSYNC | 0.005 | 0.3 | 1.7157 | 0.1480 |
| PICTURE | 0.35 | 0.1 | 0.7634 | 0.2889 |

The same first-lane errors were observed with one antenna and with two
antennas at strides of two and four words. The synthetic signal does not
establish picture quality or timing on hardware. Before changing the default,
compare recorded streams with blanking pulses and measure cycle and stack
headroom on the M7 for both ring layouts.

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
goggles. Only the combining differs: the N3 has two antennas of 16 bits and
an offset that steps twice a millisecond, the Goggles 3 four of 8 bits.

Measured on the N3 without a transmitter (2026-12-18, 10 MHz, 60 s): no sample
lost, 30.3 of 40.6 core cycles a sample on the second core, 33.6 on the first
with its waits, USB 6.9. Channel changes took 0.9 to 1.8 s without loading the
radio again. The earlier stream, which demodulated on the radio, never slept:
after 5 s of it the L1 core stopped and every change needed a fresh load. No
picture of a real transmitter has been seen on this path yet.
