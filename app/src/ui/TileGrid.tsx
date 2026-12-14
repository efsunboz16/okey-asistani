// Taş seçme ızgarası: 4 renk × 13 sayı + sahte okey.

import { StyleSheet, Text, View, useWindowDimensions } from 'react-native';

import { FAKE_OKEY, tileId, tileName } from '../model/tiles';
import { TileView } from './Tile';
import { colors } from './theme';

interface Props {
  onPick: (tile: number) => void;
  // Seçilebilir mi (verilmezse hepsi). false olan taşlar soluk ve dokunulmaz.
  enabled?: (tile: number) => boolean;
  counts?: number[]; // rozet (ör. ıstakaya eklenen kopya sayısı)
  okey?: number;
  selected?: number;
  horizontalPadding?: number;
  testIDPrefix?: string;
}

const GAP = 3;

export function TileGrid({ onPick, enabled, counts, okey, selected, horizontalPadding = 16, testIDPrefix = 'grid' }: Props) {
  const { width } = useWindowDimensions();
  const cell = Math.floor((width - 2 * horizontalPadding - 12 * GAP) / 13);
  const tileProps = (t: number) => ({
    tile: t,
    width: cell,
    okey,
    count: counts?.[t],
    dim: enabled ? !enabled(t) : false,
    selected: selected === t,
    onPress: () => onPick(t),
    testID: `${testIDPrefix}-${t}`,
  });
  return (
    <View style={styles.grid}>
      {[0, 1, 2, 3].map((c) => (
        <View key={c} style={styles.row}>
          {Array.from({ length: 13 }, (_, i) => (
            <TileView key={i} {...tileProps(tileId(c, i + 1))} />
          ))}
        </View>
      ))}
      <View style={[styles.row, styles.fakeRow]}>
        <TileView {...tileProps(FAKE_OKEY)} />
        <Text style={styles.fakeLabel}>{tileName(FAKE_OKEY)}</Text>
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  grid: { gap: 6 },
  row: { flexDirection: 'row', gap: GAP },
  fakeRow: { alignItems: 'center', gap: 8 },
  fakeLabel: { color: colors.muted, fontSize: 13 },
});
