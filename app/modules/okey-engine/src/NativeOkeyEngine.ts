import type { TurboModule } from 'react-native';
import { TurboModuleRegistry } from 'react-native';

// C++ tarafı: engine/bindings/jsi/OkeyEngineModule.{h,cpp}
export interface Spec extends TurboModule {
  engineVersion(): string;
  hello(who: string): string;
  okeyFromGosterge(gosterge: number): number;
  tileName(tile: number): string;
  // Faz 7: elle girilen masa (engine/include/okey/table.hpp). events: [tür, koltuk, taş] üçlüleri,
  // tür okey::EventType değeri (1 çekti, 2 aldı, 3 attı, 4 gösterge, 5 bitirdi). Dönüş JSON metni.
  analyze(
    gosterge: number,
    startingSeat: number,
    hand: number[],
    events: number[],
    engine: string,
    budgetMs: number,
    threads: number,
  ): string;
  // Faz 12 (ADR 0013): aynı hesap, ayrı iş parçacığında. JS beklemez.
  analyzeAsync(
    gosterge: number,
    startingSeat: number,
    hand: number[],
    events: number[],
    engine: string,
    budgetMs: number,
    threads: number,
  ): Promise<string>;
}

export default TurboModuleRegistry.getEnforcing<Spec>('OkeyEngine');
