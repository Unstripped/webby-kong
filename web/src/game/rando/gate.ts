// Which seeds webby-kong can play. A seed's logic assumes base-hack's rules for every setting, so a setting webby-kong
// doesn't implement could make the seed unbeatable: the gate accepts only the pinned randomizer version and, for each
// gameplay setting, the values webby-kong implements, and names every other one.
//
// Settings come from the seed's `settings` entry, the website form as JSON (enum ints, booleans, numbers, lists).
// Keys the gate doesn't know are accepted only at an "off" value (false, 0, empty, null): the form also carries
// cosmetics and music, which never matter, and a newer randomizer's new gameplay setting defaults to off.
import type { SettingValue } from './lanky';

// randomizer version (major.minor) the seed interpreter follows: vendor/fill_result.proto and enums.ts are from it
export const RANDO_VERSION = '6.0';

// item_rando_list values (randomizer/Enums/Settings.jsonc ItemRandoListSelected)
export const ItemPool = {
  shop: 1,
  moves: 2,
  shockwave: 3,
  banana: 5,
  crown: 9,
  blueprint: 10,
  key: 12,
  medal: 15,
  nintendocoin: 18,
  rarewarecoin: 20,
  kong: 22,
  rainbowcoin: 26,
  trainingmoves: 41,
} as const;

export interface Features {
  itemShuffle: boolean; // any vanilla item type shuffled
  moves: boolean; // moves (and the shops' slots) in the item pool
  kongs: boolean; // kong items shuffled
  levelOrder: boolean; // level entrances shuffled
  enemies: boolean;
  kasplats: boolean;
  cbs: boolean;
  coins: boolean;
  hints: boolean;
  bosses: boolean; // the level bosses shuffled between the levels (and with them the kong each portal admits)
}

export interface GateResult {
  problems: string[]; // empty: playable
  features: Features;
}

const isOff = (v: SettingValue | undefined) =>
  v === undefined || v === null || v === false || v === 0 || v === '' || (Array.isArray(v) && v.length === 0);

const show = (v: SettingValue | undefined) => (v === undefined ? 'missing' : JSON.stringify(v));

// vanilla values: the setting must hold exactly this (the randomizer's own name for it in the message)
const PINS: Record<string, SettingValue> = {
  activate_all_bananaports: 0,
  alt_minecart_mayhem: false,
  alter_switch_allocation: false,
  arcade_minigame_pool_selected: [],
  auto_keys: false,
  bananaport_placement_rando: 1,
  bananaport_rando: 0,
  blocker_selection_behavior: 0,
  bonus_barrel_auto_complete: false,
  cannons_require_blast: false,
  cb_medal_behavior_new: 0,
  chunky_phase_slam_req: 2,
  coin_door_item: 0,
  crown_door_item: 0,
  crown_enemy_difficulty: 0,
  crown_placement_rando: false,
  custom_minigames_enabled: false,
  damage_amount: 0,
  decouple_item_rando: false,
  disable_racing_patches: false,
  disable_tag_barrels: false,
  dk_portal_location_rando_v2: 0,
  dos_door_rando: false,
  enable_plandomizer: false,
  enable_tag_anywhere: 0,
  fairy_queen_behavior: 0,
  faster_checks_selected: [],
  free_trade_setting: 0,
  fungi_time: 1,
  galleon_water: 1,
  glitches_selected: [],
  hard_bosses_selected: [],
  hard_mode_selected: [],
  helm_hurry: false,
  helm_phase_count: 5,
  helm_phase_order_rando: false,
  helm_random: false,
  helm_room_bonus_count: 2,
  helm_setting: 0,
  hint_door_item: 0,
  ice_trap_count: 0,
  jetpac_minigame_pool_selected: [],
  key_8_helm: true,
  keys_random: false,
  krool_access: false,
  krool_in_boss_pool_v2: 0,
  krool_key_count: 0,
  krool_phase_count: 5,
  krool_phase_order_rando: false,
  krool_random: false,
  logic_type: 1,
  maximize_helm_blocker: false,
  medal_cb_req: 75,
  medal_jetpac_behavior: 0,
  medal_requirement: 15,
  mermaid_gb_pearls: 5,
  minigames_list_selected: [],
  mirror_mode: false,
  misc_changes_selected: [],
  no_consumable_upgrades: false,
  no_healing: false,
  no_melons: false,
  open_lobbies: false,
  pearl_mermaid_behavior: 0,
  perma_death: false,
  progressive_hint_item: 0,
  puzzle_rando_difficulty: 0,
  race_coin_rando: false,
  random_crates: false,
  random_fairies: false,
  random_patches: false,
  random_starting_region_new: 0,
  randomize_pickups: false,
  rareware_gb_fairies: 20,
  remove_barriers_selected: [],
  season5_crate_rando: false,
  season5_door_rando: false,
  select_keys: false,
  ship_location_rando: false,
  shops_dont_cost: false,
  shuffle_helm_location: false,
  shuffle_shops: false,
  smaller_shops: false,
  starting_keys_list_selected: [],
  starting_random: false,
  switchsanity_enabled: false,
  tns_location_rando: false,
  tns_selection_behavior: 0,
  total_crowns: 10,
  total_fairies: 20,
  total_gbs: 201,
  total_medals: 40,
  total_pearls: 5,
  total_rainbow_coins: 16,
  tricks_selected: [],
  vanilla_door_rando: false,
  warp_level_list_selected: [],
  win_condition_count: 1,
  win_condition_item: 0,
  win_condition_spawns_ship: false,
  wrinkly_location_rando: false,
};

