import assert from 'node:assert/strict';
import { test } from 'node:test';

import { ZONE_STEPS, addPoint, isComplete, newMarking, orderCorners, undoPoint } from './calibration.ts';

test('köşeler hangi sırayla dokunulursa dokunulsun sol-üstten saat yönüne dizilir', () => {
  const q = orderCorners([
    [0.9, 0.95],
    [0.1, 0.75],
    [0.1, 0.95],
    [0.9, 0.75],
  ]);
  assert.deepEqual(q, [
    [0.1, 0.75],
    [0.9, 0.75],
    [0.9, 0.95],
    [0.1, 0.95],
  ]);
});

test('eğik dörtgende de sıra doğru', () => {
  const q = orderCorners([
    [0.3, 0.1],
    [0.05, 0.3],
    [0.22, 0.35],
    [0.12, 0.05],
  ]);
  assert.deepEqual(q[0], [0.12, 0.05]);
  assert.deepEqual(q[2], [0.22, 0.35]);
});

test('işaretleme: dört dokunuşta bölge kaydedilir, sonraki bölgeye geçilir', () => {
  let m = newMarking();
  assert.equal(m.step, 0);
  for (const p of [
    [0.1, 0.75],
    [0.9, 0.75],
    [0.9, 0.95],
  ] as [number, number][])
    m = addPoint(m, p);
  assert.equal(m.points.length, 3);
  m = addPoint(m, [0.1, 0.95]);
  assert.equal(m.step, 1);
  assert.equal(m.points.length, 0);
  assert.ok(m.zones[ZONE_STEPS[0].zone]);
  assert.ok(!isComplete(m));
});

test('çok küçük (yanlışlıkla) dörtgen kaydedilmez', () => {
  let m = newMarking();
  for (const p of [
    [0.5, 0.5],
    [0.501, 0.5],
    [0.501, 0.501],
    [0.5, 0.501],
  ] as [number, number][])
    m = addPoint(m, p);
  assert.equal(m.step, 0);
  assert.equal(m.points.length, 0);
  assert.ok(m.error);
});

test('geri al: önce son nokta, nokta yoksa önceki bölge', () => {
  let m = newMarking();
  for (const p of [
    [0.1, 0.1],
    [0.3, 0.1],
    [0.3, 0.3],
    [0.1, 0.3],
    [0.5, 0.5],
  ] as [number, number][])
    m = addPoint(m, p);
  assert.equal(m.step, 1);
  m = undoPoint(m);
  assert.equal(m.points.length, 0);
  assert.equal(m.step, 1);
  m = undoPoint(m);
  assert.equal(m.step, 0);
  assert.equal(m.points.length, 3);
  assert.equal(m.zones[ZONE_STEPS[0].zone], undefined);
});

test('tüm bölgeler işaretlenince tamamdır', () => {
  let m = newMarking();
  for (let k = 0; k < ZONE_STEPS.length; k++)
    for (const p of [
      [0.1, 0.1],
      [0.3, 0.1],
      [0.3, 0.3],
      [0.1, 0.3],
    ] as [number, number][])
      m = addPoint(m, p);
  assert.ok(isComplete(m));
  assert.equal(Object.keys(m.zones).length, 6);
});
