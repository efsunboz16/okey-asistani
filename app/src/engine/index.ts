// Yerel motor çağrısının türlü sarmalayıcısı (docs/kararlar/0008-faz7-mobil-mvp.md).

import OkeyEngine from 'okey-engine';

import { flattenEvents, type Setup, type TableEvent } from '../model/session';
import type { AnalyzeResult } from './types';

export type EngineMode = 'v2' | 'v3';

export const ENGINE_MODES: Record<EngineMode, { spec: string; budgetMs: number; threads: number; label: string }> = {
  // Ayarlı V2 (Faz 6): ~1 ms.
  v2: { spec: 'enginev2', budgetMs: 0, threads: 1, label: 'Hızlı (V2)' },
  // V3: dünya araması 400 ms bütçeyle (en az 16 dünya), 4 iş parçacığı.
  v3: { spec: 'enginev3', budgetMs: 400, threads: 4, label: 'Derin analiz (V3)' },
};

// mode verilmezse yalnız masa durumu kurulur (karar verilmez). budgetMs yalnız V3'ün bütçesini değiştirir.
export function analyzeTable(
  setup: Setup,
  events: readonly TableEvent[],
  mode?: EngineMode,
  budgetMs?: number,
): AnalyzeResult {
  const m = mode ? ENGINE_MODES[mode] : undefined;
  const json = OkeyEngine.analyze(
    setup.gosterge,
    setup.startingSeat,
    setup.hand,
    flattenEvents(events),
    m?.spec ?? '',
    mode === 'v3' && budgetMs !== undefined ? budgetMs : (m?.budgetMs ?? 0),
    m?.threads ?? 1,
  );
  return JSON.parse(json) as AnalyzeResult;
}

export function engineVersion(): string {
  return OkeyEngine.engineVersion();
}
