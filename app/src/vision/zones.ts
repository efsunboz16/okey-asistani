// Masa bölgeleri: kullanıcının ekranda işaretlediği dörtgenler (ADR 0011 madde 2).
// Köşe sırası: sol-üst, sağ-üst, sağ-alt, sol-alt — oyuncunun bakışına göre.

import type { Point } from './observation.ts';

export type Quad = [Point, Point, Point, Point];

export const ZONE_NAMES = ['istaka', 'atik_0', 'atik_1', 'atik_2', 'atik_3', 'deste'] as const;
export type ZoneName = (typeof ZONE_NAMES)[number];
export type Zones = Partial<Record<ZoneName, Quad>>;

/** Koltuk k'nin attığı yığının bölgesi (0 ben, 1 sağ, 2 karşı, 3 sol). */
export function discardZone(seat: number): ZoneName {
  return `atik_${seat}` as ZoneName;
}

/** Işın atma ile çokgen içi testi; köşe yönünden bağımsız. */
export function inQuad(p: Point, q: Quad): boolean {
  let inside = false;
  for (let i = 0, j = q.length - 1; i < q.length; j = i++) {
    const [xi, yi] = q[i];
    const [xj, yj] = q[j];
    if (yi > p[1] !== yj > p[1] && p[0] < ((xj - xi) * (p[1] - yi)) / (yj - yi) + xi) inside = !inside;
  }
  return inside;
}

export function zoneAt(p: Point, zones: Zones): ZoneName | null {
  for (const name of ZONE_NAMES) {
    const q = zones[name];
    if (q && inQuad(p, q)) return name;
  }
  return null;
}

/**
 * Noktayı dörtgenin kendi koordinatlarına çevirir: sol-üst (0,0), sağ-üst (1,0), sol-alt (0,1).
 * Birim kareden dörtgene izdüşüm dönüşümünün (Heckbert) tersidir; perspektifi düzeltir.
 */
export function quadUV(p: Point, q: Quad): Point {
  const [[x0, y0], [x1, y1], [x2, y2], [x3, y3]] = q;
  const dx1 = x1 - x2;
  const dx2 = x3 - x2;
  const dx3 = x0 - x1 + x2 - x3;
  const dy1 = y1 - y2;
  const dy2 = y3 - y2;
  const dy3 = y0 - y1 + y2 - y3;
  let g = 0;
  let h = 0;
  if (Math.abs(dx3) > 1e-12 || Math.abs(dy3) > 1e-12) {
    const den = dx1 * dy2 - dx2 * dy1;
    g = (dx3 * dy2 - dx2 * dy3) / den;
    h = (dx1 * dy3 - dx3 * dy1) / den;
  }
  const a = x1 - x0 + g * x1;
  const b = x3 - x0 + h * x3;
  const c = x0;
  const d = y1 - y0 + g * y1;
  const e = y3 - y0 + h * y3;
  const f = y0;
  // [a b c; d e f; g h 1] matrisinin tersi (eşleniği yeter, ölçek bölmede gider).
  const A = e - f * h;
  const B = c * h - b;
  const C = b * f - c * e;
  const D = f * g - d;
  const E = a - c * g;
  const F = c * d - a * f;
  const G = d * h - e * g;
  const H = b * g - a * h;
  const I = a * e - b * d;
  const [x, y] = p;
  const w = G * x + H * y + I;
  return [(A * x + B * y + C) / w, (D * x + E * y + F) / w];
}

/** Istakadaki taşların sırası: [üst kat, alt kat], her kat soldan sağa nokta indeksleri. */
export function rackRows(points: readonly Point[], rack: Quad): [number[], number[]] {
  const uv = points.map((p) => quadUV(p, rack));
  const idx = points.map((_, i) => i);
  const byU = (i: number, j: number) => uv[i][0] - uv[j][0];
  return [idx.filter((i) => uv[i][1] < 0.5).sort(byU), idx.filter((i) => uv[i][1] >= 0.5).sort(byU)];
}
