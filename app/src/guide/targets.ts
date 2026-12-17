// Kamera üstü vurgu hedefleri (ADR 0012 §3). Yanlış taşı göstermemek, göstermekten önce gelir:
// emin olunmayan ya da sorusu bekleyen iz vurgulanmaz; o zaman yalnız bant ve ses kalır.

import type { Box } from '../vision/observation.ts';
import { ASK_CONF, type Seen, type Snapshot } from '../vision/table.ts';
import type { Quad, Zones } from '../vision/zones.ts';
import type { Guide } from './guide.ts';

export type Target = { kind: 'at' | 'al'; track: number; box: Box } | { kind: 'cek'; quad: Quad };

/** Etiketi `tile` olan, güvenilir ve sorusuz izlerden güveni en yüksek olanı. */
function best(seen: readonly Seen[], tile: number, asked: ReadonlySet<number>): Seen | null {
  let out: Seen | null = null;
  for (const x of seen) {
    if (x.tile !== tile || !x.box || x.conf < ASK_CONF || asked.has(x.track)) continue;
    if (!out || x.conf > out.conf) out = x;
  }
  return out;
}

/**
 * Hamle yapılınca (olay henüz kabul edilmemişken) eski talimatın vurgusu kalmasın: atış ıstakada
 * 15 taşken, çekiş ve alış 14 taşken gösterilir. Yoksa atılan taşın ikinci kopyası vurgulanabilirdi.
 */
const RACK_BEFORE_DISCARD = 15;
const RACK_BEFORE_DRAW = 14;

export function targetsFor(g: Guide | null, s: Snapshot, zones: Zones, asked: ReadonlySet<number>): Target[] {
  if (!g) return [];
  const n = s.rack[0].length + s.rack[1].length;
  if ((g.kind === 'at' || g.kind === 'bitir') && n !== RACK_BEFORE_DISCARD) return [];
  if ((g.kind === 'al' || g.kind === 'cek') && n !== RACK_BEFORE_DRAW) return [];
  switch (g.kind) {
    case 'at':
    case 'bitir': {
      const x = best([...s.rack[0], ...s.rack[1]], g.tile, asked);
      return x?.box ? [{ kind: 'at', track: x.track, box: x.box }] : [];
    }
    case 'al': {
      const x = best(s.piles[3], g.tile, asked);
      return x?.box ? [{ kind: 'al', track: x.track, box: x.box }] : [];
    }
    case 'cek':
      return zones.deste ? [{ kind: 'cek', quad: zones.deste }] : [];
    default:
      return [];
  }
}
