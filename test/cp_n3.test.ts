// N3 CP offload ABI and DC tracker (cp_offload_n3.h, cp_n3_dc.h).
// Run: pnpm test (or tsx --test mods/analog/test/cp_n3.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../host/testing.ts";

const { after, before, test } = linuxC;
const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const BIN = mkdtempSync(join(tmpdir(), "tg-cp-n3-"));

before(() => {
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-std=gnu11", "-o", join(BIN, "cp_n3_test"), join(DIR, "cp_n3_test.c"), "-lm"], { stdio: "inherit" });
});
after(() => rmSync(BIN, { recursive: true, force: true }));

test("cp_n3: control block ABI offsets, flags/ops and circle-midpoint DC tracker", () => {
  const r = spawnSync(join(BIN, "cp_n3_test"), { encoding: "utf8" });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});
