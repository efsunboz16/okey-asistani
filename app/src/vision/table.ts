// Masa durumu ve olay durum makinesi (ADR 0011 madde 3–5).
//
// Kamera atık yığınlarının yalnız üstünü görür. Yığınların içeriğini olaylardan tutarız ve
// görüntüyü bu bilinen duruma karşı yorumlarız. Görüntüyü önceki kareyle karşılaştırmayız.
// Böylece elle girilen bir olay da görüntüyle kendiliğinden tutarlı olur. Sıra kuralına uymayan
// her değişiklik olay üretmez; doğrulama kartı üretir.

import { EV, type EventCode, SEAT_NAMES } from '../model/session.ts';
import { NUM_TILE_TYPES, tileName, tileQuestion } from '../model/tiles.ts';
import type { Box } from './observation.ts';

/** Kararlılık penceresi: durum bu kadar süre değişmeden ve elsiz kalmalı. */
export const STABLE_MS = 600;
/** Sayı güveni bunun altındaki taş kullanıcıya sorulur (Faz 9 kalibrasyonu). */
export const ASK_CONF = 0.99;

export interface Seen {
  track: number;
  tile: number;
  conf: number;
  /** Normalize kutu [x, y, w, h] (0–1); yönlendirme vurguları için. */
  box?: Box;
}

export interface Snapshot {
  /** Istaka: [üst kat, alt kat], her kat soldan sağa. */
  rack: [Seen[], Seen[]];
  /** Koltuk başına atık bölgesinde görünen taşlar (0 ben, 1 sağ, 2 karşı, 3 sol). */
  piles: [Seen[], Seen[], Seen[], Seen[]];
  deste: Seen[];
}

export interface GameEvent {
  type: EventCode;
  seat: number;
  tile: number;
}

export type CardKind = 'beklenmeyen' | 'fazla_tas' | 'istaka_sayisi' | 'dusuk_guven';

export interface Card {
  kind: CardKind;
  text: string;
  tiles?: number[];
  track?: number;
}

export interface StepResult {
  events: GameEvent[];
  cards: Card[];
}

const rackTiles = (s: Snapshot): Seen[] => [...s.rack[0], ...s.rack[1]];
const sorted = (xs: number[]): number[] => [...xs].sort((a, b) => a - b);

/** Kararlılık anahtarı: ıstaka sırası ve deste sayılmaz. */
export function keyOf(s: Snapshot): string {
  return JSON.stringify([sorted(rackTiles(s).map((x) => x.tile)), s.piles.map((p) => sorted(p.map((x) => x.tile)))]);
}

export interface SetupReading {
  gosterge: number;
  gostergeUnsure: boolean;
  hand: number[];
  /** Güveni ASK_CONF altındaki el taşları: kurulum ekranında sorulur. */
  unsure: number[];
}

/** Kurulum bilgisi: gösterge, destedeki en güvenli taş; el, ıstakadaki taşlar. */
export function setupFrom(s: Snapshot): SetupReading {
  const g = [...s.deste].sort((a, b) => b.conf - a.conf)[0];
  const rack = rackTiles(s);
  return {
    gosterge: g ? g.tile : -1,
    gostergeUnsure: !g || g.conf < ASK_CONF,
    hand: rack.map((x) => x.tile),
    unsure: rack.filter((x) => x.conf < ASK_CONF).map((x) => x.tile),
  };
}

export class Stabilizer {
  private key: string | null = null;
  private since: number | null = null;
  private accepted: string | null = null;

  /** Durum yeni kabul edildiyse true. */
  push(t: number, el: boolean, key: string): boolean {
    if (el) {
      this.since = null;
      this.key = null;
      return false;
    }
    if (key !== this.key || this.since === null) {
      this.key = key;
      this.since = t;
    }
    if (t - this.since >= STABLE_MS && key !== this.accepted) {
      this.accepted = key;
      return true;
    }
    return false;
  }
}

