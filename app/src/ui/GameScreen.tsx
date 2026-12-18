// Oyun ekranı: masa özeti, karar kartı, ıstaka dizilimi ve olay girişi.
//
// Masa durumu her olaydan sonra motorda olaylardan kurulur (analyzeTable, karar yok). Sıra bendeyse
// karar ayrıca istenir: V3 yüzlerce milisaniye sürebildiği için ekran önce "hesaplanıyor" der, karar
// bir sonraki karede gelir.

import * as Speech from 'expo-speech';
import { useEffect, useEffectEvent, useMemo, useRef, useState } from 'react';
import { ScrollView, StyleSheet, Switch, Text, Vibration, View } from 'react-native';

import { ENGINE_MODES, analyzeTable, decideTable } from '../engine';
import { DecisionRunner, LagProbe, type Delivery } from '../engine/runner';
import type { AnalyzeResult, EngineDecision, TableState } from '../engine/types';
import { guideFor } from '../guide/guide';
import { actionText, alternativeText, eventText, reasonText, searchNote, speechText } from '../model/explain';
import {
  EV,
  ME,
  SEAT_NAMES,
  adviceStats,
  flattenEvents,
  recordAdvice,
  undo,
  withEvent,
  withResult,
  type Session,
  type TableEvent,
  type WinKind,
} from '../model/session';
import { tileName } from '../model/tiles';
import type { Settings } from '../storage/files';
import type { GameEvent } from '../vision/table';
import { Button } from './Button';
import { CameraPanel, type CameraSession } from './CameraPanel';
import { GuideBanner } from './GuideBanner';
import { Rack } from './Rack';
import { TileView } from './Tile';
import { TileGrid } from './TileGrid';
import { bottomInset, colors, topInset } from './theme';

interface Props {
  session: Session;
  settings: Settings;
  onChange: (s: Session) => void;
  onSettings: (s: Settings) => void;
  onExit: () => void;
  /** Kamerayla oyun (Faz 10): olaylar kameradan gelir, elle giriş de açık kalır. */
  camera?: CameraSession;
}

interface Advice {
  key: string; // hangi olaylar ve motor ayarı için
  decision: EngineDecision | null;
  layout: number[][];
  layoutAfter: number;
  screenMs: number;
  error?: string;
}

const WIN_KINDS: { kind: WinKind; label: string }[] = [
  { kind: 'normal', label: 'Normal' },
  { kind: 'okey', label: 'Okey atarak' },
  { kind: 'cift', label: 'Çift' },
  { kind: 'okey_cift', label: 'Okey atarak çift' },
];

const KEY_WIN_KIND: Record<string, WinKind> = {
  bitir_normal: 'normal',
  bitir_okey_atarak: 'okey',
  bitir_cift: 'cift',
  bitir_okey_atarak_cift: 'okey_cift',
};

