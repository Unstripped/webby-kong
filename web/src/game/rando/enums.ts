// Enum values the seed carries as raw integers: the randomizer's Python enums (randomizer/Enums/*.jsonc, Settings
// via SettingsMap) at the vendored commit (vendor/fill_result.proto). Only the values webby-kong reads are listed.

// randomizer/Enums/Types.jsonc
export const Types = {
  Banana: 1,
  BlueprintBanana: 2,
  Shop: 3,
  Blueprint: 4,
  Fairy: 5,
  Key: 6,
  Crown: 7,
  TrainingBarrel: 9,
  Kong: 10,
  Medal: 11,
  Shockwave: 12,
  Constant: 13,
  NoItem: 14,
  Bean: 15,
  Pearl: 16,
  RainbowCoin: 17,
  FakeItem: 18,
  JunkItem: 20,
  Climbing: 23,
  NintendoCoin: 26,
  RarewareCoin: 27,
  Cranky: 28,
  Funky: 29,
  Candy: 30,
  Snide: 31,
  Cannons: 49,
} as const;

// randomizer/Enums/Items.jsonc
export const Items = {
  NoItem: 1,
  Donkey: 3,
  Chunky: 7,
  Vines: 8,
  Swim: 9,
  Oranges: 10,
  Barrels: 11,
  Climbing: 12,
  ProgressiveSlam: 13,
  ProgressiveSlam2: 14,
  BaboonBlast: 16,
  GorillaGone: 34,
  Coconut: 35,
  Peanut: 36,
  Grape: 37,
  Feather: 38,
  Pineapple: 39,
  HomingAmmo: 40,
  SniperSight: 41,
  ProgressiveAmmoBelt: 42,
  ProgressiveAmmoBelt2: 43,
  Bongos: 44,
  Triangle: 48,
  ProgressiveInstrumentUpgrade: 49,
  ProgressiveInstrumentUpgrade3: 51,
  Camera: 52,
  Shockwave: 53,
  CameraAndShockwave: 54,
  NintendoCoin: 55,
  RarewareCoin: 56,
  JungleJapesKey: 57,
  HideoutHelmKey: 64,
  GoldenBanana: 75,
  BananaFairy: 76,
  BananaMedal: 77,
  BattleCrown: 78,
  Bean: 79,
  Pearl: 80,
  RainbowCoin: 81,
  JunkCrystal: 85,
  JunkOrange: 89,
  ProgressiveSlam3: 172,
  DonkeyBlueprint: 270,
  ChunkyBlueprint: 274,
  Cannons: 295,
} as const;

// randomizer/Enums/Kongs.jsonc: donkey 0 .. chunky 4, any 5
export const KONG_ANY = 5;

// base-hack's requirement_item (base-hack/include/common_enums.h), the item packet type the C side shares
export const Req = {
  None: 0,
  Kong: 1,
  Move: 2,
  GoldenBanana: 3,
  Blueprint: 4,
  Fairy: 5,
  Key: 6,
  Crown: 7,
  CompanyCoin: 8,
  Medal: 9,
  Bean: 10,
  Pearl: 11,
  RainbowCoin: 12,
  Junk: 18,
} as const;

// level codes inside Req.Move (base-hack item_handler.c giveItem)
export const Move = {
  Special1: 0, // + special index (0..2), kong
  Slam: 3,
  Gun: 4, // kong
  Homing: 5,
  Sniper: 6,
  Belt: 7,
  Instrument: 8, // kong
  InstrumentUpgrade: 9,
  Flag: 10, // kong = FlagMove
  Climbing: 11,
  CameraShockwave: 12,
  Cannons: 13,
} as const;

// Req.Move level 10: the kong field
export const FlagMove = { Dive: 0, Oranges: 1, Barrels: 2, Vines: 3, Camera: 4, Shockwave: 5 } as const;

export interface ItemPacket {
  type: number; // Req
  level: number;
  kong: number;
}

export const NO_ITEM: ItemPacket = { type: Req.None, level: 0, kong: 0 };

