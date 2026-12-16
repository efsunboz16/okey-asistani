// Sentetik (ya da kaydedilmiş) oyun gözlemlerinden olay algılamayı ölçer (ADR 0011 madde 6).
//
//   node scripts/eval-events.ts [../vision/data/gamevideo]
//
// Her oyun klasöründe truth.json ve obs.jsonl beklenir (python -m vision.perception.observe).
// Olayları uygulamadaki kodun aynısı çıkarır (src/vision/pipeline.ts).
//
// Uçtan uca gecikme = olayın üretildiği kare − elin kadrajdan çıktığı kare
//                     + o karenin telefonda işlenme süresi (Faz 9: ~150 ms)
//                     + öneri ekranı (Faz 7: V2 girişten ekrana en çok 183 ms).

import { existsSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

import { tileName } from '../src/model/tiles.ts';
import type { Observation } from '../src/vision/observation.ts';
import { VisionPipeline } from '../src/vision/pipeline.ts';
import { type TimedEvent, matchEvents, percentile } from '../src/vision/score.ts';
import { type Card, multisetDiff, setupFrom } from '../src/vision/table.ts';
import type { Zones } from '../src/vision/zones.ts';

const PHONE_FRAME_MS = 150;
const ADVICE_MS = 183;
const LIMIT_MS = 1500;
const CARD_WINDOW: [number, number] = [-2000, 4000];

interface Truth {
  set: string;
  starting_seat: number;
  zones: Zones;
  gosterge: number;
  hand: number[];
  start_t: number;
  events: TimedEvent[];
}

/** Yanlış okunup sorulmayan kurulum taşları (kurulum ekranı yalnız emin olunmayanları sorar). */
function silentSetupErrors(truth: Truth, setup: ReturnType<typeof setupFrom>): number {
  const unsure = [...setup.unsure];
  const wrong = multisetDiff(truth.hand, setup.hand).added.filter((t) => {
    const i = unsure.indexOf(t);
    if (i >= 0) unsure.splice(i, 1);
    return i < 0;
  }).length;
  return wrong + (setup.gosterge !== truth.gosterge && !setup.gostergeUnsure ? 1 : 0);
}

const root = process.argv[2] ?? join(import.meta.dirname, '..', '..', 'vision', 'data', 'gamevideo');
const games = readdirSync(root, { withFileTypes: true })
  .filter((d) => d.isDirectory() && existsSync(join(root, d.name, 'obs.jsonl')))
  .map((d) => d.name)
  .sort();

const rows = [];
const allLatency: number[] = [];
let total = 0;
let missed = 0;
let extra = 0;
let silent = 0;
let cardsTotal = 0;
let setupOk = 0;
let setupSilent = 0;
let setupAsked = 0;
const kinds: Record<string, number> = {};

for (const name of games) {
  const dir = join(root, name);
  const truth = JSON.parse(readFileSync(join(dir, 'truth.json'), 'utf8')) as Truth;
  const p = new VisionPipeline(truth.zones);
  const out: TimedEvent[] = [];
  const cards: { t: number; card: Card }[] = [];
  let setup: ReturnType<typeof setupFrom> | null = null;
  for (const line of readFileSync(join(dir, 'obs.jsonl'), 'utf8').split('\n')) {
    if (!line.trim()) continue;
    const o = JSON.parse(line) as Observation;
    const r = p.push(o);
    if (!setup && o.t >= truth.start_t) {
      setup = setupFrom(p.snapshot());
      // Kurulum ekranı emin olunmayan taşları sorar; kullanıcı onlarını düzeltir. Sessiz bir
      // okuma hatası varsa okunan el (hatasıyla) kullanılır.
      p.start(truth.starting_seat, silentSetupErrors(truth, setup) === 0 ? truth.hand : setup.hand);
      continue;
    }
    for (const e of r.events) out.push({ ...e, t: o.t });
    for (const c of r.cards) cards.push({ t: o.t, card: c });
  }
  const m = matchEvents(truth.events, out);
  const lat = m.pairs.map(([a, b]) => b.t - a.t + PHONE_FRAME_MS + ADVICE_MS);
  allLatency.push(...lat);
  const errors = [...m.missed, ...m.extra];
  const uncovered = errors.filter(
    (e) => !cards.some((c) => c.t - e.t >= CARD_WINDOW[0] && c.t - e.t <= CARD_WINDOW[1]),
  );
  const handDiff = setup ? multisetDiff(truth.hand, setup.hand) : null;
  const ok = !!setup && setup.gosterge === truth.gosterge && handDiff!.added.length + handDiff!.removed.length === 0;
  const silentSetup = setup ? silentSetupErrors(truth, setup) : 1;
  for (const c of cards) kinds[c.card.kind] = (kinds[c.card.kind] ?? 0) + 1;
  total += truth.events.length;
  missed += m.missed.length;
  extra += m.extra.length;
  silent += uncovered.length;
  cardsTotal += cards.length;
  setupOk += ok ? 1 : 0;
  setupSilent += silentSetup;
  setupAsked += setup ? setup.unsure.length + (setup.gostergeUnsure ? 1 : 0) : 0;
  const fmt = (e: TimedEvent) => `${e.t}:${e.type}/${e.seat}/${e.tile < 0 ? '?' : tileName(e.tile)}`;
  rows.push({
    name,
    set: truth.set,
    events: truth.events.length,
    missed: m.missed.length,
    extra: m.extra.length,
    silent: uncovered.length,
    cards: cards.length,
    setup_ok: ok,
    setup_silent: silentSetup,
    setup_asked: setup ? setup.unsure.length + (setup.gostergeUnsure ? 1 : 0) : 0,
    setup_diff: handDiff,
    latency_p50: percentile(lat, 0.5),
    latency_max: Math.max(0, ...lat),
    missed_events: m.missed.map(fmt),
    extra_events: m.extra.map(fmt),
    card_texts: cards.slice(0, 12).map((c) => `${c.t}: ${c.card.text}`),
  });
  console.log(
    `${name} ${truth.set.padEnd(13)} olay ${truth.events.length}  kaçan ${m.missed.length}  yanlış ${m.extra.length}  ` +
      `sessiz ${uncovered.length}  kart ${cards.length}  kurulum ${ok ? 'doğru' : silentSetup ? 'SESSİZ HATA' : 'soruldu'}  gecikme p50 ${percentile(lat, 0.5)} ms`,
  );
}

const pct = (a: number, b: number) => (b ? Math.round((10000 * a) / b) / 100 : 0);
const summary = {
  games: games.length,
  events: total,
  missed_pct: pct(missed, total),
  false_pct: pct(extra, total),
  silent_errors: silent,
  errors: missed + extra,
  cards_per_game: games.length ? Math.round((10 * cardsTotal) / games.length) / 10 : 0,
  card_kinds: kinds,
  setup_ok: `${setupOk}/${games.length}`,
  setup_silent_errors: setupSilent,
  setup_asked_per_game: games.length ? Math.round((10 * setupAsked) / games.length) / 10 : 0,
  latency_ms: {
    p50: percentile(allLatency, 0.5),
    p90: percentile(allLatency, 0.9),
    max: Math.max(0, ...allLatency),
    within_limit_pct: pct(allLatency.filter((x) => x <= LIMIT_MS).length, allLatency.length),
  },
  assumptions: { phone_frame_ms: PHONE_FRAME_MS, advice_ms: ADVICE_MS },
};
writeFileSync(join(root, 'eval.json'), JSON.stringify({ summary, games: rows }, null, 2));
console.log(JSON.stringify(summary, null, 2));
