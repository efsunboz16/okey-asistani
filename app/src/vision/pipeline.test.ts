import assert from 'node:assert/strict';
import { test } from 'node:test';

import { EV } from '../model/session.ts';
import { tileId } from '../model/tiles.ts';
import type { Det, Observation } from './observation.ts';
import { VisionPipeline } from './pipeline.ts';
import { STABLE_MS } from './table.ts';
import type { Quad, Zones } from './zones.ts';

// 640×480 kare; bölgeler normalize (0..1) koordinatta.
const rect = (x0: number, y0: number, x1: number, y1: number): Quad => [
  [x0, y0],
  [x1, y0],
  [x1, y1],
  [x0, y1],
];
const ZONES: Zones = {
  istaka: rect(0.05, 0.75, 0.95, 0.98),
  atik_0: rect(0.75, 0.5, 0.95, 0.7),
  atik_1: rect(0.75, 0.05, 0.95, 0.3),
  atik_2: rect(0.05, 0.05, 0.25, 0.3),
  atik_3: rect(0.05, 0.5, 0.25, 0.7),
  deste: rect(0.4, 0.35, 0.6, 0.6),
};

// görü kodlaması: s = sayı-1, r: kirmizi 0, mavi 1, sari 2, siyah 3
function tileDet(px: number, py: number, s: number, r: number, c = 0.999): Det {
  return { b: [px - 10, py - 15, 20, 30], s, r, c };
}
/** Istakada 14 taş: üst kat 8, alt kat 6; hepsi sarı (r=2) 1..14 değil, 1..13 + kırmızı 1. */
function rackDets(): Det[] {
  const out: Det[] = [];
  for (let i = 0; i < 14; i++) {
    const row = i < 8 ? 0 : 1;
    const col = i < 8 ? i : i - 8;
    const s = i < 13 ? i : 0;
    const r = i < 13 ? 2 : 0;
    out.push(tileDet(60 + col * 30, 380 + row * 40, s, r));
  }
  return out;
}
const SARI = (n: number) => tileId(0, n);

function frames(p: VisionPipeline, from: number, to: number, tiles: Det[], el = false) {
  const out = [];
  for (let t = from; t <= to; t += 150) {
    const o: Observation = { t, w: 640, h: 480, el, tiles };
    out.push({ t, ...p.push(o) });
  }
  return out;
}

test('görüntü bölgelere ve ıstaka sırasına ayrılır', () => {
  const p = new VisionPipeline(ZONES);
  const gosterge = tileDet(320, 230, 6, 1); // mavi 7
  const atik = tileDet(540, 290, 2, 3); // sol değil, benim atığım: siyah 3
  frames(p, 0, 300, [...rackDets(), gosterge, atik]);
  const s = p.snapshot();
  assert.equal(s.rack[0].length, 8);
  assert.equal(s.rack[1].length, 6);
  assert.deepEqual(
    s.rack[0].map((x) => x.tile),
    [1, 2, 3, 4, 5, 6, 7, 8].map(SARI),
  );
  assert.deepEqual(
    s.piles[0].map((x) => x.tile),
    [tileId(2, 3)],
  );
  assert.deepEqual(
    s.deste.map((x) => x.tile),
    [tileId(1, 7)],
  );
});

test('kurulumdan sonra atık olayı, el çıktıktan STABLE_MS sonra gelir', () => {
  const p = new VisionPipeline(ZONES);
  const base = rackDets();
  frames(p, 0, 1500, base);
  p.start(1);
  frames(p, 1650, 2400, base, true); // sağın eli kadrajda
  const atik = tileDet(540, 100, 8, 1); // mavi 9 sağın atığında
  const after = frames(p, 2550, 4500, [...base, atik]);
  const withEvents = after.filter((f) => f.events.length > 0);
  assert.equal(withEvents.length, 1);
  assert.deepEqual(withEvents[0].events, [{ type: EV.DISCARD, seat: 1, tile: tileId(1, 9) }]);
  // iz 2 karede onaylanır (2700), ardından STABLE_MS
  assert.ok(withEvents[0].t >= 2700 + STABLE_MS && withEvents[0].t <= 2700 + STABLE_MS + 150);
  assert.deepEqual(withEvents[0].cards, []);
});

test('başlamadan olay üretilmez', () => {
  const p = new VisionPipeline(ZONES);
  const out = frames(p, 0, 2000, [...rackDets(), tileDet(540, 100, 8, 1)]);
  assert.ok(out.every((f) => f.events.length === 0));
});

test('bölge dışındaki taşlar yok sayılır', () => {
  const p = new VisionPipeline(ZONES);
  frames(p, 0, 300, [tileDet(320, 50, 0, 0)]); // masanın ortasında üstte, bölgesiz
  const s = p.snapshot();
  assert.equal(s.rack[0].length + s.rack[1].length + s.piles.flat().length + s.deste.length, 0);
});

test('hemen alınan atış: kararsız karelerde görülen taş olaya yazılır', () => {
  const p = new VisionPipeline(ZONES);
  const base = rackDets();
  frames(p, 0, 1500, base);
  p.start(1);
  const sagAtik = tileDet(540, 100, 8, 1); // mavi 9, sağın atığında yalnız 3 kare
  frames(p, 1650, 1950, base, true);
  frames(p, 2100, 2400, [...base, sagAtik]);
  frames(p, 2550, 3000, base, true); // karşı hemen alır
  const karsiAtik = tileDet(60, 100, 2, 3); // siyah 3, karşının atığında
  const out = frames(p, 3150, 5000, [...base, karsiAtik]).flatMap((f) => f.events);
  assert.deepEqual(out, [
    { type: EV.DISCARD, seat: 1, tile: tileId(1, 9) },
    { type: EV.TAKE, seat: 2, tile: tileId(1, 9) },
    { type: EV.DISCARD, seat: 2, tile: tileId(2, 3) },
  ]);
});

test('snapshot kutuyu normalize verir', () => {
  const p = new VisionPipeline(ZONES);
  const d: Det = { b: [64, 240, 32, 48], s: 4, r: 1, c: 0.999 };
  p.push({ t: 0, w: 640, h: 480, el: false, tiles: [d] });
  p.push({ t: 100, w: 640, h: 480, el: false, tiles: [d] });
  const box = p.snapshot().piles[3][0].box;
  assert.ok(box);
  [0.1, 0.5, 0.05, 0.1].forEach((v, i) => assert.ok(Math.abs(box[i] - v) < 1e-9));
});
