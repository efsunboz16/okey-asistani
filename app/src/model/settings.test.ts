import assert from 'node:assert/strict';
import { test } from 'node:test';

import { DEFAULT_SETTINGS, mergeSettings } from './settings.ts';

test('varsayılan ayarlar', () => {
  assert.deepEqual(DEFAULT_SETTINGS, { mode: 'v2', sound: true, largeText: false, vibrate: true });
});

test('eski ayar dosyası eksik alanları varsayılanla tamamlar', () => {
  assert.deepEqual(mergeSettings({ mode: 'v3', sound: false }), {
    mode: 'v3',
    sound: false,
    largeText: false,
    vibrate: true,
  });
});

test('tam ayar olduğu gibi kalır', () => {
  const s = { mode: 'v3', sound: false, largeText: true, vibrate: false } as const;
  assert.deepEqual(mergeSettings(s), s);
});

test('bozuk girdi ya da yanlış tipli alan varsayılana döner', () => {
  assert.deepEqual(mergeSettings(null), DEFAULT_SETTINGS);
  assert.deepEqual(mergeSettings('x'), DEFAULT_SETTINGS);
  assert.deepEqual(mergeSettings({ mode: 'v9', sound: 'evet', largeText: 1 }), DEFAULT_SETTINGS);
});
