// The randomizer seed this page plays, if any. boot.ts picks it before the game starts: the save game's seed (save
// server: GET api/saves/<id>/seed) or, without the server, the seed dropped on this tab's drop zone (sessionStorage).
// It is compiled here (compile.ts) and handed to port/src/rando.c before main.
//
// A seed's save game is bound to the compiled seed: port/src/rando.c writes "WKRS" and the first 16 bytes of the
// block's SHA-256 into the EEPROM's last TAIL_SIZE bytes (its save area). binding() compares that mark with the seed
// before the game starts, so a save never runs with another seed's (or no seed's) items, and vanilla saves never run
// with a seed.
import type { Dk64Module } from '../port';
import { loadSeed, SeedRejected, type SeedInfo } from './seed';

export { SeedRejected };

const SIZE = 2048;
export const TAIL_SIZE = 144; // port/src/rando.c RANDO_TAIL_SIZE
const TAIL_START = SIZE - TAIL_SIZE;
const MAGIC = [0x57, 0x4b, 0x52, 0x53]; // "WKRS"
const TAIL_VERSION = 1;

// tools/saves.py save "seed"
export interface SaveSeed {
  fingerprint: string;
  hash: string;
  version: string;
}

export interface ActiveSeed {
  info: SeedInfo;
  text: string;
  key: string; // stable name of the .lanky text (offline: names its EEPROM file and quicksaves)
}

let active: ActiveSeed | null = null;

export function current(): ActiveSeed | null {
  return active;
}

export function deactivate(): void {
  active = null;
}

export function hashLabel(hash: readonly (number | string)[] | string): string {
  return (typeof hash === 'string' ? hash.split('') : hash.map(String)).join('-');
}

async function sha256(bytes: BufferSource): Promise<Uint8Array> {
  return new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
}

const hex = (bytes: Uint8Array) => Array.from(bytes, (b) => b.toString(16).padStart(2, '0')).join('');

// the .lanky text's stable name: its SHA-256, 16 hex digits
export async function seedKey(text: string): Promise<string> {
  return hex(await sha256(new TextEncoder().encode(text))).slice(0, 16);
}

// compiles `text`; the page plays it from now on (boot.ts, before the module starts)
export async function activate(text: string): Promise<ActiveSeed> {
  const info = await loadSeed(text);
  active = { info, text, key: await seedKey(text) };
  return active;
}

// the save server's metadata for a new randomizer save of `seed`
export function saveSeed(seed: ActiveSeed): SaveSeed & { lanky: string } {
  const c = seed.info.compiled;
  return { lanky: seed.text, fingerprint: c.fingerprint, hash: c.hash.join(''), version: seed.info.lanky.version };
}

// suffix of Module.portBuildId: a quicksave holds the seed in RAM, so it only loads with the same compiled seed
export function buildIdSuffix(): string {
  return active ? '+rando.' + active.info.compiled.fingerprint.slice(0, 16) : '';
}

// ---- the EEPROM's seed mark ----

// the 32 hex digits of the fingerprint a seed's EEPROM is marked with, or null when it is not marked
export function eepromMark(bytes: Uint8Array): string | null {
  if (bytes.length !== SIZE || MAGIC.some((b, i) => bytes[TAIL_START + i] !== b)) return null;
  return hex(bytes.subarray(TAIL_START + 8, TAIL_START + 24));
}

// a copy of a seed's EEPROM marked with `fingerprint` (the same seed compiled by a newer page); the save area's
// counters stay
export function remark(bytes: Uint8Array, fingerprint: string): Uint8Array<ArrayBuffer> {
  const out = new Uint8Array(bytes);
  out.set(MAGIC, TAIL_START);
  out.set([TAIL_VERSION, 0, 0, 0], TAIL_START + 4);
  for (let i = 0; i < 16; i++) out[TAIL_START + 8 + i] = parseInt(fingerprint.slice(i * 2, i * 2 + 2), 16);
  return out;
}

// What the EEPROM file (null: none yet) says about playing it with `fingerprint` (null: no seed):
// - ok
// - stale: marked by this seed's earlier compile (another page version); the player chooses to continue (remark)
//   or start a new save. The caller decides "same seed" from the save's record (server) or the file name (offline).
// - not-seed: progress made without a seed
// - seed-only: a seed's save, and no seed
export type Binding = 'ok' | 'stale' | 'not-seed' | 'seed-only';

export function binding(bytes: Uint8Array | null, fingerprint: string | null): Binding {
  const mark = bytes && eepromMark(bytes);
  if (fingerprint === null) return mark ? 'seed-only' : 'ok';
  if (!bytes) return 'ok';
  if (!mark) return 'not-seed';
  return mark === fingerprint.slice(0, 32) ? 'ok' : 'stale';
}

// the Esc menu's Import save: why `bytes` cannot become this page's save, or null
export function importProblem(bytes: Uint8Array): string | null {
  const mark = eepromMark(bytes);
  if (!active) return mark ? 'That file is a randomizer seed\u2019s save: import it into a save of that seed.' : null;
  if (!mark) return 'That file is not a save of this seed.';
  return mark === active.info.compiled.fingerprint.slice(0, 32) ? null : 'That file is a save of another seed.';
}

// ---- the C side ----

// writes the compiled seed into the module before main; the C side checks it again
export function install(m: Dk64Module): void {
  if (!active) return;
  const { block, fingerprint } = active.info.compiled;
  const at = m.ccall('port_rando_buffer', 'number', ['number'], [block.length]) as number;
  if (!at) throw new Error('the seed is too large');
  m.HEAPU8.set(block, at);
  const words = [0, 8, 16, 24].map((i) => parseInt(fingerprint.slice(i, i + 8), 16));
  const ok = m.ccall('port_rando_commit', 'number', Array(5).fill('number'), [block.length, ...words]) as number;
  if (!ok) throw new Error('the game refused the compiled seed');
}

// ---- the seed without the save server: this tab's, in sessionStorage (it survives reloads, e.g. the quicksave
// resume's; a new tab starts without a seed until one is dropped). Its saves stay in IDBFS by seed key. ----

const OFFLINE_KEY = 'dk64rando.key';
const OFFLINE_TEXT = 'dk64rando.lanky';

// saves.ts names the EEPROM file and quicksaves after it
export function offlineKey(): string | null {
  return sessionStorage.getItem(OFFLINE_KEY);
}

export function offlineText(): string | null {
  return sessionStorage.getItem(OFFLINE_TEXT);
}

export function setOffline(seed: ActiveSeed): void {
  sessionStorage.setItem(OFFLINE_TEXT, seed.text);
  sessionStorage.setItem(OFFLINE_KEY, seed.key);
}

export function clearOffline(): void {
  sessionStorage.removeItem(OFFLINE_KEY);
  sessionStorage.removeItem(OFFLINE_TEXT);
}
