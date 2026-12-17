// The device contract (contract/*.json), typed for TypeScript.
import device from "../../../contract/device.json" with { type: "json" };
import firmware from "../../../contract/firmware.json" with { type: "json" };

export { device, firmware };

export type PlatformId = keyof typeof device.platforms;
export type AdbMethod = "engpc" | "blackbox";
/** permissive: the devmem switch flips the kernel's enforcing bit. domain: that bit is
 *  unreliable (split from the AVC's view and re-set by the kernel), so privileged work runs
 *  in the session domain via runcon instead; SELinux stays enforcing. */
export type SelinuxStrategy = "permissive" | "domain";

export interface PlatformInfo {
  id: PlatformId;
  name: string;
  product: string;
  headless: boolean;
  /** evdev code held at power-on for a stock boot */
  bypassKeyCode: number;
  adbMethod: AdbMethod;
  selinux: SelinuxStrategy;
}

export const DEFAULT_PLATFORM: PlatformId = device.platform as PlatformId;
/** The contract's bypass key (tgd's TG_BYPASS_KEY_CODE); a platform overrides it with bypass_key_code. */
export const DEFAULT_BYPASS_KEY_CODE = (device.keys as Record<string, { code: number }>)[device.bypass_key].code;

export function isPlatformId(id: string | null | undefined): id is PlatformId {
  return !!id && Object.hasOwn(device.platforms, id);
}

export function platformInfo(id?: string | null): PlatformInfo {
  const key: PlatformId = isPlatformId(id) ? id : DEFAULT_PLATFORM;
  const p = device.platforms[key];
  return {
    id: key,
    name: p.name,
    product: p.product,
    headless: p.headless,
    bypassKeyCode: (p as { bypass_key_code?: number }).bypass_key_code ?? DEFAULT_BYPASS_KEY_CODE,
    adbMethod: p.adb_method as AdbMethod,
    selinux: ((p as { selinux?: string }).selinux ?? "permissive") as SelinuxStrategy,
  };
}

/** Map `ro.product.device`, a build display id or a DUML id (`e3t_za530`, `e3t_za530-userdebug`,
 *  `ZA530`) to a platform id: the id must stand as a whole token, not inside a longer one. */
export function platformFromProduct(raw: string | null | undefined): PlatformId | null {
  const s = (raw ?? "").trim().toLowerCase();
  if (!s) return null;
  for (const id of Object.keys(device.platforms))
    if (new RegExp(`(^|[^a-z0-9])${id}($|[^a-z0-9])`).test(s)) return id as PlatformId;
  return null;
}

/** The session-ADB unlock constants of a platform with adb_method "blackbox" (device.json
 *  platforms.<id>.adb_blackbox); null for engpc platforms. */
export interface BlackboxUnlock {
  dst: number;
  cmdSet: number;
  cmdId: number;
  ack: number;
  /** the client string's verified length budget, without the trailing NUL */
  clientMax: number;
  scriptPath: string;
}

export function blackboxUnlock(id?: string | null): BlackboxUnlock | null {
  const p = device.platforms[isPlatformId(id) ? id : DEFAULT_PLATFORM];
  if (p.adb_method !== "blackbox") return null;
  const b = (p as { adb_blackbox?: Record<string, string | number> }).adb_blackbox;
  if (!b) return null;
  const num = (v: string | number) => typeof v === "number" ? v : Number(v);
  return {
    dst: num(b.dst), cmdSet: num(b.cmd_set), cmdId: num(b.cmd_id), ack: num(b.ack),
    clientMax: num(b.client_max), scriptPath: String(b.script_path),
  };
}

/** Disambiguate DJI devices sharing VID:PID 2CA3:0020 from their USB product string. */
export function platformFromUsbProductName(productName: string | null | undefined): PlatformId | null {
  const s = (productName ?? "").trim();
  if (!s) return null;
  if (/^O4(?:\b|-)/i.test(s)) return "za530";
  if (/goggle/i.test(s)) return "zv902";
  return platformFromProduct(s);
}

