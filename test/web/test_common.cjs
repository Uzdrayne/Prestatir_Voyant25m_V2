'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');

function harness(status, actionFilter) {
  const nodes = new Map();
  function element() {
    return {
      textContent: '', hidden: false, dataset: {}, children: [],
      replaceChildren(...children) { this.children = children; },
      append(...children) { this.children.push(...children); },
      addEventListener() {}
    };
  }
  const document = {
    getElementById(id) {
      if (!nodes.has(id)) nodes.set(id, element());
      return nodes.get(id);
    },
    createElement: element,
    addEventListener() {},
    dispatchEvent() {}
  };
  if (actionFilter) document.getElementById('operation-targets').dataset.actionFilter = actionFilter;
  const sent = [], messages = [];
  let handlers;
  class ControlConnection {
    constructor(url, callbacks) {
      this.url = url;
      this.callbacks = callbacks;
      handlers = callbacks;
      this.ready = true;
      this.pending = null;
    }
    start() {
      this.callbacks.onConnection('online');
      this.callbacks.onState(status);
    }
    command(action) { sent.push(action); }
    sendProductMessage(type, fields) { messages.push({type, fields}); }
    reconnect() {}
  }
  const window = {
    ControlConnection,
    prestatir: null,
    name: mac => mac,
    location: {protocol: 'http:', host: '192.168.4.1'}
  };
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'common.js'), 'utf8');
  const ui = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'Prestatir_Network', 'web', 'ui.js'), 'utf8');
  vm.runInNewContext(ui + '\n' + code, {
    window, document, CustomEvent: class {},
    location: window.location, console
  });
  return {window, nodes, sent, handlers, messages};
}

test('the voyant owns settings extensions and rejects incomplete or running completions', () => {
  const {window, handlers, messages} = harness(status());
  const fields = {mode: 'preview-end'};
  assert.equal(window.prestatir.sendSettings(fields), true);
  assert.deepEqual(messages, [{type: 'settings', fields}]);
  assert.equal(handlers.onProductMessage({type: 'unknown'}), false);
  assert.equal(handlers.onProductMessage({type: 'settings-result', seq: 2, error: 'none'}), true);
  assert.throws(() => handlers.onProductMessage({type: 'settings-result', seq: 0, error: ''}), /invalid-settings-result/);
  assert.throws(() => handlers.validateReport({phase: 'completed', requestId: 1,
    operation: {result: 'ok', number: 1}}), /invalid-command-report/);
  assert.throws(() => handlers.validateReport({phase: 'completed', requestId: 1,
    operation: {...status().operation, requestId: 1, running: true}}), /invalid-command-report/);
});

function status() {
  return {
    ap: 'Prestatir-test',
    discoveryReady: true,
    self: 'AA:BB:CC:DD:EE:01',
    role: 'leader',
    owner: '00:00:00:00:00:00',
    groupId: 1,
    bootId: 2,
    green: false,
    busy: false,
    droppedEvents: 0,
    series: {
      sessionId: 7, state: 'prepared', phase: 'idle', remainingMs: 0,
      reloadMs: 60000, redMs: 7000, greenMs: 3000, repetitions: 3, repetition: 0,
      startAtMs: 0, preparedConfirmed: true, uncertain: false
    },
    devices: [],
    members: [],
    operation: {
      requestId: 1, action: 'series-prepare', running: false, startAtMs: 0,
      result: 'ok', targets: []
    }
  };
}

test('common status validation accepts page-game phase timer fields', () => {
  const {window} = harness(status());
  assert.equal(window.prestatir.status.series.phase, 'idle');
  assert.equal(window.prestatir.status.series.reloadMs, 60000);
});

test('USB battery is not presented as an empty battery', () => {
  const value = status();
  value.battery = {state: 'disabled', millivolts: null, percent: null, ageMs: 0};
  const {nodes, window} = harness(value);
  assert.equal(nodes.get('battery-state').textContent, 'Batterie non mesurée');
  assert.equal(nodes.get('battery-warning').hidden, true);
  assert.equal(window.prestatir.canCommand('series-start'), true);
});

test('estimated percentage, voltage and stale announcements remain explicit', () => {
  const value = status();
  value.battery = {state: 'normal', millivolts: 3800, percent: 50, ageMs: 0};
  const {nodes, window} = harness(value);
  assert.match(nodes.get('battery-state').textContent, /≈ 50 %.*3.80 V/);
  assert.match(window.prestatir.batteryText({...value.battery, ageMs: 3000}), /périmée/);
  assert.equal(window.prestatir.batteryText(null), 'Batterie inconnue');
});

