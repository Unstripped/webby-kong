// A decoded seed -> the seed block the C side reads (port/include/port/rando.h; keep the two in step), and its
// fingerprint (SHA-256 of the block). Throws CompileError for a seed whose content the gate let through but the
// interpreter can't place (a location kind or item it doesn't know).
import { itemPacket, Items, KONG_ANY, Req, Types, type ItemPacket } from './enums';
import type { Features } from './gate';
import { BALLOONS, LEVEL_MAPS, MINIGAME_MAPS } from './cbs';
import { KASPLATS } from './kasplats';
import type { Lanky, SettingValue } from './lanky';
import type { ProtoObject, ProtoValue } from './protobuf';

export const RANDO_MAGIC = 0x31524b57; // "WKR1"
export const RANDO_FORMAT = 2; // port/include/port/rando.h RANDO_FORMAT
export const RANDO_MAX_SIZE = 0x20000;

const CHUNK_GAME = 1;
const CHUNK_START = 2;
const CHUNK_LOCATIONS = 3;
const CHUNK_EXITS = 4;
const CHUNK_ENEMIES = 5;
const CHUNK_KASPLATS = 6;
const CHUNK_HINTS = 7;
const CHUNK_WIPES = 8;
const CHUNK_PLACEMENTS = 9;
const CHUNK_BALLOONS = 10;

// CHUNK_WIPES flags (port/include/port/rando.h RANDO_WIPE_*)
const WIPE_CBS = 0x1;
const WIPE_COINS = 0x2;
// CHUNK_PLACEMENTS kinds (RANDO_PLACE_*)
const PLACE_CB = 0;
const PLACE_BUNCH = 1;
const PLACE_COIN = 2;
const BALLOON_POINTS = 12;

// the Wrinkly door hints past the 36 the seed writes (Helm lobby's): as the patcher has them (UpdateHints.PushHints,
// hint_door_item off)
const HINT_PLACEHOLDER = 'OOOOOOO.... I WILL NOT REVEAL MY PRECIOUS REWARD UNTIL @ SOMETHINGS. GO FIND SOME MORE.';
const HINT_COUNT = 41; // the Wrinkly text file: the first-talk line, then 5 per lobby

// RandoGame.enemyFlags (port/include/port/rando.h RANDO_ENEMY_*)
const ENEMY_SPEEDS = 0x1;
const ENEMY_SIZES = 0x2;

export const Feature = {
  itemShuffle: 0x1,
  moves: 0x2,
  kongs: 0x4,
  levelOrder: 0x8,
  enemies: 0x10,
  kasplats: 0x20,
  cbs: 0x40,
  coins: 0x80,
  hints: 0x100,
  bosses: 0x200,
} as const satisfies Record<keyof Features, number>;

// the level bosses' maps and the kong each Troff 'n' Scoff portal admits, Japes .. Castle (the game's own order)
const VANILLA_BOSS_MAPS = [0x08, 0xc5, 0x9a, 0x6f, 0x53, 0xc4, 0xc7];
const VANILLA_BOSS_KONGS = [0, 1, 3, 2, 4, 0, 2];

export const LOC_OBJECT = 0;
export const LOC_FLAG = 1;
export const LOC_SHOP = 2;

export class CompileError extends Error {}

export interface CompiledLocation {
  flag: number; // -1: a shop slot
  kind: number;
  oldType: number;
  map: number;
  oldKong: number;
  objectId: number; // LOC_OBJECT: map object id; LOC_SHOP: placement index
  item: ItemPacket;
  location: number;
  name: string;
  price: number; // LOC_SHOP: coins
}

// progressive moves' prices by the tier the file holds (base-hack getPrice)
export interface ProgressivePrices {
  slam: number[]; // by slam level held (0..2)
  belt: number[]; // by belt level held (0..1)
  upgrade: number[]; // by instrument upgrades held (0..2)
}

// the enemy rando's enemy at a map's spawner (placement_data.enemy_rando_data); speed: its chase speed (0: the
// spawner's own)
export interface CompiledEnemy {
  map: number;
  spawner: number;
  enemy: number;
  speed: number;
}

