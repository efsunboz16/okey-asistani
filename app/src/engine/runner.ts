// Karar hesabının sıralayıcısı (ADR 0013): aynı anda en çok bir hesap; çalışırken gelen istekten
// yalnız en sonuncusu saklanır. Biten hesabın anahtarı en son istekle aynı değilse sonucu atılır.
// Yerel modülden bağımsızdır; iş, Promise döndüren bir işlev olarak verilir.

export type Delivery<T> = { ok: true; value: T } | { ok: false; error: string };

interface Req<T> {
  key: string;
  job: () => Promise<T>;
  deliver: (d: Delivery<T>) => void;
}

export class DecisionRunner<T> {
  private running: Req<T> | null = null;
  private pending: Req<T> | null = null;
  private disposed = false;

  get busy(): boolean {
    return this.running !== null;
  }

  request(key: string, job: () => Promise<T>, deliver: (d: Delivery<T>) => void): void {
    if (this.disposed) return;
    const req = { key, job, deliver };
    if (!this.running) return this.start(req);
    if (this.running.key === key) {
      // Aynı hesap zaten sürüyor: bekleyen eski istek gereksiz, teslim en son alıcıya.
      this.pending = null;
      this.running.deliver = deliver;
    } else this.pending = req;
  }

  dispose(): void {
    this.disposed = true;
    this.pending = null;
  }

  private start(req: Req<T>): void {
    this.running = req;
    let p: Promise<T>;
    try {
      p = req.job();
    } catch (e) {
      p = Promise.reject(e);
    }
    p.then(
      (value) => this.finish({ ok: true, value }),
      (e: unknown) => this.finish({ ok: false, error: e instanceof Error ? e.message : String(e) }),
    );
  }

  private finish(d: Delivery<T>): void {
    const done = this.running!;
    this.running = null;
    if (this.disposed) return;
    const next = this.pending;
    this.pending = null;
    if (next) return this.start(next); // sonuç eskidi
    done.deliver(d);
  }
}

/** JS iş parçacığının en uzun bekleyişi: düzenli bir zamanlayıcının gecikmesinden ölçülür. */
export class LagProbe {
  private prev: number | null = null;
  private max = 0;
  private readonly intervalMs: number;

  constructor(intervalMs: number) {
    this.intervalMs = intervalMs;
  }

  tick(now: number): void {
    if (this.prev !== null) this.max = Math.max(this.max, now - this.prev - this.intervalMs);
    this.prev = now;
  }

  get maxLagMs(): number {
    return this.max;
  }
}
