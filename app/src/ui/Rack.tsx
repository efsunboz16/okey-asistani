// Istaka: dizilim blokları (tamamlanmış gruplar, eksik gruplar, en sağda artanlar).

import { StyleSheet, View } from 'react-native';

import { TileView, type TileSize } from './Tile';

interface Props {
  groups: number[][];
  okey?: number;
  size?: TileSize;
  highlight?: number; // vurgulanacak taş (ör. önerilen atış)
  onPressTile?: (tile: number) => void;
  testIDPrefix?: string;
}

export function Rack({ groups, okey, size = 'md', highlight, onPressTile, testIDPrefix = 'rack' }: Props) {
  return (
    <View style={styles.rack}>
      {groups.map((g, gi) => (
        <View key={gi} style={styles.group}>
          {g.map((t, ti) => (
            <TileView
              key={ti}
              tile={t}
              size={size}
              okey={okey}
              selected={highlight === t}
              onPress={onPressTile ? () => onPressTile(t) : undefined}
              testID={`${testIDPrefix}-${gi}-${ti}`}
            />
          ))}
        </View>
      ))}
    </View>
  );
}

const styles = StyleSheet.create({
  rack: { flexDirection: 'row', flexWrap: 'wrap', columnGap: 10, rowGap: 8 },
  group: { flexDirection: 'row', gap: 2 },
});
