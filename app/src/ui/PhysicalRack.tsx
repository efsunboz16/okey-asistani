// Kameranın gördüğü fiziksel ıstaka sırası ve düzenleme önerisi (ADR 0012 §3–4): taşınacak taşlar
// sarı numaralı, konacakları yer aynı numaralı "↓" işaretiyle gösterilir.

import { StyleSheet, Text, View } from 'react-native';

import type { Move } from '../guide/rackMoves';
import type { Seen } from '../vision/table';
import { TileView } from './Tile';

interface Props {
  rows: [Seen[], Seen[]];
  moves: Move[];
  okey?: number;
}

export function PhysicalRack({ rows, moves, okey }: Props) {
  const num = new Map(moves.map((m, i) => [m.track, i + 1]));
  const firstTrack = rows[0][0]?.track ?? rows[1][0]?.track;
  return (
    <View style={styles.box} testID="physical-rack">
      {rows.map((row, r) => (
        <View key={r} style={styles.row}>
          {row.map((s) => (
            <View key={s.track} style={styles.slot}>
              {moves.map((m, i) =>
                m.after === null && s.track === firstTrack ? <Mark key={`s${i}`} n={i + 1} /> : null,
              )}
              <View>
                <TileView tile={s.tile} size="sm" okey={okey} dim={num.has(s.track)} />
                {num.has(s.track) ? <Text style={styles.num}>{num.get(s.track)}</Text> : null}
              </View>
              {moves.map((m, i) => (m.after === s.track ? <Mark key={`a${i}`} n={i + 1} /> : null))}
            </View>
          ))}
        </View>
      ))}
    </View>
  );
}

function Mark({ n }: { n: number }) {
  return (
    <View style={styles.mark}>
      <Text style={styles.markText}>↓{n}</Text>
    </View>
  );
}

const styles = StyleSheet.create({
  box: { backgroundColor: '#5D4037', borderRadius: 8, padding: 6, gap: 4 },
  row: { flexDirection: 'row', flexWrap: 'wrap', gap: 2, minHeight: 30 },
  slot: { flexDirection: 'row', alignItems: 'center', gap: 2 },
  num: {
    position: 'absolute',
    top: -6,
    right: -6,
    width: 18,
    height: 18,
    borderRadius: 9,
    backgroundColor: '#FFD54F',
    color: '#1B1B1B',
    textAlign: 'center',
    fontSize: 12,
    fontWeight: '900',
    overflow: 'hidden',
  },
  mark: { backgroundColor: '#FFD54F', borderRadius: 4, paddingHorizontal: 3, alignSelf: 'stretch', justifyContent: 'center' },
  markText: { color: '#1B1B1B', fontWeight: '900', fontSize: 12 },
});
