import assert from 'node:assert/strict';
import { test } from 'node:test';

import { EV } from '../model/session.ts';
import { matchEvents, percentile } from './score.ts';

const D = (seat: number, tile: number, t: number) => ({ type: EV.DISCARD, seat, tile, t });
const R = (seat: number, tile: number, t: number) => ({ type: EV.DRAW, seat, tile, t });

test('aynı olaylar sırayla eşleşir; gecikme çıkış - gerçek zamanıdır', () => {
  const truth = [D(1, 5, 1000), R(2, -1, 2000), D(2, 7, 2000)];
  const out = [D(1, 5, 1600), R(2, -1, 2900), D(2, 7, 2900)];
  const r = matchEvents(truth, out);
  assert.equal(r.missed.length, 0);
  assert.equal(r.extra.length, 0);
  assert.deepEqual(
    r.pairs.map(([a, b]) => b.t - a.t),
    [600, 900, 900],
  );
});

test('kaçırılan ve yanlış olaylar ayrılır', () => {
  const truth = [D(1, 5, 1000), D(2, 7, 2000), D(3, 9, 3000)];
  const out = [D(1, 5, 1500), D(2, 8, 2500), D(3, 9, 3500)];
  const r = matchEvents(truth, out);
  assert.deepEqual(r.missed, [D(2, 7, 2000)]);
  assert.deepEqual(r.extra, [D(2, 8, 2500)]);
  assert.equal(r.pairs.length, 2);
});

test('olaydan önce çıkan eşleşme kabul edilmez', () => {
  const r = matchEvents([D(1, 5, 5000)], [D(1, 5, 1000)]);
  assert.equal(r.pairs.length, 0);
  assert.equal(r.missed.length, 1);
  assert.equal(r.extra.length, 1);
});

test('yüzdelik', () => {
  assert.equal(percentile([], 0.5), 0);
  assert.equal(percentile([3, 1, 2], 0.5), 2);
  assert.equal(percentile([1, 2, 3, 4, 5, 6, 7, 8, 9, 10], 0.9), 9);
});
