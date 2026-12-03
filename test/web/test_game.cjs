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
      disabled: false, hidden: false, open: false, textContent: '', children: [], events: {},
      append(...children) { this.children.push(...children); },
      replaceChildren(...children) { this.children = children; },
      addEventListener(name, callback) { this.events[name] = callback; },
      click() { if (!this.disabled && !this.hidden && this.events.click) this.events.click(); },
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
  const status = {
    discoveryReady: true,
    role: 'leader',
    busy: false,
    series: {
      state: 'prepared', phase: 'idle', sessionId: 7, preparedConfirmed: true, uncertain: false,
      remainingMs: 0, reloadMs: 60000, redMs: 7000, greenMs: 3000, repetitions: 3, repetition: 0
    },
    members: [{mac: 'AA:BB:CC:DD:EE:FF', paired: true, reachable: true, clockReady: true}],
    operation: {
      action: 'series-prepare', result: 'ok', running: false, rollingBack: false,
      rollbackAttempted: false, targets: []
    }
  };
  const commands = [];
  const api = {
    status,
    canCommand: action => !status.busy && (!status.series.uncertain || action === 'series-stop'),
    name: () => 'Voyant',
    command: (...args) => commands.push(args)
  };
  let now = 1000;
  let timerCallback = null;
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'game.js'), 'utf8');
  vm.runInNewContext(code, {
    window: {prestatir: api},
    document,
    performance: {now: () => now},
    setInterval: callback => { timerCallback = callback; return 1; }
  });
  return {
    status, commands, node: id => document.getElementById(id),
    update: () => listeners['prestatir-update'](),
    advance: ms => { now += ms; },
    tick: () => timerCallback()
  };
}

test('game page provides unique markup ids for every script control', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'game.html'), 'utf8');
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'game.js'), 'utf8');
  const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(match => match[1]);
  assert.equal(new Set(ids).size, ids.length);
  const markupIds = new Set(ids);
  for (const [, id] of code.matchAll(/\$\('([^']+)'\)/g)) {
    assert.ok(markupIds.has(id), 'Missing game.html id: ' + id);
  }
});

test('prepared game waits for an explicit start confirmation', () => {
  const h = harness();
  assert.equal(h.node('game-timer').textContent, 'En attente');
  assert.match(h.node('game-detail').textContent, /compte à rebours est arrêté/);
  assert.equal(h.commands.length, 0);

  h.node('start-game').click();
  assert.equal(h.node('start-confirmation').open, true);
  assert.match(h.node('start-explanation').textContent, /rechargement de 01:00 commencera seulement/);
  assert.equal(h.commands.length, 0);
  h.node('cancel-start').click();
  assert.equal(h.commands.length, 0);

  h.node('start-game').click();
  h.node('confirm-start').click();
  assert.equal(h.commands.length, 1);
  assert.equal(h.commands[0][0], 'series-start');
});

test('start confirmation rechecks that the group is still ready', () => {
  const h = harness();
  h.node('start-game').click();
  h.status.members[0].reachable = false;
  h.update();
  h.node('confirm-start').click();
  assert.equal(h.commands.length, 0);
  assert.equal(h.node('start-confirmation').open, false);
});

test('scheduled departure is distinct from reloading and live phases show a countdown', () => {
  const h = harness();
  h.status.series.state = 'scheduled';
  h.status.series.phase = 'scheduled';
  h.status.series.remainingMs = 3000;
  h.update();
  assert.equal(h.node('game-phase').textContent, 'Départ synchronisé');
  assert.equal(h.node('game-timer').textContent, '00:03');
  assert.match(h.node('game-detail').textContent, /rechargement commencera à l’échéance/);

  h.advance(1200);
  h.tick();
  assert.equal(h.node('game-timer').textContent, '00:02');

  h.status.series.state = 'running';
  h.status.series.phase = 'reloading';
  h.status.series.remainingMs = 60000;
  h.update();
  assert.equal(h.node('game-phase').textContent, 'Rechargement');
  assert.equal(h.node('game-timer').textContent, '01:00');

  h.status.series.phase = 'red';
  h.status.series.remainingMs = 7000;
  h.status.series.repetition = 2;
  h.update();
  assert.equal(h.node('game-phase').textContent, 'Phase rouge');
  assert.equal(h.node('game-progress').textContent, 'Répétition 2 / 3');
  assert.equal(h.node('game-timer').textContent, '00:07');
});

test('Passer is confirmed only during a reloading phase and blocked for an unreachable member', () => {
  const h = harness();
  h.status.series.state = 'running';
  h.status.series.phase = 'reloading';
  h.update();
  assert.equal(h.node('skip-reload').hidden, false);
  assert.equal(h.node('skip-reload').disabled, false);
  assert.equal(h.node('stop-game').hidden, false);

  h.node('skip-reload').click();
  assert.equal(h.node('skip-confirmation').open, true);
  h.node('confirm-skip').click();
  assert.deepEqual(h.commands[0], ['series-skip-reload']);

  h.status.members[0].reachable = false;
  h.update();
  assert.equal(h.node('skip-reload').disabled, true);
  assert.match(h.node('group-readiness').textContent, /Passage bloqué/);
});

test('Stop stays available to resolve uncertainty and restart is blocked until confirmed', () => {
  const h = harness();
  h.status.series.state = 'finished';
  h.status.series.uncertain = true;
  h.status.operation.action = 'series-stop';
  h.status.operation.result = 'timeout';
  h.update();
  assert.equal(h.node('stop-game').hidden, false);
  assert.equal(h.node('stop-game').disabled, false);
  assert.equal(h.node('restart-game').hidden, true);
  assert.match(h.node('game-warning').textContent, /Arrêt non confirmé/);

  h.node('stop-game').click();
  h.node('confirm-stop').click();
  assert.equal(h.commands[0][0], 'series-stop');
});

test('Recommencer re-prepares the same discipline without starting it', () => {
  const h = harness();
  h.status.series.state = 'finished';
  h.status.series.phase = 'finished';
  h.update();
  assert.equal(h.node('restart-game').hidden, false);
  h.node('restart-game').click();
  assert.equal(h.node('restart-confirmation').open, true);
  assert.match(h.node('restart-explanation').textContent, /ne démarrera pas/);
  h.node('confirm-restart').click();
  assert.deepEqual(JSON.parse(JSON.stringify(h.commands[0])), ['series-prepare', null, {
    reloadMs: 60000, redMs: 7000, greenMs: 3000, repetitions: 3
  }]);
  h.status.series.state = 'prepared';
  h.status.series.preparedConfirmed = false;
  h.status.busy = true;
  h.update();
  assert.equal(h.node('start-game').hidden, false);
  assert.equal(h.node('start-game').disabled, true);
  assert.equal(h.commands.length, 1);
});
