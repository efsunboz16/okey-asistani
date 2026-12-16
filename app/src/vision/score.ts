// Olay algılama değerlendirmesi: gerçek olaylarla çıkan olayları sıra korunarak eşler
// (en uzun ortak altdizi). Kaçırılan ve yanlış olay, Faz 10 kabul kriterlerinin ölçüsüdür.

export interface TimedEvent {
  type: number;
  seat: number;
  tile: number;
  /** Gerçek olayda elin kadrajdan çıktığı an; çıkan olayda üretildiği an (ms). */
  t: number;
}

export interface Match {
  pairs: [TimedEvent, TimedEvent][];
  missed: TimedEvent[];
  extra: TimedEvent[];
}

const same = (a: TimedEvent, b: TimedEvent) => a.type === b.type && a.seat === b.seat && a.tile === b.tile && b.t >= a.t;

export function matchEvents(truth: readonly TimedEvent[], out: readonly TimedEvent[]): Match {
  const n = truth.length;
  const m = out.length;
  const L = Array.from({ length: n + 1 }, () => new Int32Array(m + 1));
  for (let i = n - 1; i >= 0; i--)
    for (let j = m - 1; j >= 0; j--)
      L[i][j] = same(truth[i], out[j]) ? L[i + 1][j + 1] + 1 : Math.max(L[i + 1][j], L[i][j + 1]);
  const pairs: [TimedEvent, TimedEvent][] = [];
  const missed: TimedEvent[] = [];
  const extra: TimedEvent[] = [];
  let i = 0;
  let j = 0;
  while (i < n && j < m) {
    if (same(truth[i], out[j]) && L[i][j] === L[i + 1][j + 1] + 1) {
      pairs.push([truth[i], out[j]]);
      i++;
      j++;
    } else if (L[i + 1][j] >= L[i][j + 1]) missed.push(truth[i++]);
    else extra.push(out[j++]);
  }
  while (i < n) missed.push(truth[i++]);
  while (j < m) extra.push(out[j++]);
  return { pairs, missed, extra };
}

/** Yakın sıra yüzdeliği (p ∈ [0, 1]). */
export function percentile(xs: readonly number[], p: number): number {
  if (xs.length === 0) return 0;
  const s = [...xs].sort((a, b) => a - b);
  return s[Math.min(s.length - 1, Math.max(0, Math.ceil(p * s.length) - 1))];
}
