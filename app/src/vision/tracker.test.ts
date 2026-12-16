import assert from 'node:assert/strict';
import { test } from 'node:test';

import { tileId } from '../model/tiles.ts';
import type { Box, Det, Observation } from './observation.ts';
import { MAX_MISSES, MIN_HITS, REPLACE_HITS, Tracker } from './tracker.ts';

// görü: sayı indeksi 4 = "5", renk 1 = mavi → motor mavi 5
const MAVI5 = tileId(1, 5);
const MAVI6 = tileId(1, 6);

function det(b: Box, s = 4, r = 1, c = 0.999): Det {
  return { b, s, r, c };
}
function obs(t: number, tiles: Det[]): Observation {
  return { t, w: 640, h: 480, el: false, tiles };
}

test('iz, MIN_HITS kare görülünce onaylanır', () => {
  const tr = new Tracker();
  for (let i = 0; i < MIN_HITS - 1; i++) tr.update(obs(i * 100, [det([10, 10, 20, 30])]));
  assert.equal(tr.confirmed().length, 0);
  tr.update(obs(1000, [det([10, 10, 20, 30])]));
  assert.equal(tr.confirmed().length, 1);
});

test('az kayan kutu aynı izde kalır', () => {
  const tr = new Tracker();
  tr.update(obs(0, [det([10, 10, 20, 30])]));
  tr.update(obs(100, [det([12, 11, 20, 30])]));
  tr.update(obs(200, [det([14, 12, 20, 30])]));
  assert.equal(tr.tracks.length, 1);
  assert.deepEqual(tr.tracks[0].box, [14, 12, 20, 30]);
});

test('örtüşmeyen kutular ayrı iz olur', () => {
  const tr = new Tracker();
  tr.update(obs(0, [det([10, 10, 20, 30]), det([100, 10, 20, 30])]));
  tr.update(obs(100, [det([100, 10, 20, 30]), det([10, 10, 20, 30])]));
  assert.equal(tr.tracks.length, 2);
  assert.notEqual(tr.tracks[0].id, tr.tracks[1].id);
});

