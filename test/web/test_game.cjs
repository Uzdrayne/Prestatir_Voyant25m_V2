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
      disabled: false, hidden: false, open: false, textContent: '', children: [], events: {}, attributes: {},
      setAttribute(name, value) { this.attributes[name] = value; },
      getAttribute(name) { return this.attributes[name] ?? null; },
      removeAttribute(name) { delete this.attributes[name]; },
      append(...children) { this.children.push(...children); },
      replaceChildren(...children) { this.children = children; },
      addEventListener(name, callback) { this.events[name] = callback; },
      click(event = {}) { if (!this.disabled && !this.hidden && this.events.click) this.events.click(event); },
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
    canCommand: action => !status.busy
      && (!status.series.uncertain || action === 'series-stop' || action === 'series-recover'),
    name: () => 'Voyant',
    batteryText: () => 'Batterie non mesurée',
    command: (...args) => commands.push(args)
  };
  let now = 1000;
  let timerCallback = null;
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'game.js'), 'utf8');
  const redirects = [];
  const ui = fs.readFileSync(path.join(__dirname, '..', '..', '..', 'Prestatir_Network', 'web', 'ui.js'), 'utf8');
  vm.runInNewContext(ui + '\n' + code, {
    window: {prestatir: api, location: {assign: destination => redirects.push(destination)}},
    document,
    performance: {now: () => now},
    setInterval: callback => { timerCallback = callback; return 1; },
    setTimeout: () => 1,
    clearTimeout() {}
  });
  return {
    api, status, commands, redirects, node: id => document.getElementById(id),
    update: () => listeners['prestatir-update'](),
    advance: ms => { now += ms; },
    tick: () => timerCallback()
  };
}

test('a critical member is never shown as ready even with a qualified clock', () => {
  const h = harness();
  h.status.members = [{
    mac: 'AA:BB:CC:DD:EE:02', paired: true, reachable: true, clockReady: true,
    battery: {state: 'shutdown', millivolts: 3400, percent: 3, ageMs: 0}
  }];
  h.update();
  const text = h.node('game-members').children[1].children.map(child => child.textContent).join(' ');
  assert.match(text, /alimentation à vérifier/);
  assert.doesNotMatch(text, /prêt/);
});

test('game page provides unique markup ids for every script control', () => {
  const html = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'game.html'), 'utf8');
  const code = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'game.js'), 'utf8');
  const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(match => match[1]);
  assert.equal(new Set(ids).size, ids.length);
  assert.doesNotMatch(html, /id="(?:start-confirmation|skip-confirmation)"/);
  assert.match(html, /<a id="game-back-link" class="back" role="link" aria-disabled="true" tabindex="-1">/);
  const markupIds = new Set(ids);
  for (const [, id] of code.matchAll(/\$\('([^']+)'\)/g)) {
    assert.ok(markupIds.has(id), 'Missing game.html id: ' + id);
  }
});

test('returning from a prepared game cancels it before opening discipline selection', () => {
  const h = harness();
  const event = {preventDefault() { this.defaultPrevented = true; }};
  h.node('game-back-link').click(event);
  assert.equal(event.defaultPrevented, true);
  assert.deepEqual(h.commands[0], ['series-stop']);
  assert.deepEqual(h.redirects, []);
  assert.equal(h.node('game-back-link').textContent, 'Annulation de la préparation…');

  h.status.series.state = 'idle';
  h.status.series.preparedConfirmed = false;
  h.status.operation.action = 'series-stop';
  h.status.operation.result = 'ok';
  h.update();
  assert.deepEqual(h.redirects, ['/session.html']);
});

test('unconfirmed preparation cancellation stays on the game page', () => {
  const h = harness();
  h.node('game-back-link').click({preventDefault() {}});
  h.status.series.uncertain = true;
  h.status.operation.action = 'series-stop';
  h.status.operation.result = 'timeout';
  h.update();
  assert.deepEqual(h.redirects, []);
  assert.equal(h.node('stop-game').hidden, false);

  h.node('game-back-link').click({preventDefault() {}});
  assert.deepEqual(h.commands[1], ['series-stop']);
  h.status.series.state = 'idle';
  h.status.series.uncertain = false;
  h.status.operation.result = 'ok';
  h.update();
  assert.deepEqual(h.redirects, ['/session.html']);
});