export function GameScreen({ session, settings, onChange, onSettings, onExit, camera }: Props) {
  const analysis = useMemo(() => analyzeTable(session.setup, session.events), [session.setup, session.events]);
  const [error, setError] = useState<string | null>(null);
  const [winMode, setWinMode] = useState(false);
  const [winKind, setWinKind] = useState<WinKind>('normal');
  const [picked, setPicked] = useState<number | null>(null);
  const [advice, setAdvice] = useState<Advice | null>(null);
  const inputAt = useRef(0); // son olay girişinin zamanı (giriş → karar ekranı süresi için)
  // Karar beklenirken JS'in en uzun bekleyişi (ADR 0013): 16 ms'lik zamanlayıcının gecikmesi.
  const probe = useRef<{ probe: LagProbe; id: ReturnType<typeof setInterval> } | null>(null);
  const [lag, setLag] = useState<{ key: string; ms: number } | null>(null);
  const [runner] = useState(() => new DecisionRunner<AnalyzeResult>());
  const [waiting, setWaiting] = useState(0); // onay bekleyen kamera olayı

  const n = session.events.length;
  const state = analysis.ok ? analysis.state : null;
  const myTurn = state !== null && state.turnSeat === ME && state.phase !== 'finished';
  // Anahtar olayların içeriğinden: geri alıp aynı sayıda başka olay girilince eski karar kullanılmasın.
  const key = `${flattenEvents(session.events).join()}|${settings.mode}|${settings.budgetMs}`;
  const current = advice && advice.key === key ? advice : null;
  const thinking = myTurn && !current;

  // Karar teslim edildi: bir tick sonra ölçer durur.
  function finishProbe(at: string) {
    const p = probe.current;
    if (!p) return;
    probe.current = null;
    setTimeout(() => {
      p.probe.tick(performance.now());
      clearInterval(p.id);
      setLag({ key: at, ms: Math.round(p.probe.maxLagMs) });
    }, 0);
  }

  // Yalnız istenen durum hâlâ ekrandaysa çağrılır; session ve settings günceldir.
  const deliver = useEffectEvent((d: Delivery<AnalyzeResult>) => {
    // Yalnız bir olay girişinin ardından gelen karar ölçülür (ayar değişince yeniden hesap ölçülmez).
    const screenMs = inputAt.current > 0 ? performance.now() - inputAt.current : 0;
    inputAt.current = 0;
    finishProbe(key);
    const r: AnalyzeResult = d.ok ? d.value : { ok: false, error: d.error, index: -2 };
    if (!r.ok) {
      setAdvice({ key, decision: null, layout: [], layoutAfter: -1, screenMs, error: r.error });
      return;
    }
    setAdvice({ key, decision: r.decision, layout: r.layout, layoutAfter: r.layoutAfter, screenMs });
    if (!r.decision) return;
    onChange(
      recordAdvice(session, {
        eventIndex: n,
        engine: r.decision.engine,
        action: r.decision.action,
        key: r.decision.key,
        ms: r.decision.ms,
        screenMs: screenMs > 0 ? screenMs : undefined,
      }),
    );
    if (settings.sound && waiting === 0) {
      Speech.stop();
      Speech.speak(speechText(r.decision), { language: 'tr-TR' });
    }
  });

  const request = useEffectEvent((live: () => boolean) => {
    const { mode, budgetMs } = settings;
    runner.request(
      key,
      () => decideTable(session.setup, session.events, mode, budgetMs),
      (d) => {
        if (live()) deliver(d);
      },
    );
  });

  useEffect(() => {
    if (!myTurn) return;
    let live = true;
    const lp = new LagProbe(16);
    lp.tick(performance.now());
    const tick = setInterval(() => lp.tick(performance.now()), 16);
    probe.current = { probe: lp, id: tick };
    request(() => live);
    return () => {
      live = false;
      clearInterval(tick);
      if (probe.current?.id === tick) probe.current = null;
    };
  }, [key, myTurn]);

  // Sıra bana geçtiğinde bir kez titreşim (ADR 0012 §4).
  const wasMyTurn = useRef(myTurn);
  useEffect(() => {
    if (myTurn && !wasMyTurn.current && settings.vibrate) Vibration.vibrate(150);
    wasMyTurn.current = myTurn;
  }, [myTurn, settings.vibrate]);

  // Kameranın masa durumu oturumdan yeniden kurulur (elle giriş, geri alma, kabul edilmeyen olay).
  function resyncCamera(events: readonly Omit<TableEvent, 'at'>[]) {
    camera?.pipeline.start(session.setup.startingSeat, session.setup.hand, events);
    camera?.review.dropWaiting();
    setWaiting(0);
  }

  function commit(ev: Omit<TableEvent, 'at'>, kind: WinKind = 'normal') {
    if (commitAll([ev], kind) && camera) resyncCamera([...session.events, ev]);
  }

  // Kameradan gelen olaylar: ilk kabul edilmeyende durulur, kamera oturuma eşitlenir.
  function commitCamera(evs: GameEvent[]) {
    const ok = commitAll(evs);
    if (!ok) resyncCamera(session.events);
  }

  function commitAll(evs: Omit<TableEvent, 'at'>[], kind: WinKind = 'normal'): boolean {
    const now = new Date();
    let next = session;
    for (const ev of evs) next = withEvent(next, ev, now);
    const r = analyzeTable(next.setup, next.events);
    if (!r.ok) {
      setError(camera ? `Kamera olayı kabul edilmedi: ${r.error}` : r.error);
      return false;
    }
    setError(null);
    setWinMode(false);
    setPicked(null);
    inputAt.current = performance.now();
    if (r.state.phase === 'finished') {
      next = withResult(
        next,
        r.state.outcome === 'bitis'
          ? { outcome: 'bitis', winner: r.state.winner, winKind: kind }
          : { outcome: 'berabere', winner: -1 },
        now,
      );
    }
    onChange(next);
    return true;
  }

  function back() {
    setError(null);
    setWinMode(false);
    setPicked(null);
    inputAt.current = 0;
    const prev = undo(session);
    onChange(prev);
    if (camera) resyncCamera(prev.events);
  }

  if (!analysis.ok || !state) {
    return (
      <View style={[styles.screen, styles.pad]}>
        <Text style={styles.error}>Kayıtlı oyun okunamadı: {analysis.ok ? '' : analysis.error}</Text>
        {n > 0 ? <Button title="Son olayı geri al" onPress={back} /> : null}
        <Button title="Ana sayfa" onPress={onExit} />
      </View>
    );
  }

  const layout = current?.layout.length ? current.layout : analysis.layout;
  const layoutAfter = current?.layout.length ? current.layoutAfter : -1;
  const last = n > 0 ? session.events[n - 1] : null;
  const guide = guideFor(state, current?.decision ?? null, current?.error, waiting);

  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content} keyboardShouldPersistTaps="handled">
      <GuideBanner guide={guide} large={settings.largeText} />
      <Header state={state} settings={settings} onSettings={onSettings} onExit={onExit} />
      {camera && state.phase !== 'finished' ? (
        <CameraPanel
          camera={camera}
          okey={state.okey}
          onEvents={commitCamera}
          onWaiting={setWaiting}
          guide={guide}
          layout={analysis.layout}
          myTurn={myTurn}
        />
      ) : null}
      <Opponents state={state} />

      {state.phase === 'finished' ? (
        <ResultCard session={session} state={state} />
      ) : waiting > 0 ? (
        // Masa durumu eski: hamle önerisi gösterilmez (bant soruya yönlendirir).
        <View style={[styles.card, styles.decision]}>
          <Text style={styles.decisionLabel}>ÖNERİ</Text>
          <Text style={styles.onFelt}>Kameranın sorusu cevaplanınca öneri gelir.</Text>
        </View>
      ) : myTurn ? (
        <DecisionCard advice={current} thinking={thinking} settings={settings} lagMs={lag?.key === key ? lag.ms : null} />
      ) : null}

      <View style={styles.card}>
        <Text style={styles.cardTitle}>
          {layoutAfter >= 0 ? `Istaka dizilimi (${tileName(layoutAfter)} atılınca)` : 'Istakam'}
        </Text>
        <Rack
          groups={layout}
          okey={state.okey}
          highlight={picked ?? undefined}
          onPressTile={myTurn && state.phase === 'discard' ? (t) => setPicked(t) : undefined}
        />
        {layoutAfter >= 0 ? (
          <View style={styles.row}>
            <Text style={styles.muted}>Atılacak:</Text>
            <TileView tile={layoutAfter} size="sm" okey={state.okey} />
          </View>
        ) : null}
      </View>

      <View style={styles.card}>
        <Text style={styles.cardTitle} testID="turn-label">
          {state.phase === 'finished'
            ? 'Oyun bitti'
            : `Sıra: ${SEAT_NAMES[state.turnSeat]} — ${state.phase === 'draw' ? 'çekiyor' : 'atıyor'}`}
        </Text>
        {error ? (
          <Text style={styles.error} testID="input-error">
            {error}
          </Text>
        ) : null}
        <InputPanel
          state={state}
          decision={current?.decision ?? null}
          picked={picked}
          winMode={winMode}
          winKind={winKind}
          onWinMode={(on) => {
            setWinMode(on);
            setWinKind('normal');
          }}
          onWinKind={setWinKind}
          onCommit={commit}
          onExit={onExit}
        />
        {last ? (
          <Button title={`Geri al: ${eventText(last)}`} kind="ghost" onPress={back} testID="undo" />
        ) : null}
      </View>

      <RecentEvents events={session.events} />
    </ScrollView>
  );
}