// a colored banana (single or bunch of 5) or a banana coin the CB and coin rando place
export interface CompiledPlacement {
  map: number;
  kind: number; // PLACE_*
  kong: number;
  x: number;
  y: number;
  z: number;
  scale: number;
}

// a balloon the CB rando places: its kong, and a path of BALLOONS
export interface CompiledBalloon {
  map: number;
  kong: number;
  path: readonly number[]; // BALLOONS[level][id]
}

// a kasplat the kasplat rando places: its kong, at a spot of KASPLATS
export interface CompiledKasplat {
  name: string;
  kong: number;
  spot: readonly number[]; // KASPLATS[name]
}

// a loading zone of `container` that led to (fromMap, fromExit) leads to (toMap, toExit)
export interface CompiledExit {
  container: number;
  fromMap: number;
  fromExit: number;
  toMap: number;
  toExit: number;
}

export interface CompiledSeed {
  block: Uint8Array<ArrayBuffer>;
  fingerprint: string; // hex SHA-256 of block
  hash: number[]; // display hash digits
  features: Features;
  startingKong: number;
  start: ItemPacket[];
  locations: CompiledLocation[];
  prices: ProgressivePrices;
  exits: CompiledExit[];
  enemies: CompiledEnemy[];
  kasplats: CompiledKasplat[];
  hints: string[]; // Wrinkly text by index (0: first talk, 1 + lobby * 5 + kong), uppercase ASCII
  wipes: [map: number, flags: number][]; // WIPE_*: the vanilla CBs / coins removed there, by map
  placements: CompiledPlacement[];
  balloons: CompiledBalloon[];
}

// vanilla item types whose locations the interpreter places (Types); shops, the Banana Fairy's gift and the kong
// cages with the moves and kong features
const PLACED_TYPES = new Set<number>([
  Types.Banana, Types.Blueprint, Types.Key, Types.Crown, Types.Medal, Types.RainbowCoin, Types.NintendoCoin,
  Types.RarewareCoin,
]);
const SHOP_TYPES = new Set<number>([Types.Shop, Types.Constant]);

// shop slots: placement index vendor * 40 + kong * 8 + level (vendor 0 Cranky, 1 Funky, 2 Candy; level 7 Isles)
const SHOP_PLACEMENTS = 120;

// vanilla tier prices (the shops' own: slam 2-3, belts, upgrades), for a seed that names none
const VANILLA_PROGRESSIVE: ProgressivePrices = { slam: [3, 5, 7], belt: [3, 5], upgrade: [5, 7, 9] };

// training barrel locations (Locations 1..4): their items are a new file's under the always-on fast start
const TRAINING_LOCATIONS = [1, 2, 3, 4];

// a location's vanilla item type (Types) -> port/include/port/rando.h RANDO_SHUF_*
const SHUFFLED_BIT: Record<number, number> = {
  [Types.Banana]: 1 << 0,
  [Types.Blueprint]: 1 << 1,
  [Types.Key]: 1 << 2,
  [Types.Crown]: 1 << 3,
  [Types.Medal]: 1 << 4,
  [Types.RainbowCoin]: 1 << 5,
  [Types.NintendoCoin]: 1 << 6,
  [Types.RarewareCoin]: 1 << 7,
};

const obj = (v: ProtoValue): ProtoObject => (v && typeof v === 'object' && !Array.isArray(v) ? (v as ProtoObject) : {});
const list = (v: ProtoValue): ProtoValue[] => (Array.isArray(v) ? v : []);
const num = (v: ProtoValue, fallback = 0): number => (typeof v === 'number' ? v : fallback);

function packet(item: number, where: string): ItemPacket {
  const p = itemPacket(item);
  if (!p) throw new CompileError(`${where}: item ${item} isn't one webby-kong can give`);
  return p;
}

