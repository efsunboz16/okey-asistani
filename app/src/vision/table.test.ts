import assert from 'node:assert/strict';
import { test } from 'node:test';

import { EV } from '../model/session.ts';
import { tileId } from '../model/tiles.ts';
import {
  ASK_CONF,
  STABLE_MS,
  type Seen,
  type Snapshot,
  Stabilizer,
  TableGame,
  keyOf,
  setupFrom,
} from './table.ts';

let nextTrack = 1;
function seen(tile: number, conf = 1): Seen {
  return { track: nextTrack++, tile, conf };
}
function snap(rack: number[], piles: number[][] = [[], [], [], []], deste: number[] = []): Snapshot {
  return {
    rack: [rack.slice(0, 8).map((t) => seen(t)), rack.slice(8).map((t) => seen(t))],
    piles: piles.map((p) => p.map((t) => seen(t))) as Snapshot['piles'],
    deste: deste.map((t) => seen(t)),
  };
}

const HAND15 = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14];
const HAND14 = HAND15.slice(0, 14);
const A = tileId(3, 9);
const B = tileId(2, 4);
const C = tileId(1, 11);

// ---------------------------------------------------------------- Stabilizer

test('durum STABLE_MS boyunca değişmezse kabul edilir', () => {
  const st = new Stabilizer();
  assert.equal(st.push(0, false, 'x'), false);
  assert.equal(st.push(STABLE_MS - 1, false, 'x'), false);
  assert.equal(st.push(STABLE_MS, false, 'x'), true);
  assert.equal(st.push(STABLE_MS + 100, false, 'x'), false); // bir kez
});

test('kadrajda el varken durum kabul edilmez, el çıkınca süre yeniden başlar', () => {
  const st = new Stabilizer();
  st.push(0, false, 'x');
  assert.equal(st.push(500, true, 'x'), false);
  assert.equal(st.push(700, false, 'x'), false);
  assert.equal(st.push(700 + STABLE_MS, false, 'x'), true);
});

test('kısa süreli gürültüden sonra aynı kabul edilmiş duruma dönmek yeni kabul değildir', () => {
  const st = new Stabilizer();
  st.push(0, false, 'x');
  st.push(STABLE_MS, false, 'x');
  st.push(STABLE_MS + 100, false, 'y');
  assert.equal(st.push(STABLE_MS + 200, false, 'x'), false);
  assert.equal(st.push(3 * STABLE_MS, false, 'x'), false);
});

test('anahtar ıstaka sırasından bağımsızdır, desteyi saymaz', () => {
  const a = snap([1, 2, 3], [[A], [], [], []], [B]);
  const b = snap([3, 1, 2], [[A], [], [], []], []);
  assert.equal(keyOf(a), keyOf(b));
  assert.notEqual(keyOf(a), keyOf(snap([1, 2, 4], [[A], [], [], []])));
});

// ---------------------------------------------------------------- kurulum

test('kurulum: gösterge desteden, el ıstakadan okunur', () => {
  const s = snap(HAND14, undefined, [A]);
  s.deste.push(seen(B, 0.5));
  const r = setupFrom(s);
  assert.equal(r.gosterge, A);
  assert.deepEqual([...r.hand].sort((x, y) => x - y), HAND14);
  assert.deepEqual(r.unsure, []);
});

test('kurulumda emin olunmayan taşlar sorulmak üzere işaretlenir', () => {
  const s = snap(HAND14.slice(0, 13), undefined, [A]);
  s.rack[1].push(seen(40, ASK_CONF - 0.1));
  s.deste[0].conf = ASK_CONF - 0.2;
  const r = setupFrom(s);
  assert.deepEqual(r.unsure, [40]);
  assert.equal(r.gostergeUnsure, true);
});

// ---------------------------------------------------------------- olaylar

test('ben başlarım: ıstakadan atık_0a taş → DISCARD(ben)', () => {
  const g = new TableGame(0, HAND15);
  const r = g.step(snap(HAND15.filter((t) => t !== 5), [[5], [], [], []]));
  assert.deepEqual(r.events, [{ type: EV.DISCARD, seat: 0, tile: 5 }]);
  assert.deepEqual(r.cards, []);
  assert.equal(g.turn, 1);
  assert.equal(g.phase, 'draw');
});

