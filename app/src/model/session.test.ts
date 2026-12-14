import assert from 'node:assert/strict';
import { test } from 'node:test';

import {
  EV,
  adviceStats,
  flattenEvents,
  newSession,
  recordAdvice,
  undo,
  withEvent,
  withResult,
} from './session.ts';
import { tileId } from './tiles.ts';

const setup = { gosterge: tileId(2, 9), startingSeat: 1, hand: [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14] };
const t0 = new Date('2026-12-14T10:00:00Z');

test('yeni oturum: kimlik başlangıç zamanından, olay yok', () => {
  const s = newSession(setup, t0);
  assert.equal(s.id, '20261214-100000');
  assert.equal(s.startedAt, '2026-12-14T10:00:00.000Z');
  assert.deepEqual(s.events, []);
  assert.deepEqual(s.advice, []);
  assert.equal(s.result, undefined);
});

test('olaylar motor için [tür, koltuk, taş] üçlülerine düzleşir', () => {
  let s = newSession(setup, t0);
  s = withEvent(s, { type: EV.DISCARD, seat: 1, tile: 7 }, t0);
  s = withEvent(s, { type: EV.DRAW, seat: 2, tile: -1 }, t0);
  assert.deepEqual(flattenEvents(s.events), [3, 1, 7, 1, 2, -1]);
  assert.equal(s.events[0].at, t0.toISOString());
});

test('geri al: son olay ve ondan sonra verilen öneriler silinir', () => {
  let s = newSession(setup, t0);
  s = withEvent(s, { type: EV.DISCARD, seat: 1, tile: 7 }, t0);
  s = recordAdvice(s, { eventIndex: 1, engine: 'enginev2', action: { type: 'draw', tile: -1 }, key: 'cek_desteden', ms: 1 });
  s = withEvent(s, { type: EV.DRAW, seat: 0, tile: 20 }, t0);
  s = recordAdvice(s, {
    eventIndex: 2,
    engine: 'enginev2',
    action: { type: 'discard', tile: 20 },
    key: 'at_en_az_eksik',
    ms: 1,
  });
  const u = undo(s);
  assert.equal(u.events.length, 1);
  assert.deepEqual(
    u.advice.map((a) => a.eventIndex),
    [1],
  );
  assert.equal(undo(newSession(setup, t0)).events.length, 0);
});

test('aynı ana ikinci öneri öncekinin yerine geçer', () => {
  let s = newSession(setup, t0);
  const a = { eventIndex: 0, engine: 'enginev2', action: { type: 'discard' as const, tile: 3 }, key: 'k', ms: 1 };
  s = recordAdvice(s, a);
  s = recordAdvice(s, { ...a, engine: 'enginev3', action: { type: 'discard', tile: 4 } });
  assert.equal(s.advice.length, 1);
  assert.equal(s.advice[0].engine, 'enginev3');
});

test('öneriye uyma: benim hamlem önerilenle aynı mı', () => {
  let s = newSession({ ...setup, startingSeat: 0, hand: [...setup.hand, 15] }, t0);
  s = recordAdvice(s, { eventIndex: 0, engine: 'e', action: { type: 'discard', tile: 15 }, key: 'k', ms: 1 });
  s = withEvent(s, { type: EV.DISCARD, seat: 0, tile: 15 }, t0); // uydu
  s = withEvent(s, { type: EV.DRAW, seat: 1, tile: -1 }, t0);
  s = withEvent(s, { type: EV.DISCARD, seat: 1, tile: 30 }, t0);
  s = withEvent(s, { type: EV.DRAW, seat: 2, tile: -1 }, t0);
  s = withEvent(s, { type: EV.DISCARD, seat: 2, tile: 31 }, t0);
  s = withEvent(s, { type: EV.DRAW, seat: 3, tile: -1 }, t0);
  s = withEvent(s, { type: EV.DISCARD, seat: 3, tile: 32 }, t0);
  s = recordAdvice(s, { eventIndex: 7, engine: 'e', action: { type: 'take', tile: 32 }, key: 'k', ms: 1 });
  s = withEvent(s, { type: EV.DRAW, seat: 0, tile: 40 }, t0); // uymadı
  s = recordAdvice(s, { eventIndex: 8, engine: 'e', action: { type: 'finish', tile: 40 }, key: 'k', ms: 1 });
  s = withEvent(s, { type: EV.WIN, seat: 0, tile: 40 }, t0); // uydu (bitiş)
  assert.deepEqual(adviceStats(s), { given: 3, followed: 2 });
});

test('sonuç ve bitiş zamanı yazılır', () => {
  const s = withResult(newSession(setup, t0), { outcome: 'bitis', winner: 2, winKind: 'okey' }, t0);
  assert.deepEqual(s.result, { outcome: 'bitis', winner: 2, winKind: 'okey' });
  assert.equal(s.finishedAt, t0.toISOString());
});
