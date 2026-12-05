# Randomizer seeds

webby-kong plays [DK64-Randomizer](https://dk64randomizer.com) seeds (version 6.0.x) on the unmodified US ROM:
the page reads the seed's `.lanky` file and the game follows it at run time. It does not apply the randomizer's
ROM patch, so only the settings listed below are played; a seed with any other setting is refused before the game
starts, and the refusal names each setting it can't play.

## Playing a seed

1. Generate a seed at [dk64randomizer.com](https://dk64randomizer.com) with one of the [presets](#presets) (or
   any settings within the [supported set](#supported-settings)) and download its `.lanky` file.
2. Drop the `.lanky` file on the page together with the ROM, or with the save server, use **New randomizer save…**
   on the dashboard. The page shows the seed's hash; **Play without it** starts the game unrandomized.
3. Start a new file. It begins as the randomizer's always-on fast start has it: training done, Jungle Japes open,
   in DK Isles, with the seed's starting kong and moves.

A save belongs to its seed. The save server keeps the `.lanky` with the save game and the EEPROM carries the
seed's fingerprint, so the save opens only with its seed; quicksaves are tied to the seed the same way. Without
the save server the seed is kept for the browser tab, with its own EEPROM file.

## Supported settings

| Feature | Settings |
| --- | --- |
| Item shuffle | `item_rando_list_*`: golden bananas, blueprints, keys, battle crowns, banana medals, the Nintendo and Rareware coins, rainbow coins, shop items, moves, the Fairy Camera / Shockwave, training moves and kongs |
| Shops | the seed's slot per vendor, kong and level at its price (`random_prices` any); progressive moves cost the seed's tier price |
| Moves as items | specials in any order, the Fairy Camera and Shockwave apart, training moves; a move works as soon as it is received and survives save and load |
| Kongs as items | with the randomizer's kong shuffle (which it generates only with `boss_location_rando`); any starting kong, `starting_kongs_count` 1..5 |
| Boss locations | `boss_location_rando`: each level's portal leads to the seed's boss and admits the seed's kong |
| Level order | `level_randomization` level order (also complex and moderate): the Isles doors and lobby exits, the Castle cannon |
| Enemies | `enemies_selected`, `enemy_speed_rando`, `randomize_enemy_sizes` |
| Kasplats | `kasplat_rando_setting`: kongs at the game's spots, or shuffled spots |
| Colored bananas | `cb_rando_enabled` with `cb_rando_list_selected` (not DK Isles) |
| Banana coins | `coin_rando` |
| Hints | `wrinkly_hints` standard or cryptic: the Wrinkly doors read the seed's hints |
| B. Lockers, Troff 'n' Scoff | the seed's counts, golden bananas only |

Climbing and Cannons must be starting moves (the game has no "can't climb" state), and without the moves feature so
must the training moves and the first slam. Settings that only change the randomizer's own UI, spoiler or hint
presentation are ignored, as are its quality-of-life patches (shorter boss fights, sturdier boulders, fast warps, warp
to DK Isles, more cutscene skips): the game plays as the base game does there. Everything else must have its default
value.

## Presets

Paste one into **Import Settings** on the randomizer's page.

**webby-kong: items** — the vanilla item types shuffled (golden bananas, blueprints, keys, crowns, medals, company
coins, rainbow coins), the rest of the game as it is:

```
eNqVkb9uFDEQxvcbr1mvb4-bmAs4zr_NQrHa6rTVKaIIXQTNKWmuTHFFmihRqpSIInVqXoAUqXgACgQCxJ-8Ac9AiaiYTKqUsTU_fZ89Y1tjfxSy4L2zpa9GYZzE3Zmp8s6VflAN3xEXKbudDdA9TVvOsImmRosJptjBLs1oTgd0aE5whtegfui-gds4rn3LEzttwzn5KjjY0Ub_YraIi7QUhs_PvuIfrug3XZgsLhriUUdse-LxNvGrl14KZBAZs_cBIXdgI5T3CI3qXGmZArkHogr1jm-ySyE5L2qgqpIYinuobiSKpS53S1JDLkg8EjfW2mXOhY91_4meGXVlRZmUq8o15bpyQ7mprJVbelrD2hZcok9dl51mb0AOH7HsPuMtjvc_4Qu-4wd-4heu8Qd4T9lfss3cS1roGc3NDfdgyjmrRTMiuoptS9LUXIL6PIrrWp-dPgsUUWM7hSgdGsRBXbblpJjanWLXzIq5PTBz-dz_joQ3kA
```

**webby-kong: full** — everything above: items, moves, shops and kongs shuffled with random prices and a random
starting kong, boss locations, level order, enemies, shuffled kasplat spots, colored bananas, banana coins and hints:

```
eNqVkr9u1EAQxv3Nes_rtS83WS5hceDiM1JkWRQnV6eIInRRaE7QXJniCjog1ZUoFXTUvAAUFIgHoEBB_E_egGegRFRMhooSr-an79v1N1qN7R-HJGz4EmRs7stRGG9XsvPPqkrvXO6LcviSOKuSv6sBupvV1Bk20dRoMcMcBzikBS3pmB6YR1jjCagfus_gNo5r3_LMztvwjHwZHOxo0t9ZrOKq2gzD2-tP-I3X9IOemySuGuJRR2x74vE-8d0jLwF5iIy59w4hdWAjlPsIjepUaZkCuYGoTL3jy7dzITkvqlBVSg3FbagbiWLJpW5TMuSC1BVxY81ucSrc1vOr2jPqzjVlpdxRXlfeUE6Uu8paOdVuDetY8BT0Cn115NAlc5wUDiFL5CukdrCmU5DDG-A9ttwHvMDD-2f4iK_4hu84xwW-IE8GOe9Mdqe3fgJvKflFtll6SYWe0Vxe4j9YpZzUohkx7Uq2LcncUynq0yiu63xysie9KaLGfhWijLGIRZ23-Syb24Ps0CyypT02S_kD_gAHBju-
```

## How it differs from the randomizer's ROM

The randomizer's ROM patch adds models, text and code the base game does not have. Played on the base game:

- Moves and kongs found in the world look like golden bananas, and a move or kong bought in a shop is a potion;
  the page names every move and kong received ("Received Strong Kong"). Shop dialogue names the item and its price.
- A banana medal or company coin that a barrel, boss, battle arena, kasplat or dirt patch would hand out is given
  at once; a boss's or battle arena's reward keeps the key or crown it shows in the base game whatever it gives.
- Company coin objects keep their own look, whatever they give.
- Enemies in bonus barrel and battle arena minigames are the game's own; Kut Out's phase kongs are the game's own.
- Where the patcher rolls enemy sizes and walk speeds (with `randomize_enemy_sizes`, `enemy_speed_rando`), the
  roll comes from the seed's fingerprint; the chase speeds and every placement are the seed's.
- A map holds at most 26 paths: a balloon that finds no free path floats where it spawns.
- Hints show at the Wrinkly doors, not in the pause menu.
- Colored bananas and coins take the save's bit per object as the game's own do: a seed that places far more
  objects than the game has would not fit the EEPROM, and the game refuses to start it.

## Testing

The headless runner takes a compiled seed block: `node tools/rando.mjs <seed.lanky> <seed.bin> [--json]` compiles
one (`--json` prints what was compiled), and `--rando <seed.bin>` plays it ([docs/testing.md](testing.md) lists the
test flags). `web/src/game/rando/*.test.ts` cover reading, gating and compiling real seeds
(`web/src/game/rando/fixtures/`).
