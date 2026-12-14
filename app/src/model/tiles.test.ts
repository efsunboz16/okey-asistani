import assert from 'node:assert/strict';
import { test } from 'node:test';

import { FAKE_OKEY, colorOf, numberOf, okeyOf, sortTiles, tileId, tileName, tileTitle } from './tiles.ts';

test('taş kodlaması motorla aynı: renk * 13 + (sayı - 1)', () => {
  assert.equal(tileId(0, 1), 0);
  assert.equal(tileId(3, 5), 3 * 13 + 4);
  assert.equal(colorOf(3 * 13 + 4), 3);
  assert.equal(numberOf(3 * 13 + 4), 5);
});

test('taş adları motorun tile_name çıktısıyla aynı', () => {
  assert.equal(tileName(0), 'sarı 1');
  assert.equal(tileName(tileId(1, 13)), 'mavi 13');
  assert.equal(tileName(tileId(2, 7)), 'siyah 7');
  assert.equal(tileName(tileId(3, 5)), 'kırmızı 5');
  assert.equal(tileName(FAKE_OKEY), 'sahte okey');
  assert.equal(tileTitle(tileId(3, 5)), 'Kırmızı 5');
  assert.equal(tileTitle(FAKE_OKEY), 'Sahte okey');
});

test('okey göstergenin bir fazlası; 13 -> 1', () => {
  assert.equal(okeyOf(tileId(3, 5)), tileId(3, 6));
  assert.equal(okeyOf(tileId(0, 13)), tileId(0, 1));
});

test('sıralama: renk, sonra sayı; sahte okey en sonda', () => {
  assert.deepEqual(sortTiles([FAKE_OKEY, tileId(1, 2), tileId(0, 9), tileId(1, 1)]), [
    tileId(0, 9),
    tileId(1, 1),
    tileId(1, 2),
    FAKE_OKEY,
  ]);
});
