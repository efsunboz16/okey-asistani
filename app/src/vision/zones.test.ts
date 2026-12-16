import assert from 'node:assert/strict';
import { test } from 'node:test';

import { type Quad, inQuad, rackRows, zoneAt } from './zones.ts';

const square: Quad = [
  [0, 0],
  [10, 0],
  [10, 10],
  [0, 10],
];

test('nokta dörtgenin içinde ya da dışında', () => {
  assert.ok(inQuad([5, 5], square));
  assert.ok(!inQuad([11, 5], square));
  assert.ok(!inQuad([-1, -1], square));
});

test('eğik (perspektifli) dörtgen', () => {
  const trap: Quad = [
    [2, 0],
    [8, 0],
    [10, 10],
    [0, 10],
  ];
  assert.ok(inQuad([5, 1], trap));
  assert.ok(!inQuad([1, 1], trap));
  assert.ok(inQuad([1, 9], trap));
});

test('köşe sırası ters verilse de çalışır', () => {
  const rev = [...square].reverse() as unknown as Quad;
  assert.ok(inQuad([5, 5], rev));
  assert.ok(!inQuad([15, 5], rev));
});

test('nokta ilk tutan bölgeye düşer, hiçbiri tutmazsa null', () => {
  const zones = {
    istaka: square,
    atik_0: square.map(([x, y]) => [x + 20, y]) as unknown as Quad,
  };
  assert.equal(zoneAt([25, 5], zones), 'atik_0');
  assert.equal(zoneAt([5, 5], zones), 'istaka');
  assert.equal(zoneAt([50, 50], zones), null);
});

test('ıstakada sıra: üst kat soldan sağa, sonra alt kat', () => {
  // ıstaka 0..100 × 0..20; üst kat y<10, alt kat y>10
  const rack: Quad = [
    [0, 0],
    [100, 0],
    [100, 20],
    [0, 20],
  ];
  const pts: [number, number][] = [
    [50, 15], // alt 1
    [10, 5], // üst 0
    [90, 4], // üst 2
    [40, 6], // üst 1
    [5, 16], // alt 0
  ];
  assert.deepEqual(rackRows(pts, rack), [
    [1, 3, 2],
    [4, 0],
  ]);
});

test('döndürülmüş ıstakada sıra köşelere göre bulunur', () => {
  // ıstaka resimde dikey duruyor: sol-üst köşe (0,100), sağ-üst (0,0)
  const rack: Quad = [
    [0, 100],
    [0, 0],
    [20, 0],
    [20, 100],
  ];
  const pts: [number, number][] = [
    [5, 20], // üst kat, ikinci (uzun eksende 0,8)
    [5, 90], // üst kat, ilk
    [15, 50], // alt kat
  ];
  assert.deepEqual(rackRows(pts, rack), [[1, 0], [2]]);
});
