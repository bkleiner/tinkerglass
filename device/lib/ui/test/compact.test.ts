// Compact 240x240 Tinkerglass console host test (TG_UI_EW_WAYLAND). Run: pnpm test
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdirSync, readdirSync, readFileSync, rmSync, symlinkSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { linuxC } from "../../../../host/testing.ts";
import { tmpDir } from "../../../../host/leftovers.ts";
import { validateManifest } from "../../../../host/core/src/mod/manifest.ts";
import { menuText, settingsText } from "../../../../host/core/src/plan.ts";
import type { BundleMod } from "../../../../host/core/src/bundle.ts";
import { genHeader } from "../../../../host/cli/src/gen.ts";

const { after, before, test } = linuxC;

const REPO = resolve(dirname(fileURLToPath(import.meta.url)), "../../../..");
const TMP = tmpDir("tg-compact-");
const BIN = join(TMP, "settings-dt501");

const MODS = [
  validateManifest({
    schema: 2, id: "core.display", name: "Display", version: "1.2.0", summary: "s",
    build: { preload: { src: ["d.c"] } },
    config: {
      console_key: { type: "bool", label: "Corner gesture", default: true, live: true },
      status_icons: { type: "enum", label: "Status icons", default: "all", options: ["all", "active", "off"], live: true },
    },
  }),
].map((manifest) => ({ manifest, files: [] }) as BundleMod);

before(() => {
  const contract = join(TMP, "tg_contract.h");
  writeFileSync(contract, genHeader("dt501"));
  execFileSync("cc", [
    "-DTG_HOST", "-include", contract,
    "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-Wno-format-truncation", "-std=gnu11",
    "-I", join(REPO, "device/sdk"), "-I", join(REPO, "device/runtime/common"), "-I", join(REPO, "device/lib/ui"),
    "-o", BIN,
    join(REPO, "device/core/settings/settings.c"),
    join(REPO, "device/lib/ui/ui.c"),
    join(REPO, "device/lib/ui/draw.c"),
    join(REPO, "device/runtime/common/tgc.c"),
    "-lm", "-lpthread",
  ], { stdio: "inherit" });
});
after(() => rmSync(TMP, { recursive: true, force: true }));

test("compact 240x240 console navigates tabs, edits a live toggle, opens/cancels a dialog and closes", () => {
  const root = join(TMP, "root");
  const ver = join(root, "vendor/tinkerglass/v1");
  const frames = join(TMP, "frames");
  const textLog = join(TMP, "ui.txt");
  mkdirSync(ver, { recursive: true });
  mkdirSync(frames, { recursive: true });
  symlinkSync("v1", join(root, "vendor/tinkerglass/current"));
  writeFileSync(join(ver, "settings"), settingsText(MODS));
  writeFileSync(join(ver, "menu"), menuText(MODS));
  for (const d of ["config", "run/display", "log"]) mkdirSync(join(root, "data/tinkerglass", d), { recursive: true });
  writeFileSync(join(root, "data/tinkerglass/log/tinkerglass.log"),
    "2026-12-26T10:33:37.365Z I core.display[100] DT501 display hooks active (240x240)\n");

  // Level 1 Categories skips Home (Mods, Logs, System, Info); y starts at 57, card height 62, gap 6:
  //   Mods=88, Logs=156, System=224; Info reached via DOWN + OK
  // Header Back: x=26, y=26; Header Close: x=214, y=26
  // First row on Mods / mod page / System: x=120, y=88
  // Dialog Cancel button: x=174, y=185
  const keys = [
    "CLICK@120:88",   // Open Mods category
    "CLICK@120:88",   // Open Display mod page
    "CLICK@120:88",   // Cycle/change first live field (status_icons)
    "CLICK@26:26",    // Back to Mods
    "CLICK@26:26",    // Back to Categories
    "CLICK@120:156",  // Open Logs category
    "CLICK@26:26",    // Back to Categories
    "DOWN",           // Select System (tab 3)
    "OK",             // Open System category
    "CLICK@120:88",   // Open Reboot dialog
    "CLICK@174:185",  // Cancel button
    "CLICK@26:26",    // Back to Categories
    "DOWN",           // Select Info (tab 4)
    "OK",             // Open Info category
    "CLICK@214:26",   // Close button
  ].join(",");

  const p = spawnSync(BIN, [], {
    env: {
      ...process.env,
      TG_ROOT: root,
      TG_UI_FONTS: join(REPO, "device/lib/ui/font/compact"),
      TG_UI_KEYS: keys,
      TG_UI_TEXT: textLog,
      TG_UI_DUMP: join(frames, "f-%03d.ppm"),
    },
    encoding: "utf8",
  });
  assert.equal(p.status, 0, p.stdout + p.stderr);

  const text = readFileSync(textLog, "utf8");
  assert.ok(!text.startsWith("screen\tHome\t"), "expected initial screen not to be Home");
  for (const title of ["Mods", "Display", "Logs", "System", "Info"])
    assert.ok(text.includes(`screen\t${title}\t`), `missing screen ${title}`);

  // Live choice changed status_icons from "all" to "active"
  const conf = readFileSync(join(root, "data/tinkerglass/config/core.display.conf"), "utf8");
  assert.ok(conf.includes("status_icons=active"), `expected status_icons=active in ${conf}`);

  // Every dumped PPM frame is 240x240
  const ppms = readdirSync(frames).filter((n) => n.endsWith(".ppm")).sort();
  assert.ok(ppms.length >= 10, `expected at least 10 frames, got ${ppms.length}`);
  for (const name of ppms) {
    const head = readFileSync(join(frames, name)).subarray(0, 20).toString("ascii");
    assert.ok(head.startsWith("P6\n240 240\n255\n"), `${name} header: ${JSON.stringify(head)}`);
  }
});
