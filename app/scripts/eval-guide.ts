// Kamera üstü atış vurgusunun isabetini ölçer (ADR 0012 §5).
//
//   node scripts/eval-guide.ts [../vision/data/gamevideo-test]
//
// Her benim atışımdan önce, el atış için kadraja girmeden hemen önceki karede, uygulamanın
// targetsFor işlevi atılacak taşı nerede vurgulardı? Vurgulanan kutunun merkezi, o anda gerçekten
// o taşı taşıyan bir ıstaka yuvasının merkezine yarım taş boyundan yakınsa isabettir.
// Vurgu bilerek çizilmediyse (düşük güven, soru bekliyor, olay onay bekliyor, taş görünmüyor)
// çekimser sayılır. Sorular ve bekleyen olaylar uygulamadaki gibi ReviewQueue'dan geçer:
// onay bekleyen olay varken oyun durumu eski olduğundan uygulama hiç vurgu çizmez.
//
// İki kullanıcı varsayımıyla ölçülür:
//   - cevapsız: doğrulama sorularını hiç cevaplamıyor (en kötü durum),
//   - cevaplı: her soruyu ANSWER_MS içinde doğru cevaplıyor (uygulamada "Doğru/Düzelt").
// Gerekenler: truth.json (rack_truth ile; python -m vision.synth.racktruth) ve obs.jsonl.

import { existsSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

import { targetsFor } from '../src/guide/targets.ts';
import { EV } from '../src/model/session.ts';
import { type Box, centerOf } from '../src/vision/observation.ts';
import type { Observation } from '../src/vision/observation.ts';
import { VisionPipeline } from '../src/vision/pipeline.ts';
import { ReviewQueue } from '../src/vision/review.ts';
import type { Snapshot } from '../src/vision/table.ts';
import type { Zones } from '../src/vision/zones.ts';

interface RackTruth {
  t: number;
  slots: [number, number, number][];
}
interface Truth {
  set: string;
  starting_seat: number;
  w: number;
  h: number;
  zones: Zones;
  hand: number[];
  start_t: number;
  events: { type: number; seat: number; tile: number; t: number }[];
  rack_truth?: RackTruth[];
}

/** Elin bir kare kaçırılmasına pay: iki kare. */
const SLACK_MS = 300;
/** "Cevaplı" varsayımında kullanıcının soruyu cevaplama süresi. */
const ANSWER_MS = 3000;

interface Counts {
  hit: number;
  wrong: number;
  abstain: number;
  reasons: Record<string, number>;
  wrongs: string[];
}

function rackAt(rt: RackTruth[], t: number): RackTruth {
  return [...rt].reverse().find((s) => s.t <= t) ?? rt[0];
}

/** Normalize kutunun merkezine en yakın yuvadaki taş; yuva merkezi yarım kutu boyundan uzaksa null. */
function slotTile(r: RackTruth, b: Box): number | null {
  const [cx, cy] = centerOf(b);
  let best: [number, number, number] | null = null;
  let bestD = Infinity;
  for (const s of r.slots) {
    if (Math.abs(s[0] - cx) >= b[2] / 2 || Math.abs(s[1] - cy) >= b[3] / 2) continue;
    const d = Math.hypot(s[0] - cx, s[1] - cy);
    if (d < bestD) {
      best = s;
      bestD = d;
    }
  }
  return best ? best[2] : null;
}

function evalGame(name: string, truth: Truth, lines: string[], answerMs: number | null): Counts {
  const rt = truth.rack_truth!;
  const discards = truth.events.filter((e) => e.seat === 0 && e.type === EV.DISCARD);
  const p = new VisionPipeline(truth.zones);
  const review = new ReviewQueue();
  const seenAt = new Map<number, number>(); // soru id → ilk görüldüğü an
  const c: Counts = { hit: 0, wrong: 0, abstain: 0, reasons: {}, wrongs: [] };
  let started = false;
  type Calm = { t: number; snap: Snapshot; asked: Set<number>; waiting: number };
  let calm: Calm | null = null; // son elsiz kare
  let preHand: Calm | null = null; // el girmeden önceki son elsiz kare
  let wasHand = false;
  let next = 0;
  for (const line of lines) {
    const o = JSON.parse(line) as Observation;
    const r = p.push(o);
    if (!started && o.t >= truth.start_t) {
      p.start(truth.starting_seat, truth.hand);
      started = true;
    }
    if (r.accepted || r.events.length || r.cards.length) review.push(r);
    for (const q of review.questions) if (!seenAt.has(q.id)) seenAt.set(q.id, o.t);
    if (answerMs !== null) {
      // CameraPanel.answer ile aynı: doğruysa okuma sabitlenir, yanlışsa durum ve iz düzeltilir.
      for (const q of [...review.questions]) {
        if (o.t - seenAt.get(q.id)! < answerMs) continue;
        const tr = q.track === undefined ? undefined : p.tracker.tracks.find((x) => x.id === q.track);
        const b = tr?.box;
        const real = b ? slotTile(rackAt(rt, o.t), [b[0] / o.w, b[1] / o.h, b[2] / o.w, b[3] / o.h]) : null;
        const res = review.answer(q.id, real);
        if (res.retag) {
          p.game?.retag(res.retag.old, res.retag.tile);
          if (tr) p.tracker.correct(tr.id, res.retag.tile);
        } else if (tr) p.tracker.correct(tr.id, q.tile);
      }
    }
    if (!o.el) calm = { t: o.t, snap: p.snapshot(), asked: review.askedTracks(), waiting: review.waiting.length };
    if (o.el && !wasHand) preHand = calm;
    wasHand = o.el;
    while (next < discards.length && o.t >= discards[next].t) {
      const e = discards[next++];
      if (!started || !preHand) continue;
      const pre = preHand;
      const tg = pre.waiting ? [] : targetsFor({ kind: 'at', tile: e.tile }, pre.snap, truth.zones, pre.asked);
      if (tg.length === 0 || tg[0].kind !== 'at') {
        c.abstain++;
        const same = [...pre.snap.rack[0], ...pre.snap.rack[1]].filter((x) => x.tile === e.tile);
        const why = pre.waiting
          ? 'olay bekliyor'
          : same.length === 0
            ? 'görünmüyor'
            : same.every((x) => pre.asked.has(x.track))
              ? 'soru'
              : 'düşük güven';
        c.reasons[why] = (c.reasons[why] ?? 0) + 1;
        continue;
      }
      // El kareyi bir an kaçırırsa "elsiz" son kare, taşın kalkmaya başladığı kare olabilir: vurgu
      // taşın SLACK_MS önceki yerini gösterir. O aralıkta geçerli ıstaka kayıtlarının biri yeter.
      const recs = [rackAt(rt, pre.t - SLACK_MS), ...rt.filter((s) => s.t > pre.t - SLACK_MS && s.t <= pre.t)];
      if (recs.some((rec) => slotTile(rec, tg[0].kind === 'at' ? tg[0].box : [0, 0, 0, 0]) === e.tile)) c.hit++;
      else {
        c.wrong++;
        c.wrongs.push(`${name} t=${e.t} taş ${e.tile}`);
      }
    }
  }
  return c;
}

const root = process.argv[2] ?? join(import.meta.dirname, '..', '..', 'vision', 'data', 'gamevideo-test');
const games = readdirSync(root, { withFileTypes: true })
  .filter((d) => d.isDirectory() && existsSync(join(root, d.name, 'obs.jsonl')))
  .map((d) => d.name)
  .sort();

const modes = { cevapsiz: null, cevapli: ANSWER_MS } as const;
const totals: Record<string, Counts> = {};
const rows = [];
for (const name of games) {
  const dir = join(root, name);
  const truth = JSON.parse(readFileSync(join(dir, 'truth.json'), 'utf8')) as Truth;
  if (!truth.rack_truth) throw new Error(`${name}: rack_truth yok (python -m vision.synth.racktruth)`);
  const lines = readFileSync(join(dir, 'obs.jsonl'), 'utf8').split('\n').filter((l) => l.trim());
  const row: Record<string, unknown> = { name, set: truth.set };
  const parts: string[] = [];
  for (const [mode, ms] of Object.entries(modes)) {
    const c = evalGame(name, truth, lines, ms);
    const t = (totals[mode] ??= { hit: 0, wrong: 0, abstain: 0, reasons: {}, wrongs: [] });
    t.hit += c.hit;
    t.wrong += c.wrong;
    t.abstain += c.abstain;
    for (const [k, v] of Object.entries(c.reasons)) t.reasons[k] = (t.reasons[k] ?? 0) + v;
    t.wrongs.push(...c.wrongs);
    row[mode] = { hit: c.hit, wrong: c.wrong, abstain: c.abstain };
    parts.push(`${mode}: isabet ${c.hit} yanlış ${c.wrong} çekimser ${c.abstain}`);
  }
  rows.push(row);
  console.log(`${name} ${truth.set.padEnd(13)} ${parts.join('  |  ')}`);
}

const summary: Record<string, unknown> = { games: games.length };
for (const [mode, t] of Object.entries(totals)) {
  const n = t.hit + t.wrong + t.abstain;
  const pct = (a: number) => (n ? Math.round((10000 * a) / n) / 100 : 0);
  summary[mode] = {
    discards: n,
    hit_pct: pct(t.hit),
    wrong_pct: pct(t.wrong),
    abstain_pct: pct(t.abstain),
    abstain_reasons: t.reasons,
    wrongs: t.wrongs,
  };
}
summary.assumptions = { slack_ms: SLACK_MS, answer_ms: ANSWER_MS };
console.log(JSON.stringify(summary, null, 2));
writeFileSync(join(root, 'eval-guide.json'), JSON.stringify({ summary, games: rows }, null, 2));
