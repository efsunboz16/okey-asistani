// Motor kararlarının ve olayların Türkçe metinleri (karar ekranı, olay listesi, sesli okuma).

import type { EngineAction, EngineAlternative, EngineDecision } from '../engine/types.ts';
import { EV, SEAT_NAMES, type TableEvent } from './session.ts';
import { tileName, tileTitle } from './tiles.ts';

// Gerekçe anahtarları: engine/include/okey/decision.hpp (Decision) ve search.hpp (decide_v3).
const REASONS: Record<string, string> = {
  gosterge_goster: 'Gösterge elinde: göstermek puan getirir.',
  bitir_normal: 'El bitiyor.',
  bitir_okey_atarak: 'Okeyi atarak bitiş: daha çok puan.',
  bitir_cift: 'Çiftten bitiş.',
  bitir_okey_atarak_cift: 'Okeyi atarak çiftten bitiş: en çok puan.',
  al_okey: 'Yerdeki taş okey.',
  al_bitiriyor: 'Yerdeki taş eli bitiriyor.',
  al_eksik_azaliyor: 'Yerdeki taş eksiği azaltıyor.',
  al_ilerleten_artiyor: 'Yerdeki taş, eli ilerletecek taş sayısını belirgin artırıyor.',
  al_zorunlu: 'Deste bitti: yerden almak zorunlu.',
  cek_desteden: 'Yerdeki taş eli yeterince ilerletmiyor.',
  at_en_az_eksik: 'En az eksik bırakan atış.',
  at_ilerleten_en_cok: 'Eksik aynı kalıyor; en çok ilerleten taşı bırakan atış.',
  at_tehlikeden_kacin: 'Sağdakine yarayabilecek taştan kaçınıldı.',
  at_savunma: 'Sağdaki bitirmeye yakın: ona yarayacak taş tutuldu.',
  at_zorunlu: 'Okeyden başka atılabilecek taş yok.',
  arama_atis: 'Derin analiz başka bir atışı daha iyi buldu.',
  arama_al: 'Derin analiz: yerdeki taşı almak daha iyi.',
  arama_cek: 'Derin analiz: desteden çekmek daha iyi.',
  arama_bekle: 'Derin analiz: şimdi bitirme, okeyi atarak bitirmek için bekle.',
};

export const EXPLANATION_KEYS = Object.keys(REASONS);

export function actionText(a: EngineAction): string {
  switch (a.type) {
    case 'draw':
      return 'Desteden çek';
    case 'take':
      return `Soldakini al: ${tileName(a.tile)}`;
    case 'discard':
      return `${tileTitle(a.tile)} at`;
    case 'finish':
      return `Bitir: ${tileName(a.tile)} at`;
    case 'gosterge':
      return 'Göstergeyi göster';
  }
}

function handAfter(deficiency: number, ukeire: number): string {
  if (deficiency < 0) return '';
  if (deficiency === 0) return ukeire >= 0 ? `Sonra: el hazır, ${ukeire} bitiren taş.` : 'Sonra: el hazır.';
  return ukeire >= 0
    ? `Sonra: ${deficiency} eksik, ${ukeire} ilerleten taş.`
    : `Sonra: ${deficiency} eksik.`;
}

export function reasonText(d: EngineDecision): string {
  const base = REASONS[d.key] ?? d.key;
  const after = handAfter(d.deficiency, d.ukeire);
  return after ? `${base} ${after}` : base;
}

function fmt(x: number, digits: number): string {
  return Math.abs(x).toFixed(digits);
}

// Seçilmeyen bir hamle ve seçilenden ne kadar geride olduğu.
// delta = seçilen − alternatif: pozitifse alternatif geride (−), negatifse önde görünür (+).
export function alternativeText(a: EngineAlternative, kind: EngineDecision['valueKind']): string {
  const sign = a.delta >= 0 ? '−' : '+';
  const digits = kind === 'ev' ? 2 : 1;
  if (Math.abs(a.delta) < 0.5 * 10 ** -digits) return `${actionText(a.action)} (eşit)`;
  // se, aramanın en iyisine göre eşli farkın standart hatasıdır; aramanın en iyisi için 0 (yazılmaz).
  const se = kind === 'ev' && a.se > 0 ? ` ± ${fmt(a.se, 2)}` : '';
  return `${actionText(a.action)} (${sign}${fmt(a.delta, digits)}${se}${kind === 'ev' ? ' puan' : ''})`;
}

// V3: arama bir hamleyi seçilenden iyi gördü ama fark anlamlılık kapısını (z) geçmedi.
export function searchNote(d: EngineDecision): string | null {
  if (d.valueKind !== 'ev' || !d.alternatives.some((a) => a.delta < 0)) return null;
  return 'Aramanın farkı anlamlı değil: hızlı motorun seçimi korundu.';
}

export function speechText(d: EngineDecision): string {
  return `${actionText(d.action)}.`;
}

export function eventText(e: TableEvent): string {
  const me = e.seat === 0;
  const who = SEAT_NAMES[e.seat];
  switch (e.type) {
    case EV.DRAW:
      return me ? `Ben çektim: ${tileName(e.tile)}` : `${who} desteden çekti`;
    case EV.TAKE:
      return `${who} yerden ${me ? 'aldım' : 'aldı'}: ${tileName(e.tile)}`;
    case EV.DISCARD:
      return `${who} ${me ? 'attım' : 'attı'}: ${tileName(e.tile)}`;
    case EV.GOSTERGE:
      return me ? 'Ben göstergeyi gösterdim' : `${who} göstergeyi gösterdi`;
    case EV.WIN:
      return `${who} ${me ? 'bitirdim' : 'bitirdi'}: ${tileName(e.tile)}`;
  }
}