test('sağ desteden çekip atar → DRAW(sağ, bilinmiyor) + DISCARD(sağ)', () => {
  const g = new TableGame(0, HAND15);
  g.step(snap(HAND14, [[14], [], [], []]));
  const r = g.step(snap(HAND14, [[14], [A], [], []]));
  assert.deepEqual(r.events, [
    { type: EV.DRAW, seat: 1, tile: -1 },
    { type: EV.DISCARD, seat: 1, tile: A },
  ]);
  assert.deepEqual(r.cards, []);
  assert.equal(g.turn, 2);
});

test('başlayan oyuncu çekmeden atar', () => {
  const g = new TableGame(2, HAND14);
  const r = g.step(snap(HAND14, [[], [], [A], []]));
  assert.deepEqual(r.events, [{ type: EV.DISCARD, seat: 2, tile: A }]);
});

test('karşı sağın atığını alır; aynı adımda kendi atar', () => {
  const g = new TableGame(1, HAND14);
  g.step(snap(HAND14, [[], [A], [], []]));
  const r = g.step(snap(HAND14, [[], [], [B], []]));
  assert.deepEqual(r.events, [
    { type: EV.TAKE, seat: 2, tile: A },
    { type: EV.DISCARD, seat: 2, tile: B },
  ]);
  assert.equal(g.turn, 3);
});

test('alma ve atma ayrı adımlarda da gelebilir', () => {
  const g = new TableGame(1, HAND14);
  g.step(snap(HAND14, [[], [A], [], []]));
  assert.deepEqual(g.step(snap(HAND14, [[], [], [], []])).events, [{ type: EV.TAKE, seat: 2, tile: A }]);
  assert.equal(g.phase, 'discard');
  assert.deepEqual(g.step(snap(HAND14, [[], [], [B], []])).events, [{ type: EV.DISCARD, seat: 2, tile: B }]);
});

test('alınan taşın altındaki taş görünür: yine TAKE', () => {
  const g = new TableGame(1, HAND14);
  g.step(snap(HAND14, [[], [A], [], []])); // sağ atar A
  g.step(snap(HAND14, [[], [A], [C], []])); // karşı çeker, C atar
  g.step(snap(HAND14, [[], [A], [C], [B]])); // sol çeker, B atar
  g.step(snap([...HAND14, 20], [[], [A], [C], [B]])); // ben çekerim
  g.step(snap(HAND14, [[20], [A], [C], [B]])); // ben 20 atarım
  g.step(snap(HAND14, [[20], [B], [C], [B]])); // sağ çeker, B atar (A'nın üstüne)
  const r = g.step(snap(HAND14, [[20], [A], [C], [B]])); // karşı B'yi alır, A görünür
  assert.deepEqual(r.events, [{ type: EV.TAKE, seat: 2, tile: B }]);
});

test('ben soldan alırım: atık_3 boşalır, ıstakaya o taş gelir', () => {
  const g = new TableGame(3, HAND14);
  g.step(snap(HAND14, [[], [], [], [A]]));
  const r = g.step(snap([...HAND14, A], [[], [], [], []]));
  assert.deepEqual(r.events, [{ type: EV.TAKE, seat: 0, tile: A }]);
  assert.equal(g.phase, 'discard');
});

test('ben desteden çekerim: ıstakaya yeni taş, sol atık aynı', () => {
  const g = new TableGame(3, HAND14);
  g.step(snap(HAND14, [[], [], [], [A]]));
  const r = g.step(snap([...HAND14, B], [[], [], [], [A]]));
  assert.deepEqual(r.events, [{ type: EV.DRAW, seat: 0, tile: B }]);
});

test('ıstakada yanlış okunmuş bir taş, çekişimi tanımayı engellemez', () => {
  const misread = [...HAND14.slice(1), 40]; // 0 sürekli 40 okunuyor
  const g = new TableGame(3, HAND14);
  g.step(snap(misread, [[], [], [], [A]]));
  const r = g.step(snap([...misread, B], [[], [], [], [A]]));
  assert.deepEqual(r.events, [{ type: EV.DRAW, seat: 0, tile: B }]);
});

test('çekişim görülmeden atışım görülürse çekiş çıkarılır', () => {
  const g = new TableGame(3, HAND14);
  g.step(snap(HAND14, [[], [], [], [A]]));
  const r = g.step(snap([...HAND14.filter((t) => t !== 2), B], [[2], [], [], [A]]));
  assert.deepEqual(r.events, [
    { type: EV.DRAW, seat: 0, tile: B },
    { type: EV.DISCARD, seat: 0, tile: 2 },
  ]);
  assert.deepEqual(r.cards, []);
});

