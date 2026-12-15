// Faz 7: manuel girişli mobil MVP (docs/kararlar/0008-faz7-mobil-mvp.md).
// Gezinme uygulama içi ekran durumuyla yapılır (birkaç ekran; expo-router kullanılmadı).

import { StatusBar } from 'expo-status-bar';
import { useEffect, useEffectEvent, useState } from 'react';
import { BackHandler, StyleSheet, View } from 'react-native';

import { engineVersion } from './src/engine';
import { newSession, type Session, type Setup } from './src/model/session';
import {
  deleteSession,
  gamesFolder,
  listSessions,
  loadSettings,
  saveSession,
  saveSettings,
  type Settings,
} from './src/storage/files';
import { GameScreen } from './src/ui/GameScreen';
import { HistoryScreen } from './src/ui/HistoryScreen';
import { HomeScreen } from './src/ui/HomeScreen';
import { SetupScreen } from './src/ui/SetupScreen';
import { VisionBenchScreen } from './src/ui/VisionBenchScreen';
import { colors } from './src/ui/theme';

type Screen = 'home' | 'setup' | 'game' | 'history' | 'vision';

export default function App() {
  const [screen, setScreen] = useState<Screen>('home');
  const [settings, setSettings] = useState<Settings>(loadSettings);
  const [session, setSession] = useState<Session | null>(null);
  const [sessions, setSessions] = useState<Session[]>(listSessions);

  function updateSession(s: Session) {
    setSession(s);
    saveSession(s); // her olaydan sonra: uygulama kapanırsa günlük kaybolmaz
  }

  function updateSettings(s: Settings) {
    setSettings(s);
    saveSettings(s);
  }

  function go(next: Screen) {
    if (next === 'home' || next === 'history') setSessions(listSessions());
    setScreen(next);
  }

  const onBack = useEffectEvent(() => {
    if (screen === 'home') return false;
    go('home');
    return true;
  });

  useEffect(() => {
    const sub = BackHandler.addEventListener('hardwareBackPress', onBack);
    return () => sub.remove();
  }, []);

  const unfinished = sessions.find((s) => !s.result) ?? null;

  return (
    <View style={styles.root}>
      {screen === 'home' ? (
        <HomeScreen
          settings={settings}
          onSettings={updateSettings}
          unfinished={unfinished}
          savedCount={sessions.length}
          engineVersion={engineVersion()}
          onNew={() => go('setup')}
          onContinue={(s) => {
            setSession(s);
            go('game');
          }}
          onHistory={() => go('history')}
          onVision={() => go('vision')}
        />
      ) : null}
      {screen === 'setup' ? (
        <SetupScreen
          onCancel={() => go('home')}
          onStart={(setup: Setup) => {
            updateSession(newSession(setup, new Date()));
            go('game');
          }}
        />
      ) : null}
      {screen === 'game' && session ? (
        <GameScreen
          key={session.id}
          session={session}
          settings={settings}
          onChange={updateSession}
          onSettings={updateSettings}
          onExit={() => go('home')}
        />
      ) : null}
      {screen === 'history' ? (
        <HistoryScreen
          sessions={sessions}
          folder={gamesFolder()}
          onOpen={(s) => {
            setSession(s);
            go('game');
          }}
          onDelete={(s) => {
            deleteSession(s.id);
            setSessions(listSessions());
          }}
          onBack={() => go('home')}
        />
      ) : null}
      {screen === 'vision' ? <VisionBenchScreen onBack={() => go('home')} /> : null}
      <StatusBar style="dark" />
    </View>
  );
}

const styles = StyleSheet.create({
  root: { flex: 1, backgroundColor: colors.bg },
});
