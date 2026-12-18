// Both antennas of the Goggles N3 in one delay mode, so that the radio writes 8 bytes a sample (n3_path_align.h).
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../host/testing.ts";

const { after, before, test } = linuxC;
const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const BIN = mkdtempSync(join(tmpdir(), "tg-n3-align-"));

before(() => {
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-std=gnu11", "-o", join(BIN, "n3_path_align_test"), join(DIR, "n3_path_align_test.c"), "-lm"], { stdio: "inherit" });
});
after(() => rmSync(BIN, { recursive: true, force: true }));

test("n3_path_align: the odd antenna moves with the same delay, anything unknown is left alone, DJI gets its own back", () => {
  const r = spawnSync(join(BIN, "n3_path_align_test"), { encoding: "utf8" });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});

test("n3_path_align: the addresses tested are the contract's", () => {
  const { cal } = JSON.parse(readFileSync(join(DIR, "../contract.json"), "utf8"));
  assert.equal(cal.mode_g2.zv300, 0x731d1c04);
  assert.equal(cal.result_g2.zv300 + 0x90, 0x73195d60);
});