function Header({
  state,
  settings,
  onSettings,
  onExit,
}: {
  state: TableState;
  settings: Settings;
  onSettings: (s: Settings) => void;
  onExit: () => void;
}) {
  return (
    <View style={styles.header}>
      <View style={styles.row}>
        <View style={styles.center}>
          <TileView tile={state.gosterge} size="sm" />
          <Text style={styles.tiny}>gösterge</Text>
        </View>
        <View style={styles.center}>
          <TileView tile={state.okey} size="sm" okey={state.okey} />
          <Text style={styles.tiny}>okey</Text>
        </View>
        <View style={styles.center}>
          <Text style={styles.pile} testID="pile-count">
            {state.pile}
          </Text>
          <Text style={styles.tiny}>deste</Text>
        </View>
      </View>
      <View style={styles.row}>
        <View style={styles.center}>
          <Switch
            value={settings.mode === 'v3'}
            onValueChange={(v) => onSettings({ ...settings, mode: v ? 'v3' : 'v2' })}
            testID="toggle-v3"
          />
          <Text style={styles.tiny}>derin</Text>
        </View>
        <View style={styles.center}>
          <Switch
            value={settings.sound}
            onValueChange={(v) => {
              if (!v) Speech.stop();
              onSettings({ ...settings, sound: v });
            }}
            testID="toggle-sound"
          />
          <Text style={styles.tiny}>ses</Text>
        </View>
        <Button title="Çık" kind="ghost" onPress={onExit} testID="exit" />
      </View>
    </View>
  );
}

