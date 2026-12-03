'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');

function harness(status) {
  const nodes = new Map();
  function element() {
    return {
      textContent: '', hidden: false, dataset: {},
      replaceChildren() {},
      addEventListener() {}
    };
  }
  const document = {
    getElementById(id) {
      if (!nodes.has(id)) nodes.set(id, element());
      return nodes.get(id);
    },
    addEventListener() {},
    dispatchEvent() {}
  };
  class ControlConnection {
    constructor(url, callbacks) {
      this.url = url;
      this.callbacks = callbacks;
      this.ready = true;
      this.pending = null;
    }
    start() {
      this.callbacks.onConnection('online');
      this.callbacks.onState(status);
    }
    command() {}
    reconnect() {}
  }
  const window = {
    ControlConnection,
    prestatir: null,
    name: mac => mac,
    location: {protocol: 'http:', host: '192.168.4.1'}
  };
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'common.js'), 'utf8');
  vm.runInNewContext(code, {
    window, document, CustomEvent: class {},
    location: window.location, console
  });
  return {window, nodes};
}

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
});

test('common status accepts dedicated Passer and Stop operation reports', () => {
  for (const action of ['series-skip-reload', 'series-stop']) {
    const value = status();
    value.operation.action = action;
    const {window, nodes} = harness(value);
    assert.equal(window.prestatir.status.operation.action, action);
    assert.match(nodes.get('operation-state').textContent, /Passage|Arrêt/);
  }
});
