// Kamera üstü yönlendirme katmanı (ADR 0012 §4). Renk her zaman şekille birlikte:
// atılacak taş kırmızı titreşen çerçeve + ✕, alınacak taş yeşil çerçeve + ▲ AL, deste mavi kesikli
// çerçeve + ▼ ÇEK, ıstaka düzenleme sarı numaralı oklar. Animasyon yalnız opaklık (yerel sürücü).

import { useEffect, useState } from 'react';
import { Animated, StyleSheet, Text, View } from 'react-native';

import type { Move } from '../guide/rackMoves';
import type { Target } from '../guide/targets';
import type { Box, Point } from '../vision/observation';

interface Props {
  width: number;
  height: number;
  targets: Target[];
  moves: Move[];
  /** İz → normalize kutu (okların uçları için). */
  boxes: Map<number, Box>;
  /** Okuma sırasında ilk iz (üst katın solu): "başa koy" okları bunun soluna gider. */
  first: number | null;
}

const RED = '#E53935';
const GREEN = '#43A047';
const BLUE = '#1E88E5';
const YELLOW = '#FFD54F';

function Pulse({ children }: { children: React.ReactNode }) {
  const [v] = useState(() => new Animated.Value(1));
  useEffect(() => {
    const loop = Animated.loop(
      Animated.sequence([
        Animated.timing(v, { toValue: 0.4, duration: 600, useNativeDriver: true }),
        Animated.timing(v, { toValue: 1, duration: 600, useNativeDriver: true }),
      ]),
    );
    loop.start();
    return () => loop.stop();
  }, [v]);
  return <Animated.View style={[StyleSheet.absoluteFill, { opacity: v }]}>{children}</Animated.View>;
}

function Frame({ b, w, h, color, badge, dashed }: { b: Box; w: number; h: number; color: string; badge: string; dashed?: boolean }) {
  const pad = 3;
  return (
    <View
      pointerEvents="none"
      style={[
        styles.frame,
        {
          left: b[0] * w - pad,
          top: b[1] * h - pad,
          width: b[2] * w + 2 * pad,
          height: b[3] * h + 2 * pad,
          borderColor: color,
          borderStyle: dashed ? 'dashed' : 'solid',
        },
      ]}
    >
      <Text style={[styles.badge, { backgroundColor: color }]}>{badge}</Text>
    </View>
  );
}

function Arrow({ a, b, n }: { a: Point; b: Point; n: number }) {
  const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
  const angle = Math.atan2(b[1] - a[1], b[0] - a[0]);
  return (
    <>
      <View
        pointerEvents="none"
        style={[
          styles.shaft,
          { left: (a[0] + b[0]) / 2 - len / 2, top: (a[1] + b[1]) / 2 - 2, width: len, transform: [{ rotate: `${angle}rad` }] },
        ]}
      />
      <Text
        pointerEvents="none"
        style={[styles.head, { left: b[0] - 10, top: b[1] - 14, transform: [{ rotate: `${angle}rad` }] }]}
      >
        ➤
      </Text>
      <Text pointerEvents="none" style={[styles.num, { left: a[0] - 10, top: a[1] - 10 }]}>
        {n}
      </Text>
    </>
  );
}

export function GuideOverlay({ width: w, height: h, targets, moves, boxes, first: firstTrack }: Props) {
  const first = firstTrack === null ? undefined : boxes.get(firstTrack);
  return (
    <View pointerEvents="none" style={StyleSheet.absoluteFill} testID="guide-overlay">
      {targets.map((t, i) => {
        if (t.kind === 'cek') {
          const xs = t.quad.map((p) => p[0]);
          const ys = t.quad.map((p) => p[1]);
          const b: Box = [Math.min(...xs), Math.min(...ys), Math.max(...xs) - Math.min(...xs), Math.max(...ys) - Math.min(...ys)];
          return <Frame key={i} b={b} w={w} h={h} color={BLUE} badge="▼ ÇEK" dashed />;
        }
        if (t.kind === 'al') return <Frame key={i} b={t.box} w={w} h={h} color={GREEN} badge="▲ AL" />;
        return (
          <Pulse key={i}>
            <Frame b={t.box} w={w} h={h} color={RED} badge="✕" />
          </Pulse>
        );
      })}
      {moves.map((m, i) => {
        const from = boxes.get(m.track);
        const after = m.after === null ? null : boxes.get(m.after);
        const ref = after ?? first;
        if (!from || !ref || (m.after !== null && !after)) return null;
        const a: Point = [(from[0] + from[2] / 2) * w, (from[1] + from[3] / 2) * h];
        const x = after ? ref[0] + ref[2] * 1.5 : ref[0] - ref[2] * 0.5;
        const b: Point = [x * w, (ref[1] + ref[3] / 2) * h];
        return <Arrow key={m.track} a={a} b={b} n={i + 1} />;
      })}
    </View>
  );
}

const styles = StyleSheet.create({
  frame: { position: 'absolute', borderWidth: 4, borderRadius: 6 },
  badge: {
    position: 'absolute',
    top: -22,
    left: -4,
    color: '#fff',
    fontSize: 13,
    fontWeight: '900',
    paddingHorizontal: 5,
    borderRadius: 4,
    overflow: 'hidden',
  },
  shaft: { position: 'absolute', height: 4, backgroundColor: YELLOW, borderRadius: 2 },
  head: { position: 'absolute', color: YELLOW, fontSize: 22, fontWeight: '900' },
  num: {
    position: 'absolute',
    width: 20,
    height: 20,
    borderRadius: 10,
    backgroundColor: YELLOW,
    color: '#1B1B1B',
    textAlign: 'center',
    fontWeight: '900',
    fontSize: 13,
    overflow: 'hidden',
  },
});