function Opponents({ state }: { state: TableState }) {
  return (
    <View style={styles.opponents}>
      {[3, 2, 1].map((seat) => {
        const pile = state.discards[seat];
        const active = state.turnSeat === seat && state.phase !== 'finished';
        return (
          <View key={seat} style={[styles.opponent, active && styles.opponentActive]} testID={`seat-${seat}`}>
            <Text style={[styles.oppName, active && styles.oppNameActive]}>
              {SEAT_NAMES[seat]} · {state.handSizes[seat]}
            </Text>
            <View style={styles.oppDiscards}>
              {pile.length === 0 ? (
                <Text style={styles.tinyLight}>atık yok</Text>
              ) : (
                pile.slice(-3).map((t, i) => <TileView key={i} tile={t} size="sm" okey={state.okey} />)
              )}
            </View>
            {state.known[seat].length > 0 ? (
              <Text style={styles.tinyLight} numberOfLines={2}>
                elinde: {state.known[seat].map(tileName).join(', ')}
              </Text>
            ) : null}
            {state.gostergeShownBy === seat ? <Text style={styles.tinyLight}>gösterge gösterdi</Text> : null}
          </View>
        );
      })}
    </View>
  );
}

function DecisionCard({
  advice,
  thinking,
  settings,
  lagMs,
}: {
  advice: Advice | null;
  thinking: boolean;
  settings: Settings;
  lagMs: number | null;
}) {
  const [why, setWhy] = useState(false);
  if (thinking || !advice) {
    return (
      <View style={[styles.card, styles.decision]}>
        <Text style={styles.decisionLabel}>ÖNERİ</Text>
        <Text style={styles.decisionText}>Hesaplanıyor…</Text>
        <Text style={styles.onFelt}>{ENGINE_MODES[settings.mode].label}</Text>
      </View>
    );
  }
  if (!advice.decision) {
    return (
      <View style={[styles.card, styles.decision]}>
        <Text style={styles.error}>{advice.error ?? 'Karar verilemedi.'}</Text>
      </View>
    );
  }
  const d = advice.decision;
  return (
    <View style={[styles.card, styles.decision]} testID="decision">
      <Text style={styles.decisionLabel}>ÖNERİ</Text>
      <View style={styles.row}>
        {d.action.tile >= 0 ? <TileView tile={d.action.tile} size="lg" /> : null}
        <Text style={[styles.decisionText, settings.largeText && styles.large]} testID="decision-text">
          {actionText(d.action)}
        </Text>
      </View>
      <Button title={why ? 'Gizle' : 'Neden?'} kind="ghostLight" onPress={() => setWhy(!why)} testID="why" />
      {why ? (
        <>
          <Text style={styles.reason}>{reasonText(d)}</Text>
          {d.alternatives.length > 0 ? (
            <Text style={styles.onFelt}>
              Diğer: {d.alternatives.map((a) => alternativeText(a, d.valueKind)).join(' · ')}
            </Text>
          ) : null}
          {searchNote(d) ? <Text style={styles.onFelt}>{searchNote(d)}</Text> : null}
          <Text style={styles.tinyLight} testID="decision-timing">
            {d.engine.startsWith('enginev3') ? 'V3' : 'V2'} · karar {d.ms.toFixed(d.ms < 10 ? 1 : 0)} ms
            {advice.screenMs > 0 ? ` · girişten ekrana ${Math.round(advice.screenMs)} ms` : ''}
            {lagMs !== null ? ` · arayüz en çok ${lagMs} ms bekledi` : ''}
          </Text>
        </>
      ) : null}
    </View>
  );
}

