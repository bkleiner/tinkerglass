// What a line of the analog picture takes from the lines before it, on synthetic NTSC and PAL signals: fine detail does
// not leak into the line below, and the hue holds still on a weak signal, with the camera's crystal off, and after the
// subcarrier jumped. The line comb's NEON code gives the plain loop's bytes.
// Run: pnpm test (or tsx --test mods/analog/test/line.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { linuxC } from "../../../host/testing.ts";
import { fileURLToPath } from "node:url";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = linuxC;

const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const SRC = join(DIR, "line_test.c");
let BIN: string;

before(() => { BIN = tmpDir("tg-line-"); });
after(() => rmSync(BIN, { recursive: true, force: true }));

test("detail stays in its line and the hue holds still", () => {
  const exe = join(BIN, "line_test");
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-std=gnu11", "-o", exe, SRC, "-lm"], { stdio: "inherit" });
  const r = spawnSync(exe, { encoding: "utf8" });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});

// Only the comb: the whole test takes over a minute in qemu
const haveA64 = ["aarch64-linux-gnu-gcc", "qemu-aarch64"].every((t) => spawnSync("sh", ["-c", `command -v ${t}`]).status === 0);
test("the line comb with NEON", { skip: haveA64 ? false : "needs aarch64-linux-gnu-gcc and qemu-aarch64" }, () => {
  const exe = join(BIN, "line_test_a64");
  execFileSync("aarch64-linux-gnu-gcc", ["-O3", "-std=gnu11", "-static", "-o", exe, SRC, "-lm"], { stdio: "inherit" });
  const r = spawnSync("qemu-aarch64", [exe, "comb"], { encoding: "utf8", timeout: 600000 });
  assert.equal(r.status, 0, `the C test failed under qemu:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});
