import assert from 'node:assert/strict';
import { test } from 'node:test';

import type { ActionType, EngineDecision, TableState } from '../engine/types.ts';
import { bannerText, guideFor } from './guide.ts';

function state(p: Partial<TableState> = {}): TableState {
  return {
    turnSeat: 0,
    phase: 'discard',
    startingSeat: 0,
    gosterge: 9,
    okey: 10,
    turnIndex: 3,
    pile: 40,
    gostergeShown: false,
    gostergeShownBy: -1,
    firstTurn: [false, false, false, false],
    handSizes: [15, 14, 14, 14],
    hand: [],
    discards: [[], [], [], []],
    known: [[], [], [], []],
    unseen: [],
    takeable: -1,
    outcome: 'devam',
    winner: -1,
    legal: [],
    ...p,
  };
}
function decision(type: ActionType, tile = -1): EngineDecision {
  return {
    action: { type, tile },
    key: 'x',
    valueKind: 'kural',
    value: 0,
    deficiency: -1,
    ukeire: -1,
    alternatives: [],
    engine: 'enginev2',
    ms: 1,
  };
}

test('oyun bittiyse talimat bitti', () => {
  const g = guideFor(state({ outcome: 'bitis' }), decision('discard', 3));
  assert.deepEqual(g, { kind: 'bitti' });
  assert.equal(bannerText(g), 'Oyun bitti');
});

test('sıra başkasındaysa bekle', () => {
  const g = guideFor(state({ turnSeat: 1 }), null);
  assert.deepEqual(g, { kind: 'bekle', seat: 1 });
  assert.equal(bannerText(g), "Bekle — sıra Sağ'da");
});

test('benim sıram ama karar yoksa hesaplanıyor', () => {
  const g = guideFor(state(), null);
  assert.equal(g, null);
  assert.equal(bannerText(g), 'Hesaplanıyor…');
});

test('karardan talimat ve bant metni', () => {
  const s = state();
  const cases: [EngineDecision, object, string][] = [
    [decision('draw'), { kind: 'cek' }, 'Ortadan çek'],
    [decision('take', 6), { kind: 'al', tile: 6 }, 'Soldakini al: sarı 7'],
    [decision('discard', 45), { kind: 'at', tile: 45 }, 'Kırmızı 7 at'],
    [decision('finish', 10), { kind: 'bitir', tile: 10, okey: true }, 'BİTİR — okeyi ortaya at'],
    [decision('finish', 2), { kind: 'bitir', tile: 2, okey: false }, 'BİTİR — sarı 3 ortaya at'],
    [decision('gosterge'), { kind: 'goster' }, 'Göstergeyi göster'],
  ];
  for (const [d, want, text] of cases) {
    const g = guideFor(s, d);
    assert.deepEqual(g, want);
    assert.equal(bannerText(g), text);
  }
});

test('sıra bendeyken motor hata verdiyse hata talimatı', () => {
  const g = guideFor(state(), null, 'motor patladı');
  assert.deepEqual(g, { kind: 'hata' });
  assert.equal(bannerText(g), 'Öneri yok — motor hata verdi');
  // Sıra başkasındaysa eski hata yok sayılır.
  assert.deepEqual(guideFor(state({ turnSeat: 1 }), null, 'x'), { kind: 'bekle', seat: 1 });
});

test('onay bekleyen olay varken hamle söylenmez: önce sorular', () => {
  const g = guideFor(state(), decision('discard', 3), null, 2);
  assert.deepEqual(g, { kind: 'cevapla' });
  assert.equal(bannerText(g), 'Önce aşağıdaki soruyu cevapla');
  assert.deepEqual(guideFor(state({ turnSeat: 1 }), null, null, 1), { kind: 'cevapla' });
  assert.deepEqual(guideFor(state({ outcome: 'bitis' }), null, null, 1), { kind: 'bitti' });
});
