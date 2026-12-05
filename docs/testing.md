# Testing

## CI

`.github/workflows/ci.yml` runs on every push to `development`, on every pull request, and before every release from
`main`. It has no ROM, so it cannot build or play the game; it runs the ROM-free checks below. Each can be run
locally from the repository root:

| Job | Proves | Local command |
| --- | --- | --- |
| `rom-guard` | No committed file is a ROM, build output (`.wasm`), starts with an N64 ROM header, or is larger than 2 MiB | `python3 tools/check_no_roms.py` |
| `patches` | `patches/*.patch` apply to the pinned `decomp/` source | `python3 tools/prepare.py check` |
| `checks` | Python parses, the page typechecks (`tsc`) and its unit/component tests pass (Vitest), shell scripts parse, tooling unit tests pass | see below |
| `e2e` | ROM-free Playwright runs against `tools/serve.py`: the game page's ROM drop zone, F2 panel and window globals, and passkey sign-up, dashboard saves and sign-in with a virtual authenticator | see below |

```sh
python3 -m compileall -q tools tests/tools
npm ci && npm run typecheck && npm test
sh -n .githooks/pre-commit
python3 -m unittest discover -s tests/tools -v
npx playwright install chromium   # once
npm run build && npm run test:e2e
```

Vitest tests live next to their sources (`web/src/**/*.test.ts(x)`, happy-dom); the Playwright specs are in
`tests/e2e/` and start two `tools/serve.py` instances (ports 8090 and 8091) on throwaway databases in `build/e2e/`.

Because CI cannot run the game, the headless scenarios below are a required local step before merging to `main`.

## Headless runner

```sh
node build/web/dk64_headless.js --rom decomp/donkey-kong.z64 --frames 2400 --input tests/title_to_menu.txt
```

Every 60 frames (VI ticks) it prints `frame <N>` and the runtime counters as JSON (VI ticks, frames, gfx and audio
tasks, map, mode, overlay, audio peak, last error, actor count, player position). Flags:

| Flag | Effect |
| --- | --- |
| `--rom FILE` | The ROM (required) |
| `--frames N` | Frames to run (default 600) |
| `--input FILE` | Scripted controller input (format below) |
| `--lax` | Log asset tables without a byte-order swapper instead of aborting |
| `--trace-assets` | Log every asset load with its RDRAM range |
| `--trace MASK` | Print game trace events (`PORT_TRACE`): 1 = map transitions, 2 = camera paths, 4 = actor spawns |
| `--qs-save F --qs-load G` | Snapshot after frame F, restore it after frame G and replay from F |
| `--resume slot,kong,map,exit,hasPos,x,y,z,yaw` | Boot straight into a map at a position |
| `--resume-again F[:slot]` | At frame F, the `--resume` point again (in file `slot`, if given): the file is reloaded from the saved EEPROM |
| `--drawdist K` | Draw/spawn distance factor 1..16 (default 4; 1 = N64) |
| `--audio-rate 22050\|44100` | Synthesizer rate (default 22050 = N64) |
| `--hrtf 0\|1` | 3D sound for positional effects (default 0; on changes only audio, never game state) |
| `--progress` | At the end, print the current level's collectable progress |
| `--rando FILE` | Play a randomizer seed block (`node tools/rando.mjs seed.lanky seed.bin` compiles one; [docs/randomizer.md](randomizer.md)) |
| `--rando-dump` | At the end, print the seed's state: the file's derived items, checked locations, move fields, the map's spawners, colored bananas and coins, level totals |
| `--rando-poke F:flag[:1]` | At frame F, `flag` set (a seed location's as if played to), or with `:1` the seed location's reward actor spawned at the player |
| `--rando-coins F:N` | At frame F, N more coins for every kong (shop tests) |
| `--rando-warp F:map:exit` | At frame F, a map transition as a door takes it (the map left is the one returned to: shops tell the level from it) |

Input files: lines starting with `#` are comments; every other line is `frame <N> press|release <button>`, with
buttons `a b z start l r dup ddown dleft dright cup cdown cleft cright`, or `frame <N> stick <x> <y>` (-80..80,
held until the next `stick` line); at most 256 events.

## Regression scenarios

| Scenario | Command arguments (after `--rom decomp/donkey-kong.z64`) | Expected |
| --- | --- | --- |
| Title to main menu | `--frames 2400 --input tests/title_to_menu.txt` | Last line has `"map":80` |
| New game intro | `--frames 21000 --input tests/new_game_intro.txt` | Ends in the Treehouse: `"map":171,"mode":0` |
| Snapshot determinism | the intro run plus `--qs-save 11000 --qs-load 12500 --trace 3` | Trace events after the load match the plain run with `--trace 3` |
| Kong swap barrel | `--frames 1500 --input tests/kong_swap_barrel.txt --resume 0,0,7,0,1,1642,330,1519,0` | No abort; ends on `"map":7` |
| D-pad kong swap | `--frames 1500 --input tests/kong_swap_dpad.txt --resume 0,0,0xb0,1,1,941,60,736,3752` | No abort; presses are refused (no other kong is unlocked on a fresh save); ends on `"map":176` with player `"type":2` |

The intro's map changes run on wall-clock cues, and patch 0012 keeps checking them after a camera path ends early
(the port runs a steady 30 fps, so frame-counted paths finish sooner than on hardware). The kong swap barrel run
selects a kong in the Japes kong swap barrel twice; each swap reloads the player model.

To reach gameplay without the intro use `--resume`, e.g. `--resume 0,0,0xb0,1,1,941,60,736,3752` (Training Grounds).

The intro and menu runs never move DK, so collision and pickup changes also need a test in the browser.

## Browser frame-time bench

```sh
node tools/bench/run.mjs            # after cmake --build build/web
```

Boots eight levels (`--scenes japes,isles,aztec,factory,galleon,fungi,caves,castle`) through the resume point in
headless Chrome (ANGLE Metal; `CHROME=` selects another binary; on Windows it finds Playwright's Chromium or an
installed Chrome and uses ANGLE D3D11; `--angle <name>` overrides, `--angle default` passes no flag) at 1280x720 CSS, DPR 2, default
settings, steps one VI per animation frame and times each step plus `gl.finish`. It prints `METRIC` lines:
`game_fps` (images presented per second of game time, 59.94 with interpolation), `frame_p95_ms` and friends, and
fails when p95 exceeds 10 ms, when a scene's render thumbnail or 1 s stick-forward distance drifts from the
references in `build/bench/ref/<config>` (written by the first run, or with `--update-ref`; ROM-derived, never commit),
or when a presented image repeats while the camera turns. Audio and gamepads are stubbed out: with them, real-time
audio queue length and a connected controller make runs diverge.

Feature settings: `--arg <port flag> <value>` (repeatable) is appended to the port's command line after the bench
defaults (`--drawdist 4 --scale 0 --msaa 4`; a repeated flag replaces its default), e.g.
`node tools/bench/run.mjs --arg --msaa 0 --arg --drawdist 2`. Each config gets its own refs in
`build/bench/ref/<slug>` (`default`, `msaa-0`, `drawdist-2_msaa-0`; sorted flags); the used dir is printed. To check a
feature config against the baseline render/motion, pass `--ref build/bench/ref/default`. The bench fails on a
software renderer (SwiftShader, llvmpipe, Microsoft Basic Render) unless `--allow-software`.