test('tek karelik yanlış okuma etiketi değiştirmez', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  tr.update(obs(0, [det(b)]));
  tr.update(obs(100, [det(b)]));
  tr.update(obs(200, [det(b, 5, 1, 0.9999)])); // bir kez "mavi 6"
  tr.update(obs(300, [det(b)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI5);
});

test('aynı yere başka taş konursa iz birkaç karede yeni taşa geçer', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 20; i++) tr.update(obs(i * 100, [det(b)]));
  tr.update(obs(2900, [])); // taşı koyan el onu örter
  for (let i = 0; i < REPLACE_HITS - 1; i++) tr.update(obs(3000 + i * 100, [det(b, 5, 1)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI5);
  tr.update(obs(4000, [det(b, 5, 1)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI6);
});

test('el görülmeden üst üste yanlış okumalar izi sıfırlamaz', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 30; i++) tr.update(obs(i * 100, [det(b)]));
  for (let i = 0; i < REPLACE_HITS + 2; i++) tr.update(obs(3000 + i * 100, [det(b, 5, 1)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI5);
});

test('kadrajın başka yerindeki el, taşı değiştiremez', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 20; i++) tr.update(obs(i * 100, [det(b)]));
  tr.update({ ...obs(2900, [det(b)]), el: true, hands: [[300, 300, 80, 80]] });
  for (let i = 0; i < REPLACE_HITS + 1; i++) tr.update(obs(3000 + i * 100, [det(b, 5, 1)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI5);
});

test('ardışık olmayan yanlış okumalar izi sıfırlamaz', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 6; i++) tr.update(obs(i * 100, [det(b)]));
  for (let i = 0; i < 6; i++) tr.update(obs(1000 + i * 100, [i % 2 ? det(b) : det(b, 5, 1)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI5);
});

test('düşük güvenli farklı okumalar izi sıfırlamaz', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 6; i++) tr.update(obs(i * 100, [det(b)]));
  for (let i = 0; i < 5; i++) tr.update(obs(1000 + i * 100, [det(b, 5, 1, 0.6)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI5);
});

test('oylar eşitse güveni yüksek olan kazanır', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  tr.update(obs(0, [det(b, 4, 1, 0.6)]));
  tr.update(obs(100, [det(b, 5, 1, 0.95)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI6);
});

test('izin güveni kazanan etiketin ortalama güvenidir', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  tr.update(obs(0, [det(b, 4, 1, 0.98)]));
  tr.update(obs(100, [det(b, 4, 1, 0.96)]));
  assert.ok(Math.abs(tr.conf(tr.tracks[0]) - 0.97) < 1e-9);
});

test('MAX_MISSES kareden uzun görünmeyen iz silinir', () => {
  const tr = new Tracker();
  tr.update(obs(0, [det([10, 10, 20, 30])]));
  for (let i = 1; i <= MAX_MISSES; i++) tr.update(obs(i * 100, []));
  assert.equal(tr.tracks.length, 1);
  tr.update(obs(1000, []));
  assert.equal(tr.tracks.length, 0);
});

test('kullanıcı düzeltmesi oyların önüne geçer ve güveni 1 yapar', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  tr.update(obs(0, [det(b, 4, 1, 0.7)]));
  tr.correct(tr.tracks[0].id, MAVI6);
  tr.update(obs(100, [det(b, 4, 1, 0.7)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI6);
  assert.equal(tr.conf(tr.tracks[0]), 1);
});

test('düzeltilen taşı sınıflandırıcı eski etiketle okumaya devam ederse düzeltme kalır', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 4; i++) tr.update(obs(i * 100, [det(b)]));
  tr.correct(tr.tracks[0].id, MAVI6);
  for (let i = 0; i < REPLACE_HITS + 2; i++) tr.update(obs(1000 + i * 100, [det(b)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI6);
});

test('el tespit edilmese de iz kısa süre örtüldüyse taş değişimi kabul edilir', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 20; i++) tr.update(obs(i * 100, [det(b)]));
  tr.update(obs(2900, [])); // el örttü ama el sınıfı kaçtı
  for (let i = 0; i < REPLACE_HITS; i++) tr.update(obs(3000 + i * 100, [det(b, 5, 1)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI6);
});


test('taşın üstüne gelen el (kutusu), örtme olmasa da değişime izin verir', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 20; i++) tr.update(obs(i * 100, [det(b)]));
  tr.update({ ...obs(2900, [det(b)]), el: true, hands: [[25, 30, 80, 80]] });
  for (let i = 0; i < REPLACE_HITS; i++) tr.update(obs(3000 + i * 100, [det(b, 5, 1)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI6);
});

test('el kutusu olmayan eski gözlemde kadrajdaki el yeterli sayılır', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 20; i++) tr.update(obs(i * 100, [det(b)]));
  tr.update({ ...obs(2900, [det(b)]), el: true });
  for (let i = 0; i < REPLACE_HITS; i++) tr.update(obs(3000 + i * 100, [det(b, 5, 1)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI6);
});

test('tekrarlanan gözlem (dedektör çalışmadı) oy vermez ama izi onaylar', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  for (let i = 0; i < 3; i++) tr.update(obs(i * 100, [det(b)]));
  tr.update(obs(300, [det(b, 5, 1, 0.55)]));
  for (let i = 0; i < 10; i++) tr.update({ ...obs(400 + i * 100, [det(b, 5, 1, 0.55)]), run: false });
  assert.equal(tr.label(tr.tracks[0]), MAVI5);
  const t2 = new Tracker();
  t2.update(obs(0, [det([100, 100, 20, 30])]));
  t2.update({ ...obs(100, [det([100, 100, 20, 30])]), run: false });
  assert.equal(t2.confirmed().length, 1);
});

test('oylar güven toplamıyla tartılır: düşük güvenli çok okuma, yüksek güvenli azı yenmez', () => {
  const tr = new Tracker();
  const b: Box = [10, 10, 20, 30];
  tr.update(obs(0, [det(b, 4, 1, 0.99)]));
  tr.update(obs(100, [det(b, 4, 1, 0.99)]));
  for (let i = 0; i < 3; i++) tr.update(obs(200 + i * 100, [det(b, 5, 1, 0.5)]));
  assert.equal(tr.label(tr.tracks[0]), MAVI5);
});
