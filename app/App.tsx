import { StatusBar } from 'expo-status-bar';
import OkeyEngine from 'okey-engine';
import { StyleSheet, Text, View } from 'react-native';

// Faz 0: C++ motorunun JSI üzerinden çağrılabildiğini gösteren iskelet ekran.
const KIRMIZI_5 = 3 * 13 + (5 - 1);

export default function App() {
  const okey = OkeyEngine.okeyFromGosterge(KIRMIZI_5);

  return (
    <View style={styles.container}>
      <Text style={styles.title}>{OkeyEngine.hello('telefon')}</Text>
      <Text testID="okey-line" style={styles.line}>
        Gösterge {OkeyEngine.tileName(KIRMIZI_5)} → okey {OkeyEngine.tileName(okey)}
      </Text>
      <StatusBar style="auto" />
    </View>
  );
}

const styles = StyleSheet.create({
  container: {
    flex: 1,
    backgroundColor: '#fff',
    alignItems: 'center',
    justifyContent: 'center',
    padding: 24,
    gap: 12,
  },
  title: { fontSize: 18, fontWeight: '600', textAlign: 'center' },
  line: { fontSize: 16 },
});
