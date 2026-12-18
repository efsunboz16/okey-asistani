// Oyun sırasında kamera paneli (ADR 0011): önizleme, canlı durum, doğrulama soruları ve bilgi
// kartları. Kameradan gelen olaylar doğrulama sırasından geçip oyuna yazılır.

import { OkeyCameraView, type NativeObservation, type OkeyCameraHandle } from 'okey-vision';
import { useRef, useState } from 'react';
import { StyleSheet, Text, View, useWindowDimensions } from 'react-native';

import type { Guide } from '../guide/guide';
import { type Move, rackMoves } from '../guide/rackMoves';
import { type Target, targetsFor } from '../guide/targets';
import { tileQuestion } from '../model/tiles';
import { correctionPath, saveCorrectionLabel, type ObservationLog } from '../storage/files';
import type { VisionPipeline } from '../vision/pipeline';
import { fromActiveSource } from '../vision/replay';
import type { ReviewQueue } from '../vision/review';
import { panelHeight } from '../vision/frame';
import type { Box } from '../vision/observation';
import type { GameEvent, Seen } from '../vision/table';
import { Button } from './Button';
import { GuideOverlay } from './GuideOverlay';
import { PhysicalRack } from './PhysicalRack';
import { TileView } from './Tile';
import { TileGrid } from './TileGrid';
import { colors } from './theme';
import { ZoneOverlay } from './ZoneOverlay';

export interface CameraSession {
  pipeline: VisionPipeline;
  review: ReviewQueue;
  log: ObservationLog | null;
  /** Video tekrarı (Faz 11): kamera yerine bu video, kurulumda kalınan yerden sürer. */
  replay?: { name: string; path: string; frameMs: number; startAt: number } | null;
}

interface Props {
  camera: CameraSession;
  okey?: number;
  onEvents: (events: GameEvent[]) => void;
  /** Onay bekleyen olay sayısı değişti (bekleyen varken masa durumu eskidir). */
  onWaiting: (count: number) => void;
  /** Yönlendirme (Faz 11): talimat, motorun dizilimi, sıra bende mi. */
  guide: Guide | null;
  layout: number[][];
  myTurn: boolean;
}

interface GuideView {
  targets: Target[];
  moves: Move[];
  boxes: Map<number, Box>;
  rows: [Seen[], Seen[]];
}

const EMPTY_VIEW: GuideView = { targets: [], moves: [], boxes: new Map(), rows: [[], []] };

