import type { ReactNode } from 'react';
import { Pressable, StyleSheet, Text, View } from 'react-native';

import { colors } from './theme';

type Kind = 'primary' | 'secondary' | 'ghost' | 'ghostLight' | 'danger';

interface Props {
  title: string;
  onPress: () => void;
  kind?: Kind;
  disabled?: boolean;
  right?: ReactNode; // başlığın sağında (ör. taş)
  testID?: string;
  big?: boolean;
}

export function Button({ title, onPress, kind = 'secondary', disabled, right, testID, big }: Props) {
  return (
    <Pressable
      onPress={onPress}
      disabled={disabled}
      accessibilityRole="button"
      accessibilityLabel={title}
      testID={testID}
      style={({ pressed }) => [
        styles.base,
        big && styles.big,
        styles[kind],
        disabled && styles.disabled,
        pressed && styles.pressed,
      ]}
    >
      <View style={styles.inner}>
        <Text style={[styles.text, big && styles.bigText, kind === 'primary' || kind === 'danger' || kind === 'ghostLight' ? styles.light : null]}>
          {title}
        </Text>
        {right}
      </View>
    </Pressable>
  );
}

const styles = StyleSheet.create({
  base: {
    minHeight: 44,
    paddingHorizontal: 14,
    borderRadius: 10,
    justifyContent: 'center',
    borderWidth: 1,
    borderColor: 'transparent',
  },
  big: { minHeight: 56 },
  inner: { flexDirection: 'row', alignItems: 'center', justifyContent: 'center', gap: 8 },
  primary: { backgroundColor: colors.accent },
  secondary: { backgroundColor: colors.card, borderColor: colors.line },
  ghost: { backgroundColor: 'transparent' },
  ghostLight: { backgroundColor: 'transparent' }, // koyu zeminde
  danger: { backgroundColor: colors.danger },
  disabled: { opacity: 0.4 },
  pressed: { opacity: 0.7 },
  text: { fontSize: 16, fontWeight: '600', color: colors.ink, textAlign: 'center' },
  bigText: { fontSize: 18 },
  light: { color: '#fff' },
});
