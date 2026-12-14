// Oyun günlükleri (<belgeler>/oyunlar/<id>.json) ve ayarlar (<belgeler>/ayarlar.json).

import { Directory, File, Paths } from 'expo-file-system';

import type { EngineMode } from '../engine';
import type { Session } from '../model/session';

export interface Settings {
  mode: EngineMode;
  sound: boolean;
}

export const DEFAULT_SETTINGS: Settings = { mode: 'v2', sound: true };

function gamesDir(): Directory {
  const dir = new Directory(Paths.document, 'oyunlar');
  if (!dir.exists) dir.create({ intermediates: true, idempotent: true });
  return dir;
}

function writeJson(file: File, value: unknown): void {
  if (!file.exists) file.create({ intermediates: true });
  file.writeSync(JSON.stringify(value, null, 1));
}

export function saveSession(s: Session): void {
  writeJson(new File(gamesDir(), `${s.id}.json`), s);
}

export function deleteSession(id: string): void {
  const f = new File(gamesDir(), `${id}.json`);
  if (f.exists) f.delete();
}

// En yeniden eskiye. Okunamayan dosyalar atlanır.
export function listSessions(): Session[] {
  const out: Session[] = [];
  for (const entry of gamesDir().list()) {
    if (!(entry instanceof File) || !entry.name.endsWith('.json')) continue;
    try {
      const s = JSON.parse(entry.textSync()) as Session;
      if (s.version === 1 && Array.isArray(s.events)) out.push(s);
    } catch {
      // bozuk dosya: listelenmez
    }
  }
  return out.sort((a, b) => b.startedAt.localeCompare(a.startedAt));
}

export function gamesFolder(): string {
  return gamesDir().uri;
}

const settingsFile = () => new File(Paths.document, 'ayarlar.json');

export function loadSettings(): Settings {
  try {
    const f = settingsFile();
    if (!f.exists) return DEFAULT_SETTINGS;
    return { ...DEFAULT_SETTINGS, ...(JSON.parse(f.textSync()) as Partial<Settings>) };
  } catch {
    return DEFAULT_SETTINGS;
  }
}

export function saveSettings(s: Settings): void {
  writeJson(settingsFile(), s);
}
