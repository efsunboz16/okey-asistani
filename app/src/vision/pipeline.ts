// Kareden olaya hat: gözlem → iz → bölge → kararlı durum → olay (ADR 0011).
// Telefonda kamera modülünün gözlemleriyle, masaüstünde kaydedilmiş/sentetik gözlemlerle
// aynı biçimde çalışır.

import { type Observation, centerOf } from './observation.ts';
import { type Card, type GameEvent, type Seen, type Snapshot, Stabilizer, TableGame, keyOf } from './table.ts';
import { Tracker } from './tracker.ts';
import { type Zones, rackRows, zoneAt } from './zones.ts';

/** Kararsız karelerde bir taşın ipucu sayılması için en az görülme. */
const HINT_FRAMES = 2;

export interface PushResult {
  /** Bu karede yeni kararlı durum kabul edildi mi. */
  accepted: boolean;
  events: GameEvent[];
  cards: Card[];
}

export class VisionPipeline {
  readonly tracker = new Tracker();
  private readonly stab = new Stabilizer();
  game: TableGame | null = null;
  private w = 1;
  private h = 1;
  /** Koltuk başına kararsız karelerde atıkta görülen yeni taş ve art arda kaç karede görüldüğü. */
  private seen: { tile: number; n: number }[] = [];

  /** Bölgeler normalize (0..1) kare koordinatındadır. */
  readonly zones: Zones;

  constructor(zones: Zones) {
    this.zones = zones;
  }

  push(o: Observation): PushResult {
    this.w = o.w;
    this.h = o.h;
    this.tracker.update(o);
    const snap = this.snapshot();
    const accepted = this.stab.push(o.t, o.el, keyOf(snap));
    if (!this.game) return { accepted, events: [], cards: [] };
    this.watchPiles(snap);
    if (!accepted) return { accepted, events: [], cards: [] };
    const hints = [0, 1, 2, 3].map((k) => (this.seen[k]?.n >= HINT_FRAMES ? this.seen[k].tile : null));
    this.seen = [];
    return { accepted, ...this.game.step(snap, hints) };
  }

  /** Atıklarda bilinen üstten farklı görünen taşı kare kare izler (el varken de). */
  private watchPiles(snap: Snapshot): void {
    const g = this.game!;
    for (let k = 0; k < 4; k++) {
      const top = g.visibleTop(k, snap);
      if (top === null || top === (g.piles[k].at(-1) ?? null)) continue;
      const cur = this.seen[k];
      this.seen[k] = cur && cur.tile === top ? { tile: top, n: cur.n + 1 } : { tile: top, n: 1 };
    }
  }

  /**
   * Oyunu başlatır; olaylar bundan sonra üretilir. El verilmezse şu anki ıstaka görüntüsü
   * kullanılır; uygulamada kurulum ekranında onaylanan el verilir.
   */
  start(startingSeat: number, hand?: readonly number[], events: readonly GameEvent[] = []): TableGame {
    const s = this.snapshot();
    const h = hand ?? [...s.rack[0], ...s.rack[1]].map((x) => x.tile);
    this.game = TableGame.fromEvents(startingSeat, h, events);
    return this.game;
  }

  snapshot(): Snapshot {
    const snap: Snapshot = { rack: [[], []], piles: [[], [], [], []], deste: [] };
    const rack: { seen: Seen; p: [number, number] }[] = [];
    for (const tr of this.tracker.confirmed()) {
      const [cx, cy] = centerOf(tr.box);
      const p: [number, number] = [cx / this.w, cy / this.h];
      const zone = zoneAt(p, this.zones);
      if (zone === null) continue;
      const b = tr.box;
      const seen: Seen = {
        track: tr.id,
        tile: this.tracker.label(tr),
        conf: this.tracker.conf(tr),
        box: [b[0] / this.w, b[1] / this.h, b[2] / this.w, b[3] / this.h],
      };
      if (zone === 'istaka') rack.push({ seen, p });
      else if (zone === 'deste') snap.deste.push(seen);
      else snap.piles[Number(zone.slice(5))].push(seen);
    }
    if (this.zones.istaka && rack.length > 0) {
      const [top, bottom] = rackRows(
        rack.map((r) => r.p),
        this.zones.istaka,
      );
      snap.rack = [top.map((i) => rack[i].seen), bottom.map((i) => rack[i].seen)];
    }
    return snap;
  }
}