test('discipline return stays disabled during departure and every running phase', () => {
  const h = harness();
  for (const phase of ['scheduled', 'reloading', 'red', 'green']) {
    h.status.series.state = phase === 'scheduled' ? 'scheduled' : 'running';
    h.status.series.phase = phase;
    h.update();
    const link = h.node('game-back-link');
    assert.equal(link.getAttribute('aria-disabled'), 'true');
    assert.equal(link.getAttribute('tabindex'), '-1');
    assert.equal(link.getAttribute('href'), null);
    const event = {preventDefault() { this.defaultPrevented = true; }};
    link.click(event);
    assert.equal(event.defaultPrevented, true);
    assert.equal(h.commands.length, 0);
    assert.deepEqual(h.redirects, []);
  }
  h.status.series.state = 'finished';
  h.status.series.phase = 'finished';
  h.update();
  const link = h.node('game-back-link');
  assert.equal(link.getAttribute('aria-disabled'), 'false');
  assert.equal(link.getAttribute('tabindex'), '0');
  assert.equal(link.getAttribute('href'), '/session.html');
  const event = {preventDefault() { this.defaultPrevented = true; }};
  link.click(event);
  assert.equal(event.defaultPrevented, undefined);
  assert.equal(h.commands.length, 0);
});

test('discipline return rechecks the current state when clicked', () => {
  const h = harness();
  h.status.series.state = 'running';
  const event = {preventDefault() { this.defaultPrevented = true; }};
  h.node('game-back-link').click(event);
  assert.equal(event.defaultPrevented, true);
  assert.equal(h.node('game-back-link').getAttribute('href'), null);
  assert.equal(h.commands.length, 0);
});

test('discipline return waits for a known, settled session state', () => {
  const h = harness();
  h.status.series.state = 'finished';
  h.status.busy = true;
  h.update();
  assert.equal(h.node('game-back-link').getAttribute('href'), null);
  h.status.busy = false;
  h.status.series.uncertain = true;
  h.update();
  assert.equal(h.node('game-back-link').getAttribute('href'), null);
  h.status.series.uncertain = false;
  h.update();
  assert.equal(h.node('game-back-link').getAttribute('href'), '/session.html');
  h.api.status = null;
  h.update();
  assert.equal(h.node('game-back-link').getAttribute('href'), null);
});

test('prepared game starts directly after readiness checks', () => {
  const h = harness();
  assert.equal(h.node('game-timer').textContent, '');
  assert.equal(h.node('game-word').textContent, 'Prêt');
  assert.match(h.node('game-detail').textContent, /compte à rebours est arrêté/);
  assert.equal(h.commands.length, 0);

  h.node('start-game').click();
  assert.equal(h.commands.length, 1);
  assert.equal(h.commands[0][0], 'series-start');
});

test('start click rechecks that the group is still ready', () => {
  const h = harness();
  h.status.members[0].reachable = false;
  h.node('start-game').click();
  assert.equal(h.commands.length, 0);
  assert.equal(h.node('start-game').disabled, true);
});

