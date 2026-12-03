# Seed fixtures

Real `.lanky` seeds from DK64-Randomizer 6.0.34 (commit `56af87c59`), generated locally with its own generator
(`randomizer.Fill.Generate_Spoiler`, then the `.lanky` zip the site downloads). The spoiler log entry is removed to keep
them small; the game reads only `fill_result`, `hash`, `version` and `settings`.

| File | Seed | Settings |
| --- | --- | --- |
| `items.lanky` | 1001 | the vanilla item types shuffled ([docs/randomizer.md](../../../../../docs/randomizer.md) preset "items") |
| `moves.lanky` | 3001 | `items.lanky`'s, plus shop items, moves and the Fairy Camera / Shockwave (`item_rando_list_1` 1, 2, 3), `random_prices` medium |
| `complex.lanky` | 12345 | many settings webby-kong does not play (the refusal test) |
