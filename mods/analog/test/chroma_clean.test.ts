// The decoder's colour cleanup on synthetic lines: text loses its rainbow, thin and dark coloured things keep
// their colour, and the NEON loop gives the plain one's bytes.
// Run: pnpm test (or tsx --test mods/analog/test/chroma_clean.test.ts)
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { linuxC } from "../../../host/testing.ts";
import { fileURLToPath } from "node:url";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = linuxC;

const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const SRC = join(DIR, "chroma_clean_test.c");
let BIN: string;

before(() => { BIN = tmpDir("tg-chroma-clean-"); });
after(() => rmSync(BIN, { recursive: true, force: true }));

test("the colour cleanup keeps real colours", () => {
  const exe = join(BIN, "chroma_clean_test");
  execFileSync("cc", ["-O2", "-Wall", "-Wextra", "-std=gnu11", "-o", exe, SRC, "-lm"], { stdio: "inherit" });
  const r = spawnSync(exe, { encoding: "utf8" });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});

const haveA64 = ["aarch64-linux-gnu-gcc", "qemu-aarch64"].every((t) => spawnSync("sh", ["-c", `command -v ${t}`]).status === 0);
test("the colour cleanup with NEON", { skip: haveA64 ? false : "needs aarch64-linux-gnu-gcc and qemu-aarch64" }, () => {
  const exe = join(BIN, "chroma_clean_test_a64");
  execFileSync("aarch64-linux-gnu-gcc", ["-O3", "-std=gnu11", "-static", "-o", exe, SRC, "-lm"], { stdio: "inherit" });
  const r = spawnSync("qemu-aarch64", [exe], { encoding: "utf8", timeout: 600000 });
  assert.equal(r.status, 0, `the C test failed under qemu:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});
