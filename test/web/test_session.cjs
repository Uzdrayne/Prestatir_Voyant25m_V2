'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');

function harness() {
  const nodes = new Map();
  const listeners = {};
  function element() {
    return {
      disabled: false, hidden: false, textContent: '', children: [], events: {},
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
    addEventListener(name, callback) { listeners[name] = callback; }
  };
  const commands = [];
  const status = {
    discoveryReady: true, role: 'leader', busy: false,
    series: {state: 'prepared', sessionId: 7, preparedConfirmed: true, uncertain: false},
    members: [{mac: 'AA:BB:CC:DD:EE:FF', paired: true, reachable: true, clockReady: true}],
    operation: {action: 'series-prepare', result: 'ok', running: false}
  };
  const api = {status, canCommand: () => !status.busy && !status.series.uncertain,
    name: () => 'Voyant', command: (...args) => commands.push(args)};
  const fetch = async () => ({ok: true, json: async () => ({
    defaultReloadMs: 60000,
    presets: [{id: 1, name: 'Test', redMs: 1000, greenMs: 1000, repetitions: 1}]
  })});
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'session.js'), 'utf8');
  vm.runInNewContext(code, {window: {prestatir: api}, document, fetch, console});
  return {status, commands, node: id => document.getElementById(id), update: () => listeners['prestatir-update']()};
}

test('start requires a confirmed preparation and rechecks readiness on confirmation', () => {
  const h = harness();
  assert.equal(h.node('start-session').disabled, false);
  h.node('start-session').click();
  assert.equal(h.node('start-confirmation').open, true);
  h.status.members[0].clockReady = false;
  h.update();
  h.node('confirm-start').click();
  assert.equal(h.commands.length, 0);
  h.status.members[0].clockReady = true;
  h.update();
  h.node('start-session').click();
  h.node('confirm-start').click();
  assert.equal(h.commands.length, 1);
  assert.equal(h.commands[0][0], 'series-start');
});

test('an uncertain cancellation remains visible and blocks starting', () => {
  const h = harness();
  h.status.series.uncertain = true;
  h.status.series.state = 'idle';
  h.update();
  assert.equal(h.node('start-session').disabled, true);
  assert.match(h.node('start-status').textContent, /non confirmée/);
  assert.equal(h.node('prepare-session').disabled, true);
});

test('preparation and member readiness are required before scheduling', () => {
  const h = harness();
  h.status.series.preparedConfirmed = false;
  h.update();
  assert.equal(h.node('start-session').disabled, true);
  h.status.series.preparedConfirmed = true;
  h.status.members[0].reachable = false;
  h.update();
  assert.equal(h.node('start-session').disabled, true);
  h.status.members[0].reachable = true;
  h.status.series.state = 'scheduled';
  h.update();
  assert.equal(h.node('start-session').disabled, true);
  assert.match(h.node('start-status').textContent, /programmé/);
});
