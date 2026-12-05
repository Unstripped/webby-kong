import { afterEach, describe, expect, it } from 'vitest';
import itemsSeed from './fixtures/items.lanky?raw';
import * as rando from './play';

const FP = 'ab'.repeat(32);
const OTHER = 'cd'.repeat(32);

// a vanilla save's bytes (the game's own data, nothing in the seed's save area)
function vanilla(): Uint8Array {
  const b = new Uint8Array(2048);
  b.fill(0x5a, 0, 1780);
  return b;
}

afterEach(() => rando.deactivate());

describe('save binding', () => {
  it('lets a seed start on no save or its own save, and asks about another compile of the seed', () => {
    expect(rando.binding(null, FP)).toBe('ok');
    const mine = rando.remark(vanilla(), FP);
    expect(rando.eepromMark(mine)).toBe(FP.slice(0, 32));
    expect(rando.binding(mine, FP)).toBe('ok');
    expect(rando.binding(mine, OTHER)).toBe('stale');
  });

  it('keeps vanilla saves and seed saves apart', () => {
    expect(rando.binding(vanilla(), FP)).toBe('not-seed');
    expect(rando.binding(vanilla(), null)).toBe('ok');
    expect(rando.binding(rando.remark(vanilla(), FP), null)).toBe('seed-only');
  });

  it('remarks only the header, keeping the save area counters and the game data', () => {
    const before = rando.remark(vanilla(), FP);
    before.fill(7, 2048 - rando.TAIL_SIZE + 24); // per-slot shop bits and golden banana high bits
    const after = rando.remark(before, OTHER);
    expect(rando.eepromMark(after)).toBe(OTHER.slice(0, 32));
    expect(after.subarray(2048 - rando.TAIL_SIZE + 24)).toEqual(before.subarray(2048 - rando.TAIL_SIZE + 24));
    expect(after.subarray(0, 2048 - rando.TAIL_SIZE)).toEqual(before.subarray(0, 2048 - rando.TAIL_SIZE));
  });

  it('imports only saves of the playing seed', async () => {
    expect(rando.importProblem(vanilla())).toBeNull();
    expect(rando.importProblem(rando.remark(vanilla(), FP))).toMatch(/randomizer seed/);
    const seed = await rando.activate(itemsSeed);
    const fp = seed.info.compiled.fingerprint;
    expect(rando.importProblem(rando.remark(vanilla(), fp))).toBeNull();
    expect(rando.importProblem(rando.remark(vanilla(), OTHER))).toMatch(/another seed/);
    expect(rando.importProblem(vanilla())).toMatch(/not a save of this seed/);
  });
});

describe('seed identity', () => {
  it('names quicksaves by the compiled seed and labels the display hash', async () => {
    expect(rando.buildIdSuffix()).toBe('');
    const seed = await rando.activate(itemsSeed);
    expect(rando.buildIdSuffix()).toBe('+rando.' + seed.info.compiled.fingerprint.slice(0, 16));
    expect(rando.hashLabel(seed.info.compiled.hash)).toMatch(/^\d+(-\d+){4}$/);
    const meta = rando.saveSeed(seed);
    expect(meta).toEqual({
      lanky: itemsSeed,
      fingerprint: seed.info.compiled.fingerprint,
      hash: seed.info.compiled.hash.join(''),
      version: '6.0.34',
    });
    expect(seed.key).toBe(await rando.seedKey(itemsSeed));
  });

  it('keeps the seed without the save server for this tab only', async () => {
    const seed = await rando.activate(itemsSeed);
    rando.setOffline(seed);
    expect(rando.offlineKey()).toBe(seed.key);
    expect(rando.offlineText()).toBe(itemsSeed);
    rando.clearOffline();
    expect(rando.offlineKey()).toBeNull();
  });
});