interface InputProps {
  state: TableState;
  decision: EngineDecision | null;
  picked: number | null;
  winMode: boolean;
  winKind: WinKind;
  onWinMode: (on: boolean) => void;
  onWinKind: (k: WinKind) => void;
  onCommit: (ev: Omit<TableEvent, 'at'>, kind?: WinKind) => void;
  onExit: () => void;
}

function InputPanel(p: InputProps) {
  const { state, decision, picked, onCommit } = p;
  const seat = state.turnSeat;
  if (state.phase === 'finished') {
    return <Button title="Ana sayfa" kind="primary" onPress={p.onExit} testID="home" />;
  }
  // Benim için motorun yasal hamleleri belirler (göstergenin ikinci kopyası elimde mi); rakip için
  // ilk turu ve gösterilmemiş olması yeter (kopyanın olabilirliğini Table denetler).
  const canShowGosterge =
    seat === ME
      ? state.legal.some((a) => a.type === 'gosterge')
      : !state.gostergeShown && state.firstTurn[seat];
  const showGosterge = canShowGosterge ? (
    <Button
      title={seat === ME ? 'Gösterge gösterdim' : 'Gösterge gösterdi'}
      kind={decision?.action.type === 'gosterge' ? 'primary' : 'secondary'}
      onPress={() => onCommit({ type: EV.GOSTERGE, seat, tile: -1 })}
      testID="show-gosterge"
    />
  ) : null;

  if (seat === ME && state.phase === 'draw') {
    const take = state.takeable >= 0;
    return (
      <View style={styles.panel}>
        {take ? (
          <Button
            title="Soldakini aldım"
            kind={decision?.action.type === 'take' ? 'primary' : 'secondary'}
            right={<TileView tile={state.takeable} size="sm" okey={state.okey} />}
            onPress={() => onCommit({ type: EV.TAKE, seat, tile: state.takeable })}
            testID="me-take"
          />
        ) : null}
        <Text style={styles.prompt}>Desteden çektiğim taş:</Text>
        <TileGrid
          okey={state.okey}
          enabled={(t) => state.unseen[t] > 0}
          onPick={(t) => onCommit({ type: EV.DRAW, seat, tile: t })}
          testIDPrefix="draw"
        />
        {showGosterge}
      </View>
    );
  }

  if (seat === ME) {
    const finishes = new Set(state.legal.filter((a) => a.type === 'finish').map((a) => a.tile));
    const myKind = (t: number): WinKind =>
      decision?.action.type === 'finish' && decision.action.tile === t
        ? (KEY_WIN_KIND[decision.key] ?? 'normal')
        : t === state.okey
          ? 'okey'
          : 'normal';
    return (
      <View style={styles.panel}>
        {decision?.action.type === 'discard' ? (
          <Button
            title="Önerileni attım"
            kind="primary"
            big
            right={<TileView tile={decision.action.tile} size="sm" okey={state.okey} />}
            onPress={() => onCommit({ type: EV.DISCARD, seat, tile: decision.action.tile })}
            testID="me-discard-advised"
          />
        ) : null}
        {decision?.action.type === 'finish' ? (
          <Button
            title="Bitirdim"
            kind="primary"
            big
            right={<TileView tile={decision.action.tile} size="sm" okey={state.okey} />}
            onPress={() =>
              onCommit({ type: EV.WIN, seat, tile: decision.action.tile }, myKind(decision.action.tile))
            }
            testID="me-finish-advised"
          />
        ) : null}
        <Text style={styles.prompt}>
          {picked === null ? 'Başka bir taş attıysan ıstakadan seç.' : `Seçilen: ${tileName(picked)}`}
        </Text>
        {picked !== null ? (
          <View style={styles.row}>
            <Button
              title="Bunu attım"
              onPress={() => onCommit({ type: EV.DISCARD, seat, tile: picked })}
              testID="me-discard-picked"
            />
            {finishes.has(picked) ? (
              <Button
                title="Bununla bitirdim"
                onPress={() => onCommit({ type: EV.WIN, seat, tile: picked }, myKind(picked))}
                testID="me-finish-picked"
              />
            ) : null}
          </View>
        ) : null}
        {showGosterge}
      </View>
    );
  }

  if (state.phase === 'draw') {
    return (
      <View style={styles.panel}>
        <Button
          title="Desteden çekti"
          kind="primary"
          big
          onPress={() => onCommit({ type: EV.DRAW, seat, tile: -1 })}
          testID="opp-draw"
        />
        {state.takeable >= 0 ? (
          <Button
            title="Yerden aldı"
            right={<TileView tile={state.takeable} size="sm" okey={state.okey} />}
            onPress={() => onCommit({ type: EV.TAKE, seat, tile: state.takeable })}
            testID="opp-take"
          />
        ) : null}
        {showGosterge}
      </View>
    );
  }

  const known = new Set(state.known[seat]);
  return (
    <View style={styles.panel}>
      <View style={styles.row}>
        <Text style={[styles.prompt, styles.flex]}>
          {p.winMode ? 'Hangi taşı atarak bitirdi?' : `${SEAT_NAMES[seat]} ne attı?`}
        </Text>
        <Text style={styles.muted}>Bitirdi</Text>
        <Switch value={p.winMode} onValueChange={p.onWinMode} testID="opp-win-mode" />
      </View>
      {p.winMode ? (
        <View style={styles.chips}>
          {WIN_KINDS.map((k) => (
            <Button
              key={k.kind}
              title={k.label}
              kind={p.winKind === k.kind ? 'primary' : 'secondary'}
              onPress={() => p.onWinKind(k.kind)}
            />
          ))}
        </View>
      ) : null}
      <TileGrid
        okey={state.okey}
        enabled={(t) => state.unseen[t] > 0 || known.has(t)}
        onPick={(t) => onCommit({ type: p.winMode ? EV.WIN : EV.DISCARD, seat, tile: t }, p.winKind)}
        testIDPrefix="opp"
      />
      {showGosterge}
    </View>
  );
}

