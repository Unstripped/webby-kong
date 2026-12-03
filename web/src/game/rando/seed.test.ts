// Real DK64-Randomizer 6.0.34 seeds (fixtures/README.md): the vanilla-item-types preset is played, the complex one
// is refused naming its settings.
import { describe, expect, it } from 'vitest';
import { RANDO_MAGIC, LOC_FLAG, LOC_OBJECT, LOC_SHOP } from './compile';
import { Items, Req } from './enums';
import complexSeed from './fixtures/complex.lanky?raw';
import itemsSeed from './fixtures/items.lanky?raw';
import movesSeed from './fixtures/moves.lanky?raw';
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

  it('stocks the shops of a moves-shuffle seed: a slot per placement, its price, the shared slots', async () => {
    const { compiled } = await loadSeed(movesSeed);
    expect(compiled.features.moves).toBe(true);
    const slots = compiled.locations.filter((l) => l.kind === LOC_SHOP);
    // every placement (vendor * 40 + kong * 8 + level) once, flagless
    expect(new Set(slots.map((l) => l.objectId)).size).toBe(slots.length);
    expect(slots.every((l) => l.flag === -1 && l.objectId >= 0 && l.objectId < 120)).toBe(true);
    // a slot every kong shares: five placements of one location at one price
    const shared = slots.filter((l) => l.name.endsWith('Shared'));
    expect(shared.length % 5).toBe(0);
    expect(shared.length).toBeGreaterThan(0);
    const one = shared.filter((l) => l.location === shared[0]!.location);
    expect(one.map((l) => Math.floor((l.objectId % 40) / 8)).sort()).toEqual([0, 1, 2, 3, 4]);
    expect(new Set(one.map((l) => l.price)).size).toBe(1);
    // the seed's random prices, and moves both in shops and in the world
    expect(slots.some((l) => l.price !== slots[0]!.price)).toBe(true);
    expect(slots.some((l) => l.item.type === Req.Move)).toBe(true);
    expect(compiled.locations.some((l) => l.kind !== LOC_SHOP && l.item.type === Req.Move)).toBe(true);
    // the progressive moves' tier prices the seed resolved (not the vanilla ones)
    expect(compiled.prices).toEqual({ slam: [3, 1, 4], belt: [4, 3], upgrade: [3, 3, 2] });
    // the Banana Fairy's gift is a location: its flag, 0x179, no longer means "has the camera"
    expect(compiled.locations.some((l) => l.kind === LOC_FLAG && l.flag === 0x179)).toBe(true);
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
