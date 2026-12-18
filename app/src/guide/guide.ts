// Yönlendirme talimatı (ADR 0012 §3): masa durumu ve motor kararından tek, kısa bir talimat.
// Arayüzden bağımsızdır; uyarı bandı, ses ve kamera vurguları bundan üretilir.

import type { EngineDecision, TableState } from '../engine/types.ts';
import { ME, SEAT_NAMES } from '../model/session.ts';
import { tileName, tileTitle } from '../model/tiles.ts';

export type Guide =
  | { kind: 'bekle'; seat: number }
  | { kind: 'cek' }
  | { kind: 'al'; tile: number }
  | { kind: 'at'; tile: number }
  | { kind: 'bitir'; tile: number; okey: boolean }
  | { kind: 'goster' }
  | { kind: 'bitti' }
  | { kind: 'hata' }
  | { kind: 'cevapla' };

export type GuideTone = 'gri' | 'mavi' | 'yesil' | 'kirmizi' | 'altin';

export const GUIDE_TONE: Record<Guide['kind'], GuideTone> = {
  bekle: 'gri',
  cek: 'mavi',
  al: 'yesil',
  at: 'kirmizi',
  bitir: 'altin',
  goster: 'altin',
  bitti: 'gri',
  hata: 'kirmizi',
  cevapla: 'altin',
};

/**
 * Karar henüz yoksa (motor hesaplıyor) null. Motor hata verdiyse (error) 'hata'.
 * ``waiting``: onay bekleyen kamera olayı sayısı. Varsa masa durumu eskidir; hamle söylenmez.
 */
export function guideFor(
  state: TableState,
  decision: EngineDecision | null,
  error?: string | null,
  waiting = 0,
): Guide | null {
  if (state.outcome !== 'devam' || state.phase === 'finished') return { kind: 'bitti' };
  if (waiting > 0) return { kind: 'cevapla' };
  if (state.turnSeat !== ME) return { kind: 'bekle', seat: state.turnSeat };
  if (!decision) return error ? { kind: 'hata' } : null;
  const { type, tile } = decision.action;
  switch (type) {
    case 'draw':
      return { kind: 'cek' };
    case 'take':
      return { kind: 'al', tile };
    case 'discard':
      return { kind: 'at', tile };
    case 'finish':
      return { kind: 'bitir', tile, okey: tile === state.okey };
    case 'gosterge':
      return { kind: 'goster' };
  }
}

export function bannerText(g: Guide | null): string {
  if (!g) return 'Hesaplanıyor…';
  switch (g.kind) {
    case 'bekle':
      return `Bekle — sıra ${SEAT_NAMES[g.seat]}'da`;
    case 'cek':
      return 'Ortadan çek';
    case 'al':
      return `Soldakini al: ${tileName(g.tile)}`;
    case 'at':
      return `${tileTitle(g.tile)} at`;
    case 'bitir':
      return g.okey ? 'BİTİR — okeyi ortaya at' : `BİTİR — ${tileName(g.tile)} ortaya at`;
    case 'goster':
      return 'Göstergeyi göster';
    case 'bitti':
      return 'Oyun bitti';
    case 'hata':
      return 'Öneri yok — motor hata verdi';
    case 'cevapla':
      return 'Önce aşağıdaki soruyu cevapla';
  }
}
