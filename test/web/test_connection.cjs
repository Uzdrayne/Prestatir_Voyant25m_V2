const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const {test} = require('node:test');

const source = fs.readFileSync(path.join(__dirname, '..', '..', 'web', 'connection.js'), 'utf8');

function harness(storage = new Map()) {
  let now = 0, nextTimer = 0;
  const timers = new Map(), sockets = [], states = [], reports = [], warnings = [], connections = [];
  class Socket {
    static OPEN = 1;
    constructor() { this.readyState = 0; this.sent = []; sockets.push(this); }
    send(data) { assert.equal(this.readyState, 1); this.sent.push(JSON.parse(data)); }
    close() { this.readyState = 3; if (this.onclose) this.onclose({}); }
    open() { this.readyState = 1; this.onopen(); }
    receive(frame) { this.onmessage({data: JSON.stringify(frame)}); }
  }
  const context = {
    module: {exports: {}}, URL, Uint8Array, WebSocket: Socket,
    performance: {now: () => now},
    crypto: {getRandomValues: bytes => bytes.fill(1)},
    sessionStorage: {getItem: key => storage.get(key) ?? null, setItem: (key, value) => storage.set(key, value)},
    console: {error() {}},
    setTimeout: (callback, delay) => { timers.set(++nextTimer, {at: now + delay, callback}); return nextTimer; },
    clearTimeout: id => timers.delete(id)
  };
  vm.runInNewContext(source, context);
  const link = new context.module.exports('ws://192.168.4.1/ws', {
    onState: state => states.push(state),
    onConnection: state => connections.push(state),
    onWarning: code => warnings.push(code),
    onReport: report => reports.push(report)
  });
  link.start();
  function advance(ms) {
    const end = now + ms;
    for (;;) {
      const next = [...timers].filter(([, timer]) => timer.at <= end).sort((a, b) => a[1].at - b[1].at)[0];
      if (!next) break;
      timers.delete(next[0]);
      now = next[1].at;
      next[1].callback();
    }
    now = end;
  }
  function handshake(socket = sockets.at(-1), boot = 10) {
    socket.open();
    socket.receive({v: 1, type: 'welcome', bootId: boot});
    socket.receive({v: 1, type: 'state', revision: 1, status: {bootId: boot, green: true}});
    return socket;
  }
  return {link, sockets, states, reports, warnings, connections, advance, handshake, storage};
}

test('requires a full state, detects a silent connection and never issues an automatic command', () => {
  const h = harness();
  assert.equal(h.link.ready, false);
  assert.throws(() => h.link.command('green-off'), /not-ready/);
  const socket = h.handshake();
  assert.equal(h.link.ready, true);
  h.advance(9000);
  assert.equal(h.link.ready, false);
  assert.equal(h.states.at(-1), null);
  assert.equal(socket.sent.filter(frame => frame.type === 'ping').length, 2);
  assert.equal(socket.sent.filter(frame => frame.type === 'command').length, 0);
});

test('recovers a completed command after loss without resending it', () => {
  const h = harness();
  const original = h.handshake();
  h.link.command('green-on');
  original.close();
  h.advance(500);
  const replacement = h.handshake();
  const hello = replacement.sent[0];
  assert.equal(hello.pending.seq, 1);
  assert.equal(hello.pending.bootId, 10);
  assert.equal(replacement.sent.filter(frame => frame.type === 'command').length, 0);
  replacement.receive({v: 1, type: 'command', bootId: 10, seq: 1, requestId: 5,
    phase: 'completed', error: 'none', operation: {requestId: 5, result: 'ok'}});
  assert.equal(h.link.pending, null);
  assert.equal(h.reports.at(-1).operation.result, 'ok');
});

test('settings frames carry the boot id, never create a pending command and need a ready link', () => {
  const h = harness();
  assert.throws(() => h.link.sendSettings({mode: 'preview', red: 50, green: 60}), /not-ready/);
  const socket = h.handshake();
  h.link.sendSettings({mode: 'save', name: 'Poste 1', red: 50, green: 60});
  const frame = socket.sent.find(item => item.type === 'settings');
  assert.deepEqual({...frame}, {v: 1, type: 'settings', bootId: 10, mode: 'save', name: 'Poste 1', red: 50, green: 60});
  assert.equal(h.link.pending, null);
  socket.receive({v: 1, type: 'error', bootId: 10, seq: 0, code: 'series-active'});
  assert.equal(h.warnings.at(-1), 'series-active');
});

test('sends a complete series configuration as part of the journaled command', () => {
  const h = harness();
  const socket = h.handshake();
  const config = {reloadMs: 60000, redMs: 7000, greenMs: 10000, repetitions: 1};
  h.link.command('series-prepare', null, config);
  const command = socket.sent.find(frame => frame.type === 'command');
  assert.equal(command.action, 'series-prepare');
  assert.deepEqual({...command.config}, config);
  assert.equal(h.link.pending.seq, command.seq);
});