test('device settings are validated and out-of-range brightness is refused', () => {
  const value = status();
  value.settings = {name: 'Poste 1', redPercent: 80, greenPercent: 60, revision: 2, saveFailed: false, firmware: 'v8'};
  const {window} = harness(value);
  assert.equal(window.prestatir.status.settings.redPercent, 80);
  const noSettings = harness(status());
  assert.equal(noSettings.window.prestatir.status.settings, undefined);
  for (const bad of [{redPercent: 5}, {greenPercent: 101}, {name: 3}, {saveFailed: 'no'}]) {
    const invalid = status();
    invalid.settings = {...value.settings, ...bad};
    const refused = harness(invalid);
    assert.equal(refused.window.prestatir.status, null);
    assert.match(refused.nodes.get('action-error').textContent, /diagnostic invalide/);
  }
});

test('a finished series returns the voyants to standby once, and only when all are reachable', () => {
  const finished = () => {
    const value = status();
    value.series.state = 'finished';
    value.series.phase = 'finished';
    value.members = [{mac: 'AA:BB:CC:DD:EE:02', paired: true, reachable: true, clockReady: true, battery: null}];
    return value;
  };
  const ok = harness(finished());
  assert.equal(ok.window.prestatir.returnToStandby(), true);
  assert.deepEqual(ok.sent, ['series-cancel']);
  assert.equal(ok.window.prestatir.returnToStandby(), false);
  assert.equal(ok.sent.length, 1);

  const lost = finished();
  lost.members[0].reachable = false;
  const unreachable = harness(lost);
  assert.equal(unreachable.window.prestatir.returnToStandby(), false);
  const uncertain = finished();
  uncertain.series.uncertain = true;
  assert.equal(harness(uncertain).window.prestatir.returnToStandby(), false);
  const running = finished();
  running.series.state = 'running';
  assert.equal(harness(running).window.prestatir.returnToStandby(), false);
});

test('a page opened before the series finished never returns the voyants to standby', () => {
  const value = status();
  value.members = [{mac: 'AA:BB:CC:DD:EE:02', paired: true, reachable: true, clockReady: true, battery: null}];
  value.series.state = 'running';
  value.series.phase = 'green';
  const h = harness(value);
  assert.equal(h.window.prestatir.returnToStandby(), false);
  value.series.state = 'finished';
  value.series.phase = 'finished';
  assert.equal(h.window.prestatir.returnToStandby(), false);
  assert.deepEqual(h.sent, []);
});

test('voyants are named by rank and unknown devices by short id', () => {
  const value = status();
  value.members = [{mac: 'AA:BB:CC:DD:EE:02', paired: true, reachable: true, clockReady: true, battery: null},
    {mac: 'AA:BB:CC:DD:EE:03', paired: true, reachable: true, clockReady: true, battery: null}];
  const {window} = harness(value);
  const api = window.prestatir;
  assert.equal(api.name('AA:BB:CC:DD:EE:01'), 'Maître');
  assert.equal(api.name('AA:BB:CC:DD:EE:02'), 'Voyant 2');
  assert.equal(api.name('AA:BB:CC:DD:EE:03'), 'Voyant 3');
  assert.equal(api.name('AA:BB:CC:DD:EE:09'), 'Voyant DDEE09');
  assert.equal(api.shortId('AA:BB:CC:DD:EE:09'), 'DDEE09');
});

test('battery info gives an estimated percentage, a low level and stale state', () => {
  const {window} = harness(status());
  const info = window.prestatir.batteryInfo;
  assert.deepEqual({...info({state: 'normal', millivolts: 3900, percent: 64, ageMs: 100})},
    {measured: true, percent: 64, text: '64 %', level: 'ok', stale: false});
  assert.equal(info({state: 'normal', millivolts: 3500, percent: 18, ageMs: 4000}).level, 'low');
  assert.equal(info({state: 'normal', millivolts: 3500, percent: 18, ageMs: 4000}).stale, true);
  assert.equal(info({state: 'disabled', millivolts: null, percent: null, ageMs: 0}).text, '—');
  assert.equal(info(null).level, 'unknown');
});

test('critical member warns without declaring the group stopped', () => {
  const value = status();
  value.members = [{mac: 'AA:BB:CC:DD:EE:02', paired: true, reachable: true, clockReady: true,
    battery: {state: 'shutdown', millivolts: 3400, percent: 3, ageMs: 0}}];
  const {nodes, window} = harness(value);
  assert.match(nodes.get('battery-warning').textContent, /Voyant 2 :.*Les autres voyants continuent/);
  assert.equal(nodes.get('battery-warning').hidden, false);
  assert.equal(window.prestatir.canCommand('series-start'), false);
  assert.equal(window.prestatir.canCommand('series-prepare'), false);
  assert.equal(window.prestatir.canCommand('series-stop'), true);
});

