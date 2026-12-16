// Uygulama ayarları ve kayıtlı ayar dosyasının güvenli okunması (eski dosyalarda eksik alanlar).

export interface Settings {
  mode: 'v2' | 'v3';
  sound: boolean;
  /** Bant ve öneri kartı yazısı 1,3 kat (Faz 11). */
  largeText: boolean;
  /** Sıra bana geçince titreşim (Faz 11). */
  vibrate: boolean;
}

export const DEFAULT_SETTINGS: Settings = { mode: 'v2', sound: true, largeText: false, vibrate: true };

export function mergeSettings(raw: unknown): Settings {
  if (typeof raw !== 'object' || raw === null) return DEFAULT_SETTINGS;
  const r = raw as Record<string, unknown>;
  const bool = (k: 'sound' | 'largeText' | 'vibrate') => (typeof r[k] === 'boolean' ? (r[k] as boolean) : DEFAULT_SETTINGS[k]);
  return {
    mode: r.mode === 'v2' || r.mode === 'v3' ? r.mode : DEFAULT_SETTINGS.mode,
    sound: bool('sound'),
    largeText: bool('largeText'),
    vibrate: bool('vibrate'),
  };
}
