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
    discoveryReady: true, role: 'leader', self: 'AA:BB:CC:A4:F2:C1',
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
    document, console, Date,
    location: {assign: destination => redirects.push(destination)},
    setInterval: callback => { interval = callback; return 1; },
    clearInterval() { interval = null; },
    setTimeout() { return 1; }
  });
  return {
    api, status, sent, redirects, node: id => document.getElementById(id),
    update: () => listeners['prestatir-update'](), tick: () => interval && interval()
  };
}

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

test('saving sends the trimmed name and leaves only after the voyant confirms a new revision', () => {
  const h = harness();
  h.node('name-input').type('  Poste 2 droite ');
  h.node('green-slider').type('90');
  h.node('save-settings').click();
  assert.deepEqual(h.sent.at(-1), {mode: 'save', name: 'Poste 2 droite', red: 80, green: 90});
  assert.equal(h.node('save-settings').textContent, 'Enregistrement…');
  assert.deepEqual(h.redirects, []);

  h.status.settings = {...h.status.settings, name: 'Poste 2 droite', greenPercent: 90, revision: 4};
  h.update();
  assert.deepEqual(h.redirects, ['/']);
});

test('a failed save keeps the page open and says so', () => {
  const h = harness();
  h.node('name-input').type('Autre');
  h.node('save-settings').click();
  h.status.settings = {...h.status.settings, revision: 4, saveFailed: true};
  h.update();
  assert.deepEqual(h.redirects, []);
  assert.equal(h.node('settings-notice').hidden, false);
  assert.match(h.node('settings-notice').textContent, /Enregistrement impossible/);
  assert.equal(h.node('name-input').value, 'Autre');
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

test('an old firmware without settings explains that an update is required', () => {
  const h = harness({settings: undefined});
  assert.equal(h.node('settings-fields').disabled, true);
  assert.match(h.node('settings-notice').textContent, /mise à jour du firmware/);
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
