// Kamerayla oyun kurulumu (ADR 0011): yerleşim rehberi, bölge işaretleme, eli ve göstergeyi
// okuma. Okunan kurulum, emin olunmayan taşlar işaretli olarak kurulum ekranına aktarılır.

import OkeyVision, { OkeyCameraView, type NativeObservation, type ReplayEntry } from 'okey-vision';
import { useEffect, useRef, useState } from 'react';
import { PermissionsAndroid, ScrollView, StyleSheet, Text, View, useWindowDimensions } from 'react-native';

import { tileName } from '../model/tiles';
import { saveZones } from '../storage/files';
import { ZONE_STEPS, addPoint, isComplete, newMarking, undoPoint, type Marking } from '../vision/calibration';
import { panelHeight } from '../vision/frame';
import { VisionPipeline } from '../vision/pipeline';
import { fromActiveSource, parseReplayTruth, type ReplayInfo } from '../vision/replay';
import { setupFrom, type SetupReading } from '../vision/table';
import type { Zones } from '../vision/zones';
import { Button } from './Button';
import { TileView } from './Tile';
import { bottomInset, colors, topInset } from './theme';
import { ZoneOverlay } from './ZoneOverlay';

/** Video tekrarıyla kurulum (Faz 11): oyun ekranı videoyu kalınan yerden sürdürür. */
export interface ReplayStart {
  name: string;
  path: string;
  frameMs: number;
  startAt: number;
  startingSeat: number;
}

interface Props {
  savedZones: Zones | null;
  onRead: (pipeline: VisionPipeline, reading: SetupReading, replay: ReplayStart | null) => void;
  onCancel: () => void;
}

type Step = 'guide' | 'pick' | 'mark' | 'read';

