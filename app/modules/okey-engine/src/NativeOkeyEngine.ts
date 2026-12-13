import type { TurboModule } from 'react-native';
import { TurboModuleRegistry } from 'react-native';

// C++ tarafı: engine/bindings/jsi/OkeyEngineModule.{h,cpp}
export interface Spec extends TurboModule {
  engineVersion(): string;
  hello(who: string): string;
  okeyFromGosterge(gosterge: number): number;
  tileName(tile: number): string;
}

export default TurboModuleRegistry.getEnforcing<Spec>('OkeyEngine');
