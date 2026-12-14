// Kayıtlı oyun günlükleri (ileride algı testleri için gerçek oyun verisi).

import { ScrollView, StyleSheet, Text, View } from 'react-native';

import { SEAT_NAMES, adviceStats, type Session } from '../model/session';
import { Button } from './Button';
import { bottomInset, colors, topInset } from './theme';

interface Props {
  sessions: Session[];
  folder: string;
  onOpen: (s: Session) => void;
  onDelete: (s: Session) => void;
  onBack: () => void;
}

function resultText(s: Session): string {
  if (!s.result) return 'Yarım';
  if (s.result.outcome === 'berabere') return 'Berabere';
  const w = s.result.winner;
  return w === 0 ? 'Ben bitirdim' : `${SEAT_NAMES[w]} bitirdi`;
}

export function HistoryScreen({ sessions, folder, onOpen, onDelete, onBack }: Props) {
  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content}>
      <View style={styles.header}>
        <Text style={styles.title}>Kayıtlı oyunlar</Text>
        <Button title="Geri" kind="ghost" onPress={onBack} testID="history-back" />
      </View>
      <Text style={styles.hint}>Günlükler: {folder}</Text>
      {sessions.length === 0 ? <Text style={styles.hint}>Henüz kayıtlı oyun yok.</Text> : null}
      {sessions.map((s) => {
        const st = adviceStats(s);
        return (
          <View key={s.id} style={styles.card}>
            <Text style={styles.cardTitle}>{new Date(s.startedAt).toLocaleString('tr-TR')}</Text>
            <Text style={styles.line}>
              {resultText(s)} · {s.events.length} olay · öneriye uyulan {st.followed}/{st.given}
            </Text>
            <View style={styles.row}>
              <Button title={s.result ? 'Aç' : 'Devam et'} onPress={() => onOpen(s)} />
              <Button title="Sil" kind="ghost" onPress={() => onDelete(s)} />
            </View>
          </View>
        );
      })}
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: colors.bg },
  content: { paddingTop: topInset + 8, paddingBottom: bottomInset + 16, paddingHorizontal: 16, gap: 10 },
  header: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between' },
  title: { fontSize: 24, fontWeight: '800', color: colors.ink },
  hint: { fontSize: 12, color: colors.muted },
  card: { backgroundColor: colors.card, borderRadius: 12, padding: 12, gap: 6 },
  cardTitle: { fontSize: 15, fontWeight: '700', color: colors.ink },
  line: { fontSize: 14, color: colors.ink },
  row: { flexDirection: 'row', gap: 8 },
});