/** Çoklu küme farkı: b'de olup a'da olmayanlar (added) ve tersi (removed). */
export function multisetDiff(a: readonly number[], b: readonly number[]): { added: number[]; removed: number[] } {
  const c = new Map<number, number>();
  for (const x of a) c.set(x, (c.get(x) ?? 0) + 1);
  const added: number[] = [];
  for (const x of b) {
    const n = c.get(x) ?? 0;
    if (n > 0) c.set(x, n - 1);
    else added.push(x);
  }
  const removed: number[] = [];
  for (const [x, n] of c) for (let i = 0; i < n; i++) removed.push(x);
  return { added: sorted(added), removed: sorted(removed) };
}

export type Phase = 'draw' | 'discard';

export class TableGame {
  turn: number;
  phase: Phase;
  /** Bilinen atık yığınları (alttan üste). */
  piles: number[][] = [[], [], [], []];
  /** Bilinen elim (çoklu küme). */
  rack: number[];
  /** Bir önceki kararlı görüntüdeki ıstaka. */
  private lastRack: number[];
  private asked = new Set<number>();
  private hints: readonly (number | null)[] = [];
  private reported = new Map<string, string>();

  /** Elim: kurulumda onaylanan taşlar (başlayan bensem 15). */
  constructor(startingSeat: number, hand: readonly number[]) {
    this.turn = startingSeat;
    this.phase = 'discard'; // başlayan oyuncu 15 taşla başlar, çekmeden atar
    this.rack = [...hand];
    this.lastRack = [...hand];
  }

  /** Oturumdaki olaylardan kurar: geri alma, elle giriş, uygulamanın yeniden açılması. */
  static fromEvents(startingSeat: number, hand: readonly number[], events: readonly GameEvent[]): TableGame {
    const g = new TableGame(startingSeat, hand);
    for (const e of events) g.apply(e);
    g.lastRack = [...g.rack];
    return g;
  }

  /** Kullanıcı düzeltmesi: bilinen durumdaki taşı değiştirir (önce yığın üstleri, sonra el). */
  retag(old: number, tile: number): void {
    for (const p of this.piles) {
      if (p.at(-1) === old) {
        p[p.length - 1] = tile;
        return;
      }
    }
    for (const r of [this.rack, this.lastRack]) {
      const i = r.indexOf(old);
      if (i >= 0) r[i] = tile;
    }
  }

  /** Olayı bilinen duruma uygular (otomatik ya da elle girilmiş). */
  apply(e: GameEvent): void {
    if (e.type === EV.DRAW) {
      if (e.seat === 0 && e.tile >= 0) this.rack.push(e.tile);
    } else if (e.type === EV.TAKE) {
      this.piles[(e.seat + 3) % 4].pop();
      if (e.seat === 0) this.rack.push(e.tile);
    } else if (e.type === EV.DISCARD) {
      this.piles[e.seat].push(e.tile);
      if (e.seat === 0) {
        const i = this.rack.indexOf(e.tile);
        if (i >= 0) this.rack.splice(i, 1);
      }
      this.turn = (e.seat + 1) % 4;
      this.phase = 'draw';
      return;
    } else return;
    this.turn = e.seat;
    this.phase = 'discard';
  }

