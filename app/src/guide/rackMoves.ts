// Istaka düzenleme önerisi (ADR 0012 §3): fiziksel sıradan motorun dizilimine giden en az taşıma.
// Yerinde kalabilecek en uzun ortak alt dizi (LCS) dışındaki taşlar, hedefteki öncüllerinin sağına
// taşınır. Okuma motorun eliyle belirgin uyuşmuyorsa öneri verilmez: yanlış taşı oynatmamak için.

import { multisetDiff, type Seen } from '../vision/table.ts';

export interface Move {
  track: number;
  tile: number;
  /** Taşın sağına konacağı izin kimliği; null: en başa. */
  after: number | null;
}

/** Bu kadar taştan çok uyuşmazlıkta öneri yok. */
const MAX_MISMATCH = 2;

export function rackMoves(current: readonly Seen[], layout: readonly number[][], max = 3): Move[] {
  const target = layout.flat();
  const cur = current.map((s) => s.tile);
  const { added, removed } = multisetDiff(cur, target);
  if (added.length + removed.length > MAX_MISMATCH) return [];

  // LCS tablosu: L[i][j] = cur[i:] ile target[j:] arasındaki en uzun ortak alt dizi.
  const n = cur.length;
  const m = target.length;
  const L = Array.from({ length: n + 1 }, () => new Array<number>(m + 1).fill(0));
  for (let i = n - 1; i >= 0; i--) {
    for (let j = m - 1; j >= 0; j--) {
      L[i][j] = cur[i] === target[j] ? L[i + 1][j + 1] + 1 : Math.max(L[i + 1][j], L[i][j + 1]);
    }
  }
  // Hedef konum → yerinde kalan izin indeksi.
  const keptAt = new Map<number, number>();
  const usedCur = new Set<number>();
  for (let i = 0, j = 0; i < n && j < m; ) {
    if (cur[i] === target[j]) {
      keptAt.set(j, i);
      usedCur.add(i);
      i++;
      j++;
    } else if (L[i + 1][j] >= L[i][j + 1]) i++;
    else j++;
  }

  const moves: Move[] = [];
  let prevTrack: number | null = null;
  for (let j = 0; j < m; j++) {
    const kept = keptAt.get(j);
    if (kept !== undefined) {
      prevTrack = current[kept].track;
      continue;
    }
    const i = cur.findIndex((t, k) => t === target[j] && !usedCur.has(k));
    if (i < 0) continue; // ıstakada görülmeyen taş (eksik okuma)
    usedCur.add(i);
    moves.push({ track: current[i].track, tile: cur[i], after: prevTrack });
    prevTrack = current[i].track;
  }
  return moves.slice(0, max);
}
