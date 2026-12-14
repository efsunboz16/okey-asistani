import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';

import type { EngineDecision } from '../engine/types.ts';
import {
  EXPLANATION_KEYS,
  actionText,
  alternativeText,
  eventText,
  reasonText,
  searchNote,
  speechText,
} from './explain.ts';
import { EV } from './session.ts';
import { FAKE_OKEY, tileId } from './tiles.ts';

const K5 = tileId(3, 5);

function decision(over: Partial<EngineDecision>): EngineDecision {
  return {
    action: { type: 'discard', tile: K5 },
    key: 'at_en_az_eksik',
    valueKind: 'skor',
    value: -180,
    deficiency: 2,
    ukeire: 14,
    alternatives: [],
    engine: 'enginev2()',
    ms: 1,
    ...over,
  };
}

test('hamle metinleri', () => {
  assert.equal(actionText({ type: 'discard', tile: K5 }), 'Kırmızı 5 at');
  assert.equal(actionText({ type: 'draw', tile: -1 }), 'Desteden çek');
  assert.equal(actionText({ type: 'take', tile: tileId(1, 3) }), 'Soldakini al: mavi 3');
  assert.equal(actionText({ type: 'finish', tile: FAKE_OKEY }), 'Bitir: sahte okey at');
  assert.equal(actionText({ type: 'gosterge', tile: -1 }), 'Göstergeyi göster');
});

test('motorun her gerekçe anahtarının metni var', () => {
  for (const key of EXPLANATION_KEYS) {
    const text = reasonText(decision({ key, deficiency: -1, ukeire: -1 }));
    assert.ok(text.length > 0 && !text.includes(key), key);
  }
  assert.equal(reasonText(decision({ key: 'bilinmeyen_anahtar', deficiency: -1 })), 'bilinmeyen_anahtar');
});

test('motor kaynaklarındaki her gerekçe anahtarı burada da var', () => {
  const keys = new Set<string>();
  for (const f of ['decision.cpp', 'search.cpp']) {
    const src = readFileSync(new URL(`../../../engine/src/${f}`, import.meta.url), 'utf8');
    for (const m of src.matchAll(/"((?:at|al|cek|bitir|gosterge|arama)_[a-z_]+)"/g)) keys.add(m[1]);
  }
  assert.ok(keys.size >= 15, `yalnız ${keys.size} anahtar bulundu`);
  for (const k of keys) assert.ok(EXPLANATION_KEYS.includes(k), k);
});

test('gerekçe, karardan sonraki eli de söyler', () => {
  assert.equal(
    reasonText(decision({})),
    'En az eksik bırakan atış. Sonra: 2 eksik, 14 ilerleten taş.',
  );
  assert.equal(reasonText(decision({ deficiency: 0, ukeire: 6 })).endsWith('Sonra: el hazır, 6 bitiren taş.'), true);
});

test('alternatif metni: skor farkı ya da beklenen puan farkı ± standart hata', () => {
  assert.equal(
    alternativeText({ action: { type: 'discard', tile: K5 }, value: 1, delta: 4.234, se: 0, deficiency: 2, ukeire: 9 }, 'skor'),
    'Kırmızı 5 at (−4.2)',
  );
  assert.equal(
    alternativeText({ action: { type: 'draw', tile: -1 }, value: 1, delta: 0.164, se: 0.088, deficiency: -1, ukeire: -1 }, 'ev'),
    'Desteden çek (−0.16 ± 0.09 puan)',
  );
  // Eşit skor: işaretli sıfır yerine "eşit".
  assert.equal(
    alternativeText({ action: { type: 'discard', tile: K5 }, value: 1, delta: 0.01, se: 0, deficiency: 2, ukeire: 9 }, 'skor'),
    'Kırmızı 5 at (eşit)',
  );
  // V3 aramanın en iyisi seçilenden iyi göründü ama anlamlılık kapısını geçmedi: standart hatası
  // aramanın en iyisine göredir (kendisi için 0), yazılmaz.
  assert.equal(
    alternativeText({ action: { type: 'discard', tile: K5 }, value: 1, delta: -0.37, se: 0, deficiency: -1, ukeire: -1 }, 'ev'),
    'Kırmızı 5 at (+0.37 puan)',
  );
});

test('V3 notu: arama daha iyi görünen hamleyi anlamlı bulmadıysa söylenir', () => {
  const alt = { action: { type: 'discard' as const, tile: K5 }, value: 1, delta: -0.37, se: 0, deficiency: -1, ukeire: -1 };
  assert.equal(searchNote(decision({ valueKind: 'ev', alternatives: [alt] })), 'Aramanın farkı anlamlı değil: hızlı motorun seçimi korundu.');
  assert.equal(searchNote(decision({ valueKind: 'ev', alternatives: [{ ...alt, delta: 0.2 }] })), null);
  assert.equal(searchNote(decision({ valueKind: 'skor', alternatives: [alt] })), null);
});

test('sesli okuma kısa: yalnız hamle', () => {
  assert.equal(speechText(decision({})), 'Kırmızı 5 at.');
});

test('olay metinleri', () => {
  assert.equal(eventText({ type: EV.DISCARD, seat: 3, tile: tileId(1, 3), at: '' }), 'Sol attı: mavi 3');
  assert.equal(eventText({ type: EV.DRAW, seat: 1, tile: -1, at: '' }), 'Sağ desteden çekti');
  assert.equal(eventText({ type: EV.DRAW, seat: 0, tile: 0, at: '' }), 'Ben çektim: sarı 1');
  assert.equal(eventText({ type: EV.TAKE, seat: 2, tile: K5, at: '' }), 'Karşı yerden aldı: kırmızı 5');
  assert.equal(eventText({ type: EV.GOSTERGE, seat: 0, tile: -1, at: '' }), 'Ben göstergeyi gösterdim');
  assert.equal(eventText({ type: EV.WIN, seat: 2, tile: K5, at: '' }), 'Karşı bitirdi: kırmızı 5');
});