// UI, spoiler and hint-display preferences, and tuning of features the pins keep off: any value
const FREE = new Set<string>([
  'blocker_text',
  'bosses_selected', // the boss pool, used only by boss_location_rando
  'coin_door_item_count',
  'crown_door_item_count',
  'dim_solved_hints',
  'disable_hard_minigames',
  'enable_shop_hints',
  'fast_warps',
  'filler_items_selected',
  'fps_display',
  'generate_spoilerlog',
  'half_medal_percentage',
  'has_password',
  'hint_door_item_count',
  'ice_trap_model_v2',
  'ice_traps_damage',
  'item_rando_list_0',
  'item_rando_list_5',
  'item_rando_list_6',
  'item_rando_list_7',
  'item_rando_list_8',
  'item_rando_list_9',
  'item_reward_previews',
  'kong_model_mode',
  'less_fragile_boulders',
  'lives',
  'more_cutscene_skips',
  'most_snide_rewards',
  'pause_hints_lockout_timer',
  'pause_hints_setting',
  'portal_numbers',
  'progressive_hint_algorithm',
  'progressive_hint_count',
  'serious_hints',
  'shop_indicator',
  'shorten_boss',
  'spoiler_hints',
  'spoiler_include_blocker_info',
  'spoiler_include_level_order',
  'spoiler_include_woth_count',
  'troff_text',
  'warp_to_isles',
  'enemy_kill_crown_timer',
  'points_list_active_moves',
  'points_list_barrel_moves',
  'points_list_bean',
  'points_list_fairy_moves',
  'points_list_guns',
  'points_list_important_shared',
  'points_list_instruments',
  'points_list_keys',
  'points_list_kongs',
  'points_list_pad_moves',
  'points_list_shopkeepers',
  'points_list_training_moves',
]);

const FREE_PREFIXES = ['trap_weight_', 'switchsanity_switch_', 'helmhurry_list_', 'music_', 'plando_'];

const VANILLA_BLOCKERS = [1, 5, 15, 30, 50, 65, 80, 100];
const VANILLA_TROFF = [60, 120, 200, 250, 300, 350, 400, 0];

// item types the item shuffle can move around (vanilla item types and, with the moves feature, moves and kongs)
const POOL_VANILLA: number[] = [
  ItemPool.banana, ItemPool.crown, ItemPool.blueprint, ItemPool.key, ItemPool.medal,
  ItemPool.nintendocoin, ItemPool.rarewarecoin, ItemPool.rainbowcoin,
];
const POOL_MOVES: number[] = [ItemPool.shop, ItemPool.moves, ItemPool.shockwave, ItemPool.trainingmoves];

// moves a file may start with. Climbing and Cannons are never gated (the game has no "can't climb" or "can't use
// cannons" state), so they must be in the list; without the moves feature the training moves and the first slam are
// a new file's too (fast start), so they must be as well (else the randomizer shuffles them as items)
const START_ALWAYS = [12, 295];
const START_WITHOUT_MOVES = [8, 9, 10, 11, 13];
const START_MOVES = new Set<number>([
  ...START_ALWAYS, ...START_WITHOUT_MOVES, 14, 172, // slam copies
  16, 17, 18, 20, 21, 22, 24, 25, 26, 28, 29, 30, 32, 33, 34, // specials
  35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54,
]);

