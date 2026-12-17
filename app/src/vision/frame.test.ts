import assert from 'node:assert/strict';
import { test } from 'node:test';

import { panelHeight } from './frame.ts';

test('panel yüksekliği karenin en-boy oranından: kamera dikey 3:4, video yatay 4:3', () => {
  assert.equal(panelHeight(300, null), 400);
  assert.equal(panelHeight(300, { w: 480, h: 640 }), 400);
  assert.equal(panelHeight(300, { w: 640, h: 480 }), 225);
});
