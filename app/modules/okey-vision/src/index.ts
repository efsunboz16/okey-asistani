import { requireNativeModule, requireNativeView } from 'expo';
import type { Ref } from 'react';
import type { ViewProps } from 'react-native';

// Kotlin tarafı: android/src/main/java/com/okeyasistani/vision/OkeyVisionModule.kt
export type BenchmarkResult = {
  device: string;
  abi: string;
  threads: number;
  runs: number;
  tiles: number;
  /** Kare başına medyan süreler (ms). */
  preprocessMs: number;
  detectorMs: number;
  classifierMs: number;
  totalMs: number;
  totalP90Ms: number;
  /** Örnek kırpıntılarda (paketlenmiş test kırpıntıları) taş doğruluğu. */
  sampleCorrect: number;
  sampleTotal: number;
  /** Örnek sahnede bulunan ve beklenen taş sayısı. */
  detected: number;
  expected: number;
};

/** Telefondaki video tekrarı: <dış dosyalar>/tekrar/<oyun>/{video.mp4, truth.json}. */
export type ReplayEntry = { name: string; path: string; truth: string };

type OkeyVisionNative = {
  benchmark(runs: number, threads: number): Promise<BenchmarkResult>;
  listReplays(): Promise<ReplayEntry[]>;
};

export default requireNativeModule<OkeyVisionNative>('OkeyVision');

// Faz 10 kamera görünümü (OkeyCameraView.kt, ADR 0011). Gözlem biçimi src/vision/observation.ts.
export type NativeObservation = {
  t: number;
  w: number;
  h: number;
  el: boolean;
  hands: [number, number, number, number][];
  tiles: { b: [number, number, number, number]; s: number; r: number; c: number }[];
  /** Dedektör bu karede çalıştı mı (değişmeyen karede önceki gözlem tekrarlanır). */
  run: boolean;
  /** Video tekrarından geldi (canlı kamerada alan yok). */
  replay?: boolean;
  ms: number;
};

export type OkeyCameraHandle = {
  /** Son işlenen kareden kutuyu PNG olarak kaydeder (düzeltme verisi). */
  saveCrop(box: number[], path: string): Promise<boolean>;
};

export type OkeyCameraProps = ViewProps & {
  active: boolean;
  threads?: number;
  /** Verilirse düşük çözünürlüklü video bu dosyaya kaydedilir. */
  recordPath?: string | null;
  /** Video tekrarı (Faz 11): verilirse kamera yerine bu video oynatılır ve işlenir. */
  source?: string | null;
  /** Videonun kare süresi (ms); source'tan önce verilir. */
  frameMs?: number;
  /** Videoda başlanacak zaman (ms): kurulumdan oyuna geçişte kalınan yerden sürer. */
  startAt?: number;
  /** Videoda durulacak zaman (ms; 0: sonuna kadar). Kurulum ekranı burada durur. */
  stopAt?: number;
  onReplayEnd?: (e: { nativeEvent: { t: number } }) => void;
  onObservation?: (e: { nativeEvent: NativeObservation }) => void;
  onCameraError?: (e: { nativeEvent: { message: string } }) => void;
  ref?: Ref<OkeyCameraHandle>;
};

export const OkeyCameraView = requireNativeView<OkeyCameraProps>('OkeyVision');
