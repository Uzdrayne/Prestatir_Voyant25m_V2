'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');

function harness(series, extra = {}, storage = new Map()) {
  const nodes = new Map();
  let time = 1000;
  const clock = {now: () => time};
  const intervals = [];
  function element() {
    return {
      disabled: false, hidden: false, open: false, textContent: '', children: [], events: {}, dataset: {},
      append(...children) { this.children.push(...children); },
      replaceChildren(...children) { this.children = children; },
      setAttribute() {},
      addEventListener(name, callback) { this.events[name] = callback; },
      click() { if (!this.disabled && this.events.click) this.events.click(); },
      showModal() { this.open = true; },
      close() { this.open = false; }
    };
  }
  const document = {
    getElementById(id) {
      if (!nodes.has(id)) nodes.set(id, element());
      return nodes.get(id);
    },
    createElement: element,
    addEventListener() {},
    querySelectorAll() { return []; }
  };
  const status = {
    discoveryReady: true, role: 'leader', busy: false, series,
    self: 'AA:BB:CC:DD:EE:01', battery: {state: 'normal', percent: 82, millivolts: 4000, ageMs: 0},
    members: [], devices: [], droppedEvents: 0,
    operation: {action: '', result: 'ok', running: false},
    ...extra
  };
  const redirects = [];
  const commands = [];
  const api = {
    status,
    canCommand: () => true,
    batteryText: () => 'Batterie non mesurée',
    batteryInfo: battery => ({
      measured: Boolean(battery), percent: battery ? battery.percent : null,
      text: battery ? battery.percent + ' %' : '—', level: battery ? 'ok' : 'unknown', stale: false
    }),
    shortId: mac => String(mac).replaceAll(':', '').slice(-6),
    label: mac => {
      const named = status.devices.find(device => device.mac === mac && device.name);
      return (mac === status.self ? status.settings && status.settings.name : named && named.name)
        || String(mac).replaceAll(':', '').slice(-6);
    },
    name: mac => 'Voyant ' + mac.slice(-2),
    command: (...args) => commands.push(args),
    returnToStandby() {}
  };
  const location = {assign: destination => redirects.push(destination)};
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'devices.js'), 'utf8');
  const ui = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'Prestatir_Network', 'web', 'ui.js'), 'utf8');
  vm.runInNewContext(ui + '\n' + code, {
    window: {prestatir: api, location},
    document, location, console, setTimeout() { return 1; }, clearTimeout() {},
    setInterval(callback) { intervals.push(callback); return 1; }, Date: clock,
    sessionStorage: {
      getItem: key => storage.get(key) ?? null,
      setItem: (key, value) => storage.set(key, value),
      removeItem: key => storage.delete(key)
    }
  });
  return {redirects, commands, storage, button: document.getElementById('open-session'),
    node: id => document.getElementById(id),
    // Fait avancer l'horloge simulée puis déclenche le rafraîchissement périodique de la page.
    advance: ms => { time += ms; intervals.forEach(callback => callback()); }};
}

const member = (mac, fields) => ({
  mac, paired: true, reachable: true, clockReady: true,
  battery: {state: 'normal', percent: 64, millivolts: 3900, ageMs: 500}, ...fields
});
const idle = {state: 'idle', uncertain: false};

test('a follower-only profile never requests creation or offers pairing', () => {
  const h = harness(idle, {role: 'free', groupConfig: {enabled: true, canCreateGroup: false}});
  h.advance(15000);
  assert.deepEqual(h.commands, []);
  assert.equal(h.node('near-section').hidden, true);
  assert.match(h.node('readiness-state').textContent, /désactivée/);
});

test('the advertised capacity includes the local voyant', () => {
  const h = harness(idle, {groupConfig: {maxDevices: 2}, members: [member('AA:BB:CC:DD:EE:02')],
    devices: [{mac: 'AA:BB:CC:DD:EE:03', compatible: true, role: 'free'}]});
  assert.equal(h.node('group-count').textContent, '2 / 2');
  h.node('near').children[0].children[2].click();
  assert.equal(h.node('sheet-body').children.at(-1).children[0].disabled, true);
});

test('group heading counts voyants ready and flags synchronisation in progress', () => {
  const h = harness(idle, {members: [member('AA:BB:CC:DD:EE:02'), member('AA:BB:CC:DD:EE:03', {clockReady: false})]});
  assert.equal(h.node('group-heading').textContent, 'Synchronisation · 2 sur 3');
  assert.equal(h.node('group-heading').dataset.tone, 'amber');
  assert.equal(h.node('group-alert').hidden, true);
  assert.equal(h.node('groupbox').children.length, 3);
});