// levels of each kind (LevelRandomization): level order shuffles only the lobby entrances
const LEVEL_ORDER_MODES = new Set([1, 4, 5]);

const FILLER_OK = new Set([1, 3, 5, 7, 8]); // junk, crown, medal, banana, rainbow coin

export interface GateOptions {
  // features the running build implements; defaults to all
  implemented?: Partial<Record<keyof Features, boolean>>;
}

export function checkSettings(settings: Record<string, SettingValue>, options: GateOptions = {}): GateResult {
  const problems: string[] = [];
  const bad = (key: string, why?: string) => problems.push(why ? `${key} = ${show(settings[key])} (${why})` : `${key} = ${show(settings[key])}`);
  const seen = new Set<string>();
  const check = (key: string, ok: boolean, why?: string) => {
    seen.add(key);
    if (!ok) bad(key, why);
  };
  const get = (key: string) => settings[key];

  for (const [key, want] of Object.entries(PINS)) {
    check(key, JSON.stringify(get(key)) === JSON.stringify(want) || (isOff(want) && isOff(get(key))));
  }

  // item shuffle: pools 1-4 hold the shuffled item types
  const pools = [1, 2, 3, 4].flatMap((i) => {
    const v = get('item_rando_list_' + i);
    seen.add('item_rando_list_' + i);
    return Array.isArray(v) ? (v as number[]) : [];
  });
  const vanillaShuffled = pools.filter((x) => POOL_VANILLA.includes(x));
  const movesShuffled = pools.some((x) => POOL_MOVES.includes(x));
  const kongsShuffled = pools.includes(ItemPool.kong);
  for (const x of pools) {
    if (!POOL_VANILLA.includes(x) && !POOL_MOVES.includes(x) && x !== ItemPool.kong) {
      problems.push(`item_rando_list contains ${x} (an item type webby-kong can't shuffle)`);
    }
  }
  const filler = get('filler_items_selected');
  if (Array.isArray(filler) && filler.some((x) => !FILLER_OK.has(x as number))) {
    bad('filler_items_selected', 'only junk, GB, crown, medal and rainbow coin filler');
  }

  // starting state
  for (let i = 1; i <= 5; i++) {
    const list = get('starting_moves_list_' + i);
    const count = get('starting_moves_list_count_' + i);
    seen.add('starting_moves_list_' + i);
    seen.add('starting_moves_list_count_' + i);
    if (Array.isArray(list) && list.some((x) => !START_MOVES.has(x as number))) {
      bad('starting_moves_list_' + i, 'only moves');
    }
    // a list that gives only some of its moves picks them at random: only all-or-nothing lists are supported
    if (Array.isArray(list) && list.length > 0 && count !== list.length) {
      bad('starting_moves_list_count_' + i, 'a starting move list must give all its moves');
    }
  }
  const startList = get('starting_moves_list_1');
  const required = movesShuffled ? START_ALWAYS : [...START_ALWAYS, ...START_WITHOUT_MOVES];
  if (!required.every((x) => Array.isArray(startList) && startList.includes(x))) {
    problems.push(
      movesShuffled
        ? 'starting_moves_list_1 must hold Climbing and Cannons (webby-kong never takes them away)'
        : 'starting_moves_list_1 must hold the training moves, Climbing, Cannons and a Progressive Slam (webby-kong starts every file with them)',
    );
  }
  check('starting_kongs_count', typeof get('starting_kongs_count') === 'number' && (get('starting_kongs_count') as number) >= 1 && (get('starting_kongs_count') as number) <= 5);
  check('starting_kong', typeof get('starting_kong') === 'number' && (get('starting_kong') as number) >= 0 && (get('starting_kong') as number) <= 5);
  const startKongs = get('starting_kongs_count') as number;
  if (!kongsShuffled && startKongs !== 1 && startKongs !== 5) {
    problems.push(`starting_kongs_count = ${startKongs} (without kong shuffle only 1 or all 5)`);
  }
  // (Kongs.any, 5, resolves to DK too: without kong shuffle the randomizer always starts as DK)
  if (!kongsShuffled && startKongs === 1 && get('starting_kong') !== 0 && get('starting_kong') !== 5) {
    bad('starting_kong', 'without kong shuffle the file starts as DK, who frees the others');
  }

  // B. Locker and Troff n Scoff: pre-selected at the vanilla counts (the generator may only lower them)
  for (let i = 0; i < 8; i++) {
    check('blocker_' + i, get('blocker_' + i) === VANILLA_BLOCKERS[i]);
    check('troff_' + i, get('troff_' + i) === VANILLA_TROFF[i]);
  }
  for (let i = 1; i <= 8; i++) {
    check('task_' + i + '_condition', get('task_' + i + '_condition') === 29 || isOff(get('task_' + i + '_condition')));
    seen.add('task_' + i + '_count');
  }
  for (let i = 1; i <= 8; i++) {
    seen.add('prog_slam_level_' + i);
  }
  for (const k of ['kong_model_dk', 'kong_model_diddy', 'kong_model_lanky', 'kong_model_tiny', 'kong_model_chunky']) {
    check(k, isOff(get(k)));
  }

  // world features
  const levelRando = get('level_randomization');
  seen.add('level_randomization');
  const levelOrder = typeof levelRando === 'number' && LEVEL_ORDER_MODES.has(levelRando);
  if (!isOff(levelRando) && !levelOrder) bad('level_randomization', 'only level order shuffles');
  const enemies = Array.isArray(get('enemies_selected')) && (get('enemies_selected') as SettingValue[]).length > 0;
  seen.add('enemies_selected');
  check('enemy_speed_rando', isOff(get('enemy_speed_rando')) || enemies);
  check('randomize_enemy_sizes', isOff(get('randomize_enemy_sizes')) || enemies);
  const kasplat = get('kasplat_rando_setting');
  seen.add('kasplat_rando_setting');
  const kasplats = kasplat === 1 || kasplat === 2;
  if (!isOff(kasplat) && !kasplats) bad('kasplat_rando_setting');
  const cbs = get('cb_rando_enabled') === true;
  seen.add('cb_rando_enabled');
  seen.add('cb_rando_list_selected');
  if (cbs && (get('cb_rando_list_selected') as number[] | undefined)?.includes(8)) {
    bad('cb_rando_list_selected', 'Isles CB shuffle adds Isles medals');
  }
  const coins = get('coin_rando') === true;
  seen.add('coin_rando');
  const hintsMode = get('wrinkly_hints');
  seen.add('wrinkly_hints');
  const hints = hintsMode === 1 || hintsMode === 2;
  if (!isOff(hintsMode) && !hints) bad('wrinkly_hints', 'only standard and cryptic hints');
  check('wrinkly_available', isOff(get('wrinkly_available')) || hints);
  check('microhints_enabled', isOff(get('microhints_enabled')));
  check('random_prices', isOff(get('random_prices')) || movesShuffled);

  const features: Features = {
    itemShuffle: vanillaShuffled.length > 0 || movesShuffled || kongsShuffled,
    moves: movesShuffled,
    kongs: kongsShuffled || startKongs === 5,
    levelOrder,
    enemies,
    kasplats,
    cbs,
    coins,
    hints,
    bosses: get('boss_location_rando') === true,
  };
  seen.add('boss_location_rando');
  const implemented = options.implemented;
  if (implemented) {
    for (const [name, on] of Object.entries(features) as [keyof Features, boolean][]) {
      if (on && implemented[name] === false) problems.push(`${name} isn't supported by this build`);
    }
  }

  for (const [key, value] of Object.entries(settings)) {
    if (seen.has(key) || FREE.has(key) || FREE_PREFIXES.some((p) => key.startsWith(p))) continue;
    if (!isOff(value)) problems.push(`${key} = ${show(value)} (not a setting webby-kong knows)`);
  }
  return { problems, features };
}

export function checkVersion(version: string): string | null {
  const m = /^(\d+)\.(\d+)\./.exec(version + '.');
  if (!m || `${m[1]}.${m[2]}` !== RANDO_VERSION) {
    return `randomizer version ${version || 'unknown'} (webby-kong reads ${RANDO_VERSION}.x seeds)`;
  }
  return null;
}
