// Oyun oturumu: kurulum + olay günlüğü + verilen öneriler. Saf veri; dosyaya olduğu gibi yazılır
// (oyunlar/<id>.json). Masa durumu her seferinde motor tarafından olaylardan kurulur
// (docs/kararlar/0008-faz7-mobil-mvp.md).

import type { EngineAction } from '../engine/types.ts';

// Koltuklar: 0 ben, 1 sağ (benim attığımı alır), 2 karşı, 3 sol (onun attığını alırım).
export const ME = 0;
export const SEAT_NAMES = ['Ben', 'Sağ', 'Karşı', 'Sol'] as const;

// okey::EventType değerleri.
export const EV = {
  DRAW: 1,
  TAKE: 2,
  DISCARD: 3,
  GOSTERGE: 4,
  WIN: 5,
} as const;
export type EventCode = (typeof EV)[keyof typeof EV];

export interface Setup {
  gosterge: number;
  startingSeat: number;
  hand: number[]; // dağıtımdaki elim
}

export interface TableEvent {
  type: EventCode;
  seat: number;
  tile: number; // başkasının çektiği taş -1
  at: string; // ISO zaman
}

export type WinKind = 'normal' | 'okey' | 'cift' | 'okey_cift';

export interface GameResult {
  outcome: 'bitis' | 'berabere' | 'yarim';
  winner: number; // berabere / yarım: -1
  winKind?: WinKind;
}

// Benim sıramda verilen öneri: eventIndex, önerinin verildiği andaki olay sayısıdır; benim
// hamlem events[eventIndex] olur.
export interface AdviceRecord {
  eventIndex: number;
  engine: string;
  action: EngineAction;
  key: string;
  ms: number; // motorun karar süresi
  screenMs?: number; // olay girişinden kararın ekrana gelmesine kadar
}

export interface Session {
  version: 1;
  id: string;
  startedAt: string;
  finishedAt?: string;
  setup: Setup;
  events: TableEvent[];
  advice: AdviceRecord[];
  result?: GameResult;
}

function pad(n: number): string {
  return String(n).padStart(2, '0');
}

export function newSession(setup: Setup, now: Date): Session {
  const id =
    `${now.getUTCFullYear()}${pad(now.getUTCMonth() + 1)}${pad(now.getUTCDate())}-` +
    `${pad(now.getUTCHours())}${pad(now.getUTCMinutes())}${pad(now.getUTCSeconds())}`;
  return { version: 1, id, startedAt: now.toISOString(), setup, events: [], advice: [] };
}

export function withEvent(s: Session, e: Omit<TableEvent, 'at'>, now: Date): Session {
  return { ...s, events: [...s.events, { ...e, at: now.toISOString() }] };
}

export function undo(s: Session): Session {
  if (s.events.length === 0) return s;
  const n = s.events.length - 1;
  return {
    ...s,
    events: s.events.slice(0, n),
    advice: s.advice.filter((a) => a.eventIndex <= n),
    result: undefined,
    finishedAt: undefined,
  };
}

export function recordAdvice(s: Session, a: AdviceRecord): Session {
  return { ...s, advice: [...s.advice.filter((x) => x.eventIndex !== a.eventIndex), a] };
}

export function withResult(s: Session, r: GameResult, now: Date): Session {
  return { ...s, result: r, finishedAt: now.toISOString() };
}

// Motorun analyze çağrısı için [tür, koltuk, taş] üçlüleri.
export function flattenEvents(events: readonly TableEvent[]): number[] {
  const out: number[] = [];
  for (const e of events) out.push(e.type, e.seat, e.tile);
  return out;
}

const ACTION_EVENT: Record<EngineAction['type'], EventCode> = {
  draw: EV.DRAW,
  take: EV.TAKE,
  discard: EV.DISCARD,
  finish: EV.WIN,
  gosterge: EV.GOSTERGE,
};

export function followedAdvice(a: AdviceRecord, e: TableEvent): boolean {
  if (e.seat !== ME || ACTION_EVENT[a.action.type] !== e.type) return false;
  return a.action.type === 'discard' || a.action.type === 'finish' ? a.action.tile === e.tile : true;
}

// Hamlesi girilmiş önerilerden kaçına uyuldu.
export function adviceStats(s: Session): { given: number; followed: number } {
  let given = 0;
  let followed = 0;
  for (const a of s.advice) {
    const e = s.events[a.eventIndex];
    if (!e || e.seat !== ME) continue;
    given += 1;
    if (followedAdvice(a, e)) followed += 1;
  }
  return { given, followed };
}