test('scheduled departure is distinct from reloading and live phases show a countdown', () => {
  const h = harness();
  h.status.series.state = 'scheduled';
  h.status.series.phase = 'scheduled';
  h.status.series.remainingMs = 500;
  h.update();
  assert.equal(h.node('game-word').textContent, 'Départ');
  assert.equal(h.node('game-timer').textContent, '');
  assert.equal(h.node('game-detail').textContent, 'Synchronisation du départ…');

  h.status.series.state = 'running';
  h.status.series.phase = 'reloading';
  h.status.series.remainingMs = 60000;
  h.update();
  assert.equal(h.node('game-word').textContent, 'Rechargement');
  assert.equal(h.node('game-timer').textContent, '60');
  assert.equal(h.node('game-body').attributes['data-tone'], 'amber');
  assert.equal(h.node('game-corner').textContent, 'Série 1 / 3');

  h.status.series.phase = 'red';
  h.status.series.remainingMs = 7000;
  h.status.series.repetition = 2;
  h.update();
  assert.equal(h.node('game-word').textContent, 'Rouge\nAttendre');
  assert.equal(h.node('game-body').attributes['data-tone'], 'red');
  assert.equal(h.node('game-corner').textContent, 'Série 2 / 3');
  assert.equal(h.node('game-detail').textContent, 'Répétition 2 sur 3.');
  assert.equal(h.node('game-timer').textContent, '07');
  assert.equal(h.node('foot-sync').textContent, '2 / 2 voyants synchronisés');
  assert.equal(h.node('foot-config').textContent, 'Rouge 7 s\nVert 3 s');

  h.advance(3200);
  h.tick();
  assert.equal(h.node('game-timer').textContent, '04');

  h.status.series.phase = 'green';
  h.status.series.remainingMs = 2000;
  h.update();
  assert.equal(h.node('game-word').textContent, 'Vert\nTirer');
  assert.equal(h.node('game-body').attributes['data-tone'], 'green');
  assert.equal(h.node('game-timer').textContent, '02');
});

test('an unsynchronized voyant is counted in the footer, never reported as synchronized', () => {
  const h = harness();
  h.status.series.state = 'running';
  h.status.series.phase = 'green';
  h.status.series.remainingMs = 2000;
  h.status.series.repetition = 1;
  h.status.members[0].clockReady = false;
  h.update();
  assert.equal(h.node('foot-sync').textContent, '1 / 2 voyants synchronisés');
  assert.equal(h.node('group-readiness').hidden, false);
});

test('losing the link shows a stale grey screen with the last known state and no countdown', () => {
  const h = harness();
  h.status.series.state = 'running';
  h.status.series.phase = 'green';
  h.status.series.remainingMs = 2000;
  h.status.series.repetition = 1;
  h.update();
  h.api.status = null;
  h.update();
  assert.equal(h.node('game-body').attributes['data-screen'], 'lost');
  assert.equal(h.node('game-body').attributes['data-tone'], 'grey');
  assert.equal(h.node('game-word').textContent, 'Liaison\nperdue');
  assert.equal(h.node('game-timer').textContent, '');
  assert.equal(h.node('stale-banner').hidden, false);
  assert.equal(h.node('stale-text').textContent, 'Les voyants continuent leur séquence');
  assert.equal(h.node('game-detail').textContent, 'Dernier état connu : Vert · il y a 0 s');
  assert.equal(h.node('stop-game').hidden, true);
  assert.equal(h.node('game-reconnecting').hidden, false);
  h.advance(6000);
  h.tick();
  assert.equal(h.node('game-detail').textContent, 'Dernier état connu : Vert · il y a 6 s');
});

test('an unconfirmed stop shows each voyant and offers a retry of the stop', () => {
  const h = harness();
  h.status.members.push({mac: 'AA:BB:CC:DD:EE:03', paired: true, reachable: true, clockReady: true});
  h.status.self = 'AA:BB:CC:DD:EE:01';
  h.status.series.state = 'running';
  h.status.series.phase = 'green';
  h.status.series.uncertain = true;
  h.status.operation = {
    action: 'series-stop', result: 'timeout', running: false, targets: [
      {mac: 'AA:BB:CC:DD:EE:01', confirmation: 'confirmed', result: 'ok'},
      {mac: 'AA:BB:CC:DD:EE:FF', confirmation: 'confirmed', result: 'ok'},
      {mac: 'AA:BB:CC:DD:EE:03', confirmation: 'unconfirmed', result: 'timeout'}
    ]
  };
  h.update();
  assert.equal(h.node('game-body').attributes['data-screen'], 'incident');
  assert.equal(h.node('game-word').textContent, 'Arrêt non confirmé');
  assert.equal(h.node('incident-bar').hidden, false);
  const rows = h.node('game-members').children.map(item => item.children.map(child => child.textContent));
  assert.deepEqual(rows.map(rowValue => rowValue[1]), ['arrêt confirmé', 'arrêt confirmé', 'non confirmé']);
  assert.match(h.node('game-detail').textContent, /encore poursuivre la série/);
  assert.equal(h.node('stop-game').textContent, 'Réessayer l’arrêt');
  assert.equal(h.node('stop-game').hidden, false);
  assert.equal(h.node('stop-game').disabled, false);
});

