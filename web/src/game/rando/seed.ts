// .lanky text -> a playable seed or the reasons it isn't: read, gate (version and settings), compile.
import { compileSeed, CompileError, type CompiledSeed } from './compile';
import { checkSettings, checkVersion, type GateOptions } from './gate';
import { LankyError, readLanky, type Lanky } from './lanky';

export interface SeedInfo {
  lanky: Lanky;
  compiled: CompiledSeed;
}

export class SeedRejected extends Error {
  readonly problems: string[];
  readonly lanky: Lanky | null;

  constructor(problems: string[], lanky: Lanky | null) {
    super(
      problems.length === 1
        ? problems[0]!
        : 'This seed uses settings webby-kong does not support:\n' + problems.map((p) => '- ' + p).join('\n'),
    );
    this.problems = problems;
    this.lanky = lanky;
  }
}

export async function loadSeed(text: string, options?: GateOptions): Promise<SeedInfo> {
  let lanky: Lanky;
  try {
    lanky = await readLanky(text);
  } catch (err) {
    if (err instanceof LankyError) throw new SeedRejected([err.message], null);
    throw err;
  }
  const problems: string[] = [];
  const version = checkVersion(lanky.version);
  if (version) problems.push(version);
  const gate = checkSettings(lanky.settings, options);
  problems.push(...gate.problems);
  if (problems.length) throw new SeedRejected(problems, lanky);
  try {
    return { lanky, compiled: await compileSeed(lanky, gate.features) };
  } catch (err) {
    if (err instanceof CompileError) throw new SeedRejected([err.message], lanky);
    throw err;
  }
}
