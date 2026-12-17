// N3 RFIC gain runtime decision logic (n3gain.h).
// Run: pnpm test (or tsx --test mods/analog/test/n3gain.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../host/testing.ts";

const { after, before, test } = linuxC;
const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const BIN = mkdtempSync(join(tmpdir(), "tg-n3gain-"));

before(() => {
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-std=gnu11", "-o", join(BIN, "n3gain_test"), join(DIR, "n3gain_test.c")], { stdio: "inherit" });
});
after(() => rmSync(BIN, { recursive: true, force: true }));

test("n3gain: table selection, LUT fill/restore, template patches and live SPI sequence", () => {
  const r = spawnSync(join(BIN, "n3gain_test"), { encoding: "utf8" });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});
