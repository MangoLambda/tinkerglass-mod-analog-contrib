# Offline analog video tests

From the tinkerglass root with the external analog checkout, run

```sh
node mods-external/analog/test/run-video.mjs
```

This requires Node 24 and a host C compiler. The launcher resolves the files relative to itself so it cannot accidentally test the in-tree analog copy. On Apple Silicon, install the Xcode command line tools if cc is missing. The two additional QEMU checks require aarch64-linux-gnu-gcc and qemu-aarch64 on Linux. No device, Android NDK or radio access is used.

## Compare recorded video

Use a local 15.36 MSPS BBD1 version 1 file containing FM8 samples. The format does not reliably identify the sample rate. Exclude 10.24 MSPS recordings. Captures stay local.

```sh
node mods-external/analog/test/run-video.mjs --replay path/to/capture.bbd
```

Each recording is decoded three times with fresh state. Off bypasses dropout correction. Fixed uses the viewer's optional filter. Candidate adds a test-only correction for drifting groups of phase clicks. The candidate has no effect on the running viewer.

The first 20 fields allow sync and filter learning to settle. Runs and pixels are averages per scored field. A pixel is counted if the adjacent rows agree within 12 luma levels and the middle differs from their average by more than 30. Runs count contiguous sequences of those pixels. Fine picture detail can also trigger this metric. Check field counts and the percentage of line syncs on time before comparing results. A loss of sync can reduce apparent outliers.

Gap bytes count runs of at least 256 extreme marker samples. The replay skips those samples and invalidates the filter history. Event records are skipped, so timestamps and retune events are not reconstructed. Extra FM8 counts sample positions replaced by the candidate after fixed concealment. It is a workload measure, not a count of repaired pixels.

The candidate was tuned on recordings of flat scenes. It could erase real horizontal detail and has no on-device timing measurements. Before considering it for live use, compare clean moving patterns and natural PAL and NTSC scenes, including periods of weak signal and reacquisition.

## Known-reference pattern tests

The same command runs patterns_test.c. It compares generated FM8 input against its known original, with exact NTSC or PAL timing. Each 800 ms scene contains moving bars, narrow stripes, flat regions and a colour subcarrier. A single thin row deliberately mimics repeated phase clicks. The test covers clean video, fixed blanks and drifting clicks with both 2048 and 997 sample pieces. No private recordings are required.

The three error totals are raw input, fixed filter, and fixed plus candidate. Each total is the sum of the shortest 8-bit circular distances to the original samples. Clean edits count positions where a filter damaged a sample that initially matched the reference. A clean fixture must stay identical. For damaged fixtures the test requires halving total error, fewer clean edits than 5% of the damaged count, and more samples helped than hurt. These are regression thresholds for these patterns, not estimates of visible picture quality.

The candidate looks for isolated downward clicks on a raised baseline or a flat blank with spikes at both ends. Each type requires evidence at a similar position in at least three distinct milliseconds out of the last eight. A new stream or lost lock clears that evidence. The correction remains an offline experiment. Blanks split across decoder pieces are conservatively skipped by this check.