export function CameraPanel({ camera, okey, onEvents, onWaiting, guide, layout, myTurn }: Props) {
  const source = camera.replay ?? null;
  const { width } = useWindowDimensions();
  const w = width - 32;
  const [frame, setFrame] = useState<{ w: number; h: number } | null>(null);
  const h = panelHeight(w, frame); // kameradan dikey 3:4, yatay videodan 4:3
  const ref = useRef<OkeyCameraHandle>(null);
  const [, setTick] = useState(0);
  const [status, setStatus] = useState('Kamera açılıyor…');
  const [fixing, setFixing] = useState<number | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [hand, setHand] = useState(false);
  const [view, setView] = useState<GuideView>(EMPTY_VIEW);
  const { pipeline, review } = camera;

  function onObservation(o: NativeObservation) {
    if (!fromActiveSource(o, source !== null)) return;
    if (!frame || frame.w !== o.w || frame.h !== o.h) setFrame({ w: o.w, h: o.h });
    camera.log?.append(o);
    const r = pipeline.push(o);
    setStatus(o.el ? 'El var: bekleniyor' : `Kararlı izleniyor · ${o.run ? `${Math.round(o.ms)} ms` : 'değişiklik yok'}`);
    setHand(o.el);
    // Vurgular yalnız elsiz karelerde güncellenir: taşınırken titremesin.
    if (!o.el) {
      const snap = pipeline.snapshot();
      const rack = [...snap.rack[0], ...snap.rack[1]];
      const boxes = new Map(rack.flatMap((x) => (x.box ? [[x.track, x.box] as [number, Box]] : [])));
      setView({
        // Onay bekleyen olay varken masa durumu eski: vurgu yok, yalnız bant.
        targets: review.waiting.length ? [] : targetsFor(guide, snap, pipeline.zones, review.askedTracks()),
        moves: myTurn || review.waiting.length ? [] : rackMoves(rack, layout, review.askedTracks()),
        boxes,
        rows: snap.rack,
      });
    }
    if (!r.accepted && r.events.length === 0 && r.cards.length === 0) return;
    const ready = review.push(r);
    if (ready.length) onEvents(ready);
    onWaiting(review.waiting.length);
    setTick((x) => x + 1);
  }

  async function answer(id: number, tile: number | null) {
    const q = review.questions.find((x) => x.id === id);
    const res = review.answer(id, tile);
    if (res.retag) {
      pipeline.game?.retag(res.retag.old, res.retag.tile);
      const tr = pipeline.tracker.tracks.find((t) => t.id === res.retag?.track);
      if (tr) {
        pipeline.tracker.correct(tr.id, res.retag.tile);
        const file = correctionPath();
        if (await ref.current?.saveCrop([...tr.box], file))
          saveCorrectionLabel({ file, tile: res.retag.tile, was: res.retag.old, at: new Date().toISOString() });
      }
    } else if (q?.track !== undefined) {
      pipeline.tracker.correct(q.track, q.tile); // onaylanan okuma sabitlenir
    }
    setFixing(null);
    if (res.ready.length) onEvents(res.ready);
    onWaiting(review.waiting.length);
    setTick((x) => x + 1);
  }

  return (
    <View style={styles.card}>
      <View style={{ width: w, height: h }}>
        <OkeyCameraView
          ref={ref}
          style={StyleSheet.absoluteFill}
          active
          recordPath={source ? null : (camera.log?.videoUri ?? null)}
          frameMs={source?.frameMs}
          startAt={source?.startAt}
          source={source?.path ?? null}
          onReplayEnd={() => {
            setStatus('Video bitti');
            setHand(false);
            setView(EMPTY_VIEW); // kare gelmeyecek: son vurgu ekranda kalmasın
          }}
          onObservation={(e) => onObservation(e.nativeEvent)}
          onCameraError={(e) => setError(e.nativeEvent.message)}
        />
        <ZoneOverlay width={w} height={h} zones={pipeline.zones} />
        <GuideOverlay
          width={w}
          height={h}
          targets={view.targets}
          moves={view.moves}
          boxes={view.boxes}
          first={(view.rows[0][0] ?? view.rows[1][0])?.track ?? null}
        />
      </View>
      <View style={styles.chips}>
        {hand ? <Chip text="El kadrajda — bekleniyor" warn /> : null}
        <Chip
          text={review.questions.length ? `Algı: ${review.questions.length} soru bekliyor` : 'Algı: iyi'}
          warn={review.questions.length > 0}
        />
        <Chip text={source ? `Video: ${source.name}` : 'Kaynak: Kamera'} />
        <Chip text={source ? 'Bölgeler: videodan' : 'Bölgeler: kayıtlı'} />
      </View>
      {view.moves.length ? (
        <>
          <Text style={styles.hint}>Istakanı düzenle (sıra sende değilken):</Text>
          <PhysicalRack rows={view.rows} moves={view.moves} okey={okey} />
        </>
      ) : null}
      <Text style={styles.status} testID="camera-status">
        {error ?? status}
        {review.waiting.length ? ` · ${review.waiting.length} olay onay bekliyor` : ''}
      </Text>

      {review.questions.map((q) => (
        <View key={q.id} style={styles.question}>
          <View style={styles.row}>
            <TileView tile={q.tile} size="sm" okey={okey} />
            <Text style={styles.qText}>{tileQuestion(q.tile)}</Text>
          </View>
          {fixing === q.id ? (
            <TileGrid onPick={(t) => answer(q.id, t)} okey={okey} horizontalPadding={28} testIDPrefix="fix" />
          ) : (
            <View style={styles.row}>
              <Button title="Doğru" kind="primary" onPress={() => answer(q.id, null)} testID={`q-ok-${q.id}`} />
              <Button title="Düzelt" onPress={() => setFixing(q.id)} testID={`q-fix-${q.id}`} />
            </View>
          )}
        </View>
      ))}

      {review.notices.map((c, i) => (
        <View key={`${i}-${c.text}`} style={styles.notice}>
          <Text style={styles.noticeText}>{c.text}</Text>
          <Text style={styles.hint}>Gerekirse hamleyi aşağıdan elle gir.</Text>
          <Button
            title="Tamam"
            kind="ghost"
            onPress={() => {
              review.dismiss(i);
              setTick((x) => x + 1);
            }}
          />
        </View>
      ))}
    </View>
  );
}

function Chip({ text, warn }: { text: string; warn?: boolean }) {
  return (
    <View style={[styles.chip, warn && styles.chipWarn]}>
      <Text style={styles.chipText}>{text}</Text>
    </View>
  );
}

const styles = StyleSheet.create({
  chips: { flexDirection: 'row', flexWrap: 'wrap', gap: 6 },
  chip: { backgroundColor: '#E8E3D7', borderRadius: 10, paddingHorizontal: 8, paddingVertical: 3 },
  chipWarn: { backgroundColor: '#FFE082' },
  chipText: { fontSize: 12, color: '#1B1B1B', fontWeight: '600' },
  card: { backgroundColor: colors.card, borderRadius: 12, padding: 8, gap: 8 },
  status: { fontSize: 13, color: colors.muted },
  row: { flexDirection: 'row', alignItems: 'center', gap: 8 },
  question: { backgroundColor: colors.accentSoft, borderRadius: 10, padding: 10, gap: 8 },
  qText: { fontSize: 15, fontWeight: '600', color: colors.ink, flex: 1 },
  notice: { backgroundColor: colors.dangerSoft, borderRadius: 10, padding: 10, gap: 4 },
  noticeText: { fontSize: 14, color: colors.ink },
  hint: { fontSize: 12, color: colors.muted },
});
