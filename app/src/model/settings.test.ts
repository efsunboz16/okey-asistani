import assert from 'node:assert/strict';
import { test } from 'node:test';

import { DEFAULT_SETTINGS, mergeSettings } from './settings.ts';

test('varsayılan ayarlar', () => {
  assert.deepEqual(DEFAULT_SETTINGS, { mode: 'v2', sound: true, largeText: false, vibrate: true, budgetMs: 400 });
});

test('eski ayar dosyası eksik alanları varsayılanla tamamlar', () => {
  assert.deepEqual(mergeSettings({ mode: 'v3', sound: false }), {
    mode: 'v3',
    sound: false,
    largeText: false,
    vibrate: true,
    budgetMs: 400,
  });
});

test('tam ayar olduğu gibi kalır', () => {
  const s = { mode: 'v3', sound: false, largeText: true, vibrate: false, budgetMs: 1000 } as const;
  assert.deepEqual(mergeSettings(s), s);
});

test('bozuk girdi ya da yanlış tipli alan varsayılana döner', () => {
  assert.deepEqual(mergeSettings(null), DEFAULT_SETTINGS);
  assert.deepEqual(mergeSettings('x'), DEFAULT_SETTINGS);
  assert.deepEqual(mergeSettings({ mode: 'v9', sound: 'evet', largeText: 1 }), DEFAULT_SETTINGS);
});

test('geçersiz bütçe varsayılana döner', () => {
  assert.equal(mergeSettings({ budgetMs: 300 }).budgetMs, 400);
  assert.equal(mergeSettings({ budgetMs: '200' }).budgetMs, 400);
  assert.equal(mergeSettings({ budgetMs: 200 }).budgetMs, 200);
  assert.equal(mergeSettings({ budgetMs: 1000 }).budgetMs, 1000);
});
