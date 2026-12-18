import assert from 'node:assert/strict';
import { test } from 'node:test';

import { fromActiveSource, parseReplayTruth } from './replay.ts';

const ISTAKA = [
  [0.05, 0.65],
  [0.95, 0.68],
  [0.95, 0.97],
  [0.04, 0.95],
];

test('tekrar bilgisinden bölgeler, başlayan koltuk ve kare süresi', () => {
  const text = JSON.stringify({
    zones: { istaka: ISTAKA },
    starting_seat: 2,
    frame_ms: 150,
    start_t: 1950,
    set: 'proc-01',
    hand: [1, 2],
  });
  const r = parseReplayTruth(text, 'oyun-01-003');
  assert.deepEqual(r, { name: 'oyun-01-003', zones: { istaka: ISTAKA }, startingSeat: 2, frameMs: 150, startT: 1950 });
});

test('bölgesi ya da koltuğu eksik tekrar bilgisi hata verir', () => {
  assert.throws(() => parseReplayTruth(JSON.stringify({ starting_seat: 0, frame_ms: 150 }), 'x'), /tekrar bilgisi bozuk/);
  assert.throws(() => parseReplayTruth(JSON.stringify({ zones: { istaka: ISTAKA }, frame_ms: 150 }), 'x'), /tekrar bilgisi bozuk/);
  assert.throws(() => parseReplayTruth('{', 'x'), /tekrar bilgisi bozuk/);
});

test('videoya geçerken yolda kalan canlı kare atılır, tersi de', () => {
  assert.equal(fromActiveSource({ replay: true }, true), true);
  assert.equal(fromActiveSource({}, true), false);
  assert.equal(fromActiveSource({ replay: true }, false), false);
  assert.equal(fromActiveSource({}, false), true);
});