export function CameraSetupScreen({ savedZones, onRead, onCancel }: Props) {
  const { width } = useWindowDimensions();
  const w = width - 32;
  const [frame, setFrame] = useState<{ w: number; h: number } | null>(null);
  const h = panelHeight(w, frame);
  const [permitted, setPermitted] = useState<boolean | null>(null);
  const [step, setStep] = useState<Step>('guide');
  const [marking, setMarking] = useState<Marking>(() => newMarking());
  const [reading, setReading] = useState<SetupReading | null>(null);
  const [pipeline, setPipeline] = useState<VisionPipeline | null>(() =>
    savedZones ? new VisionPipeline(savedZones) : null,
  );
  const lastUi = useRef(0);
  const lastT = useRef(0);
  const [replays, setReplays] = useState<ReplayEntry[] | null>(null);
  const [replay, setReplay] = useState<(ReplayInfo & { path: string }) | null>(null);
  const [replayError, setReplayError] = useState<string | null>(null);

  function openReplays() {
    setStep('pick');
    OkeyVision.listReplays()
      .then(setReplays)
      .catch((e: Error) => setReplayError(e.message));
  }

  function pickReplay(e: ReplayEntry) {
    try {
      const info = parseReplayTruth(e.truth, e.name);
      setReplay({ ...info, path: e.path });
      setPipeline(new VisionPipeline(info.zones));
      setReading(null);
      setStep('read');
    } catch (err) {
      setReplayError((err as Error).message);
    }
  }

  useEffect(() => {
    PermissionsAndroid.request(PermissionsAndroid.PERMISSIONS.CAMERA).then((r) =>
      setPermitted(r === PermissionsAndroid.RESULTS.GRANTED),
    );
  }, []);

  function onObservation(o: NativeObservation) {
    if (!fromActiveSource(o, replay !== null)) return;
    if (!frame || frame.w !== o.w || frame.h !== o.h) setFrame({ w: o.w, h: o.h });
    const p = pipeline;
    if (!p || step !== 'read') return;
    lastT.current = o.t;
    p.push(o);
    if (o.t - lastUi.current < 500) return; // ekranı saniyede iki kez güncelle
    lastUi.current = o.t;
    setReading(setupFrom(p.snapshot()));
  }

  function tap(pt: [number, number]) {
    const m = addPoint(marking, pt);
    setMarking(m);
    if (isComplete(m)) {
      saveZones(m.zones);
      setPipeline(new VisionPipeline(m.zones));
      setStep('read');
    }
  }

  if (permitted === false) {
    return (
      <View style={[styles.screen, styles.content]}>
        <Text style={styles.text}>Kamera izni verilmedi. Ayarlardan izin verip yeniden dene.</Text>
        <Button title="Geri" onPress={onCancel} />
      </View>
    );
  }

  const cur = ZONE_STEPS[marking.step];
  const zones = step === 'mark' ? marking.zones : (pipeline?.zones ?? {});

  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content}>
      <View style={styles.header}>
        <Text style={styles.title}>Kamerayla oyna</Text>
        <Button title="Vazgeç" kind="ghost" onPress={onCancel} testID="camera-cancel" />
      </View>

      {step === 'guide' ? (
        <Button title="Video tekrarı (taşsız deneme)" onPress={openReplays} testID="replay" />
      ) : null}

      {step === 'guide' ? (
        <View style={styles.card}>
          <Text style={styles.section}>Telefonu yerleştir</Text>
          <Text style={styles.text}>
            • Telefonu ıstakanın arkasına, masaya yukarıdan bakacak biçimde sabitle.{'\n'}• Görüntüde ıstakan
            altta, dört atık yeri ve ortadaki deste ile gösterge görünsün.{'\n'}• Telefonu oyun boyunca oynatma;
            kayarsa bölgeleri yeniden işaretle.{'\n'}• Işık taşlara doğrudan vursun, parlama olmasın.
          </Text>
        </View>
      ) : null}

      {permitted ? (
        <View style={{ width: w, height: h }}>
          <OkeyCameraView
            style={StyleSheet.absoluteFill}
            active
            frameMs={replay?.frameMs}
            stopAt={replay?.startT}
            source={replay?.path ?? null}
            onReplayEnd={() => setReplayError(null)}
            onCameraError={(e) => setReplayError(e.nativeEvent.message)}
            onObservation={(e) => onObservation(e.nativeEvent)}
          />
          <ZoneOverlay
            width={w}
            height={h}
            zones={zones}
            points={step === 'mark' ? marking.points : []}
            onTap={step === 'mark' ? tap : undefined}
          />
        </View>
      ) : (
        <Text style={styles.text}>Kamera izni bekleniyor…</Text>
      )}

      {step === 'guide' ? (
        <>
          <Button
            title="Bölgeleri işaretle"
            kind="primary"
            onPress={() => {
              setMarking(newMarking());
              setStep('mark');
            }}
            testID="mark-zones"
          />
          {savedZones ? (
            <Button title="Kayıtlı bölgeleri kullan" onPress={() => setStep('read')} testID="use-saved-zones" />
          ) : null}
        </>
      ) : null}

      {replayError ? <Text style={styles.error}>{replayError}</Text> : null}

      {step === 'pick' ? (
        <View style={styles.card}>
          <Text style={styles.section}>Video tekrarı</Text>
          <Text style={styles.text}>
            Sentetik bir oyun videosu kamera yerine oynatılır; algı, takip ve yönlendirme canlıdaki gibi çalışır.
          </Text>
          {replays === null ? (
            <Text style={styles.text}>Aranıyor…</Text>
          ) : replays.length === 0 ? (
            <Text style={styles.text}>
              Telefonda tekrar videosu yok. Bilgisayardan kopyala: adb push &lt;oyun klasörü&gt;
              /sdcard/Android/data/com.okeyasistani.app/files/tekrar/ (izin adımı app/README.md&apos;de)
            </Text>
          ) : (
            replays.map((e) => (
              <Button key={e.name} title={e.name} onPress={() => pickReplay(e)} testID={`replay-${e.name}`} />
            ))
          )}
          <Button title="Geri" kind="ghost" onPress={() => setStep('guide')} />
        </View>
      ) : null}

      {step === 'mark' && cur ? (
        <View style={styles.card}>
          <Text style={styles.section}>
            {marking.step + 1}/{ZONE_STEPS.length}: {cur.title}
          </Text>
          <Text style={styles.text}>
            {cur.hint}. Dört köşesine dokun ({marking.points.length}/4).
          </Text>
          {marking.error ? <Text style={styles.error}>{marking.error}</Text> : null}
          <Button title="Geri al" kind="ghost" onPress={() => setMarking(undoPoint(marking))} />
        </View>
      ) : null}

      {step === 'read' ? (
        <View style={styles.card}>
          <Text style={styles.section}>Okunan el</Text>
          {reading ? (
            <>
              <Text style={styles.text}>
                Istakada {reading.hand.length} taş. Gösterge:{' '}
                {reading.gosterge >= 0 ? tileName(reading.gosterge) : 'okunamadı'}
                {reading.gostergeUnsure && reading.gosterge >= 0 ? ' (emin değilim)' : ''}
              </Text>
              <View style={styles.tiles}>
                {reading.hand.map((t, i) => (
                  <TileView key={i} tile={t} size="sm" />
                ))}
              </View>
              {reading.unsure.length ? (
                <Text style={styles.error}>
                  Emin olunmayan: {reading.unsure.map((t) => tileName(t)).join(', ')}. Sonraki ekranda kontrol et.
                </Text>
              ) : null}
              <Button
                title="Bu eli kullan"
                kind="primary"
                disabled={reading.hand.length === 0 || !pipeline}
                onPress={() =>
                  pipeline &&
                  onRead(
                    pipeline,
                    reading,
                    replay
                      ? {
                          name: replay.name,
                          path: replay.path,
                          frameMs: replay.frameMs,
                          startAt: Math.max(lastT.current, replay.startT) + replay.frameMs,
                          startingSeat: replay.startingSeat,
                        }
                      : null,
                  )
                }
                testID="use-reading"
              />
            </>
          ) : (
            <Text style={styles.text}>Taşlar okunuyor…</Text>
          )}
          {replay ? null : (
            <Button title="Bölgeleri yeniden işaretle" kind="ghost" onPress={() => setStep('mark')} />
          )}
        </View>
      ) : null}
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: colors.bg },
  content: { paddingTop: topInset + 12, paddingBottom: bottomInset + 16, paddingHorizontal: 16, gap: 12 },
  header: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between' },
  title: { fontSize: 24, fontWeight: '800', color: colors.ink },
  card: { backgroundColor: colors.card, borderRadius: 12, padding: 14, gap: 8 },
  section: { fontSize: 16, fontWeight: '700', color: colors.ink },
  text: { fontSize: 14, color: colors.ink, lineHeight: 20 },
  error: { fontSize: 13, color: colors.danger },
  tiles: { flexDirection: 'row', flexWrap: 'wrap', gap: 3 },
});
