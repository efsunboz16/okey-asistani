import assert from 'node:assert/strict';
import { test } from 'node:test';

import { DecisionRunner, LagProbe, type Delivery } from './runner.ts';

function deferred<T>() {
  let resolve!: (v: T) => void;
  let reject!: (e: unknown) => void;
  const promise = new Promise<T>((a, b) => {
    resolve = a;
    reject = b;
  });
  return { promise, resolve, reject };
}

const flush = () => new Promise((r) => setTimeout(r, 0));

test('tek istek teslim edilir', async () => {
  const r = new DecisionRunner<string>();
  const got: Delivery<string>[] = [];
  r.request('a', () => Promise.resolve('A'), (d) => got.push(d));
  await flush();
  assert.deepEqual(got, [{ ok: true, value: 'A' }]);
  assert.equal(r.busy, false);
});

test('çalışırken gelen istekler: yalnız en sonuncusu başlar', async () => {
  const r = new DecisionRunner<string>();
  const a = deferred<string>();
  const started: string[] = [];
  const got: Delivery<string>[] = [];
  const job = (k: string, p?: Promise<string>) => () => {
    started.push(k);
    return p ?? Promise.resolve(k.toUpperCase());
  };
  r.request('a', job('a', a.promise), (d) => got.push(d));
  r.request('b', job('b'), (d) => got.push(d));
  r.request('c', job('c'), (d) => got.push(d));
  assert.deepEqual(started, ['a']);
  assert.equal(r.busy, true);
  a.resolve('A');
  await flush();
  assert.deepEqual(started, ['a', 'c']);
  assert.deepEqual(got, [{ ok: true, value: 'C' }]);
});

test('bitince anahtar değiştiyse sonuç atılır ve en son istek başlar', async () => {
  const r = new DecisionRunner<string>();
  const a = deferred<string>();
  const got: Delivery<string>[] = [];
  r.request('a', () => a.promise, (d) => got.push(d));
  r.request('b', () => Promise.resolve('B'), (d) => got.push(d));
  a.resolve('A');
  await flush();
  assert.deepEqual(got, [{ ok: true, value: 'B' }]);
});

test('iş reddedilirse hata teslim edilir', async () => {
  const r = new DecisionRunner<string>();
  const got: Delivery<string>[] = [];
  r.request('a', () => Promise.reject(new Error('bozuk')), (d) => got.push(d));
  await flush();
  assert.deepEqual(got, [{ ok: false, error: 'bozuk' }]);
  assert.equal(r.busy, false);
});

test('dispose sonrası teslim yok', async () => {
  const r = new DecisionRunner<string>();
  const a = deferred<string>();
  const got: Delivery<string>[] = [];
  r.request('a', () => a.promise, (d) => got.push(d));
  r.dispose();
  a.resolve('A');
  await flush();
  assert.deepEqual(got, []);
});

test('aynı anahtar yeniden istenince ikinci iş başlamaz', async () => {
  const r = new DecisionRunner<string>();
  const a = deferred<string>();
  let starts = 0;
  const got: Delivery<string>[] = [];
  const job = () => {
    starts++;
    return a.promise;
  };
  r.request('a', job, (d) => got.push(d));
  r.request('a', job, (d) => got.push(d));
  a.resolve('A');
  await flush();
  assert.equal(starts, 1);
  assert.deepEqual(got, [{ ok: true, value: 'A' }]);
});

test('LagProbe en büyük gecikmeyi tutar', () => {
  const p = new LagProbe(16);
  for (const t of [0, 16, 450, 466]) p.tick(t);
  assert.equal(p.maxLagMs, 418);
  const q = new LagProbe(16);
  q.tick(100);
  q.tick(110); // erken tick: gecikme 0
  assert.equal(q.maxLagMs, 0);
});