  /**
   * Kabul edilen yeni görüntüyü yorumlar. ``hints``: koltuk başına, kararsız karelerde atık
   * yığınında birkaç kez görülen yeni taş (hemen alınan atışın taşını bulmak için).
   */
  step(s: Snapshot, hints: readonly (number | null)[] = []): StepResult {
    this.hints = hints;
    const events: GameEvent[] = [];
    const cards: Card[] = [];
    const emit = (e: GameEvent) => {
      events.push(e);
      this.apply(e);
    };
    const observedRack = rackTiles(s).map((x) => x.tile);
    const rackDiff = () => multisetDiff(this.rack, observedRack);

    // Sıra kuralına göre beklenen hamleleri sırayla ara (bir adımda birkaç hamle olabilir).
    for (let guard = 0; guard < 8; guard++) {
      const seat = this.turn;
      if (this.phase === 'draw') {
        const from = (seat + 3) % 4;
        if (this.takeSeen(from, s)) {
          const tile = this.piles[from].at(-1)!;
          if (seat === 0 && !rackDiff().added.includes(tile)) {
            cards.push({ kind: 'beklenmeyen', text: `Soldan ${tileName(tile)} alındı ama ıstakada görünmüyor`, tiles: [tile] });
          }
          emit({ type: EV.TAKE, seat, tile });
          continue;
        }
        if (seat === 0) {
          // Çekilen taş: önce bir önceki kararlı görüntüye göre (eldeki eski bir yanlış okuma
          // çekişi kilitlemesin), sonra bilinen ele göre aranır.
          const prev = multisetDiff(this.lastRack, observedRack);
          const known = rackDiff();
          if (prev.added.length === 1 && prev.removed.length === 0 && observedRack.length === this.rack.length + 1) {
            emit({ type: EV.DRAW, seat, tile: prev.added[0] });
            continue;
          }
          if (known.added.length === 1 && known.removed.length === 0) {
            emit({ type: EV.DRAW, seat, tile: known.added[0] });
            continue;
          }
          // Çekiş görülmeden atış görüldü (ikisi aynı kararlı aralıkta): çekilen taş çıkarılır.
          const x = this.discardSeen(0, s);
          if (x !== null) {
            const d = multisetDiff(this.rack, [...observedRack, x]);
            const tile = d.added.length === 1 && d.removed.length === 0 ? d.added[0] : -1;
            if (tile < 0) cards.push({ kind: 'beklenmeyen', text: 'Çektiğin taş okunamadı; lütfen seç' });
            emit({ type: EV.DRAW, seat, tile });
            continue;
          }
          break;
        }
        // Başkasının çekişi görünmez: atışı (ya da hemen alınan atışı) görülünce çıkarılır.
        if (this.discardSeen(seat, s) !== null || this.hiddenDiscard(seat, s, observedRack) !== null) {
          emit({ type: EV.DRAW, seat, tile: -1 });
          continue;
        }
        break;
      }
      const x = this.discardSeen(seat, s);
      if (x === null) {
        if (this.catchUp(seat, s, observedRack, emit, cards)) continue;
        break;
      }
      if (seat === 0 && !this.rack.includes(x)) {
        cards.push({ kind: 'beklenmeyen', text: `Atılan ${tileName(x)} ıstakada görünmüyordu`, tiles: [x] });
      }
      emit({ type: EV.DISCARD, seat, tile: x });
    }

    cards.push(...this.leftovers(s, observedRack));
    cards.push(...this.consistency(s, observedRack));
    this.lastRack = observedRack;
    return { events, cards };
  }

  /**
   * Atış görülmeden sonraki oyuncunun hamlesi görüldüyse: atılan taş hemen alınmış, yığın
   * değişmemiş görünür. Sıra kuralı tek açıklamaya izin verir; atılan taş ıstaka farkından
   * bulunur, bulunamazsa durum yine ilerler ve kart çıkar (zincirleme kaçırmayı önler).
   */
  private catchUp(
    seat: number,
    s: Snapshot,
    observedRack: number[],
    emit: (e: GameEvent) => void,
    cards: Card[],
  ): boolean {
    const tile = this.hiddenDiscard(seat, s, observedRack);
    if (tile === null) return false;
    const next = (seat + 1) % 4;
    if (tile >= 0) {
      emit({ type: EV.DISCARD, seat, tile });
      emit({ type: EV.TAKE, seat: next, tile });
      return true;
    }
    this.apply({ type: EV.DISCARD, seat, tile: -1 });
    this.apply({ type: EV.TAKE, seat: next, tile: -1 });
    cards.push({
      kind: 'beklenmeyen',
      text: `${SEAT_NAMES[seat]} oyuncusunun attığı taş görülemedi; ${SEAT_NAMES[next]} aldı. Taşı seç`,
    });
    return true;
  }

  /**
   * Sonraki oyuncunun hamlesi görüldü ama bu oyuncunun atışı görülmedi mi? Öyleyse atılan taş
   * (bilinmiyorsa -1): yığın değişmemiş görünür, çünkü taş hemen alınmıştır. Değilse null.
   */
  private hiddenDiscard(seat: number, s: Snapshot, observedRack: number[]): number | null {
    if (this.visibleTop(seat, s) !== (this.piles[seat].at(-1) ?? null)) return null;
    const next = (seat + 1) % 4;
    const d = multisetDiff(this.lastRack, observedRack);
    if (next === 0) {
      const clean = d.added.length === 1 && d.removed.length === 0 && observedRack.length === this.rack.length + 1;
      return clean ? d.added[0] : null;
    }
    if (this.discardSeen(next, s) === null) return null;
    if (seat === 0 && d.removed.length === 1 && d.added.length === 0) return d.removed[0];
    return this.hints[seat] ?? -1;
  }

