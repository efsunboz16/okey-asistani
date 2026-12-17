import assert from 'node:assert/strict';
import { test } from 'node:test';

import type { Snapshot, Seen } from '../vision/table.ts';
import type { Quad, Zones } from '../vision/zones.ts';
import { targetsFor } from './targets.ts';

const DESTE: Quad = [
  [0.4, 0.3],
  [0.6, 0.3],
  [0.6, 0.6],
  [0.4, 0.6],
];
const ZONES: Zones = { deste: DESTE };
const NONE = new Set<number>();

function seen(track: number, tile: number, conf = 0.999): Seen {
  return { track, tile, conf, box: [track / 100, 0.8, 0.05, 0.1] };
}
/** Istaka `n` taşa doldurulur (dolgu taşı 30, izler 200+): atış 15, çekiş/alış 14 taşta vurgulanır. */
function snap(rack: Seen[], pile3: Seen[] = [], n = 15): Snapshot {
  const fill = Array.from({ length: Math.max(0, n - rack.length) }, (_, i) => seen(200 + i, 30));
  return { rack: [[...rack, ...fill], []], piles: [[], [], [], pile3], deste: [] };
}

test('at: tek kopya o izin kutusunu hedefler', () => {
  const t = targetsFor({ kind: 'at', tile: 45 }, snap([seen(1, 3), seen(2, 45)]), ZONES, NONE);
  assert.deepEqual(t, [{ kind: 'at', track: 2, box: [0.02, 0.8, 0.05, 0.1] }]);
});

test('at: iki kopyadan güveni yüksek olan', () => {
  const t = targetsFor({ kind: 'at', tile: 45 }, snap([seen(1, 45, 0.995), seen(2, 45, 0.999)]), ZONES, NONE);
  assert.equal(t.length, 1);
  assert.equal(t[0].kind === 'at' && t[0].track, 2);
});

test('at: düşük güvenli taş vurgulanmaz', () => {
  assert.deepEqual(targetsFor({ kind: 'at', tile: 45 }, snap([seen(2, 45, 0.9)]), ZONES, NONE), []);
});

test('at: sorusu bekleyen iz vurgulanmaz', () => {
  assert.deepEqual(targetsFor({ kind: 'at', tile: 45 }, snap([seen(2, 45)]), ZONES, new Set([2])), []);
});

test('at: taş ıstakada görünmüyorsa hedef yok', () => {
  assert.deepEqual(targetsFor({ kind: 'at', tile: 45 }, snap([seen(1, 3)]), ZONES, NONE), []);
});

test('bitir, at gibi atılacak taşı hedefler', () => {
  const t = targetsFor({ kind: 'bitir', tile: 45, okey: false }, snap([seen(2, 45)]), ZONES, NONE);
  assert.equal(t.length === 1 && t[0].kind, 'at');
});

test('al: sol atıktaki aynı etiketli taş; etiket farklıysa hedef yok', () => {
  const t = targetsFor({ kind: 'al', tile: 6 }, snap([], [seen(9, 6)], 14), ZONES, NONE);
  assert.deepEqual(t, [{ kind: 'al', track: 9, box: [0.09, 0.8, 0.05, 0.1] }]);
  assert.deepEqual(targetsFor({ kind: 'al', tile: 6 }, snap([], [seen(9, 7)], 14), ZONES, NONE), []);
});

test('cek: deste bölgesi; bölge yoksa hedef yok', () => {
  assert.deepEqual(targetsFor({ kind: 'cek' }, snap([], [], 14), ZONES, NONE), [{ kind: 'cek', quad: DESTE }]);
  assert.deepEqual(targetsFor({ kind: 'cek' }, snap([], [], 14), {}, NONE), []);
});

test('bekle, göster, bitti ve karar yok: hedef yok', () => {
  for (const g of [{ kind: 'bekle', seat: 1 } as const, { kind: 'goster' } as const, { kind: 'bitti' } as const, null]) {
    assert.deepEqual(targetsFor(g, snap([seen(2, 45)]), ZONES, NONE), []);
  }
});

test('atış yapılınca (ıstakada 14 taş) eski atış vurgusu ikinci kopyaya kaymaz', () => {
  // atılacak taşın iki kopyası vardı; biri atıldı, olay henüz kabul edilmedi
  assert.deepEqual(targetsFor({ kind: 'at', tile: 45 }, snap([seen(2, 45)], [], 14), ZONES, NONE), []);
});

test('çekilince ya da alınınca (ıstakada 15 taş) çek/al vurgusu söner', () => {
  assert.deepEqual(targetsFor({ kind: 'cek' }, snap([], [], 15), ZONES, NONE), []);
  assert.deepEqual(targetsFor({ kind: 'al', tile: 6 }, snap([], [seen(9, 6)], 15), ZONES, NONE), []);
});
