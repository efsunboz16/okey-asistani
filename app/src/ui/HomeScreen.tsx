import { ScrollView, StyleSheet, Switch, Text, View } from 'react-native';

import { ENGINE_MODES } from '../engine';
import { SEAT_NAMES, type Session } from '../model/session';
import { BUDGETS } from '../model/settings';
import type { Settings } from '../storage/files';
import { Button } from './Button';
import { bottomInset, colors, topInset } from './theme';

interface Props {
  settings: Settings;
  onSettings: (s: Settings) => void;
  unfinished: Session | null;
  savedCount: number;
  engineVersion: string;
  onNew: () => void;
  onContinue: (s: Session) => void;
  onHistory: () => void;
  onVision: () => void;
  onCamera: () => void;
}

const sn = (ms: number) => String(ms / 1000).replace('.', ',');

export function HomeScreen(p: Props) {
  const u = p.unfinished;
  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content}>
      <View style={styles.hero}>
        <Text style={styles.title}>Okey Asistanı</Text>
        <Text style={styles.subtitle}>Taşları ve hamleleri gir, motor önerisini gör ve duy.</Text>
      </View>

      <Button title="Yeni oyun" kind="primary" big onPress={p.onNew} testID="new-game" />
      <Button title="Kamerayla oyna (deneysel)" onPress={p.onCamera} testID="camera-game" />
      {u ? (
        <Button
          title={`Yarım oyuna devam et (${u.events.length} olay, başlayan ${SEAT_NAMES[u.setup.startingSeat].toLocaleLowerCase('tr-TR')})`}
          onPress={() => p.onContinue(u)}
          testID="continue-game"
        />
      ) : null}
      <Button title={`Kayıtlı oyunlar (${p.savedCount})`} onPress={p.onHistory} testID="history" />
      <Button title="Algı ölçümü (kamera modelleri)" kind="ghost" onPress={p.onVision} testID="vision-bench" />

      <View style={styles.card}>
        <Text style={styles.cardTitle}>Ayarlar</Text>
        <View style={styles.setting}>
          <View style={styles.flex}>
            <Text style={styles.label}>Derin analiz (V3)</Text>
            <Text style={styles.hint}>
              {p.settings.mode === 'v3'
                ? `${ENGINE_MODES.v3.label}: Monte Carlo araması, en çok ${sn(p.settings.budgetMs)} sn.`
                : `${ENGINE_MODES.v2.label}: ayarlı motor, anında.`}
            </Text>
          </View>
          <Switch
            value={p.settings.mode === 'v3'}
            onValueChange={(v) => p.onSettings({ ...p.settings, mode: v ? 'v3' : 'v2' })}
            testID="home-toggle-v3"
          />
        </View>
        {p.settings.mode === 'v3' ? (
          <View style={styles.budgets}>
            {BUDGETS.map((b) => (
              <View key={b} style={styles.flex}>
                <Button
                  title={`${sn(b)} sn`}
                  kind={b === p.settings.budgetMs ? 'primary' : 'secondary'}
                  onPress={() => p.onSettings({ ...p.settings, budgetMs: b })}
                  testID={`home-budget-${b}`}
                />
              </View>
            ))}
          </View>
        ) : null}
        <View style={styles.setting}>
          <View style={styles.flex}>
            <Text style={styles.label}>Sesli okuma</Text>
            <Text style={styles.hint}>Öneri Türkçe okunur.</Text>
          </View>
          <Switch
            value={p.settings.sound}
            onValueChange={(v) => p.onSettings({ ...p.settings, sound: v })}
            testID="home-toggle-sound"
          />
        </View>
        <View style={styles.setting}>
          <View style={styles.flex}>
            <Text style={styles.label}>Büyük yazı</Text>
            <Text style={styles.hint}>Talimat bandı ve öneri daha büyük yazılır.</Text>
          </View>
          <Switch
            value={p.settings.largeText}
            onValueChange={(v) => p.onSettings({ ...p.settings, largeText: v })}
            testID="home-toggle-large"
          />
        </View>
        <View style={styles.setting}>
          <View style={styles.flex}>
            <Text style={styles.label}>Titreşim</Text>
            <Text style={styles.hint}>Sıra sana gelince telefon titrer.</Text>
          </View>
          <Switch
            value={p.settings.vibrate}
            onValueChange={(v) => p.onSettings({ ...p.settings, vibrate: v })}
            testID="home-toggle-vibrate"
          />
        </View>
      </View>
      <Text style={styles.version}>Motor {p.engineVersion}</Text>
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: colors.bg },
  content: { paddingTop: topInset + 24, paddingBottom: bottomInset + 16, paddingHorizontal: 20, gap: 12 },
  hero: { backgroundColor: colors.felt, borderRadius: 16, padding: 20, gap: 6, marginBottom: 8 },
  title: { color: '#fff', fontSize: 30, fontWeight: '800' },
  subtitle: { color: '#CFE3DA', fontSize: 15 },
  card: { backgroundColor: colors.card, borderRadius: 12, padding: 14, gap: 12, marginTop: 8 },
  cardTitle: { fontSize: 16, fontWeight: '700', color: colors.ink },
  setting: { flexDirection: 'row', alignItems: 'center', gap: 12 },
  budgets: { flexDirection: 'row', gap: 8 },
  flex: { flex: 1 },
  label: { fontSize: 15, fontWeight: '600', color: colors.ink },
  hint: { fontSize: 12, color: colors.muted },
  version: { textAlign: 'center', color: colors.muted, fontSize: 12 },
});