test('benim atışımı sağ hemen aldıysa atış ve alış çıkarılır', () => {
  const g = new TableGame(0, HAND15);
  const r = g.step(snap(HAND15.filter((t) => t !== 5), [[], [A], [], []]));
  assert.deepEqual(r.events, [
    { type: EV.DISCARD, seat: 0, tile: 5 },
    { type: EV.TAKE, seat: 1, tile: 5 },
    { type: EV.DISCARD, seat: 1, tile: A },
  ]);
  assert.deepEqual(r.cards, []);
});

test('solun atışını hemen aldıysam atış ve alış çıkarılır', () => {
  const g = new TableGame(3, HAND14);
  const r = g.step(snap([...HAND14, A]));
  assert.deepEqual(r.events, [
    { type: EV.DISCARD, seat: 3, tile: A },
    { type: EV.TAKE, seat: 0, tile: A },
  ]);
  assert.deepEqual(r.cards, []);
});

test('hiç görülmeden alınan atış: kart çıkar, durum ilerler', () => {
  const g = new TableGame(1, HAND14);
  const r = g.step(snap(HAND14, [[], [], [B], []]));
  assert.deepEqual(r.events, [{ type: EV.DISCARD, seat: 2, tile: B }]);
  assert.ok(r.cards.some((c) => c.kind === 'beklenmeyen'));
  assert.equal(g.turn, 3);
  assert.deepEqual(g.piles[1], []);
});

test('ıstakayı yeniden dizmek olay değildir', () => {
  const g = new TableGame(1, HAND14);
  const r = g.step(snap([...HAND14].reverse()));
  assert.deepEqual(r.events, []);
  assert.deepEqual(r.cards, []);
});

test('sırası olmayan oyuncunun atığı değişirse olay yok, doğrulama kartı var', () => {
  const g = new TableGame(1, HAND14);
  const r = g.step(snap(HAND14, [[], [], [], [A]]));
  assert.deepEqual(r.events, []);
  assert.equal(r.cards.length, 1);
  assert.equal(r.cards[0].kind, 'beklenmeyen');
});

test('başkasının sırasında ıstaka değişirse kart', () => {
  const g = new TableGame(1, HAND14);
  const r = g.step(snap([...HAND14.slice(1), 30]));
  assert.ok(r.cards.some((c) => c.kind === 'beklenmeyen'));
});

test('ben attım ama taş ıstakadan eksilmedi → kart', () => {
  const g = new TableGame(0, HAND15);
  const r = g.step(snap(HAND15, [[A], [], [], []]));
  assert.deepEqual(r.events, [{ type: EV.DISCARD, seat: 0, tile: A }]);
  assert.ok(r.cards.some((c) => c.kind === 'beklenmeyen'));
});

// ---------------------------------------------------------------- tutarlılık

test('bir taş tipinden ikiden fazla görünürse kart', () => {
  const g = new TableGame(1, HAND14);
  const r = g.step(snap(HAND14, [[], [3], [], []]));
  // 3 ıstakada bir kez + atıkta bir kez = 2: sorun yok
  assert.ok(!r.cards.some((c) => c.kind === 'fazla_tas'));
  const g2 = new TableGame(1, [...HAND14.slice(0, 13), 3]);
  const r2 = g2.step(snap([...HAND14.slice(0, 13), 3], [[], [3], [], []]));
  assert.ok(r2.cards.some((c) => c.kind === 'fazla_tas' && c.tiles?.[0] === 3));
});

test('ıstaka taş sayısı beklenenden farklıysa kart', () => {
  const g = new TableGame(1, HAND14);
  const r = g.step(snap(HAND14, [[], [A], [], []]));
  assert.ok(!r.cards.some((c) => c.kind === 'istaka_sayisi'));
  const r2 = g.step(snap(HAND14.slice(1), [[], [A], [], []]));
  assert.ok(r2.cards.some((c) => c.kind === 'istaka_sayisi'));
});