test('local low, invalid or warming-up battery blocks new actions, not Stop', () => {
  for (const state of ['low', 'fault', 'measuring']) {
    const value = status();
    value.battery = {state, millivolts: state === 'low' ? 3400 : null,
      percent: state === 'low' ? 3 : null, ageMs: 0};
    const {window} = harness(value);
    assert.equal(window.prestatir.canCommand('series-start'), false);
    assert.equal(window.prestatir.canCommand('series-stop'), true);
  }
});

test('group limits apply to members and operation targets when announced', () => {
  const value = status();
  value.groupConfig = {enabled: true, canCreateGroup: false, canBeLeader: true,
    canBeFollower: false, synchronized: true, maxDevices: 7, maxPeers: 16};
  value.members = Array.from({length: 6}, (_, i) => ({mac: 'AA:BB:CC:DD:EE:0' + (i + 2),
    paired: true, reachable: true, clockReady: true}));
  const h = harness(value);
  assert.equal(h.window.prestatir.status, value);
  assert.equal(h.window.prestatir.canCommand('create'), false);
  value.groupConfig.maxDevices = 6;
  assert.match(harness(value).nodes.get('action-error').textContent, /Réponse de diagnostic invalide/);
  value.members = [];
  value.operation.targets = Array.from({length: 7}, () => ({
    mac: value.self, result: 'ok', confirmation: 'confirmed'}));
  assert.match(harness(value).nodes.get('action-error').textContent, /Réponse de diagnostic invalide/);
});

test('malformed battery data is explicitly rejected', () => {
  for (const battery of [
    {state: 'normal', millivolts: 3800, percent: 101, ageMs: 0},
    {state: 'normal', millivolts: 4500, percent: 50, ageMs: 0},
    {state: 'disabled', millivolts: 0, percent: 0, ageMs: 0},
    {state: 'normal', millivolts: 3800, percent: 50, ageMs: -1}
  ]) {
    const value = status();
    value.battery = battery;
    const {nodes} = harness(value);
    assert.match(nodes.get('action-error').textContent, /Réponse de diagnostic invalide/);
  }
});

test('connection badge changes to connected when the WebSocket state is received', () => {
  const {nodes} = harness(status());
  assert.equal(nodes.get('link-pill').textContent, 'Connecté');
  assert.equal(nodes.get('link-pill').dataset.state, 'ok');
});

test('common status validation rejects a missing phase timer field', () => {
  const value = status();
  delete value.series.remainingMs;
  const {nodes} = harness(value);
  assert.match(nodes.get('action-error').textContent, /Réponse de diagnostic invalide/);
});

test('uncertain series blocks new commands but still allows an explicit Stop retry', () => {
  const value = status();
  value.series.uncertain = true;
  const {window} = harness(value);
  assert.equal(window.prestatir.canCommand('series-start'), false);
  assert.equal(window.prestatir.canCommand('series-prepare'), false);
  assert.equal(window.prestatir.canCommand('series-stop'), true);
  assert.equal(window.prestatir.canCommand('series-recover'), true);
});

test('common status accepts dedicated Passer and Stop operation reports', () => {
  for (const action of ['series-skip-reload', 'series-stop', 'series-recover']) {
    const value = status();
    value.operation.action = action;
    const {window, nodes} = harness(value);
    assert.equal(window.prestatir.status.operation.action, action);
    assert.match(nodes.get('operation-state').textContent, /Passage|Arrêt|Récupération/);
  }
});

test('group command target reports use their action label instead of undefined', () => {
  for (const [action, label] of [['pair', 'Appairage'], ['unpair', 'Libération du voyant'],
    ['identify', 'Identification'], ['dissolve', 'Libération du groupe']]) {
    const value = status();
    value.operation.action = action;
    value.operation.targets = [{mac: 'AA:BB:CC:DD:EE:02', confirmation: 'confirmed', result: 'ok'}];
    const {nodes} = harness(value);
    assert.equal(nodes.get('operation-targets').children[0].textContent,
      'Voyant DDEE02 : ' + label + ' : Confirmé');
  }
});

test('discipline preparation targets exclude results from unrelated commands', () => {
  for (const action of ['pair', 'series-stop', 'series-prepare']) {
    const value = status();
    value.operation.action = action;
    value.operation.targets = [{mac: value.self, confirmation: 'confirmed', result: 'ok'}];
    const {nodes} = harness(value, 'series-prepare');
    const targets = nodes.get('operation-targets').children;
    if (action === 'series-prepare') {
      assert.equal(targets.length, 1);
      assert.equal(targets[0].textContent, 'Ce voyant : préparation Confirmé');
    } else {
      assert.equal(targets.length, 0);
    }
  }
});