// resolved_settings "prices": the randomizer's dict of Locations -> price and progressive Items -> tier prices, as
// its own JSON encoding ({"__dict__": [[{"__enum__": "Locations", "value": n}, price], ...]})
function parsePrices(misc: ProtoObject): { byLocation: Map<number, number>; progressive: ProgressivePrices } {
  const byLocation = new Map<number, number>();
  const progressive: ProgressivePrices = {
    slam: [...VANILLA_PROGRESSIVE.slam],
    belt: [...VANILLA_PROGRESSIVE.belt],
    upgrade: [...VANILLA_PROGRESSIVE.upgrade],
  };
  const entry = list(misc.resolved_settings).map(obj).find((e) => e.name === 'prices');
  if (!entry || typeof entry.json_value !== 'string') return { byLocation, progressive };
  let parsed: unknown;
  try {
    parsed = JSON.parse(entry.json_value);
  } catch {
    throw new CompileError('the seed\'s shop prices are unreadable');
  }
  const pairs = parsed && typeof parsed === 'object' && '__dict__' in parsed ? parsed.__dict__ : undefined;
  if (!Array.isArray(pairs)) throw new CompileError('the seed\'s shop prices are unreadable');
  const tiers = (v: unknown, into: number[]) => {
    if (!Array.isArray(v)) return;
    v.forEach((p, i) => {
      if (i < into.length && typeof p === 'number') into[i] = p;
    });
  };
  for (const pair of pairs) {
    if (!Array.isArray(pair) || pair.length !== 2) continue;
    const [key, value]: unknown[] = pair;
    if (!key || typeof key !== 'object' || !('__enum__' in key) || !('value' in key)) continue;
    if (key.__enum__ === 'Locations' && typeof key.value === 'number' && typeof value === 'number') {
      byLocation.set(key.value, value);
    } else if (key.__enum__ === 'Items') {
      if (key.value === Items.ProgressiveSlam) tiers(value, progressive.slam);
      else if (key.value === Items.ProgressiveAmmoBelt) tiers(value, progressive.belt);
      else if (key.value === Items.ProgressiveInstrumentUpgrade) tiers(value, progressive.upgrade);
    }
  }
  return { byLocation, progressive };
}

class Writer {
  private buf = new Uint8Array(RANDO_MAX_SIZE);
  private view = new DataView(this.buf.buffer);
  pos = 0;

  u8(v: number) {
    this.room(1);
    this.view.setUint8(this.pos++, v);
  }
  u16(v: number) {
    this.room(2);
    this.view.setUint16(this.pos, v, true);
    this.pos += 2;
  }
  s16(v: number) {
    this.room(2);
    this.view.setInt16(this.pos, v, true);
    this.pos += 2;
  }
  f32(v: number) {
    this.room(4);
    this.view.setFloat32(this.pos, v, true);
    this.pos += 4;
  }
  u32(v: number) {
    this.room(4);
    this.view.setUint32(this.pos, v >>> 0, true);
    this.pos += 4;
  }
  item(p: ItemPacket) {
    this.u8(p.type);
    this.u8(p.level);
    this.u8(p.kong);
    this.u8(0);
  }
  align() {
    while (this.pos & 3) this.u8(0);
  }
  patchU32(at: number, v: number) {
    this.view.setUint32(at, v >>> 0, true);
  }
  patchU16(at: number, v: number) {
    this.view.setUint16(at, v, true);
  }
  bytes(): Uint8Array<ArrayBuffer> {
    return this.buf.slice(0, this.pos);
  }
  private room(n: number) {
    if (this.pos + n > this.buf.length) throw new CompileError('the seed block is larger than ' + RANDO_MAX_SIZE + ' bytes');
  }
}

