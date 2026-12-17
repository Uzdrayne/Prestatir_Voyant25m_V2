'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');

function harness(overrides = {}) {
  const nodes = new Map();
  const listeners = {};
  function element() {
    return {
      disabled: false, hidden: false, value: '', textContent: '', events: {},
      addEventListener(name, callback) { this.events[name] = callback; },
      click() { if (!this.disabled && this.events.click) this.events.click(); },
      check(value) { this.checked = value; this.events.change({target: this}); },
      type(value) { this.value = value; this.events.input({target: this}); }
    };
  }
  const document = {
    visibilityState: 'visible',
    getElementById(id) {
      if (!nodes.has(id)) nodes.set(id, element());
      return nodes.get(id);
    },
    addEventListener(name, callback) { listeners[name] = callback; }
  };
  const status = {
    discoveryReady: true, bootId: 10, role: 'leader', self: 'AA:BB:CC:A4:F2:C1',
    series: {state: 'idle'},
    settings: {name: 'Poste 1', redPercent: 80, greenPercent: 60, revision: 3, saveFailed: false, firmware: 'v8 · Dec 4 2026'},
    ...overrides
  };
  const sent = [];
  const redirects = [];
  const api = {
    status,
    sendSettings: frame => { sent.push(JSON.parse(JSON.stringify(frame))); return true; },
    shortId: mac => mac.replaceAll(':', '').slice(-6)
  };
  let interval = null;
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'settings.js'), 'utf8');
  vm.runInNewContext(code, {
    window: {prestatir: api, addEventListener() {}},
    document, console, Date, TextEncoder,
    location: {assign: destination => redirects.push(destination)},
    setInterval: callback => { interval = callback; return 1; },
    clearInterval() { interval = null; },
    setTimeout() { return 1; }
  });
  return {
    api, status, sent, redirects, node: id => document.getElementById(id),
    update: () => listeners['prestatir-update'](), tick: () => interval && interval(),
    receipt: (error, seq = 1, bootId = 10) => listeners['settings-result']({detail: {seq, bootId, error}})
  };
}

test('names count code points and UTF-8 bytes separately and can be cleared', () => {
  const h = harness();
  for (const [name, allowed] of [['😀'.repeat(15), true], ['😀'.repeat(16), false],
    ['é'.repeat(21), false], ['名'.repeat(20), true], ['a\0b', false], ['', true]]) {
    h.node('name-input').type(name);
    assert.equal(h.node('save-settings').disabled, !allowed);
  }
});

test('settings page starts from the stored values and only enables Save after a change', () => {
  const h = harness();
  assert.equal(h.node('name-input').value, 'Poste 1');
  assert.equal(h.node('name-count').textContent, '7 / 20');
  assert.equal(h.node('red-value').textContent, '80 %');
  assert.equal(h.node('green-value').textContent, '60 %');
  assert.equal(h.node('settings-subtitle').textContent, 'Maître · A4F2C1');
  assert.equal(h.node('firmware-version').textContent, 'Firmware v8 · Dec 4 2026');
  assert.equal(h.node('save-settings').disabled, true);
  assert.equal(h.node('settings-fields').disabled, false);
  assert.equal(h.node('settings-notice').hidden, true);
});

test('OTA navigation requires a free idle device and never discards an unsaved draft', () => {
  const h = harness();
  h.node('ota-file').click();
  assert.deepEqual(h.redirects, []);
  h.status.role = 'free';
  h.status.series.state = 'prepared';
  h.update();
  assert.equal(h.node('ota-file').disabled, true);
  h.status.series.state = 'idle';
  h.update();
  h.node('name-input').type('Nouveau');
  h.node('ota-file').click();
  assert.deepEqual(h.redirects, []);
  h.node('name-input').type('Poste 1');
  h.node('ota-file').click();
  assert.deepEqual(h.redirects, ['/ota.html']);
});

test('checked colours light up at their slider value and stay lit until unchecked', () => {
  const h = harness();
  h.node('red-slider').type('50');
  assert.deepEqual(h.sent, []);

  h.node('red-lit').check(true);
  assert.deepEqual(h.sent[0], {mode: 'preview', red: 50, green: 60, litRed: true, litGreen: false});
  h.node('green-lit').check(true);
  assert.deepEqual(h.sent[1], {mode: 'preview', red: 50, green: 60, litRed: true, litGreen: true});
  h.node('green-slider').type('90');
  assert.deepEqual(h.sent[2], {mode: 'preview', red: 50, green: 90, litRed: true, litGreen: true});
  assert.equal(h.node('green-value').textContent, '90 %');
  assert.equal(h.node('save-settings').disabled, false);

  h.tick();
  assert.deepEqual(h.sent[3], {mode: 'preview', red: 50, green: 90, litRed: true, litGreen: true});

  h.node('red-lit').check(false);
  assert.deepEqual(h.sent[4], {mode: 'preview', red: 50, green: 90, litRed: false, litGreen: true});
  h.node('green-lit').check(false);
  assert.deepEqual(h.sent[5], {mode: 'preview-end'});
  assert.equal(h.tick(), null);
  assert.equal(h.sent.length, 6);
});

