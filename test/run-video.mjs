// SPDX-License-Identifier: AGPL-3.0-or-later
// Resolve from this checkout so that a sibling mods/analog never shadows the external mod.
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const dir = import.meta.dirname;
function run(command, args) {
  const result = spawnSync(command, args, { stdio: "inherit" });
  if (result.error) throw result.error;
  if (result.status !== 0) process.exitCode = result.status ?? 1;
  return result.status === 0;
}

const args = process.argv.slice(2);
if (args[0] === "--replay" && args.length > 1) {
  const scratch = mkdtempSync(join(tmpdir(), "analog-replay-"));
  try {
    const exe = join(scratch, "replay");
    if (run("cc", ["-std=gnu11", "-O3", "-DCVBS_OUT_YUV", join(dir, "video_replay.c"), "-lm", "-o", exe]))
      run(exe, args.slice(1));
  } finally {
    rmSync(scratch, { recursive: true, force: true });
  }
} else if (!args.length) {
  const names = ["colour", "despike", "fm8", "offset", "pace", "picture", "replay", "settings", "sync", "torn", "video"];
  if (!["darwin", "linux"].includes(process.platform)) throw new Error("Run on macOS or Linux");
  if (run("cc", ["--version"]))
    run(process.execPath, ["--test", "--import=" + join(dir, "../../../host/leftovers.ts"),
      ...names.map(name => join(dir, name + ".test.ts"))]);
} else {
  console.error("Usage: node test/run-video.mjs [--replay FILE.bbd ...]");
  process.exitCode = 2;
}
