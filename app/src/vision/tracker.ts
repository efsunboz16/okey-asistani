// Taş izleri: kareler arası IoU eşlemesi ve iz başına etiket oylaması (ADR 0011 madde 3).
// Taşlar çoğunlukla durduğu için açgözlü IoU eşlemesi yeterlidir.

import { type Box, type Observation, iou, tileOf } from './observation.ts';

function handTouches(o: Observation, b: Box): boolean {
  if (!o.el) return false;
  if (!o.hands) return true; // el kutusu yok (eski kayıt): kadrajdaki el yeterli
  const dx = b[2] * HAND_REACH;
  const dy = b[3] * HAND_REACH;
  return o.hands.some(
    (h) => h[0] < b[0] + b[2] + dx && h[0] + h[2] > b[0] - dx && h[1] < b[1] + b[3] + dy && h[1] + h[3] > b[1] - dy,
  );
}

/** İz, bu kadar kare görülünce onaylanır. */
export const MIN_HITS = 2;
/** İz, bu kadar ardışık kare görülmezse silinir (dedektörün tek kare kaçırması izi bozmaz). */
export const MAX_MISSES = 2;
const IOU_MIN = 0.3;
/**
 * Üst üste bu kadar kare, izin etiketinden farklı aynı taş yüksek güvenle okunursa yerine başka
 * taş konmuş sayılır ve oylar sıfırlanır (atık yığınında taş üstüne taş konur, el kısa örter).
 */
export const REPLACE_HITS = 3;
const REPLACE_CONF = 0.9;
/**
 * Taşı değiştirmek için el gerekir: son bu kadar sürede (ms) bir el kutusu taşa değmiş ya da iz
 * en az bir kare örtülmüş olmalı. Kadrajın başka yerindeki el sayılmaz. El kutusu olmayan eski
 * gözlemlerde kadrajdaki el yeterli sayılır.
 */
const REPLACE_AFTER_HAND_MS = 2000;
/** El kutusu taşın kutusunu bu oranda büyütülmüş hâliyle kesişirse "değdi" sayılır. */
const HAND_REACH = 0.5;

interface Vote {
  n: number;
  c: number;
}

export interface Track {
  id: number;
  box: Box;
  hits: number;
  misses: number;
  votes: Map<number, Vote>;
  /** Kullanıcı düzeltmesi: oyların önüne geçer. */
  fixed?: number;
  /** İzin etiketinden farklı, ardışık yüksek güvenli okumalar. */
  streak?: { tile: number; votes: Vote };
  /** Son görülmediği kare zamanı: taşı değiştiren el onu örter (el sınıfı kaçsa da). */
  lastMiss?: number;
  /** Bir el kutusunun taşa son değdiği zaman. */
  lastHand?: number;
}

export class Tracker {
  tracks: Track[] = [];
  private nextId = 1;
  private now = 0;

  update(o: Observation): Track[] {
    this.now = o.t;
    // Dedektör çalışmadıysa okumalar önceki karenin tekrarıdır: yeni kanıt değildir, oy vermez.
    const fresh = o.run !== false;
    for (const tr of this.tracks) if (handTouches(o, tr.box)) tr.lastHand = o.t;
    const pairs: [number, number, number][] = [];
    this.tracks.forEach((tr, i) =>
      o.tiles.forEach((d, j) => {
        const v = iou(tr.box, d.b);
        if (v >= IOU_MIN) pairs.push([v, i, j]);
      }),
    );
    pairs.sort((a, b) => b[0] - a[0]);
    const usedT = new Set<number>();
    const usedD = new Set<number>();
    for (const [, i, j] of pairs) {
      if (usedT.has(i) || usedD.has(j)) continue;
      usedT.add(i);
      usedD.add(j);
      const tr = this.tracks[i];
      const d = o.tiles[j];
      tr.box = d.b;
      tr.hits += 1;
      tr.misses = 0;
      this.observe(tr, tileOf(d.s, d.r), d.c, fresh);
    }
    this.tracks.forEach((tr, i) => {
      if (!usedT.has(i)) {
        tr.misses += 1;
        tr.lastMiss = o.t;
      }
    });
    this.tracks = this.tracks.filter((tr) => tr.misses <= MAX_MISSES);
    o.tiles.forEach((d, j) => {
      if (usedD.has(j)) return;
      const tr: Track = { id: this.nextId++, box: d.b, hits: 1, misses: 0, votes: new Map() };
      vote(tr, tileOf(d.s, d.r), d.c);
      this.tracks.push(tr);
    });
    return this.tracks;
  }

  private observe(tr: Track, tile: number, c: number, fresh: boolean): void {
    // Sınıflandırıcının kendi çoğunluğuyla karşılaştırılır: kullanıcı düzeltmesi, aynı taşın
    // eski etiketle okunmaya devam etmesiyle silinmez.
    const last = Math.max(tr.lastMiss ?? Number.NEGATIVE_INFINITY, tr.lastHand ?? Number.NEGATIVE_INFINITY);
    const handNear = this.now - last <= REPLACE_AFTER_HAND_MS;
    if (tile === majority(tr) || c < REPLACE_CONF || (!handNear && !tr.streak)) {
      tr.streak = undefined;
    } else {
      if (tr.streak?.tile !== tile) tr.streak = { tile, votes: { n: 0, c: 0 } };
      tr.streak.votes.n += 1;
      tr.streak.votes.c += c;
      if (tr.streak.votes.n >= REPLACE_HITS) {
        tr.votes = new Map([[tile, tr.streak.votes]]);
        tr.fixed = undefined;
        tr.streak = undefined;
        return;
      }
    }
    if (fresh) vote(tr, tile, c);
  }

  confirmed(): Track[] {
    return this.tracks.filter((tr) => tr.hits >= MIN_HITS);
  }

  label(tr: Track): number {
    return tr.fixed ?? majority(tr);
  }

  conf(tr: Track): number {
    if (tr.fixed !== undefined) return 1;
    const v = tr.votes.get(this.label(tr));
    return v ? v.c / v.n : 0;
  }

  correct(id: number, tile: number): void {
    const tr = this.tracks.find((t) => t.id === id);
    if (tr) tr.fixed = tile;
  }
}

function vote(tr: Track, tile: number, c: number): void {
  const v = tr.votes.get(tile);
  if (v) {
    v.n += 1;
    v.c += c;
  } else tr.votes.set(tile, { n: 1, c });
}

/** Güvenle tartılmış oy çoğunluğu: toplam güveni en yüksek etiket; eşitlikte okuma sayısı. */
function majority(tr: Track): number {
  let best = -1;
  let bv: Vote = { n: 0, c: 0 };
  for (const [tile, v] of tr.votes) {
    if (v.c > bv.c || (v.c === bv.c && v.n > bv.n)) {
      best = tile;
      bv = v;
    }
  }
  return best;
}
