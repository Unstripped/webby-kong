// #rom-drop (RomDrop.tsx): the no-ROM screen. Click it or drop a file anywhere; it also shows load progress and
// errors, asks the questions the start needs answered (ask()), and is removed once the game runs.
import { signal } from '@preact/signals';

// idle / error take a file; loading / failed / ask don't (failed: the ROM passed but the start failed, which needs a
// reload: boot.ts never resets `started`)
export type DropState = 'idle' | 'loading' | 'error' | 'failed' | 'ask';

export interface DropView {
  state: DropState;
  title: string;
  detail: string;
  choices?: string[]; // ask: the answers, one button each
  note?: string; // longer text under the zone (a rejected seed's settings)
}

// null: hidden (until the server ROM check settles); removed: the game runs
export const drop = signal<DropView | null>(null);
export const over = signal(false);
export const removed = signal(false);
// the randomizer seed the next ROM starts with (boot.ts), shown under the cartridge
export const seedLabel = signal<string | null>(null);
let answer: ((choice: string) => void) | null = null;

export function setDrop(state: DropState, title: string, detail: string, note?: string): void {
  drop.value = { state, title, detail, note };
  over.value = false;
}

// shows `choices` as buttons until one is clicked
export function ask(title: string, detail: string, choices: string[]): Promise<string> {
  drop.value = { state: 'ask', title, detail, choices };
  over.value = false;
  return new Promise((resolve) => {
    answer = resolve;
  });
}

export function choose(choice: string): void {
  const done = answer;
  answer = null;
  if (done) done(choice);
}

export function setOver(on: boolean): void {
  over.value = on;
}

export function accepting(): boolean {
  const d = drop.value;
  return !removed.value && d !== null && (d.state === 'idle' || d.state === 'error');
}

export function removeDrop(): void {
  removed.value = true;
}
