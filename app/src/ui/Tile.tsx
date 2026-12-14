import { Pressable, StyleSheet, Text, View } from 'react-native';

import { COLOR_INK, colorOf, isFake, numberOf, tileName } from '../model/tiles';
import { colors } from './theme';

export type TileSize = 'sm' | 'md' | 'lg';

const SIZES: Record<TileSize, { w: number; h: number; font: number }> = {
  sm: { w: 24, h: 32, font: 14 },
  md: { w: 30, h: 40, font: 18 },
  lg: { w: 44, h: 58, font: 26 },
};

interface Props {
  tile: number;
  size?: TileSize;
  width?: number; // verilirse genişlik (ızgara hücresi); yükseklik orantılı
  okey?: number; // bu taş okeyse altın kenar
  count?: number; // sağ üstte sayı rozeti (ör. ıstakada 2 kopya)
  dim?: boolean;
  selected?: boolean;
  onPress?: () => void;
  testID?: string;
}

export function TileView({ tile, size = 'md', width, okey, count, dim, selected, onPress, testID }: Props) {
  const base = SIZES[size];
  const w = width ?? base.w;
  const h = Math.round((w * base.h) / base.w);
  const font = Math.round((w * base.font) / base.w);
  const isOkey = okey !== undefined && tile === okey;
  const body = (
    <View
      style={[
        styles.tile,
        { width: w, height: h },
        isOkey && styles.okey,
        selected && styles.selected,
        dim && styles.dim,
      ]}
    >
      {isFake(tile) ? (
        <Text style={[styles.fake, { fontSize: font * 0.8 }]}>★</Text>
      ) : (
        <Text style={[styles.num, { fontSize: font, color: COLOR_INK[colorOf(tile)] }]}>{numberOf(tile)}</Text>
      )}
      {count !== undefined && count > 0 ? (
        <View style={styles.badge}>
          <Text style={styles.badgeText}>{count}</Text>
        </View>
      ) : null}
    </View>
  );
  if (!onPress) return body;
  return (
    <Pressable
      onPress={onPress}
      disabled={dim}
      accessibilityRole="button"
      accessibilityLabel={tileName(tile)}
      testID={testID}
      hitSlop={2}
      style={({ pressed }) => pressed && { opacity: 0.6 }}
    >
      {body}
    </Pressable>
  );
}

const styles = StyleSheet.create({
  tile: {
    backgroundColor: colors.tile,
    borderColor: colors.tileEdge,
    borderWidth: 1,
    borderBottomWidth: 3,
    borderRadius: 5,
    alignItems: 'center',
    justifyContent: 'center',
  },
  okey: { borderColor: colors.gold, borderWidth: 2, borderBottomWidth: 3 },
  selected: { backgroundColor: '#FFE9A8', borderColor: colors.gold },
  dim: { opacity: 0.25 },
  num: { fontWeight: '800' },
  fake: { color: colors.felt, fontWeight: '800' },
  badge: {
    position: 'absolute',
    top: -6,
    right: -6,
    minWidth: 16,
    height: 16,
    borderRadius: 8,
    backgroundColor: colors.felt,
    alignItems: 'center',
    justifyContent: 'center',
    paddingHorizontal: 3,
  },
  badgeText: { color: '#fff', fontSize: 10, fontWeight: '700' },
});