export async function compileSeed(lanky: Lanky, features: Features): Promise<CompiledSeed> {
  const fill = lanky.fill;
  const misc = obj(fill.misc_data);
  const assignments = list(misc.item_assignments).map(obj);
  const inaccessible = new Set(list(obj(fill.location_assignments).inaccessible_locations).map((x) => num(x)));
  const allAssigned = obj(obj(fill.location_assignments).assignments);

  // ---- game settings the seed resolved
  const blockerItems = list(misc.blocker_entry_items).map((x) => num(x));
  if (blockerItems.some((x) => x !== 3)) throw new CompileError('B. Lockers that ask for something other than golden bananas');
  const blockers = list(misc.blocker_entry_counts).map((x) => num(x));
  const troff = list(misc.boss_bananas).map((x) => num(x));
  if (blockers.length !== 8 || troff.length !== 8) throw new CompileError('the seed lacks B. Locker or Troff n Scoff counts');
  const startKongList = list(misc.starting_kong_list).map((x) => num(x));
  const startingKong = num(misc.resolved_starting_kong, startKongList[0] ?? 0);
  let startingKongs = 0;
  for (const k of startKongList) {
    if (k < 0 || k > 4) throw new CompileError('starting kong ' + k);
    startingKongs |= 1 << k;
  }
  if (startingKong > 4 || !(startingKongs & (1 << startingKong))) throw new CompileError('the starting kong is not a starting kong');
  // the level bosses: each level's portal leads to the seed's boss and admits its kong
  const bossMaps = features.bosses ? list(misc.boss_maps).map((x) => num(x)) : VANILLA_BOSS_MAPS;
  const bossKongs = list(misc.boss_kongs).map((x) => num(x));
  if (bossMaps.length !== 7 || new Set(bossMaps).size !== 7 || bossMaps.some((m) => !VANILLA_BOSS_MAPS.includes(m))) {
    throw new CompileError(`the seed's bosses (${bossMaps.join(', ')}) are not the seven level bosses once each`);
  }
  if (bossKongs.length !== 7 || bossKongs.some((k) => k < 0 || k > 4)) throw new CompileError('the seed lacks the bosses\' kongs');
  if (!features.bosses && !features.kongs && bossKongs.some((k, i) => k !== VANILLA_BOSS_KONGS[i])) {
    throw new CompileError('the bosses take other kongs than the game\'s own');
  }
  // K. Rool's required keys are events JapesKeyTurnedIn (4) .. HelmKeyTurnedIn (11); the others start turned in
  const required = new Set(list(misc.krool_keys_required).map((x) => num(x) - 4));
  let keysAtStart = 0;
  for (let k = 0; k < 8; k++) if (!required.has(k)) keysAtStart |= 1 << k;

  // ---- a new file's items: the training barrels' items (fast start) and the pre-given moves
  const start: ItemPacket[] = [];
  const assignedAt = (loc: number): number | undefined => {
    const a = assignments.find((x) => num(x.location) === loc);
    if (a) return num(a.new_item, -1);
    const v = allAssigned[String(loc)];
    return typeof v === 'number' ? v : undefined;
  };
  for (const loc of TRAINING_LOCATIONS) {
    if (inaccessible.has(loc)) continue;
    const item = assignedAt(loc);
    if (item !== undefined && item !== Items.NoItem && item !== -1) start.push(packet(item, 'training barrel ' + loc));
  }
  for (const item of list(misc.pregiven_items)) {
    start.push(packet(num(item), 'pre-given item'));
  }
  // ---- locations
  const prices = parsePrices(misc);
  const locations: CompiledLocation[] = [];
  for (const a of assignments) {
    const location = num(a.location);
    const name = typeof a.name === 'string' ? a.name : 'location ' + location;
    const oldType = num(a.old_item, -1);
    if (TRAINING_LOCATIONS.includes(location)) continue; // given at start
    const placed =
      PLACED_TYPES.has(oldType) ||
      (features.moves && (SHOP_TYPES.has(oldType) || oldType === Types.Shockwave)) ||
      (features.kongs && oldType === Types.Kong);
    if (!placed) {
      throw new CompileError(`${name}: a location of type ${oldType} webby-kong can't place items at`);
    }
    const newItem = num(a.new_item, -1);
    const item = newItem === -1 ? packet(Items.NoItem, name) : packet(newItem, name);
    if (!features.moves && (item.type === Req.Move)) throw new CompileError(`${name} holds a move`);
    if (!features.kongs && item.type === Req.Kong) throw new CompileError(`${name} holds a kong`);
    if (item.type === Req.Fairy || item.type === Req.Bean || item.type === Req.Pearl) {
      throw new CompileError(`${name} holds an item webby-kong can't give yet`);
    }
    const oldKong = num(a.old_kong, KONG_ANY);
    if (SHOP_TYPES.has(oldType)) {
      // a shop slot; a shared one (every kong's slot of a vendor and level) has five placements
      const price = prices.byLocation.get(location);
      if (price === undefined || price < 0 || price > 0xffff) throw new CompileError(`${name} has no price`);
      const placements = list(a.placement_index).map((x) => num(x, -1));
      if (placements.length === 0) throw new CompileError(`${name} is in no shop`);
      for (const p of placements) {
        if (p < 0 || p >= SHOP_PLACEMENTS) throw new CompileError(`${name}: shop slot ${p}`);
        locations.push({ flag: -1, kind: LOC_SHOP, oldType, map: 0, oldKong, objectId: p, item, location, name, price });
      }
      continue;
    }
    const maps = obj(a.maps_to_actor_ids);
    const isObject = !a.is_reward_point && Object.keys(maps).length > 0;
    const flag = num(a.old_flag, -1);
    if (flag < 0 || flag > 0x7fff) throw new CompileError(`${name} has no flag`);
    // an object that shows in more than one map (the arcade GB, the mill levers GB) gets a record per map
    for (const [map, id] of isObject ? Object.entries(maps) : [['0', 0xffff] as const]) {
      locations.push({
        flag,
        kind: isObject ? LOC_OBJECT : LOC_FLAG,
        oldType,
        map: Number(map),
        oldKong,
        objectId: num(id as ProtoValue),
        item,
        location,
        name,
        price: 0,
      });
    }
  }
  // the seed's flags must name each location once, and each shop slot hold one location
  const seenFlags = new Map<number, CompiledLocation>();
  const seenSlots = new Map<number, CompiledLocation>();
  for (const l of locations) {
    const seen = l.kind === LOC_SHOP ? seenSlots : seenFlags;
    const key = l.kind === LOC_SHOP ? l.objectId : l.flag;
    const other = seen.get(key);
    if (other && other.location !== l.location) {
      throw new CompileError(`${l.name} and ${other.name} share ${l.kind === LOC_SHOP ? 'shop slot' : 'flag'} ${key}`);
    }
    seen.set(key, l);
  }

  // vanilla item types whose locations hold the seed's items (RandoGame.shuffled)
  let shuffled = 0;
  for (const l of locations) shuffled |= SHUFFLED_BIT[l.oldType] ?? 0;
  let featureBits = 0;
  for (const [name, on] of Object.entries(features) as [keyof Features, boolean][]) if (on) featureBits |= Feature[name];

  // ---- level order: the loading zones it sends elsewhere
  const exits = features.levelOrder ? parseExits(fill) : [];
  // ---- enemy rando: the enemy at each spawner, and how the patcher tunes them
  const enemies = features.enemies ? parseEnemies(fill) : [];
  // ---- kasplat rando: each kasplat's spot and kong
  const kasplats = features.kasplats ? parseKasplats(fill) : [];
  // ---- Wrinkly hints: the seed's texts
  const hints = features.hints ? parseHints(fill) : [];
  // ---- CB and coin rando: what each map loses of the game's own, and what it gets
  const wipes = new Map<number, number>();
  const placements: CompiledPlacement[] = [];
  const balloons: CompiledBalloon[] = [];
  if (features.cbs) parseCbs(fill, lanky.settings.cb_rando_list_selected, wipes, placements, balloons);
  if (features.coins) parseCoins(fill, wipes, placements);
  const enemyFlags =
    (lanky.settings.enemy_speed_rando === true ? ENEMY_SPEEDS : 0) | (lanky.settings.randomize_enemy_sizes === true ? ENEMY_SIZES : 0);

  // ---- write
  const hash = parseHash(lanky.hash);
  const w = new Writer();
  const chunks: [tag: number, count: number, body: () => void][] = [
    [
      CHUNK_GAME,
      1,
      () => {
        w.u32(featureBits);
        w.u8(startingKong);
        w.u8(startingKongs);
        w.u8(keysAtStart);
        w.u8(enemyFlags);
        for (const b of blockers) w.u16(b);
        for (const t of troff) w.u16(t);
        w.u32(shuffled);
        for (const p of [...prices.progressive.slam, ...prices.progressive.belt, ...prices.progressive.upgrade]) w.u8(p);
        for (const m of bossMaps) w.u8(m);
        for (const k of bossKongs) w.u8(k);
        w.u16(0);
      },
    ],
    [CHUNK_START, start.length, () => start.forEach((p) => w.item(p))],
    [
      CHUNK_LOCATIONS,
      locations.length,
      () => {
        for (const l of locations) {
          w.s16(l.flag);
          w.u8(l.kind);
          w.u8(l.oldType);
          w.u8(l.map);
          w.u8(l.oldKong);
          w.u16(l.objectId);
          w.item(l.item);
          w.u16(l.location);
          w.u16(l.price);
        }
      },
    ],
  ];
  if (exits.length > 0) {
    chunks.push([
      CHUNK_EXITS,
      exits.length,
      () => {
        for (const e of exits) {
          w.u8(e.container);
          w.u8(e.fromMap);
          w.u8(e.fromExit);
          w.u8(e.toMap);
          w.u8(e.toExit);
          w.u8(0);
          w.u8(0);
          w.u8(0);
        }
      },
    ]);
  }
  if (enemies.length > 0) {
    chunks.push([
      CHUNK_ENEMIES,
      enemies.length,
      () => {
        for (const e of enemies) {
          w.u8(e.map);
          w.u8(e.spawner);
          w.u8(e.enemy);
          w.u8(e.speed);
        }
      },
    ]);
  }
  if (kasplats.length > 0) {
    chunks.push([
      CHUNK_KASPLATS,
      kasplats.length,
      () => {
        for (const k of kasplats) {
          const [map, x, y, z, xmin, xmax, zmin, zmax, vanilla, scale] = k.spot;
          w.u8(map!);
          w.u8(k.kong);
          w.u8(vanilla!);
          w.u8(scale!);
          for (const v of [x, y, z, xmin, xmax, zmin, zmax]) w.s16(v!);
          w.u16(0);
        }
      },
    ]);
  }
  if (hints.length > 0) {
    const text = hints.map((h) => Array.from(h, (c) => c.charCodeAt(0)));
    chunks.push([
      CHUNK_HINTS,
      hints.length,
      () => {
        let at = 0;
        for (const t of text) {
          w.u16(at);
          w.u16(t.length);
          at += t.length;
        }
        for (const t of text) t.forEach((c) => w.u8(c));
      },
    ]);
  }
  const wipeList = [...wipes].sort((a, b) => a[0] - b[0]);
  if (wipeList.length > 0) {
    chunks.push([
      CHUNK_WIPES,
      wipeList.length,
      () => {
        for (const [m, flags] of wipeList) {
          w.u8(m);
          w.u8(flags);
        }
      },
    ]);
  }
  if (placements.length > 0) {
    // by map, each map's in the order the patcher appends them (CBs, then coins)
    const sorted = placements.map((p, i) => [p, i] as const).sort((a, b) => a[0].map - b[0].map || a[1] - b[1]);
    chunks.push([
      CHUNK_PLACEMENTS,
      sorted.length,
      () => {
        for (const [p] of sorted) {
          w.u8(p.map);
          w.u8(p.kind);
          w.u8(p.kong);
          w.u8(0);
          w.f32(p.x);
          w.f32(p.y);
          w.f32(p.z);
          w.f32(p.scale);
        }
      },
    ]);
  }
  if (balloons.length > 0) {
    chunks.push([
      CHUNK_BALLOONS,
      balloons.length,
      () => {
        for (const b of balloons) {
          const [, speed, sx, sy, sz, ...points] = b.path;
          w.u8(b.map);
          w.u8(b.kong);
          w.u8(speed!);
          w.u8(points.length / 3);
          w.s16(sx!);
          w.s16(sy!);
          w.s16(sz!);
          w.u16(0);
          for (let i = 0; i < BALLOON_POINTS * 3; i++) w.s16(points[i] ?? 0);
        }
      },
    ]);
  }
  w.u32(RANDO_MAGIC);
  w.u16(RANDO_FORMAT);
  w.u16(chunks.length);
  const sizeAt = w.pos;
  w.u32(0);
  for (let i = 0; i < 5; i++) w.u8(hash[i] ?? 0);
  w.u8(0);
  w.u8(0);
  w.u8(0);
  for (const [tag, count, body] of chunks) {
    w.u16(tag);
    w.u16(count);
    const at = w.pos;
    w.u32(0);
    const begin = w.pos;
    body();
    w.patchU32(at, w.pos - begin);
    w.align();
  }
  w.patchU32(sizeAt, w.pos);
  const block = w.bytes();
  const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', block));
  return {
    block,
    fingerprint: Array.from(digest, (b) => b.toString(16).padStart(2, '0')).join(''),
    hash,
    features,
    startingKong,
    start,
    locations,
    prices: prices.progressive,
    exits,
    enemies,
    kasplats,
    hints,
    wipes: wipeList,
    placements,
    balloons,
  };
}

