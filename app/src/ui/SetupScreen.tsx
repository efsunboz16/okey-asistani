// Yeni oyun: gösterge, başlayan oyuncu, ıstaka girişi. Kamerayla kurulumda (Faz 10) okunan el ve
// gösterge önceden doldurulur; kameranın emin olmadığı taşlar kullanıcıya gösterilir.

import { useState } from 'react';
import { ScrollView, StyleSheet, Text, View } from 'react-native';

import { analyzeTable } from '../engine';
import { SEAT_NAMES, type Setup } from '../model/session';
import { countsOf, okeyOf, sortTiles, tileName } from '../model/tiles';
import { Button } from './Button';
import { TileView } from './Tile';
import { TileGrid } from './TileGrid';
import { bottomInset, colors, topInset } from './theme';

interface Props {
  onStart: (setup: Setup) => void;
  onCancel: () => void;
  initial?: { gosterge: number; hand: number[]; unsure: number[]; startingSeat?: number };
}

const SEAT_HINTS = ['', 'benden sonra oynar', 'karşımda', 'benden önce oynar'];

export function SetupScreen({ onStart, onCancel, initial }: Props) {
  const [gosterge, setGosterge] = useState<number | null>(
    initial && initial.gosterge >= 0 && initial.gosterge !== 52 ? initial.gosterge : null,
  );
  const [starting, setStarting] = useState<number | null>(
    initial?.startingSeat ?? (initial?.hand.length === 15 ? 0 : null),
  );
  const [hand, setHand] = useState<number[]>(initial ? initial.hand.slice(0, 15) : []);
  const [error, setError] = useState<string | null>(null);

  const need = starting === 0 ? 15 : 14;
  const counts = countsOf(hand);
  const okey = gosterge === null ? undefined : okeyOf(gosterge);
  const maxCopies = (t: number) => (t === gosterge ? 1 : 2);
  const complete = gosterge !== null && starting !== null && hand.length === need;

  function add(t: number) {
    if (counts[t] >= maxCopies(t) || hand.length >= need) return;
    setHand([...hand, t]);
    setError(null);
  }

  function remove(t: number) {
    const i = hand.indexOf(t);
    if (i >= 0) setHand([...hand.slice(0, i), ...hand.slice(i + 1)]);
    setError(null);
  }

  function start() {
    if (gosterge === null || starting === null) return;
    const setup: Setup = { gosterge, startingSeat: starting, hand: sortTiles(hand) };
    const r = analyzeTable(setup, []);
    if (!r.ok) {
      setError(r.error);
      return;
    }
    onStart(setup);
  }

  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content}>
      <View style={styles.header}>
        <Text style={styles.title}>Yeni oyun</Text>
        <Button title="Vazgeç" kind="ghost" onPress={onCancel} testID="setup-cancel" />
      </View>

      {initial ? (
        <Text style={styles.note} testID="camera-reading-note">
          Kameranın okuduğu el ve gösterge dolduruldu; kontrol et.
          {initial.unsure.length
            ? ` Emin olunmayan: ${initial.unsure.map((t) => tileName(t)).join(', ')}. Yanlışsa çıkarıp doğrusunu ekle.`
            : ''}
        </Text>
      ) : null}

      <Text style={styles.section}>1. Gösterge</Text>
      {gosterge === null ? (
        <TileGrid onPick={(t) => setGosterge(t)} enabled={(t) => t !== 52} testIDPrefix="gosterge" />
      ) : (
        <View style={styles.summary}>
          <TileView tile={gosterge} size="lg" />
          <Text style={styles.summaryText}>
            Gösterge {tileName(gosterge)}, okey {tileName(okeyOf(gosterge))}
          </Text>
          <Button
            title="Değiştir"
            kind="ghost"
            onPress={() => {
              setGosterge(null);
              setHand(hand.filter((t) => t !== gosterge));
            }}
          />
        </View>
      )}

      <Text style={styles.section}>2. Kim başlıyor? (15 taşla başlar)</Text>
      <View style={styles.seats}>
        {SEAT_NAMES.map((name, s) => (
          <View key={s} style={styles.seatCell}>
            <Button
              title={name}
              kind={starting === s ? 'primary' : 'secondary'}
              onPress={() => {
                setStarting(s);
                if (s !== 0 && hand.length > 14) setHand(hand.slice(0, 14));
              }}
              testID={`starting-${s}`}
            />
            {SEAT_HINTS[s] ? <Text style={styles.hint}>{SEAT_HINTS[s]}</Text> : null}
          </View>
        ))}
      </View>

      <Text style={styles.section}>
        3. Istakan ({hand.length}/{need})
      </Text>
      <View style={styles.chosen}>
        {hand.length === 0 ? (
          <Text style={styles.hint}>Taşlara dokunarak ekle; çıkarmak için buradaki taşa dokun.</Text>
        ) : (
          sortTiles(hand).map((t, i) => (
            <TileView key={i} tile={t} okey={okey} onPress={() => remove(t)} testID={`hand-${i}`} />
          ))
        )}
      </View>
      <TileGrid
        onPick={add}
        counts={counts}
        okey={okey}
        enabled={(t) => counts[t] < maxCopies(t) && hand.length < need}
        testIDPrefix="rackgrid"
      />
      {hand.length > 0 ? <Button title="Istakayı temizle" kind="ghost" onPress={() => setHand([])} /> : null}

      {error ? <Text style={styles.error}>{error}</Text> : null}
      <Button
        title={complete ? 'Oyunu başlat' : `Eksik: ${gosterge === null ? 'gösterge, ' : ''}${starting === null ? 'başlayan, ' : ''}${need - hand.length} taş`}
        kind="primary"
        big
        disabled={!complete}
        onPress={start}
        testID="setup-start"
      />
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: colors.bg },
  content: { paddingTop: topInset + 8, paddingBottom: bottomInset + 16, paddingHorizontal: 16, gap: 12 },
  header: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between' },
  title: { fontSize: 24, fontWeight: '800', color: colors.ink },
  section: { fontSize: 16, fontWeight: '700', color: colors.ink, marginTop: 8 },
  summary: { flexDirection: 'row', alignItems: 'center', gap: 12 },
  summaryText: { flex: 1, fontSize: 15, color: colors.ink },
  seats: { flexDirection: 'row', gap: 8 },
  seatCell: { flex: 1, gap: 4 },
  hint: { fontSize: 12, color: colors.muted, textAlign: 'center' },
  chosen: { flexDirection: 'row', flexWrap: 'wrap', gap: 4, minHeight: 44, alignItems: 'center' },
  error: { color: colors.danger, fontSize: 15, fontWeight: '600' },
  note: { backgroundColor: colors.accentSoft, borderRadius: 10, padding: 10, fontSize: 14, color: colors.ink },
});
