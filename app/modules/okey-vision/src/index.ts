import { requireNativeModule } from 'expo';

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

type OkeyVisionNative = {
  benchmark(runs: number, threads: number): Promise<BenchmarkResult>;
};

export default requireNativeModule<OkeyVisionNative>('OkeyVision');
