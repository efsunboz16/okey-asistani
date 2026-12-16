// Oyun günlükleri (<belgeler>/oyunlar/<id>.json) ve ayarlar (<belgeler>/ayarlar.json).
// Faz 10 (ADR 0011): masa bölgeleri (masa-bolgeleri.json), kamera kayıtları
// (kayitlar/<id>/gozlem.jsonl + video.mp4) ve düzeltmeler (duzeltmeler/*.png + etiketler.jsonl).

import { Directory, File, Paths } from 'expo-file-system';

import type { EngineMode } from '../engine';
import type { Session } from '../model/session';
import type { Zones } from '../vision/zones';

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

// --- Faz 10: kamera ----------------------------------------------------------------------------

const zonesFile = () => new File(Paths.document, 'masa-bolgeleri.json');

export function loadZones(): Zones | null {
  try {
    const f = zonesFile();
    return f.exists ? (JSON.parse(f.textSync()) as Zones) : null;
  } catch {
    return null;
  }
}

export function saveZones(z: Zones): void {
  writeJson(zonesFile(), z);
}

function subDir(...names: string[]): Directory {
  const dir = new Directory(Paths.document, ...names);
  if (!dir.exists) dir.create({ intermediates: true, idempotent: true });
  return dir;
}

/** Oyunun kamera kaydı: gözlemler (JSON satırları) tamponlanıp toplu yazılır; video aynı klasörde. */
export class ObservationLog {
  private readonly file: File;
  private buf: string[] = [];
  readonly videoUri: string;

  constructor(sessionId: string, meta: unknown) {
    const dir = subDir('kayitlar', sessionId);
    this.file = new File(dir, 'gozlem.jsonl');
    if (!this.file.exists) this.file.create({ intermediates: true });
    writeJson(new File(dir, 'bilgi.json'), meta);
    this.videoUri = new File(dir, 'video.mp4').uri;
  }

  append(obs: unknown): void {
    this.buf.push(JSON.stringify(obs));
    if (this.buf.length >= 20) this.flush();
  }

  flush(): void {
    if (this.buf.length === 0) return;
    this.file.writeSync(this.buf.join('\n') + '\n', { append: true });
    this.buf = [];
  }
}

/** Düzeltme kırpıntısının yolu; etiketi etiketler.jsonl'e eklenir (Faz 8 veri döngüsü). */
export function correctionPath(): string {
  return new File(subDir('duzeltmeler'), `${Date.now()}.png`).uri;
}

export function saveCorrectionLabel(entry: { file: string; tile: number; was: number; at: string }): void {
  const f = new File(subDir('duzeltmeler'), 'etiketler.jsonl');
  if (!f.exists) f.create({ intermediates: true });
  f.writeSync(JSON.stringify(entry) + '\n', { append: true });
}