const levelOfMap = new Map<number, number>();
for (const [level, maps] of Object.entries(LEVEL_MAPS)) for (const m of maps) levelOfMap.set(m, Number(level));

// placement_data.cb_placements: {map, kong, type "cb" (locations [{amount 1|5, scale, x, y, z}]) | "balloons" (id, of
// the level's balloon paths), level}. The patcher (BananaPlacer.randomize_cbs) first wipes every map of the chosen
// levels, and of no level, of its colored bananas and balloons.
function parseCbs(
  fill: ProtoObject,
  levelList: SettingValue | undefined,
  wipes: Map<number, number>,
  placements: CompiledPlacement[],
  balloons: CompiledBalloon[],
): void {
  const chosen = Array.isArray(levelList) && levelList.length > 0 ? new Set(levelList.map((x) => Number(x))) : null;
  for (let m = 0; m < 216; m++) {
    const level = levelOfMap.get(m);
    if (level === undefined || chosen === null || chosen.has(level)) wipes.set(m, (wipes.get(m) ?? 0) | WIPE_CBS);
  }
  for (const c of list(obj(fill.placement_data).cb_placements).map(obj)) {
    const map = num(c.map);
    const kong = num(c.kong);
    if (kong < 0 || kong > 4) throw new CompileError(`colored bananas of kong ${kong} in map ${map}`);
    if (c.type === 'balloons') {
      const path = BALLOONS[num(c.level)]?.[num(c.id)];
      if (!path || path[0] !== map) throw new CompileError(`balloon ${num(c.id)} of level ${num(c.level)}, one webby-kong doesn't know`);
      if ((path.length - 5) / 3 > BALLOON_POINTS) throw new CompileError(`balloon ${num(c.id)} has too long a path`);
      balloons.push({ map, kong, path });
      continue;
    }
    for (const l of list(c.locations).map(obj)) {
      const amount = num(l.amount, 1);
      if (amount !== 1 && amount !== 5) throw new CompileError(`a group of ${amount} colored bananas in map ${map}`);
      placements.push({ map, kind: amount === 5 ? PLACE_BUNCH : PLACE_CB, kong, x: num(l.x), y: num(l.y), z: num(l.z), scale: num(l.scale, 1) });
    }
  }
}

