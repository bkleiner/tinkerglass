// tgd built for dt501 (ew_wayland UI: /system/bin/dt501_rx_gui): stops and restarts dt501_rx_gui,
// spawns it with LD_PRELOAD and XDG_RUNTIME_DIR=/tmp without -g -f, and restores stock on stop.
// Run: pnpm test (or tsx --test device/runtime/tgd/test/tgd-dt501.test.ts)
import "./dt501-platform.ts";
import assert from "node:assert/strict";
import { chmodSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { firmwareInfo } from "../../../../host/core/src/contract.ts";
import { PLATFORM, makeRoot, stage, tgd, read, ctl, until, describe, test } from "./tgd.fixture.ts";

const FAKE_DT501_UI = `#!/bin/sh
echo "argv=$* preload=$LD_PRELOAD xdg=$XDG_RUNTIME_DIR expect=$TG_EXPECT" >> "$TG_ROOT/ui.log"
mkdir -p "$TG_ROOT/data/tinkerglass/run"
echo "pid=$$ loaded=$TG_EXPECT expected=$TG_EXPECT frames=5 t=1" > "$TG_ROOT/data/tinkerglass/run/health"
trap 'exit 0' TERM
while true; do sleep 0.1; done
`;

const sessionText = (r: Parameters<typeof tgd>[0]) => String((tgd(r, "status").session as { text: unknown }).text);

describe("dt501 ew_wayland UI session", () => {
  test("platform contract selects ew_wayland and dt501_rx_gui", () => {
    assert.equal(PLATFORM, "dt501");
    const fw = firmwareInfo("01.03.0603", PLATFORM);
    assert.equal(fw.headless, false);
    assert.equal(fw.uiKind, "ew_wayland");
    assert.equal(fw.uiService, "dt501_rx_gui");
    assert.deepEqual(fw.screen, { w: 240, h: 240 });
  });

  test("stops dt501_rx_gui, spawns it with LD_PRELOAD and XDG_RUNTIME_DIR, and restores it on stop", async () => {
    const r = makeRoot();
    writeFileSync(join(r.dir, "system/bin/dt501_rx_gui"), FAKE_DT501_UI);
    chmodSync(join(r.dir, "system/bin/dt501_rx_gui"), 0o755);
    writeFileSync(join(r.dir, "props/init.svc.dt501_rx_gui"), "running");

    const c = tgd(r, "commit", stage(r));
    assert.equal(c.ok, true, c.error);
    assert.equal(tgd(r, "start", "--detach").ok, true);
    await until(() => /, healthy, /.test(sessionText(r)));

    assert.match(ctl(r), /^ctl\.stop dt501_rx_gui$/m);
    const uiLog = read(r, "ui.log");
    assert.match(uiLog, /^argv= preload=.*loader\.so.* xdg=\/tmp expect=2$/m);
    assert.doesNotMatch(uiLog, /-g -f/);

    assert.equal(tgd(r, "stop").ok, true);
    assert.match(ctl(r), /ctl\.start dt501_rx_gui\s*$/);
  });
});
