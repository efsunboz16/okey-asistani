import assert from 'node:assert/strict';
import { test } from 'node:test';

import { EV } from '../model/session.ts';
import { ReviewQueue } from './review.ts';
import type { Card } from './table.ts';

const ask = (tile: number, track: number): Card => ({ kind: 'dusuk_guven', text: '?', tiles: [tile], track });
const note: Card = { kind: 'beklenmeyen', text: 'x' };

test('soru yoksa olaylar hemen işlenir, bilgi kartları ayrı tutulur', () => {
  const q = new ReviewQueue();
  const ready = q.push({ events: [{ type: EV.DISCARD, seat: 1, tile: 5 }], cards: [note] });
  assert.deepEqual(ready, [{ type: EV.DISCARD, seat: 1, tile: 5 }]);
  assert.equal(q.notices.length, 1);
  assert.equal(q.questions.length, 0);
});

test('düşük güvenli taşın olayı ve sonrakiler yanıta kadar bekler', () => {
  const q = new ReviewQueue();
  const ready = q.push({
    events: [
      { type: EV.DRAW, seat: 1, tile: -1 },
      { type: EV.DISCARD, seat: 1, tile: 5 },
      { type: EV.DISCARD, seat: 2, tile: 9 },
    ],
    cards: [ask(5, 7)],
  });
  assert.deepEqual(ready, [{ type: EV.DRAW, seat: 1, tile: -1 }]);
  assert.equal(q.waiting.length, 2);
  // sonraki adımın olayları da bekler
  assert.deepEqual(q.push({ events: [{ type: EV.DISCARD, seat: 3, tile: 11 }], cards: [] }), []);
  const r = q.answer(q.questions[0].id, null);
  assert.deepEqual(r.ready, [
    { type: EV.DISCARD, seat: 1, tile: 5 },
    { type: EV.DISCARD, seat: 2, tile: 9 },
    { type: EV.DISCARD, seat: 3, tile: 11 },
  ]);
  assert.equal(r.retag, undefined);
});

test('düzeltilen taş bekleyen olaylarda değiştirilir', () => {
  const q = new ReviewQueue();
  q.push({
    events: [
      { type: EV.DISCARD, seat: 1, tile: 5 },
      { type: EV.TAKE, seat: 2, tile: 5 },
    ],
    cards: [ask(5, 7)],
  });
  const r = q.answer(q.questions[0].id, 6);
  assert.deepEqual(r.ready, [
    { type: EV.DISCARD, seat: 1, tile: 6 },
    { type: EV.TAKE, seat: 2, tile: 6 },
  ]);
  assert.deepEqual(r.retag, { old: 5, tile: 6, track: 7 });
});

test('olaya girmeyen düşük güvenli taş (ıstakada) bekletmez ama sorulur', () => {
  const q = new ReviewQueue();
  const ready = q.push({ events: [{ type: EV.DISCARD, seat: 1, tile: 5 }], cards: [ask(30, 4)] });
  assert.equal(ready.length, 1);
  assert.equal(q.questions.length, 1);
  assert.deepEqual(q.answer(q.questions[0].id, 31), { ready: [], retag: { old: 30, tile: 31, track: 4 } });
});

test('bilgi kartı kapatılır; aynı soru iki kez eklenmez', () => {
  const q = new ReviewQueue();
  q.push({ events: [], cards: [note, ask(3, 1), ask(3, 1)] });
  assert.equal(q.questions.length, 1);
  q.dismiss(0);
  assert.equal(q.notices.length, 0);
});

test('askedTracks cevaplanmamış soruların izleri', () => {
  const q = new ReviewQueue();
  q.push({ events: [], cards: [ask(5, 7), ask(9, 8)] });
  assert.deepEqual([...q.askedTracks()].sort(), [7, 8]);
  q.answer(q.questions[0].id, null);
  assert.deepEqual([...q.askedTracks()], [8]);
});

test('dropWaiting bekleyen olayları siler, soruları bırakır', () => {
  const q = new ReviewQueue();
  q.push({ events: [{ type: 3, seat: 1, tile: 5 }], cards: [ask(5, 1)] });
  assert.equal(q.waiting.length, 1);
  q.dropWaiting();
  assert.equal(q.waiting.length, 0);
  assert.deepEqual(q.answer(q.questions[0].id, null), { ready: [] });
});
