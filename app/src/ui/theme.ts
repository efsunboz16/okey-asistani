import { Platform, StatusBar } from 'react-native';

export const colors = {
  bg: '#F3EFE6',
  felt: '#1F5E46', // masa çuhası
  feltDark: '#174A37',
  card: '#FFFFFF',
  ink: '#1B1B1B',
  muted: '#6B6B6B',
  line: '#D9D2C3',
  tile: '#FFF9EC',
  tileEdge: '#D8C9A3',
  accent: '#1F5E46',
  accentSoft: '#E3EFE9',
  danger: '#B3261E',
  dangerSoft: '#FBE9E7',
  gold: '#E0A800',
};

// Android'de içerik durum çubuğunun altına taşar (kenardan kenara); üstten boşluk bırakılır.
export const topInset = Platform.OS === 'android' ? (StatusBar.currentHeight ?? 24) : 44;
export const bottomInset = 24;