// an Items id -> the packet the C side grants (randomizer/Patching/ItemRando.py getItemPatchingData); null: not an
// item webby-kong can grant
export function itemPacket(item: number): ItemPacket | null {
  if (item === Items.NoItem || item === -1) return NO_ITEM;
  if (item >= Items.Donkey && item <= Items.Chunky) return { type: Req.Kong, level: 0, kong: item - Items.Donkey };
  if (item === Items.Vines) return { type: Req.Move, level: Move.Flag, kong: FlagMove.Vines };
  if (item === Items.Swim) return { type: Req.Move, level: Move.Flag, kong: FlagMove.Dive };
  if (item === Items.Oranges) return { type: Req.Move, level: Move.Flag, kong: FlagMove.Oranges };
  if (item === Items.Barrels) return { type: Req.Move, level: Move.Flag, kong: FlagMove.Barrels };
  if (item === Items.Climbing) return { type: Req.Move, level: Move.Climbing, kong: 0 };
  if (item === Items.ProgressiveSlam || item === Items.ProgressiveSlam2 || item === Items.ProgressiveSlam3) {
    return { type: Req.Move, level: Move.Slam, kong: 0 };
  }
  // special moves: 16..18 DK, 20..22 Diddy, 24..26 Lanky, 28..30 Tiny, 32..34 Chunky (each kong's progressive potion
  // id sits just before them)
  if (item >= Items.BaboonBlast && item <= Items.GorillaGone && (item - Items.BaboonBlast) % 4 !== 3) {
    const k = Math.floor((item - Items.BaboonBlast) / 4);
    return { type: Req.Move, level: Move.Special1 + ((item - Items.BaboonBlast) % 4), kong: k };
  }
  if (item >= Items.Coconut && item <= Items.Pineapple) return { type: Req.Move, level: Move.Gun, kong: item - Items.Coconut };
  if (item === Items.HomingAmmo) return { type: Req.Move, level: Move.Homing, kong: 0 };
  if (item === Items.SniperSight) return { type: Req.Move, level: Move.Sniper, kong: 0 };
  if (item === Items.ProgressiveAmmoBelt || item === Items.ProgressiveAmmoBelt2) return { type: Req.Move, level: Move.Belt, kong: 0 };
  if (item >= Items.Bongos && item <= Items.Triangle) return { type: Req.Move, level: Move.Instrument, kong: item - Items.Bongos };
  if (item >= Items.ProgressiveInstrumentUpgrade && item <= Items.ProgressiveInstrumentUpgrade3) {
    return { type: Req.Move, level: Move.InstrumentUpgrade, kong: 0 };
  }
  if (item === Items.Camera) return { type: Req.Move, level: Move.Flag, kong: FlagMove.Camera };
  if (item === Items.Shockwave) return { type: Req.Move, level: Move.Flag, kong: FlagMove.Shockwave };
  if (item === Items.CameraAndShockwave) return { type: Req.Move, level: Move.CameraShockwave, kong: 0 };
  if (item === Items.Cannons) return { type: Req.Move, level: Move.Cannons, kong: 0 };
  if (item === Items.NintendoCoin) return { type: Req.CompanyCoin, level: 0, kong: 0 };
  if (item === Items.RarewareCoin) return { type: Req.CompanyCoin, level: 0, kong: 1 };
  if (item >= Items.JungleJapesKey && item <= Items.HideoutHelmKey) return { type: Req.Key, level: item - Items.JungleJapesKey, kong: 0 };
  if (item === Items.GoldenBanana) return { type: Req.GoldenBanana, level: 0, kong: 0 };
  if (item === Items.BananaFairy) return { type: Req.Fairy, level: 0, kong: 0 };
  if (item === Items.BananaMedal) return { type: Req.Medal, level: 0, kong: 0 };
  if (item === Items.BattleCrown) return { type: Req.Crown, level: 0, kong: 0 };
  if (item === Items.Bean) return { type: Req.Bean, level: 0, kong: 0 };
  if (item === Items.Pearl) return { type: Req.Pearl, level: 0, kong: 0 };
  if (item === Items.RainbowCoin) return { type: Req.RainbowCoin, level: 0, kong: 0 };
  if (item >= Items.JunkCrystal && item <= Items.JunkOrange) return { type: Req.Junk, level: item - Items.JunkCrystal, kong: 0 };
  if (item >= Items.DonkeyBlueprint && item <= Items.ChunkyBlueprint) {
    return { type: Req.Blueprint, level: 0, kong: item - Items.DonkeyBlueprint };
  }
  return null;
}
