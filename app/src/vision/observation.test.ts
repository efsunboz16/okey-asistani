import assert from 'node:assert/strict';
import { test } from 'node:test';

import { FAKE_OKEY, tileId } from '../model/tiles.ts';
import { centerOf, iou, tileOf } from './observation.ts';

test('görü başlıkları motor taş koduna çevrilir (renk sırası farklı)', () => {
  // görü: kirmizi 0, mavi 1, sari 2, siyah 3 — motor: sarı 0, mavi 1, siyah 2, kırmızı 3
  assert.equal(tileOf(0, 0), tileId(3, 1)); // kırmızı 1
  assert.equal(tileOf(4, 1), tileId(1, 5)); // mavi 5
  assert.equal(tileOf(12, 2), tileId(0, 13)); // sarı 13
  assert.equal(tileOf(6, 3), tileId(2, 7)); // siyah 7
});

test('sahte okeyin rengi yok sayılır', () => {
  for (const r of [0, 1, 2, 3]) assert.equal(tileOf(13, r), FAKE_OKEY);
});

test('geçersiz başlık indeksi hata verir', () => {
  assert.throws(() => tileOf(14, 0));
  assert.throws(() => tileOf(3, 4));
});

test('kutu merkezi ve IoU', () => {
  assert.deepEqual(centerOf([10, 20, 30, 40]), [25, 40]);
  assert.equal(iou([0, 0, 10, 10], [0, 0, 10, 10]), 1);
  assert.equal(iou([0, 0, 10, 10], [20, 20, 5, 5]), 0);
  assert.ok(Math.abs(iou([0, 0, 10, 10], [5, 0, 10, 10]) - 50 / 150) < 1e-9);
});
