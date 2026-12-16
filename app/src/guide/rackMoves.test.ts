import assert from 'node:assert/strict';
import { test } from 'node:test';

import type { Seen } from '../vision/table.ts';
import { type Move, rackMoves } from './rackMoves.ts';

function rack(tiles: number[]): Seen[] {
  return tiles.map((tile, i) => ({ track: i + 1, tile, conf: 1 }));
}
/** Taşımaları sırayla uygular: iz çıkarılır, `after` izinin sağına (null: başa) konur. */
function applyMoves(cur: Seen[], moves: Move[]): number[] {
  const seq = [...cur];
  for (const m of moves) {
    const i = seq.findIndex((s) => s.track === m.track);
    const [x] = seq.splice(i, 1);
    const at = m.after === null ? 0 : seq.findIndex((s) => s.track === m.after) + 1;
    seq.splice(at, 0, x);
  }
  return seq.map((s) => s.tile);
}

test('zaten diziliyse taşıma yok', () => {
  assert.deepEqual(rackMoves(rack([1, 2, 3, 4]), [[1, 2, 3], [4]]), []);
});

test('tek yanlış yer tek taşımayla düzelir', () => {
  const cur = rack([1, 2, 4, 3]);
  const moves = rackMoves(cur, [[1, 2, 3], [4]]);
  assert.equal(moves.length, 1);
  assert.deepEqual(applyMoves(cur, moves), [1, 2, 3, 4]);
});

test('en çok max taşıma; hepsi uygulanınca hedef dizilim', () => {
  const cur = rack([9, 7, 5, 3, 1, 2, 4, 6, 8]);
  const layout = [[1, 2, 3], [4, 5, 6], [7, 8, 9]];
  assert.equal(rackMoves(cur, layout).length, 3);
  const all = rackMoves(cur, layout, 20);
  assert.deepEqual(applyMoves(cur, all), [1, 2, 3, 4, 5, 6, 7, 8, 9]);
});

test('ilk taşımalar ilk bloğu tamamlar', () => {
  const cur = rack([9, 7, 5, 3, 1, 2, 4, 6, 8]);
  const first = rackMoves(cur, [[1, 2, 3], [4, 5, 6], [7, 8, 9]], 1);
  assert.ok([1, 2, 3].includes(first[0].tile));
});

test('aynı taşın iki kopyası', () => {
  const cur = rack([7, 1, 7]);
  assert.deepEqual(applyMoves(cur, rackMoves(cur, [[1, 7, 7]], 20)), [1, 7, 7]);
});

test('ikiden çok taş uyuşmuyorsa öneri yok', () => {
  assert.deepEqual(rackMoves(rack([1, 2, 3]), [[1, 2, 3, 4, 5, 6]]), []);
});

test('eksik okunan bir taş: kalanlar için taşıma', () => {
  const cur = rack([3, 1, 2]);
  const moves = rackMoves(cur, [[1, 2, 3, 4]], 20);
  assert.deepEqual(applyMoves(cur, moves), [1, 2, 3]);
});
