// okey::analyze_table_json çıktısının türleri (engine/src/table.cpp).

export type ActionType = 'draw' | 'take' | 'discard' | 'finish' | 'gosterge';

export interface EngineAction {
  type: ActionType;
  tile: number; // draw / gosterge: -1
}

export interface EngineAlternative {
  action: EngineAction;
  value: number;
  delta: number; // seçilen değer − bu değer
  se: number; // yalnız "ev": eşli farkın standart hatası
  deficiency: number;
  ukeire: number;
}

export interface EngineDecision {
  action: EngineAction;
  key: string; // gerekçe anahtarı (decision.hpp, search.hpp)
  valueKind: 'skor' | 'ev' | 'kural';
  value: number;
  deficiency: number; // karardan sonraki elin eksik sayısı (-1: bilinmiyor)
  ukeire: number; // karardan sonraki ilerleten görünmeyen taş (-1: bilinmiyor)
  alternatives: EngineAlternative[];
  engine: string; // kanonik motor tanımı
  ms: number; // karar süresi
}

export interface TableState {
  turnSeat: number;
  phase: 'draw' | 'discard' | 'finished';
  startingSeat: number;
  gosterge: number;
  okey: number;
  turnIndex: number;
  pile: number;
  gostergeShown: boolean;
  gostergeShownBy: number;
  firstTurn: boolean[];
  handSizes: number[];
  hand: number[];
  discards: number[][]; // sonuncusu üstte
  known: number[][]; // koltuğun elinde olduğu kesin bilinen taşlar
  unseen: number[]; // 53 tip: benim için görünmeyen kopya sayısı
  takeable: number; // çekme evresinde sırası gelenin soldan alabileceği taş (yoksa -1)
  outcome: 'devam' | 'bitis' | 'berabere' | 'iptal';
  winner: number;
  legal: EngineAction[];
}

export interface AnalyzeOk {
  ok: true;
  state: TableState;
  deficiency: number;
  layout: number[][]; // ıstaka dizilimi: soldan sağa bloklar
  layoutAfter: number; // dizilim bu taş atıldıktan sonraki el içinse taş, değilse -1
  decision: EngineDecision | null;
}

export interface AnalyzeError {
  ok: false;
  error: string;
  index: number; // hatalı olayın sırası; -1 kurulum, -2 motor tanımı
}

export type AnalyzeResult = AnalyzeOk | AnalyzeError;