  /** Görünen üst taş: yığında olmayan yeni taş öncelikli, yoksa bilinen üst. */
  visibleTop(seat: number, s: Snapshot): number | null {
    const v = s.piles[seat].map((x) => x.tile);
    if (v.length === 0) return null;
    if (v.length === 1) return v[0];
    const known = this.piles[seat];
    const fresh = v.find((t) => !known.includes(t));
    if (fresh !== undefined) return fresh;
    const top = known.at(-1);
    return top !== undefined && v.includes(top) ? top : v[0];
  }

  private takeSeen(seat: number, s: Snapshot): boolean {
    const p = this.piles[seat];
    if (p.length === 0) return false;
    return this.visibleTop(seat, s) === (p.at(-2) ?? null) && p.at(-1) !== p.at(-2);
  }

  private discardSeen(seat: number, s: Snapshot): number | null {
    const top = this.visibleTop(seat, s);
    return top !== null && top !== (this.piles[seat].at(-1) ?? null) ? top : null;
  }

  /** Açıklanamayan değişiklikler; aynı tutarsızlık bir kez bildirilir. */
  private leftovers(s: Snapshot, observedRack: number[]): Card[] {
    const cards: Card[] = [];
    const report = (key: string, sig: string, card: Card) => {
      if (this.reported.get(key) !== sig) cards.push(card);
      this.reported.set(key, sig);
    };
    s.piles.forEach((_, k) => {
      const top = this.visibleTop(k, s);
      const want = this.piles[k].at(-1) ?? null;
      if (top === want) this.reported.delete(`atik_${k}`);
      else
        report(`atik_${k}`, String(top), {
          kind: 'beklenmeyen',
          text:
            top === null
              ? `${SEAT_NAMES[k]} atığı boş görünüyor; beklenen ${tileName(want!)}`
              : `${SEAT_NAMES[k]} atığında ${tileName(top)} görünüyor; sıra ${SEAT_NAMES[this.turn]} oyuncusunda`,
          tiles: top === null ? [want!] : [top],
        });
    });
    const d = multisetDiff(this.rack, observedRack);
    if (d.added.length === 0 && d.removed.length === 0) this.reported.delete('istaka');
    else
      report('istaka', JSON.stringify(d), {
        kind: 'beklenmeyen',
        text: `Istaka beklenenden farklı: ${[...d.added.map((t) => `+${tileName(t)}`), ...d.removed.map((t) => `−${tileName(t)}`)].join(', ')}`,
        tiles: [...d.added, ...d.removed],
      });
    return cards;
  }

  private consistency(s: Snapshot, observedRack: number[]): Card[] {
    const cards: Card[] = [];
    const counts = new Array<number>(NUM_TILE_TYPES).fill(0);
    for (const t of [...observedRack, ...this.piles.flat()]) counts[t] += 1;
    counts.forEach((n, t) => {
      if (n > 2) cards.push({ kind: 'fazla_tas', text: `${tileName(t)} ${n} kez görünüyor (en çok 2)`, tiles: [t] });
    });

    const expected = this.turn === 0 && this.phase === 'discard' ? 15 : 14;
    if (observedRack.length === expected) this.reported.delete('sayi');
    else {
      const sig = `${observedRack.length}/${expected}`;
      if (this.reported.get('sayi') !== sig)
        cards.push({ kind: 'istaka_sayisi', text: `Istakada ${observedRack.length} taş görünüyor; ${expected} olmalı` });
      this.reported.set('sayi', sig);
    }

    for (const x of [...rackTiles(s), ...s.piles.flat()]) {
      if (x.conf >= ASK_CONF || this.asked.has(x.track)) continue;
      this.asked.add(x.track);
      cards.push({ kind: 'dusuk_guven', text: tileQuestion(x.tile), tiles: [x.tile], track: x.track });
    }
    return cards;
  }
}
