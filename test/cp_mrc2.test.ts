// The Goggles N3's two antennas combined on the radio (hook/cp_mrc2.h).
// Run: pnpm test (or tsx --test mods/analog/test/cp_mrc2.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { join } from "node:path";
import { tmpDir } from "../../../host/leftovers.ts";
import { linuxC } from "../../../host/testing.ts";

const bin = tmpDir("tg-cp-mrc2-");
const { test } = linuxC;

test("cp_mrc2: 3 dB from two antennas, nothing lost to a dead one, the offset's steps, a weak or a loud signal", () => {
  const exe = join(bin, "cp_mrc2_test");
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-o", exe, join(import.meta.dirname, "cp_mrc2_test.c"), "-lm"], { stdio: "inherit" });
  const r = spawnSync(exe, { encoding: "utf8" });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});

// The loop that runs in the radio is ARM assembly: built for ARM and run in qemu-arm, where both are installed
const haveArm = ["arm-none-eabi-gcc", "qemu-arm"].every((t) => spawnSync("sh", ["-c", `command -v ${t}`]).status === 0);
test("cp_mrc2: the loop in ARM assembly gives the bytes of its C", { skip: haveArm ? false : "needs arm-none-eabi-gcc and qemu-arm" }, () => {
  const exe = join(bin, "cp_mrc2_asm");
  execFileSync("arm-none-eabi-gcc", ["-march=armv7-a", "-mthumb", "-mfloat-abi=soft", "-O2", "-ffreestanding", "-nostdlib", "-nostartfiles",
    "-static", "-o", exe, join(import.meta.dirname, "cp_mrc2_asm.c"), "-lgcc"], { stdio: "inherit" });
  const r = spawnSync("qemu-arm", [exe], { encoding: "utf8", timeout: 120000 });
  assert.equal(r.status, 0, "assembly and C differ");
});
