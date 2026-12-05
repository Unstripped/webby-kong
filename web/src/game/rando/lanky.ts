// DK64-Randomizer seed files (.lanky): base64 text of a zip (the generator's worker/tasks.py update_seed_results)
// whose entries are fill_result (protobuf randomizer.proto.FillResult), settings (the website form as JSON: setting
// name -> enum int, bool, number or list), version, hash (display only), seed_id, seed_number, generated_time and
// spoiler_log (JSON; trimmed unless the seed was generated with a spoiler log).
import { listZip, readZipEntry } from '../texpacks/zip';
import { decode, parseProto, type ProtoObject, type Schema } from './protobuf';
import fillResultProto from './vendor/fill_result.proto?raw';

export type SettingValue = number | boolean | string | null | SettingValue[] | { [k: string]: SettingValue };

export interface Lanky {
  version: string;
  settings: Record<string, SettingValue>;
  fill: ProtoObject;
  hash: string; // the five-digit display hash, e.g. "[3, 2, 6, 5, 4]"
  seedId: string;
  spoiler: Record<string, unknown> | null;
}

let schema: Schema | null = null;

export function fillResultSchema(): Schema {
  return (schema ??= parseProto(fillResultProto));
}

export class LankyError extends Error {}

function base64Bytes(text: string): Uint8Array<ArrayBuffer> {
  const clean = text.replace(/\s+/g, '');
  if (!/^[A-Za-z0-9+/]*={0,2}$/.test(clean) || clean.length % 4 !== 0) {
    throw new LankyError('Not a .lanky seed file (not base64 text)');
  }
  const bin = atob(clean);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

export async function readLanky(text: string): Promise<Lanky> {
  const zipBytes = base64Bytes(text);
  const blob = new Blob([zipBytes]);
  let entries;
  try {
    entries = await listZip(blob);
  } catch {
    throw new LankyError('Not a .lanky seed file (no zip inside)');
  }
  const files = new Map<string, Uint8Array<ArrayBuffer>>();
  for (const e of entries) files.set(e.name, await readZipEntry(blob, e));
  const text8 = (name: string) => {
    const b = files.get(name);
    return b ? new TextDecoder().decode(b) : null;
  };
  const fill = files.get('fill_result');
  if (!fill) {
    throw new LankyError(
      files.has('patch')
        ? 'This seed is from randomizer 5.x or older (an xdelta patch); webby-kong reads 6.x seeds'
        : 'Not a .lanky seed file (no fill_result)',
    );
  }
  const settingsText = text8('settings');
  if (settingsText === null) throw new LankyError('This seed has no settings entry; regenerate it with a newer randomizer');
  let settings: Record<string, SettingValue>;
  try {
    settings = JSON.parse(settingsText) as Record<string, SettingValue>;
  } catch {
    throw new LankyError('The seed\'s settings entry is not JSON');
  }
  let spoiler: Record<string, unknown> | null = null;
  const spoilerText = text8('spoiler_log');
  if (spoilerText) {
    try {
      spoiler = JSON.parse(spoilerText) as Record<string, unknown>;
    } catch {
      spoiler = null;
    }
  }
  let decoded: ProtoObject;
  try {
    decoded = decode(fillResultSchema(), 'FillResult', fill);
  } catch (err) {
    throw new LankyError('The seed\'s fill_result does not decode: ' + (err as Error).message);
  }
  return {
    version: (text8('version') ?? '').trim(),
    settings,
    fill: decoded,
    hash: (text8('hash') ?? '').trim(),
    seedId: (text8('seed_id') ?? '').trim(),
    spoiler,
  };
}
