// Bölge kalibrasyonu: kullanıcı kamera görüntüsünde her bölgenin dört köşesine dokunur
// (ADR 0011 madde 2). Koordinatlar normalize (0..1) önizleme/analiz karesidir; ikisi aynı görüş
// alanını paylaşır (OkeyCameraView: UseCaseGroup + ViewPort).

import type { Point } from './observation.ts';
import type { Quad, ZoneName, Zones } from './zones.ts';

export const ZONE_STEPS: { zone: ZoneName; title: string; hint: string }[] = [
  { zone: 'istaka', title: 'Istakam', hint: 'Iki katın dış köşeleri' },
  { zone: 'atik_3', title: 'Solun atığı', hint: 'Soldaki oyuncunun attığı yer (sen alırsın)' },
  { zone: 'atik_0', title: 'Benim atığım', hint: 'Senin attığın yer (sağdaki alır)' },
  { zone: 'atik_1', title: 'Sağın atığı', hint: 'Sağdaki oyuncunun attığı yer' },
  { zone: 'atik_2', title: 'Karşının atığı', hint: 'Karşıdaki oyuncunun attığı yer' },
  { zone: 'deste', title: 'Deste ve gösterge', hint: 'Ortadaki deste ve açık gösterge' },
];

/** Normalize alanın bundan küçüğü yanlışlıkla dokunuş sayılır. */
const MIN_AREA = 0.0004;

export interface Marking {
  step: number;
  points: Point[];
  zones: Zones;
  error?: string;
}

export function newMarking(zones: Zones = {}): Marking {
  return { step: 0, points: [], zones: { ...zones } };
}

/** Köşeleri merkez etrafında açıya göre dizer, sol-üstten (x+y en küçük) başlatır. */
export function orderCorners(pts: readonly Point[]): Quad {
  const cx = pts.reduce((a, p) => a + p[0], 0) / pts.length;
  const cy = pts.reduce((a, p) => a + p[1], 0) / pts.length;
  const byAngle = [...pts].sort((a, b) => Math.atan2(a[1] - cy, a[0] - cx) - Math.atan2(b[1] - cy, b[0] - cx));
  let start = 0;
  byAngle.forEach((p, i) => {
    if (p[0] + p[1] < byAngle[start][0] + byAngle[start][1]) start = i;
  });
  return [0, 1, 2, 3].map((k) => byAngle[(start + k) % 4]) as Quad;
}

function area(q: Quad): number {
  let s = 0;
  for (let i = 0; i < 4; i++) {
    const [x1, y1] = q[i];
    const [x2, y2] = q[(i + 1) % 4];
    s += x1 * y2 - x2 * y1;
  }
  return Math.abs(s) / 2;
}

export function addPoint(m: Marking, p: Point): Marking {
  if (isComplete(m)) return m;
  const points = [...m.points, p];
  if (points.length < 4) return { ...m, points, error: undefined };
  const q = orderCorners(points);
  if (area(q) < MIN_AREA) return { ...m, points: [], error: 'Bölge çok küçük; köşelere yeniden dokun' };
  const zone = ZONE_STEPS[m.step].zone;
  return { step: m.step + 1, points: [], zones: { ...m.zones, [zone]: q }, error: undefined };
}

export function undoPoint(m: Marking): Marking {
  if (m.points.length > 0) return { ...m, points: m.points.slice(0, -1), error: undefined };
  if (m.step === 0) return m;
  const prev = ZONE_STEPS[m.step - 1].zone;
  const q = m.zones[prev];
  const zones = { ...m.zones };
  delete zones[prev];
  return { step: m.step - 1, points: q ? q.slice(0, 3) : [], zones, error: undefined };
}

export function isComplete(m: Marking): boolean {
  return m.step >= ZONE_STEPS.length;
}