// placement_data.coin_placements: {map, kong, locations [{scale, x, y, z}]}. The patcher (CoinPlacer.randomize_coins)
// first wipes every map but the minigames' of its banana coins.
function parseCoins(fill: ProtoObject, wipes: Map<number, number>, placements: CompiledPlacement[]): void {
  for (let m = 0; m < 216; m++) {
    if (!MINIGAME_MAPS.includes(m)) wipes.set(m, (wipes.get(m) ?? 0) | WIPE_COINS);
  }
  for (const c of list(obj(fill.placement_data).coin_placements).map(obj)) {
    const map = num(c.map);
    const kong = num(c.kong);
    if (kong < 0 || kong > 4) throw new CompileError(`banana coins of kong ${kong} in map ${map}`);
    for (const l of list(c.locations).map(obj)) {
      placements.push({ map, kind: PLACE_COIN, kong, x: num(l.x), y: num(l.y), z: num(l.z), scale: num(l.scale, 1) });
    }
  }
}

// hint_data.hint_set.hints: the Wrinkly texts in door order, uppercased as the patcher writes them (control bytes
// 0x04..0x0D colour them); past the seed's 36 the Helm lobby's placeholder
function parseHints(fill: ProtoObject): string[] {
  const texts = list(obj(obj(fill.hint_data).hint_set).hints).map((h) => {
    const t = obj(h).hint_text;
    return typeof t === 'string' ? t : '';
  });
  const hints: string[] = [];
  for (let i = 0; i < HINT_COUNT; i++) {
    const text = i < 36 ? texts[i] || 'error: missing hint' : HINT_PLACEHOLDER;
    if (/[^\x01-\x7e]/.test(text)) throw new CompileError(`Wrinkly hint ${i} has characters the game has no glyph for`);
    hints.push(text.replace(/[a-z]/g, (c) => c.toUpperCase()));
  }
  return hints;
}

