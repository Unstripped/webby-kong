#!/usr/bin/env node
// Reads a DK64-Randomizer .lanky seed with the page's own code (web/src/game/rando) and writes the seed block the
// headless runner takes with --rando, or names the settings webby-kong rejects.
//   node tools/rando.mjs <seed.lanky> [<out.bin>] [--json]
// --json prints the compiled seed (features, starting items, locations) as JSON.
import { writeFileSync, readFileSync } from 'node:fs';
import { register } from 'node:module';

register('./rando-loader.mjs', import.meta.url);
const { loadSeed, SeedRejected } = await import('../web/src/game/rando/seed.ts');

const args = process.argv.slice(2);
const json = args.includes('--json');
const [input, output] = args.filter((a) => a !== '--json');
if (!input) {
  console.error('usage: node tools/rando.mjs <seed.lanky> [<out.bin>] [--json]');
  process.exit(2);
}
try {
  const { lanky, compiled } = await loadSeed(readFileSync(input, 'utf8'));
  if (output) writeFileSync(output, compiled.block);
  if (json) {
    const { block, ...rest } = compiled;
    console.log(JSON.stringify({ version: lanky.version, size: block.length, ...rest }, null, 1));
  } else {
    console.log(`seed ${compiled.hash.join('')} (${lanky.version}): ${compiled.locations.length} location records, ` +
      `${compiled.block.length} bytes, fingerprint ${compiled.fingerprint}`);
  }
} catch (err) {
  if (err instanceof SeedRejected) {
    console.error(err.message);
    process.exit(1);
  }
  throw err;
}
