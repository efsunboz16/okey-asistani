// Uyarı bandı (ADR 0012 §4): her karar anında tek, büyük, kısa talimat. Renk her zaman bir
// simgeyle birlikte (renk körlüğü): ✕ at, ▲ al, ▼ çek, ★ bitir/göster, ⏸ bekle.

import { StyleSheet, Text, View } from 'react-native';

import { GUIDE_TONE, bannerText, type Guide, type GuideTone } from '../guide/guide';

const TONE: Record<GuideTone, { bg: string; fg: string }> = {
  gri: { bg: '#5F6368', fg: '#FFFFFF' },
  mavi: { bg: '#1565C0', fg: '#FFFFFF' },
  yesil: { bg: '#2E7D32', fg: '#FFFFFF' },
  kirmizi: { bg: '#B3261E', fg: '#FFFFFF' },
  altin: { bg: '#E0A800', fg: '#1B1B1B' },
};

const ICON: Record<Guide['kind'], string> = {
  bekle: '⏸',
  cek: '▼',
  al: '▲',
  at: '✕',
  bitir: '★',
  goster: '★',
  bitti: '■',
  hata: '!',
  cevapla: '?',
};

export function GuideBanner({ guide, large }: { guide: Guide | null; large: boolean }) {
  const tone = TONE[guide ? GUIDE_TONE[guide.kind] : 'gri'];
  const scale = large ? 1.3 : 1;
  return (
    <View style={[styles.band, { backgroundColor: tone.bg }]} testID="guide-banner" accessibilityRole="header">
      <Text style={[styles.icon, { color: tone.fg, fontSize: 26 * scale }]}>{guide ? ICON[guide.kind] : '…'}</Text>
      <Text style={[styles.text, { color: tone.fg, fontSize: 22 * scale }]} testID="guide-text">
        {bannerText(guide)}
      </Text>
    </View>
  );
}

const styles = StyleSheet.create({
  band: { flexDirection: 'row', alignItems: 'center', gap: 12, borderRadius: 12, paddingVertical: 14, paddingHorizontal: 16 },
  icon: { fontWeight: '900' },
  text: { flex: 1, fontWeight: '800' },
});
