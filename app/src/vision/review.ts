// Doğrulama sırası (ADR 0011 madde 5): düşük güvenli taşı içeren olay, kullanıcı yanıtlayana kadar
// oturuma yazılmaz. Sıra kuralı bozulmasın diye ondan sonraki olaylar da bekler. Diğer kartlar
// bilgi kartıdır (beklenmeyen değişiklik, taş sayısı); olay akışını durdurmaz.

import type { Card, GameEvent, StepResult } from './table.ts';

export interface Question {
  id: number;
  tile: number;
  track?: number;
  text: string;
}

export interface Answer {
  ready: GameEvent[];
  /** Düzeltme: bilinen durumda ve izde taş değiştirilir, kırpıntı etiketli veri olur. */
  retag?: { old: number; tile: number; track?: number };
}

export class ReviewQueue {
  /** Yanıt bekleyen sorular. */
  questions: Question[] = [];
  /** Kapatılana kadar gösterilen bilgi kartları. */
  notices: Card[] = [];
  /** Oturuma henüz yazılmamış olaylar (sıralı). */
  waiting: GameEvent[] = [];
  private nextId = 1;

  /** Adım sonucunu ekler; hemen işlenebilecek olayları döndürür. */
  push(r: StepResult): GameEvent[] {
    for (const c of r.cards) {
      if (c.kind === 'dusuk_guven' && c.tiles?.length) {
        if (this.questions.some((q) => q.track !== undefined && q.track === c.track)) continue;
        this.questions.push({ id: this.nextId++, tile: c.tiles[0], track: c.track, text: c.text });
      } else this.notices.push(c);
    }
    this.waiting.push(...r.events);
    return this.flush();
  }

  /** ``tile`` null: okunan doğru. Değilse doğru taş. */
  answer(id: number, tile: number | null): Answer {
    const q = this.questions.find((x) => x.id === id);
    if (!q) return { ready: [] };
    this.questions = this.questions.filter((x) => x.id !== id);
    let retag: Answer['retag'];
    if (tile !== null && tile !== q.tile) {
      this.waiting = this.waiting.map((e) => (e.tile === q.tile ? { ...e, tile } : e));
      retag = { old: q.tile, tile, track: q.track };
    }
    return retag ? { ready: this.flush(), retag } : { ready: this.flush() };
  }

  /** Cevaplanmamış soruların izleri: bu izler kamera üstünde vurgulanmaz (ADR 0012 §3). */
  askedTracks(): Set<number> {
    return new Set(this.questions.flatMap((q) => (q.track === undefined ? [] : [q.track])));
  }

  /** Masa durumu baştan kuruldu (elle giriş, geri alma): eski duruma ait bekleyen olaylar geçersiz. */
  dropWaiting(): void {
    this.waiting = [];
  }

  dismiss(index: number): void {
    this.notices = this.notices.filter((_, i) => i !== index);
  }

  private flush(): GameEvent[] {
    const blocked = new Set(this.questions.map((q) => q.tile));
    const stop = this.waiting.findIndex((e) => e.tile >= 0 && blocked.has(e.tile));
    const n = stop < 0 ? this.waiting.length : stop;
    return this.waiting.splice(0, n);
  }
}