test('cancelling ends the preview, and a series starting switches the lights off and unchecks them', () => {
  const h = harness();
  h.node('red-lit').check(true);
  h.node('cancel-settings').click();
  assert.deepEqual(h.sent.at(-1), {mode: 'preview-end'});
  assert.deepEqual(h.redirects, ['/']);

  const other = harness();
  other.node('green-lit').check(true);
  other.status.series = {state: 'running'};
  other.update();
  assert.deepEqual(other.sent.at(-1), {mode: 'preview-end'});
  assert.equal(other.node('green-lit').checked, false);
});

test('only the matching private receipt confirms a save, not another tab or a reboot', () => {
  const h = harness();
  h.node('name-input').type('  Poste 2 droite ');
  h.node('green-slider').type('90');
  h.node('save-settings').click();
  assert.deepEqual(h.sent.at(-1), {mode: 'save', seq: 1, revision: 3, name: 'Poste 2 droite', red: 80, green: 90});
  assert.equal(h.node('save-settings').textContent, 'Enregistrement…');
  assert.deepEqual(h.redirects, []);

  h.status.settings = {...h.status.settings, name: 'Autre', revision: 4};
  h.update();
  assert.deepEqual(h.redirects, []);
  h.receipt('none', 2);
  h.receipt('none', 1, 11);
  assert.deepEqual(h.redirects, []);
  h.receipt('none');
  assert.deepEqual(h.redirects, ['/']);
});

test('a failed save keeps the page open and says so', () => {
  const h = harness();
  h.node('name-input').type('Autre');
  h.node('save-settings').click();
  h.status.settings = {...h.status.settings, revision: 4, saveFailed: true};
  h.receipt('storage');
  h.update();
  assert.deepEqual(h.redirects, []);
  assert.equal(h.node('settings-notice').hidden, false);
  assert.match(h.node('settings-notice').textContent, /Enregistrement impossible/);
  assert.equal(h.node('name-input').value, 'Autre');
});

test('a disconnect never confirms the save and a late receipt cannot close the page', () => {
  const h = harness();
  h.node('name-input').type('Autre');
  h.node('save-settings').click();
  h.api.status = null;
  h.update();
  h.api.status = h.status;
  h.update();
  h.receipt('none');
  assert.deepEqual(h.redirects, []);
  assert.match(h.node('settings-notice').textContent, /Connexion interrompue/);
  assert.equal(h.sent.length, 1);
});

test('a draft keeps the original revision until the user acknowledges a conflict', () => {
  const h = harness();
  h.node('name-input').type('A');
  h.status.settings = {...h.status.settings, name: 'B', revision: 4};
  h.update();
  h.node('save-settings').click();
  assert.equal(h.sent.at(-1).revision, 3);
  h.receipt('stale');
  assert.match(h.node('settings-notice').textContent, /modifiés ailleurs/);
  h.node('save-settings').click();
  assert.equal(h.sent.at(-1).revision, 4);
  assert.equal(h.sent.at(-1).seq, 2);
});

test('settings are locked for a follower and while a series is prepared or running', () => {
  for (const [override, text] of [
    [{role: 'follower'}, /piloté par le maître/],
    [{series: {state: 'prepared'}}, /partie est préparée ou en cours/],
    [{series: {state: 'running'}}, /partie est préparée ou en cours/]
  ]) {
    const h = harness(override);
    assert.equal(h.node('settings-fields').disabled, true);
    assert.equal(h.node('save-settings').disabled, true);
    assert.match(h.node('settings-notice').textContent, text);
    assert.deepEqual(h.sent, []);
  }
});

test('missing settings disable editing and report an incomplete state', () => {
  const h = harness({settings: undefined});
  assert.equal(h.node('settings-fields').disabled, true);
  assert.match(h.node('settings-notice').textContent, /État incomplet/);
  assert.deepEqual(h.sent, []);
});

test('settings page ids exist in the markup and are unique', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'settings.html'), 'utf8');
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'settings.js'), 'utf8');
  const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(match => match[1]);
  assert.equal(new Set(ids).size, ids.length);
  for (const [, id] of code.matchAll(/\$\('([^']+)'\)/g)) {
    assert.ok(ids.includes(id), 'Missing settings.html id: ' + id);
  }
  for (const [, id] of code.matchAll(/\$\(color \+ '-(slider|lit)'\)/g)) {
    assert.ok(ids.includes('red-' + id) && ids.includes('green-' + id));
  }
});
