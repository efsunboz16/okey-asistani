// Uygulama ayarları ve kayıtlı ayar dosyasının güvenli okunması (eski dosyalarda eksik alanlar).

/** V3 arama bütçesi seçenekleri, ms (Faz 12). */
export const BUDGETS = [200, 400, 1000] as const;
export type Budget = (typeof BUDGETS)[number];

export interface Settings {
  mode: 'v2' | 'v3';
  sound: boolean;
  /** Bant ve öneri kartı yazısı 1,3 kat (Faz 11). */
  largeText: boolean;
  /** Sıra bana geçince titreşim (Faz 11). */
  vibrate: boolean;
  /** V3 arama bütçesi (Faz 12). */
  budgetMs: Budget;
}

export const DEFAULT_SETTINGS: Settings = { mode: 'v2', sound: true, largeText: false, vibrate: true, budgetMs: 400 };

export function mergeSettings(raw: unknown): Settings {
  if (typeof raw !== 'object' || raw === null) return DEFAULT_SETTINGS;
  const r = raw as Record<string, unknown>;
  const bool = (k: 'sound' | 'largeText' | 'vibrate') => (typeof r[k] === 'boolean' ? (r[k] as boolean) : DEFAULT_SETTINGS[k]);
  return {
    mode: r.mode === 'v2' || r.mode === 'v3' ? r.mode : DEFAULT_SETTINGS.mode,
    sound: bool('sound'),
    largeText: bool('largeText'),
    vibrate: bool('vibrate'),
    budgetMs: BUDGETS.find((b) => b === r.budgetMs) ?? DEFAULT_SETTINGS.budgetMs,
  };
}
