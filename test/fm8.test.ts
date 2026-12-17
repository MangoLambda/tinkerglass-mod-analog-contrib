// FM8 input (N3 CP offload FM bytes): reconstructing phase gives the phase8 decoder's exact state.
// Run: pnpm test (or tsx --test mods/analog/test/fm8.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { hostC, linuxC } from "../../../host/testing.ts";

const { after, before, test } = process.platform === "darwin" ? hostC : linuxC;
const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const BIN = mkdtempSync(join(tmpdir(), "tg-fm8-"));

before(() => {
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-std=gnu11", "-o", join(BIN, "fm8_test"), join(DIR, "fm8_test.c"), "-lm"], { stdio: "inherit" });
});
after(() => rmSync(BIN, { recursive: true, force: true }));

test("fm8: FM bytes reconstruct to the exact phase8 demodulator state", () => {
  const r = spawnSync(join(BIN, "fm8_test"), { encoding: "utf8" });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});

test("fm8: viewer preserves deltas, reports noise and resets phase history", () => {
  const exe = join(BIN, "fm8_view_test");
  execFileSync("cc", [
    "-O2", "-std=gnu11", "-D_GNU_SOURCE", "-DTG_HOST", "-DCVBS_OUT_YUV",
    "-I", resolve(DIR, "../../../device/sdk"), "-I", resolve(DIR, "../../../device/runtime/common"),
    "-ffunction-sections", "-fdata-sections", process.platform === "darwin" ? "-Wl,-dead_strip" : "-Wl,--gc-sections",
    join(DIR, "fm8_view_test.c"), join(DIR, "../view/offset.c"), "-lm", "-pthread", "-o", exe,
  ], { stdio: "inherit" });
  execFileSync(exe, { stdio: "inherit" });
});

hostC.test("FM8 dropout filter: PAL, NTSC, motion, history wrap, gap, retune and loss of sync", () => {
  const exe = join(BIN, "dropout_test");
  execFileSync("cc", [
    "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
    join(DIR, "dropout_test.c"), "-o", exe,
  ], { stdio: "inherit" });
  execFileSync(exe, { stdio: "inherit" });
});