function ResultCard({ session, state }: { session: Session; state: TableState }) {
  const r = session.result;
  const stats = adviceStats(session);
  const kind = WIN_KINDS.find((k) => k.kind === r?.winKind)?.label.toLocaleLowerCase('tr-TR');
  const text =
    state.outcome === 'bitis'
      ? `${SEAT_NAMES[state.winner]} ${state.winner === ME ? 'bitirdim' : 'bitirdi'}${kind ? ` (${kind})` : ''}`
      : 'Berabere: deste bitti';
  return (
    <View style={[styles.card, styles.decision]} testID="result">
      <Text style={styles.decisionLabel}>SONUÇ</Text>
      <Text style={styles.decisionText}>{text}</Text>
      <Text style={styles.onFelt}>
        {session.events.length} olay · öneriye uyulan hamle {stats.followed}/{stats.given}
      </Text>
    </View>
  );
}

function RecentEvents({ events }: { events: TableEvent[] }) {
  if (events.length === 0) return null;
  return (
    <View style={styles.card}>
      <Text style={styles.cardTitle}>Son olaylar</Text>
      {events
        .slice(-6)
        .reverse()
        .map((e, i) => (
          <Text key={events.length - i} style={styles.event}>
            {eventText(e)}
          </Text>
        ))}
    </View>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: colors.bg },
  pad: { padding: 24, paddingTop: topInset + 24, gap: 12 },
  content: { paddingTop: topInset + 4, paddingBottom: bottomInset + 16, paddingHorizontal: 12, gap: 10 },
  header: { flexDirection: 'row', justifyContent: 'space-between', alignItems: 'center' },
  row: { flexDirection: 'row', alignItems: 'center', gap: 10 },
  flex: { flex: 1 },
  center: { alignItems: 'center' },
  tiny: { fontSize: 11, color: colors.muted },
  tinyLight: { fontSize: 11, color: '#CFE3DA' },
  pile: { fontSize: 22, fontWeight: '800', color: colors.ink, minWidth: 30, textAlign: 'center' },
  opponents: { flexDirection: 'row', gap: 6 },
  opponent: {
    flex: 1,
    backgroundColor: colors.felt,
    borderRadius: 10,
    padding: 8,
    gap: 6,
    borderWidth: 2,
    borderColor: 'transparent',
  },
  opponentActive: { borderColor: colors.gold },
  oppName: { color: '#E8F2ED', fontWeight: '700', fontSize: 13 },
  oppNameActive: { color: colors.gold },
  oppDiscards: { flexDirection: 'row', gap: 2, minHeight: 32, alignItems: 'center' },
  card: { backgroundColor: colors.card, borderRadius: 12, padding: 12, gap: 8 },
  cardTitle: { fontSize: 15, fontWeight: '700', color: colors.ink },
  decision: { backgroundColor: colors.felt },
  decisionLabel: { color: colors.gold, fontWeight: '800', fontSize: 12, letterSpacing: 1 },
  decisionText: { color: '#fff', fontSize: 26, fontWeight: '800', flexShrink: 1 },
  large: { fontSize: 34 },
  reason: { color: '#E8F2ED', fontSize: 15 },
  muted: { color: colors.muted, fontSize: 13 },
  onFelt: { color: '#CFE3DA', fontSize: 13 },
  panel: { gap: 10 },
  prompt: { fontSize: 15, color: colors.ink, fontWeight: '600' },
  chips: { flexDirection: 'row', flexWrap: 'wrap', gap: 6 },
  error: { color: colors.danger, fontSize: 15, fontWeight: '600' },
  event: { fontSize: 14, color: colors.ink },
});
