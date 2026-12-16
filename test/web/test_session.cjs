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
    series: {state: 'idle', sessionId: 0, preparedConfirmed: false, uncertain: false},
    members: [{mac: 'AA:BB:CC:DD:EE:FF', paired: true, reachable: true, clockReady: true}],
    operation: {action: 'create', result: 'ok', running: false}
  };
  const api = {status, canCommand: () => !status.busy && !status.series.uncertain,
    name: () => 'Voyant', returnToStandby() {}, command: (...args) => commands.push(args)};
  const redirects = [];
  const fetch = async () => ({ok: true, json: async () => ({
    defaultReloadMs: 60000,
    presets: [{id: 1, name: 'Test', redMs: 1000, greenMs: 1000, repetitions: 1}]
  })});
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'session.js'), 'utf8');
  const context = vm.createContext({
    window: {prestatir: api, location: {replace: path => redirects.push(path)}},
    document, fetch, console, AbortController, setTimeout, clearTimeout
  });
  const http = path.join(__dirname, '..', '..', '..', 'Prestatir_Network', 'web', 'http.js');
  vm.runInContext(fs.readFileSync(http, 'utf8'), context);
  vm.runInContext(code, context);
  return {
    status, commands, redirects, node: id => document.getElementById(id),
    update: () => listeners['prestatir-update']()
  };
}

test('discipline page back link returns to the group page', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'session.html'), 'utf8');
  assert.match(html, /<a class="back" href="\/">← Groupe<\/a>/);
});

test('confirmed preparation opens the game page without starting the series', () => {
  const h = harness();
  h.status.series.state = 'prepared';
  h.status.series.sessionId = 7;
  h.status.series.preparedConfirmed = true;
  h.update();
  h.update();
  assert.deepEqual(h.redirects, ['/game.html']);
  assert.equal(h.commands.length, 0);
});

test('discipline preparation requires explicit confirmation', async () => {
  const h = harness();
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(h.node('prepare-session').disabled, false);
  h.node('prepare-session').click();
  assert.equal(h.node('prepare-confirmation').open, true);
  assert.equal(h.commands.length, 0);
  h.node('confirm-prepare').click();
  assert.equal(h.commands.length, 1);
  assert.equal(h.commands[0][0], 'series-prepare');
  assert.equal(h.commands[0][2].reloadMs, 60000);
});

test('discipline selection stays blocked while a group member is not ready', () => {
  const h = harness();
  h.status.members[0].reachable = false;
  h.update();
  assert.equal(h.node('prepare-session').disabled, true);
  h.status.members[0].reachable = true;
  h.status.series.state = 'scheduled';
  h.update();
  assert.equal(h.node('prepare-session').disabled, true);
});