export type FirmwareStatus = "supported" | "untested" | "unknown";

export interface FirmwareInfo {
  platform: PlatformId;
  version: string | null;        // formal version, e.g. "01.00.1600" or "01.00.0400"
  status: FirmwareStatus;
  latest: string;
  adbCmdId: number;
  selinuxState: string[];
  selinuxEnforceOffset: number;
  /** whether init on this firmware reads our .rc (boot start possible) */
  bootStart: boolean;
  bootStartNote?: string;
}

type FwEntry = { status: string; build?: string; boot_start?: boolean; boot_start_note?: string };
type PlatformFwTable = { latest: string; firmware: Record<string, FwEntry> };
const fwTables = firmware.platforms as Record<PlatformId, PlatformFwTable>;

/** Normalize DJI's 4-part external version ("01.00.04.00") to the 3-part formal form ("01.00.0400"). */
export function normalizeFormalVersion(version: string | null | undefined): string | null {
  const s = (version ?? "").trim();
  if (!s) return null;
  const m = /^(\d{2})\.(\d{2})\.(\d{2})\.(\d{2})$/.exec(s);
  return m ? `${m[1]}.${m[2]}.${m[3]}${m[4]}` : s;
}

export function firmwareInfo(version: string | null, platform: PlatformId = DEFAULT_PLATFORM): FirmwareInfo {
  const norm = normalizeFormalVersion(version);
  const table = fwTables[platform];
  const e = norm ? table.firmware[norm] : undefined;
  return {
    platform,
    version: norm, status: e ? (e.status === "supported" ? "supported" : "untested") : "unknown", latest: table.latest,
    adbCmdId: firmware.adb_cmd_id, selinuxState: firmware.selinux_state, selinuxEnforceOffset: firmware.selinux_enforce_offset,
    bootStart: e?.boot_start === true, bootStartNote: e ? e.boot_start_note : "untested firmware",
  };
}

/** Device path of a file in a contract dir. */
export const devPath = (dir: keyof typeof device.paths, name?: string) =>
  name ? `${device.paths[dir]}/${name}` : device.paths[dir];

export const TGD = `${device.paths.current}/${device.files.tgd}`;

/** The command for an interactive root shell (web terminal, `tg dev shell` without a command).
 * DJI's /system/etc/mkshrc, which every interactive mksh runs, loops on `check_secure_debug` on
 * production units ("[sec_debug_state:206] secure debug value 0x0") and waits for a debug
 * password; ENV=/dev/null gives the shell an empty rc instead, and PS1 a prompt. */
export const INTERACTIVE_SHELL = `ENV=/dev/null PS1='tg:$PWD # ' exec ${device.paths.shell} -i`;

/** Formal version from the module build (ro.dji.build.version; the control link reports it joined with
 *  ro.build.display.id as "a|b", so only the part before "|" counts), when ADB is
 *  already on and no DUML handshake told us the formal version. */
export function firmwareFromBuild(build: string, platform?: PlatformId): string | null {
  const b = build.split("|")[0].trim();
  if (!b) return null;
  for (const [id, table] of Object.entries(fwTables)) {
    if (platform && id !== platform) continue;
    for (const [formal, e] of Object.entries(table.firmware))
      if (e.build === b) return formal;
  }
  return null;
}

/** Platform from a combined build string ("10.00.17.07|e3t_za530-..."), e.g. over the control link. */
export function platformFromBuild(build: string): PlatformId | null {
  const [ver, display] = build.split("|");
  const fromDisplay = platformFromProduct(display);
  if (fromDisplay) return fromDisplay;
  const b = (ver ?? "").trim();
  if (b)
    for (const [plat, table] of Object.entries(fwTables))
      for (const e of Object.values(table.firmware))
        if (e.build === b) return plat as PlatformId;
  return null;
}