test('finished game summarises the series and offers restart or another discipline', () => {
  const h = harness();
  h.status.series.state = 'finished';
  h.status.series.phase = 'finished';
  h.status.series.repetition = 3;
  h.update();
  assert.equal(h.node('game-word').textContent, 'Terminé');
  assert.equal(h.node('game-corner').textContent, 'Partie terminée');
  assert.equal(h.node('game-summary').hidden, false);
  assert.equal(h.node('game-finish-note').hidden, false);
  assert.equal(h.node('game-summary').children[1].children[1].textContent, '3 / 3');
  assert.equal(h.node('restart-game').hidden, false);
  assert.equal(h.node('select-discipline').hidden, false);
  assert.equal(h.node('select-discipline').textContent, 'Changer de discipline');
});

test('Passer acts directly during reloading and is blocked for an unreachable member', () => {
  const h = harness();
  h.status.series.state = 'running';
  h.status.series.phase = 'reloading';
  h.status.series.remainingMs = 60000;
  h.update();
  assert.equal(h.node('skip-reload').hidden, false);
  assert.equal(h.node('skip-reload').disabled, false);
  assert.equal(h.node('stop-game').hidden, false);

  h.node('skip-reload').click();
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
  assert.equal(h.node('stop-confirmation').open, true);
  assert.equal(h.commands.length, 0);
  h.node('confirm-stop').click();
  assert.equal(h.commands[0][0], 'series-stop');
});

test('a confirmed Skip shows a toast once instead of a line under the countdown', () => {
  const h = harness();
  h.node('toast').hidden = true;
  h.status.series.state = 'running';
  h.status.series.phase = 'reloading';
  h.status.series.remainingMs = 60000;
  h.status.operation = {requestId: 4, action: 'series-prepare', result: 'ok', running: false, targets: []};
  h.update();
  assert.equal(h.node('toast').hidden, true);

  h.status.operation = {requestId: 5, action: 'series-skip-reload', result: 'ok', running: true, targets: []};
  h.update();
  assert.match(h.node('game-status').textContent, /En attente des confirmations/);

  h.status.operation = {requestId: 5, action: 'series-skip-reload', result: 'ok', running: false, targets: []};
  h.status.series.phase = 'red';
  h.update();
  assert.equal(h.node('game-status').textContent, '');
  assert.equal(h.node('toast').hidden, false);
  assert.match(h.node('toast').textContent, /Passage du rechargement confirmé/);

  h.node('toast').hidden = true;
  h.update();
  assert.equal(h.node('toast').hidden, true);
});

