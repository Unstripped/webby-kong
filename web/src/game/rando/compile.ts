// A decoded seed -> the seed block the C side reads (port/include/port/rando.h; keep the two in step), and its
// fingerprint (SHA-256 of the block). Throws CompileError for a seed whose content the gate let through but the
// interpreter can't place (a location kind or item it doesn't know).
import { itemPacket, Items, KONG_ANY, Req, Types, type ItemPacket } from './enums';
import type { Features } from './gate';
import type { Lanky } from './lanky';
import type { ProtoObject, ProtoValue } from './protobuf';

export const RANDO_MAGIC = 0x31524b57; // "WKR1"
export const RANDO_FORMAT = 1; // port/include/port/rando.h RANDO_FORMAT
export const RANDO_MAX_SIZE = 0x10000;

const CHUNK_GAME = 1;
const CHUNK_START = 2;
const CHUNK_LOCATIONS = 3;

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
} as const satisfies Record<keyof Features, number>;

export const LOC_OBJECT = 0;
export const LOC_FLAG = 1;

export class CompileError extends Error {}

export interface CompiledLocation {
  flag: number;
  kind: number;
  oldType: number;
  map: number;
  oldKong: number;
  objectId: number;
  item: ItemPacket;
  location: number;
  name: string;
}

export interface CompiledSeed {
  block: Uint8Array<ArrayBuffer>;
  fingerprint: string; // hex SHA-256 of block
  hash: number[]; // display hash digits
  features: Features;
  startingKong: number;
  start: ItemPacket[];
  locations: CompiledLocation[];
}

// vanilla item types whose locations the interpreter places (Types)
const PLACED_TYPES = new Set<number>([
  Types.Banana, Types.Blueprint, Types.Key, Types.Crown, Types.Medal, Types.RainbowCoin, Types.NintendoCoin,
  Types.RarewareCoin,
]);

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
  const locations: CompiledLocation[] = [];
  for (const a of assignments) {
    const location = num(a.location);
    const name = typeof a.name === 'string' ? a.name : 'location ' + location;
    const oldType = num(a.old_item, -1);
    if (TRAINING_LOCATIONS.includes(location)) continue; // given at start
    if (!PLACED_TYPES.has(oldType)) {
      throw new CompileError(`${name}: a location of type ${oldType} webby-kong can't place items at`);
    }
    const newItem = num(a.new_item, -1);
    const item = newItem === -1 ? packet(Items.NoItem, name) : packet(newItem, name);
    if (!features.moves && (item.type === Req.Move)) throw new CompileError(`${name} holds a move`);
    if (!features.kongs && item.type === Req.Kong) throw new CompileError(`${name} holds a kong`);
    if (item.type === Req.Fairy || item.type === Req.Bean || item.type === Req.Pearl) {
      throw new CompileError(`${name} holds an item webby-kong can't give yet`);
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
        oldKong: num(a.old_kong, KONG_ANY),
        objectId: num(id as ProtoValue),
        item,
        location,
        name,
      });
    }
  }
  // the seed's flags must name each location once
  const seenFlags = new Map<number, CompiledLocation>();
  for (const l of locations) {
    const other = seenFlags.get(l.flag);
    if (other && other.location !== l.location) throw new CompileError(`${l.name} and ${other.name} share flag ${l.flag}`);
    seenFlags.set(l.flag, l);
  }

  // vanilla item types whose locations hold the seed's items (RandoGame.shuffled)
  let shuffled = 0;
  for (const l of locations) shuffled |= SHUFFLED_BIT[l.oldType] ?? 0;
  let featureBits = 0;
  for (const [name, on] of Object.entries(features) as [keyof Features, boolean][]) if (on) featureBits |= Feature[name];

  // ---- write
  const hash = parseHash(lanky.hash);
  const w = new Writer();
  w.u32(RANDO_MAGIC);
  w.u16(RANDO_FORMAT);
  w.u16(3); // chunk count
  const sizeAt = w.pos;
  w.u32(0);
  for (let i = 0; i < 5; i++) w.u8(hash[i] ?? 0);
  w.u8(0);
  w.u8(0);
  w.u8(0);

  const chunk = (tag: number, count: number, body: () => void) => {
    w.u16(tag);
    w.u16(count);
    const at = w.pos;
    w.u32(0);
    const start = w.pos;
    body();
    w.patchU32(at, w.pos - start);
    w.align();
  };
  chunk(CHUNK_GAME, 1, () => {
    w.u32(featureBits);
    w.u8(startingKong);
    w.u8(startingKongs);
    w.u8(keysAtStart);
    w.u8(0);
    for (const b of blockers) w.u16(b);
    for (const t of troff) w.u16(t);
    w.u32(shuffled);
  });
  chunk(CHUNK_START, start.length, () => start.forEach((p) => w.item(p)));
  chunk(CHUNK_LOCATIONS, locations.length, () => {
    for (const l of locations) {
      w.s16(l.flag);
      w.u8(l.kind);
      w.u8(l.oldType);
      w.u8(l.map);
      w.u8(l.oldKong);
      w.u16(l.objectId);
      w.item(l.item);
      w.u16(l.location);
      w.u16(0);
    }
  });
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
  };
}

// "[3, 2, 6, 5, 4]" -> [3, 2, 6, 5, 4]
export function parseHash(text: string): number[] {
  const digits = text.match(/\d/g) ?? [];
  return digits.slice(0, 5).map(Number);
}
