// Kamera önizlemesinin üstünde bölge dörtgenleri ve işaretlenen noktalar.
// Çizgiler döndürülmüş ince görünümlerdir (ek çizim kütüphanesi yok).

import { Pressable, StyleSheet, Text, View } from 'react-native';

import type { Point } from '../vision/observation';
import { ZONE_NAMES, type Quad, type ZoneName, type Zones } from '../vision/zones';

const ZONE_LABEL: Record<ZoneName, string> = {
  istaka: 'Istaka',
  atik_0: 'Benim atığım',
  atik_1: 'Sağ',
  atik_2: 'Karşı',
  atik_3: 'Sol',
  deste: 'Deste',
};

interface Props {
  width: number;
  height: number;
  zones: Zones;
  points?: Point[];
  onTap?: (p: Point) => void;
}

function Segment({ a, b, w, h }: { a: Point; b: Point; w: number; h: number }) {
  const x1 = a[0] * w;
  const y1 = a[1] * h;
  const x2 = b[0] * w;
  const y2 = b[1] * h;
  const len = Math.hypot(x2 - x1, y2 - y1);
  const angle = Math.atan2(y2 - y1, x2 - x1);
  return (
    <View
      pointerEvents="none"
      style={[
        styles.line,
        {
          left: (x1 + x2) / 2 - len / 2,
          top: (y1 + y2) / 2 - 1,
          width: len,
          transform: [{ rotate: `${angle}rad` }],
        },
      ]}
    />
  );
}

function QuadView({ q, label, w, h }: { q: Quad; label: string; w: number; h: number }) {
  return (
    <>
      {q.map((p, i) => (
        <Segment key={i} a={p} b={q[(i + 1) % 4]} w={w} h={h} />
      ))}
      <Text pointerEvents="none" style={[styles.label, { left: q[0][0] * w + 3, top: q[0][1] * h + 2 }]}>
        {label}
      </Text>
    </>
  );
}

export function ZoneOverlay({ width, height, zones, points = [], onTap }: Props) {
  return (
    <Pressable
      style={[StyleSheet.absoluteFill]}
      disabled={!onTap}
      onPress={(e) => onTap?.([e.nativeEvent.locationX / width, e.nativeEvent.locationY / height])}
      testID="zone-overlay"
    >
      {ZONE_NAMES.map((z) => {
        const q = zones[z];
        return q ? <QuadView key={z} q={q} label={ZONE_LABEL[z]} w={width} h={height} /> : null;
      })}
      {points.map((p, i) => (
        <View key={i} pointerEvents="none" style={[styles.dot, { left: p[0] * width - 6, top: p[1] * height - 6 }]} />
      ))}
    </Pressable>
  );
}

const styles = StyleSheet.create({
  line: { position: 'absolute', height: 2, backgroundColor: '#FFD54F' },
  label: {
    position: 'absolute',
    color: '#FFD54F',
    fontSize: 11,
    fontWeight: '700',
    textShadowColor: '#000',
    textShadowRadius: 2,
  },
  dot: { position: 'absolute', width: 12, height: 12, borderRadius: 6, backgroundColor: '#FF7043' },
});