test('düşük güvenli taş bir kez sorulur', () => {
  const low = seen(A, ASK_CONF - 0.05);
  const s = snap(HAND14);
  s.piles[1].push(low);
  const g = new TableGame(1, HAND14);
  const r = g.step(s);
  assert.deepEqual(r.events.at(-1), { type: EV.DISCARD, seat: 1, tile: A });
  const ask = r.cards.filter((c) => c.kind === 'dusuk_guven');
  assert.equal(ask.length, 1);
  assert.equal(ask[0].track, low.track);
  const s2 = snap([...HAND14].reverse());
  s2.piles[1].push(low);
  assert.equal(g.step(s2).cards.filter((c) => c.kind === 'dusuk_guven').length, 0);
});

test('elle girilen olay durumu ilerletir', () => {
  const g = new TableGame(1, HAND14);
  g.apply({ type: EV.DISCARD, seat: 1, tile: A });
  assert.equal(g.turn, 2);
  assert.equal(g.phase, 'draw');
  assert.deepEqual(g.piles[1], [A]);
  // görüntü de bunu gösterirse yeni olay ya da kart üretilmez
  assert.deepEqual(g.step(snap(HAND14, [[], [A], [], []])), { events: [], cards: [] });
  g.apply({ type: EV.DRAW, seat: 2, tile: -1 });
  assert.equal(g.phase, 'discard');
});

test('oturum olaylarından yeniden kurulur (geri alma, uygulama yeniden açılışı)', () => {
  const g = TableGame.fromEvents(3, HAND14, [
    { type: EV.DISCARD, seat: 3, tile: A },
    { type: EV.TAKE, seat: 0, tile: A },
    { type: EV.DISCARD, seat: 0, tile: 2 },
    { type: EV.DRAW, seat: 1, tile: -1 },
  ]);
  assert.equal(g.turn, 1);
  assert.equal(g.phase, 'discard');
  assert.deepEqual(g.piles, [[2], [], [], []]);
  assert.deepEqual(sortedOf(g.rack), sortedOf([...HAND14.filter((t) => t !== 2), A]));
  // görüntü bu durumu gösteriyorsa olay ve kart yok
  assert.deepEqual(g.step(snap([...HAND14.filter((t) => t !== 2), A], [[2], [], [], []])), { events: [], cards: [] });
});

test('düzeltilen taş bilinen durumda değiştirilir', () => {
  const g = TableGame.fromEvents(1, HAND14, [{ type: EV.DISCARD, seat: 1, tile: A }]);
  g.retag(A, B);
  assert.deepEqual(g.piles[1], [B]);
  g.retag(3, C);
  assert.ok(g.rack.includes(C) && !g.rack.includes(3));
});

function sortedOf(xs: number[]) {
  return [...xs].sort((a, b) => a - b);
}

test('başkasının çekişi görünmez: çekip atar, ben hemen alırım → hepsi çıkarılır', () => {
  const Z = tileId(0, 12);
  const g = TableGame.fromEvents(3, HAND14, [
    { type: EV.DISCARD, seat: 3, tile: A },
    { type: EV.TAKE, seat: 0, tile: A },
    { type: EV.DISCARD, seat: 0, tile: 2 },
    { type: EV.DRAW, seat: 1, tile: -1 },
    { type: EV.DISCARD, seat: 1, tile: B },
    { type: EV.DRAW, seat: 2, tile: -1 },
    { type: EV.DISCARD, seat: 2, tile: C },
  ]);
  const rack = [...HAND14.filter((t) => t !== 2), A];
  assert.equal(g.turn, 3);
  assert.equal(g.phase, 'draw');
  const r = g.step(snap([...rack, Z], [[2], [B], [C], []]));
  assert.deepEqual(r.events, [
    { type: EV.DRAW, seat: 3, tile: -1 },
    { type: EV.DISCARD, seat: 3, tile: Z },
    { type: EV.TAKE, seat: 0, tile: Z },
  ]);
  assert.deepEqual(r.cards, []);
});

test('hemen alınan atışın taşı, kararsız karelerde görüldüyse ipucundan alınır', () => {
  const g = new TableGame(1, HAND14);
  const r = g.step(snap(HAND14, [[], [], [B], []]), [null, A, null, null]);
  assert.deepEqual(r.events, [
    { type: EV.DISCARD, seat: 1, tile: A },
    { type: EV.TAKE, seat: 2, tile: A },
    { type: EV.DISCARD, seat: 2, tile: B },
  ]);
  assert.deepEqual(r.cards, []);
});