test('persists pending uncertainty across navigation and handles an evicted journal explicitly', () => {
  const first = harness();
  first.handshake();
  first.link.command('identify', 'AC:A7:04:96:16:C0');
  first.link.stop();
  const second = harness(first.storage);
  const socket = second.handshake();
  assert.equal(socket.sent[0].seq, 1);
  assert.equal(socket.sent[0].pending.seq, 1);
  socket.receive({v: 1, type: 'error', bootId: 10, seq: 1, code: 'unknown'});
  assert.equal(second.reports.at(-1).phase, 'unknown');
  assert.equal(second.link.pending, null);
  second.link.command('green-off');
  assert.equal(socket.sent.at(-1).seq, 2);
});

test('a reboot invalidates old results, and late events from an old socket cannot clobber new state', () => {
  const h = harness();
  const original = h.handshake();
  h.link.command('green-on');
  original.close();
  h.advance(500);
  const replacement = h.handshake(h.sockets.at(-1), 11);
  assert.equal(h.link.pending, null);
  assert.equal(h.reports.at(-1).phase, 'unknown');
  assert.equal(h.reports.at(-1).error, 'restarted');
  original.receive({v: 1, type: 'state', revision: 99, status: {bootId: 10}});
  original.close();
  assert.equal(h.link.ready, true);
  assert.equal(h.states.at(-1).bootId, 11);
  assert.equal(replacement.sent.filter(frame => frame.type === 'command').length, 0);
});

test('valid pongs keep the connection live; unrelated receipts do not confirm a pending command', () => {
  const h = harness();
  const socket = h.handshake();
  h.link.command('green-off');
  for (let i = 0; i < 3; ++i) {
    h.advance(3000);
    socket.receive({v: 1, type: 'pong', bootId: 10, id: socket.sent.at(-1).id});
  }
  assert.equal(h.link.ready, true);
  socket.receive({v: 1, type: 'command', bootId: 10, seq: 99, requestId: 5, phase: 'rejected', error: 'busy'});
  assert.equal(h.link.pending.seq, 1);
  socket.receive({v: 1, type: 'command', bootId: 10, seq: 1, requestId: 0, phase: 'rejected', error: 'busy'});
  assert.equal(h.link.pending, null);
});

test('confirmation timeout reconnects for recovery instead of replaying the action', () => {
  const h = harness();
  const socket = h.handshake();
  h.link.command('green-on');
  for (let i = 0; i < 3; ++i) {
    h.advance(3000);
    socket.receive({v: 1, type: 'pong', bootId: 10, id: socket.sent.at(-1).id});
  }
  h.advance(3000);
  assert.equal(h.link.ready, false);
  assert.equal(h.link.pending.seq, 1);
  assert.ok(h.warnings.includes('confirmation-timeout'));
  assert.equal(socket.sent.filter(frame => frame.type === 'command').length, 1);
});

test('malformed messages invalidate state rather than leaving controls live', () => {
  const h = harness();
  const socket = h.handshake();
  socket.receive({v: 99, type: 'state', status: {}});
  assert.equal(h.link.ready, false);
  assert.equal(h.states.at(-1), null);
  assert.ok(h.warnings.includes('invalid-message'));
});

test('a replaced tab stops reconnecting instead of stealing the same session back forever', () => {
  const h = harness();
  const socket = h.handshake();
  socket.readyState = 3;
  socket.onclose({reason: 'session-replaced'});
  h.advance(20000);
  assert.equal(h.link.ready, false);
  assert.equal(h.sockets.length, 1);
  assert.ok(h.warnings.includes('session-replaced'));
});

test('a send failure preserves pending uncertainty and schedules recovery', () => {
  const h = harness();
  const socket = h.handshake();
  socket.send = () => { throw new Error('socket closed during send'); };
  assert.throws(() => h.link.command('green-on'), /transport-error/);
  assert.equal(h.link.pending.seq, 1);
  assert.equal(h.link.ready, false);
  h.advance(500);
  const replacement = h.handshake();
  assert.equal(replacement.sent[0].pending.seq, 1);
});

test('a terminal receipt survives navigation instead of being replaced by another browser result', () => {
  const first = harness();
  const socket = first.handshake();
  first.link.command('green-off');
  socket.receive({v: 1, type: 'command', bootId: 10, seq: 1, requestId: 5,
    phase: 'completed', error: 'none', operation: {requestId: 5, result: 'ok'}});
  first.link.stop();
  const second = harness(first.storage);
  second.handshake();
  assert.equal(second.reports.at(-1).operation.requestId, 5);
  assert.equal(second.link.pending, null);
});
