// Real DK64-Randomizer 6.0.34 seeds (fixtures/README.md): the vanilla-item-types preset is played, the complex one
// is refused naming its settings.
import { describe, expect, it } from 'vitest';
import { RANDO_MAGIC, LOC_FLAG, LOC_OBJECT } from './compile';
import { Items, Req } from './enums';
import complexSeed from './fixtures/complex.lanky?raw';
import itemsSeed from './fixtures/items.lanky?raw';
import { loadSeed, SeedRejected } from './seed';

async function rejection(text: string): Promise<SeedRejected> {
  try {
    await loadSeed(text);
  } catch (err) {
    if (err instanceof SeedRejected) return err;
    throw err;
  }
  throw new Error('the seed was accepted');
}

describe('loadSeed', () => {
  it('compiles the item-shuffle seed into the block the C side reads', async () => {
    const { lanky, compiled } = await loadSeed(itemsSeed);
    expect(lanky.version).toBe('6.0.34');
    const view = new DataView(compiled.block.buffer);
    expect(view.getUint32(0, true)).toBe(RANDO_MAGIC);
    expect(view.getUint32(8, true)).toBe(compiled.block.length);
    const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', compiled.block));
    expect(compiled.fingerprint).toBe(Array.from(digest, (b) => b.toString(16).padStart(2, '0')).join(''));
    expect(compiled.features.itemShuffle).toBe(true);
    expect(compiled.features.moves).toBe(false);

    // the preset's starting moves: training barrels' (fast start), Climbing, the first slam, Cannons
    expect(compiled.start.every((p) => p.type === Req.Move)).toBe(true);
    expect(compiled.start.length).toBe(7);

    // every vanilla-type location once (by flag); the GB that shows in two maps has a record per map
    const byFlag = new Map<number, number>();
    for (const l of compiled.locations) byFlag.set(l.flag, (byFlag.get(l.flag) ?? 0) + 1);
    expect(byFlag.size).toBe(compiled.locations.length - 2);
    const arcade = compiled.locations.filter((l) => l.kind === LOC_OBJECT && byFlag.get(l.flag) === 2);
    expect(arcade.map((l) => l.map).sort((a, b) => a - b)).toEqual([26, 48, 61, 110]);
    // reward locations (bosses' keys, medals, crowns) are flags, not objects
    expect(compiled.locations.some((l) => l.kind === LOC_FLAG && l.item.type === Req.Key)).toBe(true);
    // the shuffled pool: golden bananas, blueprints, keys, crowns, medals, company coins, rainbow coins
    const types = new Set(compiled.locations.map((l) => l.item.type));
    for (const t of [Req.GoldenBanana, Req.Blueprint, Req.Key, Req.Crown, Req.Medal, Req.RainbowCoin]) {
      expect(types.has(t)).toBe(true);
    }
    expect(compiled.locations.some((l) => l.item.type === Req.Move || l.item.type === Req.Kong)).toBe(false);
    expect(Items.NoItem).toBe(1);
  });

  it('compiles a seed to the same block every time', async () => {
    const a = await loadSeed(itemsSeed);
    const b = await loadSeed(itemsSeed);
    expect(b.compiled.fingerprint).toBe(a.compiled.fingerprint);
  });

  it('refuses a seed with unsupported settings, naming each', async () => {
    const err = await rejection(complexSeed);
    expect(err.problems.length).toBeGreaterThan(10);
    for (const name of ['auto_keys', 'fungi_time', 'galleon_water', 'krool_key_count', 'enable_tag_anywhere']) {
      expect(err.problems.some((p) => p.startsWith(name + ' '))).toBe(true);
    }
    expect(err.message).toContain('auto_keys');
  });

  it('refuses text that is not a seed', async () => {
    expect((await rejection('not a seed at all!')).problems).toEqual(['Not a .lanky seed file (not base64 text)']);
    expect((await rejection(btoa('PK not really a zip'))).problems[0]).toMatch(/no zip inside/);
  });
});
