// Kamera hattının tek karelik gözlemi (docs/kararlar/0011-faz10-kamera-takip.md madde 1).
// Kotlin modülü ve masaüstündeki Python gözlemcisi aynı biçimi üretir; olay mantığı yalnız
// burada, TypeScript'te çalışır.

import { FAKE_OKEY, tileId } from '../model/tiles.ts';

/** Kutu: sol, üst, genişlik, yükseklik (kare pikseli). */
export type Box = [number, number, number, number];
export type Point = [number, number];

export interface Det {
  b: Box;
  /** Sayı başlığı: 0–12 → 1–13, 13 → sahte okey (vision/schema.py NUMBER_CLASSES). */
  s: number;
  /** Renk başlığı, vision/schema.py COLORS sırasıyla: kirmizi, mavi, sari, siyah. */
  r: number;
  /** Sayı başlığının kalibre güveni. */
  c: number;
}

export interface Observation {
  /** Kare zamanı (ms). */
  t: number;
  w: number;
  h: number;
  /** Karede el var mı (dedektörün `el` sınıfı). */
  el: boolean;
  /** El kutuları; eski kayıtlarda olmayabilir. */
  hands?: Box[];
  tiles: Det[];
  /** false: kare değişmediği için dedektör çalışmadı, önceki gözlem tekrarlandı. */
  run?: boolean;
}

// Görü renk indeksi → motor renk indeksi (motor: sarı 0, mavi 1, siyah 2, kırmızı 3).
const VISION_TO_ENGINE_COLOR = [3, 1, 0, 2] as const;
const FAKE_CLASS = 13;

/** Sınıflandırıcı başlıklarını motorun taş koduna (0..52) çevirir. */
export function tileOf(s: number, r: number): number {
  if (!Number.isInteger(s) || s < 0 || s > FAKE_CLASS) throw new RangeError(`sayı indeksi: ${s}`);
  if (s === FAKE_CLASS) return FAKE_OKEY;
  if (!Number.isInteger(r) || r < 0 || r > 3) throw new RangeError(`renk indeksi: ${r}`);
  return tileId(VISION_TO_ENGINE_COLOR[r], s + 1);
}

export function centerOf(b: Box): Point {
  return [b[0] + b[2] / 2, b[1] + b[3] / 2];
}

export function iou(a: Box, b: Box): number {
  const x1 = Math.max(a[0], b[0]);
  const y1 = Math.max(a[1], b[1]);
  const x2 = Math.min(a[0] + a[2], b[0] + b[2]);
  const y2 = Math.min(a[1] + a[3], b[1] + b[3]);
  const inter = Math.max(0, x2 - x1) * Math.max(0, y2 - y1);
  const union = a[2] * a[3] + b[2] * b[3] - inter;
  return union > 0 ? inter / union : 0;
}