test('a lost voyant shows an incident banner and blocks the green status', () => {
  const lost = member('AA:BB:CC:DD:EE:03', {reachable: false, battery: {state: 'normal', percent: 18, millivolts: 3500, ageMs: 14000}});
  const h = harness(idle, {members: [member('AA:BB:CC:DD:EE:02'), lost]});
  assert.equal(h.node('group-heading').textContent, 'Groupe incomplet · 2 sur 3');
  assert.equal(h.node('group-alert').hidden, false);
  assert.equal(h.node('group-alert-title').textContent, 'Voyant 03 injoignable');
  assert.match(h.node('group-alert-text').textContent, /il y a 14 s\. Départ impossible\./);
});

test('a custom name replaces the short id on the voyant rows', () => {
  const h = harness(idle, {
    settings: {name: 'ESP_ROUGE'},
    members: [member('AA:BB:CC:DD:EE:02')],
    devices: [{mac: 'AA:BB:CC:DD:EE:02', name: 'Poste 2 droite'}]
  });
  const metas = h.node('groupbox').children.map(row => row.children[1].children[1].textContent);
  assert.equal(metas[0], 'ESP_ROUGE · prêt');
  assert.equal(metas[1], 'Poste 2 droite · prêt');
  const unnamed = harness(idle, {members: [member('AA:BB:CC:DD:EE:02')]});
  assert.equal(unnamed.node('groupbox').children[1].children[1].children[1].textContent, 'DDEE02 · prêt');
});

test('a released voyant stays free on reload until the user reuses it', () => {
  const selfMac = 'AA:BB:CC:DD:EE:01';
  const released = harness(idle, {role: 'free'}, new Map([['prestatir-released:' + selfMac, '1']]));
  assert.deepEqual(released.commands, []);
  assert.equal(released.node('group-heading').textContent, 'Voyant libéré');

  // Toucher le voyant libéré propose de le réutiliser, ce qui recrée le groupe.
  released.node('groupbox').children[0].click();
  const sheetButtons = released.node('sheet-body').children.flatMap(node => node.children || []);
  const reuse = sheetButtons.find(node => node.textContent === 'Réutiliser dans mon groupe');
  assert.ok(reuse);
  reuse.click();
  assert.equal(released.storage.size, 0);
  assert.deepEqual(released.commands, [['create']]);

  // Sans libération mémorisée, un voyant libre reprend son groupe comme avant.
  const fresh = harness(idle, {role: 'free'});
  assert.deepEqual(fresh.commands, [['create']]);
});

test('the last-signal age keeps counting between state updates', () => {
  const lost = member('AA:BB:CC:DD:EE:03', {reachable: false, battery: {state: 'normal', percent: 18, millivolts: 3500, ageMs: 14000}});
  const h = harness(idle, {members: [lost]});
  const meta = () => h.node('groupbox').children[1].children[1].children[1].textContent;
  assert.equal(meta(), 'DDEE03 · perdu · 14 s · dernière valeur');
  h.advance(6000);
  assert.equal(meta(), 'DDEE03 · perdu · 20 s · dernière valeur');
  assert.match(h.node('group-alert-text').textContent, /il y a 20 s/);
});

test('every voyant ready shows the group as ready', () => {
  const h = harness(idle, {members: [member('AA:BB:CC:DD:EE:02')]});
  assert.equal(h.node('group-heading').textContent, 'Prêt · 2 sur 2');
  assert.equal(h.node('group-heading').dataset.tone, 'green');
});

for (const state of ['prepared', 'scheduled', 'running']) {
  test(`Voir la séance opens the game page when state is ${state}`, () => {
    const h = harness({state, uncertain: false});
    assert.equal(h.button.textContent, 'Voir la séance');
    h.button.click();
    assert.deepEqual(h.redirects, ['/game.html']);
  });
}

test('uncertain session opens the game page', () => {
  const h = harness({state: 'running', uncertain: true});
  h.button.click();
  assert.deepEqual(h.redirects, ['/game.html']);
});

test('choosing a discipline opens the discipline page when idle', () => {
  const h = harness({state: 'idle', uncertain: false});
  assert.equal(h.button.textContent, 'Choisir une discipline');
  h.button.click();
  assert.deepEqual(h.redirects, ['/session.html']);
});
