// Faz 9: algı modellerinin cihazda ölçümü (docs/kararlar/0010-faz9-algi-modelleri.md).
// INT8 TFLite dedektör + sınıflandırıcı; örnek kırpıntılarda doğruluk eşliği, örnek sahnede taş sayısı.

import { useState } from 'react';
import { ScrollView, StyleSheet, Text, View } from 'react-native';
import OkeyVision, { type BenchmarkResult } from 'okey-vision';

import { Button } from './Button';
import { bottomInset, colors, topInset } from './theme';

interface Props {
  onBack: () => void;
}

const BUDGET_MS = 60; // proje planı Faz 9: algı hattı ≤ 60 ms/kare

export function VisionBenchScreen({ onBack }: Props) {
  const [busy, setBusy] = useState(false);
  const [results, setResults] = useState<BenchmarkResult[]>([]);
  const [error, setError] = useState<string | null>(null);

  async function run(threads: number) {
    setBusy(true);
    setError(null);
    try {
      const r = await OkeyVision.benchmark(30, threads);
      setResults((prev) => [r, ...prev]);
    } catch (e) {
      setError(String(e));
    } finally {
      setBusy(false);
    }
  }

  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content}>
      <Text style={styles.title}>Algı ölçümü</Text>
      <Text style={styles.hint}>
        Dedektör (YOLO11n, 640 px) ve taş sınıflandırıcı (MobileNetV3, 15 taş), INT8 TFLite. Hedef: kare başına
        ≤ {BUDGET_MS} ms.
      </Text>
      <Button title="Ölç: 1 iş parçacığı" kind="primary" disabled={busy} onPress={() => run(1)} testID="bench-1" />
      <Button title="Ölç: 4 iş parçacığı" disabled={busy} onPress={() => run(4)} testID="bench-4" />
      {busy ? <Text style={styles.hint}>Ölçülüyor…</Text> : null}
      {error ? <Text style={styles.error}>{error}</Text> : null}
      {results.map((r, i) => (
        <View key={i} style={styles.card} testID={`bench-result-${i}`}>
          <Text style={styles.big} testID={i === 0 ? 'bench-total' : undefined}>
            {r.totalMs.toFixed(1)} ms/kare {r.totalMs <= BUDGET_MS ? '✓' : '✗'}
          </Text>
          <Text style={styles.line}>
            {r.device} · {r.abi} · {r.threads} iş parçacığı · {r.runs} tekrar
          </Text>
          <Text style={styles.line}>
            Ön işleme {r.preprocessMs.toFixed(1)} · dedektör {r.detectorMs.toFixed(1)} · sınıflandırıcı (
            {r.tiles} taş) {r.classifierMs.toFixed(1)} ms · p90 {r.totalP90Ms.toFixed(1)} ms
          </Text>
          <Text style={styles.line} testID={i === 0 ? 'bench-samples' : undefined}>
            Örnek kırpıntı doğruluğu {r.sampleCorrect}/{r.sampleTotal} · örnek sahnede {r.detected}/{r.expected} taş
          </Text>
        </View>
      ))}
      <Button title="Geri" kind="ghost" onPress={onBack} testID="bench-back" />
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: colors.bg },
  content: { paddingTop: topInset + 24, paddingBottom: bottomInset + 16, paddingHorizontal: 20, gap: 12 },
  title: { fontSize: 24, fontWeight: '800', color: colors.ink },
  hint: { fontSize: 13, color: colors.muted },
  error: { fontSize: 13, color: '#B42318' },
  card: { backgroundColor: colors.card, borderRadius: 12, padding: 14, gap: 6 },
  big: { fontSize: 22, fontWeight: '800', color: colors.ink },
  line: { fontSize: 13, color: colors.ink },
});
