// Video tekrarı (ADR 0012 §1–2): sentetik oyun klasöründeki truth.json'dan uygulamanın
// ihtiyacı olanlar. Bölgeler videodan gelir (elle işaretleme yok), başlayan koltuk önceden dolar.

import { ZONE_NAMES, type Quad, type Zones } from './zones.ts';

export interface ReplayInfo {
  name: string;
  zones: Zones;
  startingSeat: number;
  frameMs: number;
  /** Kurulumun bittiği an (ms): kurulum ekranında video burada durur, oyun buradan sürer. */
  startT: number;
}

function isQuad(q: unknown): q is Quad {
  return (
    Array.isArray(q) &&
    q.length === 4 &&
    q.every((p) => Array.isArray(p) && p.length === 2 && p.every((v) => typeof v === 'number'))
  );
}

export function parseReplayTruth(text: string, name: string): ReplayInfo {
  const bad = () => new Error(`${name}: tekrar bilgisi bozuk`);
  let raw: unknown;
  try {
    raw = JSON.parse(text);
  } catch {
    throw bad();
  }
  const r = raw as { zones?: Record<string, unknown>; starting_seat?: unknown; frame_ms?: unknown; start_t?: unknown };
  const seat = r.starting_seat;
  if (!r.zones || typeof seat !== 'number' || seat < 0 || seat > 3) throw bad();
  const zones: Zones = {};
  for (const z of ZONE_NAMES) {
    const q = r.zones[z];
    if (q === undefined) continue;
    if (!isQuad(q)) throw bad();
    zones[z] = q;
  }
  if (!zones.istaka) throw bad();
  return {
    name,
    zones,
    startingSeat: seat,
    frameMs: typeof r.frame_ms === 'number' ? r.frame_ms : 150,
    startT: typeof r.start_t === 'number' ? r.start_t : 0,
  };
}

/**
 * Gözlem seçili kaynaktan mı? Kaynak değişirken eski kaynağın bir karesi geç gelebilir. Canlı karenin
 * zamanı (saat, ms) videonunkinden çok büyüktür; kabul edilirse okuma ekranı bir
 * daha yenilenmez.
 */
export function fromActiveSource(o: { replay?: boolean }, replaying: boolean): boolean {
  return (o.replay ?? false) === replaying;
}