// shuffle_data.shuffled_kasplat_map: kasplat spot name -> kong (proto3 JSON leaves out DK's 0)
function parseKasplats(fill: ProtoObject): CompiledKasplat[] {
  const kasplats: CompiledKasplat[] = [];
  for (const [name, kong] of Object.entries(obj(obj(fill.shuffle_data).shuffled_kasplat_map))) {
    const spot = KASPLATS[name];
    const k = num(kong);
    if (!spot) throw new CompileError(`a kasplat at ${name}, a spot webby-kong doesn't know`);
    if (k < 0 || k > 4) throw new CompileError(`the kasplat at ${name} is kong ${k}`);
    kasplats.push({ name, kong: k, spot });
  }
  return kasplats.sort((a, b) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
}

// placement_data.enemy_rando_data: map id -> {entries: [{enemy, speeds: [chase speed], spawner_id, location}]}
// (proto3 JSON leaves out zeros: enemy 0 is the blue beaver); sorted by (map, spawner) for the C side's search
function parseEnemies(fill: ProtoObject): CompiledEnemy[] {
  const enemies: CompiledEnemy[] = [];
  for (const [mapKey, value] of Object.entries(obj(obj(fill.placement_data).enemy_rando_data))) {
    const map = Number(mapKey);
    if (!Number.isInteger(map) || map < 0 || map > 0xff) throw new CompileError(`the enemy rando names map ${mapKey}`);
    for (const entry of list(obj(value).entries).map(obj)) {
      const enemy = num(entry.enemy);
      const spawner = num(entry.spawner_id);
      const speed = num(list(entry.speeds)[0]);
      if (enemy < 0 || enemy > 0xff || spawner < 0 || spawner > 0xff || speed < 0 || speed > 0xff) {
        throw new CompileError(`the enemy rando's spawner ${spawner} in map ${map}`);
      }
      enemies.push({ map, spawner, enemy, speed });
    }
  }
  return enemies.sort((a, b) => a.map - b.map || a.spawner - b.spawner);
}

// shuffle_data.exit_instructions: per container map, a JSON string of its loading zones and where they lead now
// (Spoiler.UpdateExits: {"container_map": M, "zones": [{vanilla_map, vanilla_exit, new_map, new_exit}, ...]})
function parseExits(fill: ProtoObject): CompiledExit[] {
  const exits: CompiledExit[] = [];
  const byte = (v: unknown, what: string): number => {
    if (typeof v !== 'number' || !Number.isInteger(v) || v < 0 || v > 0xff) throw new CompileError(`the level order names ${what} ${String(v)}`);
    return v;
  };
  for (const text of list(obj(fill.shuffle_data).exit_instructions)) {
    if (typeof text !== 'string') continue;
    let parsed: unknown;
    try {
      parsed = JSON.parse(text);
    } catch {
      throw new CompileError('the seed\'s level order is unreadable');
    }
    if (!parsed || typeof parsed !== 'object' || !('container_map' in parsed) || !('zones' in parsed)) continue;
    const container = byte(parsed.container_map, 'map');
    if (!Array.isArray(parsed.zones)) continue;
    for (const z of parsed.zones as unknown[]) {
      if (!z || typeof z !== 'object') continue;
      const get = (k: string): unknown => (k in z ? Reflect.get(z, k) : 0);
      const e: CompiledExit = {
        container,
        fromMap: byte(get('vanilla_map'), 'map'),
        fromExit: byte(get('vanilla_exit'), 'exit'),
        toMap: byte(get('new_map'), 'map'),
        toExit: byte(get('new_exit'), 'exit'),
      };
      if (e.fromMap !== e.toMap || e.fromExit !== e.toExit) exits.push(e);
    }
  }
  return exits;
}

// "[3, 2, 6, 5, 4]" -> [3, 2, 6, 5, 4]
export function parseHash(text: string): number[] {
  const digits = text.match(/\d/g) ?? [];
  return digits.slice(0, 5).map(Number);
}
