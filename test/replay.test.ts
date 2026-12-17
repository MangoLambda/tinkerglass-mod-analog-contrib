// SPDX-License-Identifier: AGPL-3.0-or-later
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { writeFileSync, rmSync } from "node:fs";
import { join } from "node:path";
import { hostC, linuxC } from "../../../host/testing.ts";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = process.platform === "darwin" ? hostC : linuxC;
const dir = tmpDir("tg-bbd-");
const exe = join(dir, "replay");
before(() => {
  execFileSync("cc", ["-std=gnu11", "-O2", "-DCVBS_OUT_YUV",
    join(import.meta.dirname, "replay_test.c"), "-lm", "-o", exe], { stdio: "inherit" });
});
after(() => rmSync(dir, { recursive: true, force: true }));

test("moving clicks need an agreeing reference and cannot propagate through history", () => {
  execFileSync(exe, [], { stdio: "inherit" });
});

const file = join(dir, "synthetic.bbd");
function capture(bytes: number, events = 0) {
  const data = Buffer.alloc(40 + events * 24 + bytes);
  data.write("BBD1");
  data.writeUInt32LE(1, 4);
  data.writeBigUInt64LE(BigInt(bytes), 8);
  data.writeUInt32LE(events, 24);
  return data;
}

test("BBD1 rejects truncated payloads, bogus lengths, unsupported versions and short streams", () => {
  const badLength = capture(50);
  badLength.writeBigUInt64LE(2n ** 64n - 1n, 8);
  const badVersion = capture(50);
  badVersion.writeUInt32LE(2, 4);
  for (const data of [Buffer.alloc(4), capture(50).subarray(0, 89), badLength, badVersion, capture(50)]) {
    writeFileSync(file, data);
    const r = spawnSync(exe, [file], { encoding: "utf8" });
    assert.equal(r.status, 1, r.stderr);
    assert.match(r.stderr, /BBD1|Insufficient decoded fields/);
  }
});

test("a gap spanning decoder pieces counts once, event bytes and short runs do not count", () => {
  const data = capture(8 * 1024 * 1024, 12);
  const start = 40 + 12 * 24;
  data.fill(0x7f, 40, start);
  data.fill(0x80, start + 500, start + 755);
  data.fill(0x7f, start + 2000, start + 2200);
  data.fill(0x80, start + 2200, start + 2300);
  writeFileSync(file, data);
  const text = execFileSync(exe, [file], { encoding: "utf8" });
  const rows = text.split("\n").filter(line => /^  (off|fixed|candidate)\s/.test(line));
  assert.equal(rows.length, 3);
  for (const row of rows) assert.match(row, /\s300\s+0$/);
});

test("moving PAL and NTSC patterns preserve clean detail and reduce injected error", () => {
  const patterns = join(dir, "patterns");
  execFileSync("cc", ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O3",
    join(import.meta.dirname, "patterns_test.c"), "-lm", "-o", patterns], { stdio: "inherit" });
  execFileSync(patterns, [], { stdio: "inherit" });
});