test('a failed Skip stays on screen', () => {
  const h = harness();
  h.node('toast').hidden = true;
  h.status.series.state = 'running';
  h.status.series.phase = 'reloading';
  h.status.series.remainingMs = 60000;
  h.update();
  h.status.operation = {requestId: 6, action: 'series-skip-reload', result: 'timeout', running: false, targets: []};
  h.update();
  assert.match(h.node('game-status').textContent, /Passage non confirmé/);
  assert.equal(h.node('toast').hidden, true);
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

test('scheduled Skip and Stop wait for execution and show recovery failures explicitly', () => {
  const h = harness();
  h.status.series.state = 'running';
  h.status.series.phase = 'reloading';
  h.status.series.remainingMs = 60000;
  h.status.operation.scheduled = true;
  h.status.operation.running = true;
  h.status.busy = true;
  for (const action of ['series-skip-reload', 'series-stop']) {
    h.status.operation.action = action;
    h.update();
    assert.match(h.node('game-status').textContent, /programmé à \+0,5 s/);
    assert.equal(h.node('skip-reload').disabled, true);
    assert.equal(h.node('stop-game').disabled, true);
  }
  h.status.operation.rollbackAttempted = true;
  h.status.operation.rollingBack = true;
  h.status.operation.targets = [{mac: 'AA:BB:CC:DD:EE:FF', confirmation: 'unconfirmed'}];
  h.update();
  assert.match(h.node('game-status').textContent, /Voyant.*récupération immédiat/);
  h.status.operation.rollingBack = false;
  h.status.operation.running = false;
  h.status.operation.rollbackComplete = false;
  h.status.series.uncertain = true;
  h.status.busy = false;
  h.update();
  assert.match(h.node('game-status').textContent, /nouveau départ bloqué/);
  assert.equal(h.node('stop-game').disabled, false);
});

test('Skip expires between states, even after a render or before the next tick', () => {
  for (const tick of [true, false]) {
    const h = harness();
    Object.assign(h.status.series, {state: 'running', phase: 'reloading', remainingMs: 800});
    h.update();
    h.advance(299);
    h.update();
    assert.equal(h.node('skip-reload').disabled, false);
    h.advance(1);
    if (tick) {
      h.tick();
      assert.equal(h.node('skip-reload').disabled, true);
    }
    h.node('skip-reload').click();
    assert.deepEqual(h.commands, []);
  }
});

test('Skip is blocked for stale clocks or less than 500 ms of reload remaining', () => {
  const h = harness();
  h.status.series.state = 'running';
  h.status.series.phase = 'reloading';
  h.status.series.remainingMs = 60000;
  h.status.members[0].clockReady = false;
  h.update();
  assert.equal(h.node('skip-reload').disabled, true);
  h.status.members[0].clockReady = true;
  h.status.series.remainingMs = 500;
  h.update();
  assert.equal(h.node('skip-reload').disabled, true);
});

test('group recovery requires explicit confirmation and never prepares or starts automatically', () => {
  const h = harness();
  h.status.series.state = 'idle';
  h.status.series.uncertain = true;
  h.status.series.recoveryAvailable = true;
  h.update();
  assert.equal(h.node('recover-group').disabled, false);
  h.node('recover-group').click();
  assert.equal(h.node('recovery-confirmation').open, true);
  h.node('cancel-recovery').click();
  assert.equal(h.commands.length, 0);
  h.node('recover-group').click();
  h.node('confirm-recovery').click();
  assert.deepEqual(h.commands, [['series-recover']]);
  h.status.busy = true;
  h.status.operation.action = 'series-recover';
  h.status.operation.running = true;
  h.status.operation.recoveryPairing = true;
  h.update();
  assert.equal(h.node('recover-group').disabled, true);
  assert.equal(h.node('stop-game').disabled, true);
  h.status.busy = false;
  h.status.operation.running = false;
  h.status.series.uncertain = false;
  h.status.series.recoveryAvailable = false;
  h.status.members[0].clockReady = false;
  h.update();
  assert.match(h.node('game-status').textContent, /Aucun départ automatique/);
  assert.equal(h.node('select-discipline').hidden, false);
  assert.equal(h.commands.length, 1);
  assert.deepEqual(h.redirects, []);
});

test('group recovery rechecks availability when the operator confirms', () => {
  const h = harness();
  h.status.series.recoveryAvailable = true;
  h.update();
  h.node('recover-group').click();
  h.status.series.recoveryAvailable = false;
  h.node('confirm-recovery').click();
  assert.equal(h.node('recovery-confirmation').open, false);
  assert.equal(h.commands.length, 0);
  h.status.series.uncertain = true;
  h.update();
  assert.equal(h.node('recover-group').hidden, false);
  assert.equal(h.node('recover-group').disabled, true);
});

test('failed group recovery keeps uncertainty visible and explicit Stop available', () => {
  const h = harness();
  h.status.series.state = 'idle';
  h.status.series.uncertain = true;
  h.status.series.recoveryAvailable = false;
  h.status.operation.action = 'series-recover';
  h.status.operation.result = 'timeout';
  h.update();
  assert.match(h.node('game-warning').textContent, /Récupération non confirmée/);
  assert.equal(h.node('game-back-link').getAttribute('href'), null);
  assert.equal(h.node('restart-game').hidden, true);
  assert.equal(h.node('stop-game').disabled, false);
  assert.equal(h.node('recover-group').disabled, true);
  assert.equal(h.commands.length, 0);
});
