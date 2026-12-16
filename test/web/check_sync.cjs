'use strict';
const assert = require('node:assert/strict');
const {connect} = require('./check_device.cjs');

const [, , url, self, ...peers] = process.argv;
const devices = [self, ...peers].sort();
assert(url && peers.length && devices.every(mac => /^(?:[A-F0-9]{2}:){5}[A-F0-9]{2}$/.test(mac))
  && new Set(devices).size === devices.length, 'Usage: node check_sync.cjs ws://<device>/ws SELF PEER [PEER...]');

async function run() {
  const c = connect(url);
  let sequence = 0;
  async function command(action, params = {}) {
    const seq = ++sequence;
    c.send({type: 'command', bootId: c.boot, seq, action, ...params});
    const reply = await c.wait(f => f.seq === seq &&
      (f.type === 'error' || (f.type === 'command' && f.phase !== 'accepted')), 8000);
    assert.equal(reply.phase, 'completed', reply.code || reply.error);
    const op = reply.operation;
    assert.equal(op.result, 'ok', `${action}: ${op.result}`);
    assert(op.targets.every(t => t.confirmation === 'confirmed'), action);
    if (action.startsWith('series-')) assert.deepEqual(op.targets.map(t => t.mac).sort(), devices);
    return reply;
  }
  const state = predicate => c.wait(f => f.type === 'state' && predicate(f.status), 12000);
  try {
    await c.ready();
    const initial = c.frames.find(f => f.type === 'state').status;
    assert.equal(initial.self, self);
    assert.equal(initial.role, 'free');
    assert.equal(initial.series.state, 'idle');
    assert(!initial.busy);
    await state(s => peers.every(mac => s.devices.some(p => p.mac === mac && p.compatible && p.role === 'free')));
    await command('create');
    try {
      let pair;
      for (const mac of peers) pair = await command('pair', {mac});
      const paired = performance.now();
      const ready = await state(s => s.operation.requestId === pair.requestId &&
        peers.every(mac => s.members.some(m => m.mac === mac && m.reachable && m.clockReady)));
      const readyMs = Math.round(performance.now() - paired);
      if (initial.radioHealth) {
        const clocks = ready.status.members.map(({mac, clockRttMs, clockUncertaintyMs}) => {
          assert(Number.isInteger(clockRttMs) && clockRttMs >= 0 && clockRttMs <= 20);
          assert(Number.isInteger(clockUncertaintyMs) && clockUncertaintyMs >= 0 && clockUncertaintyMs <= 8);
          return {mac, clockRttMs, clockUncertaintyMs};
        });
        console.log(JSON.stringify({clocks}));
      }
      await command('series-prepare', {config: {reloadMs: 60000, redMs: 7000, greenMs: 3000, repetitions: 1}});
      try {
        const start = await command('series-start');
        const at = start.operation.startAtMs;
        assert(Number.isInteger(at));
        const running = await state(s => s.operation.requestId === start.requestId &&
          s.series.startAtMs === at && s.series.state === 'running' && s.series.phase === 'reloading');
        assert(!running.status.series.uncertain);
        console.log(JSON.stringify({self, peers, boot: c.boot, readyMs, startAtMs: at, confirmed: devices.length}));
      } finally {
        await command('series-cancel');
      }
    } finally {
      const last = await command('dissolve');
      await state(s => s.operation.requestId === last.requestId && s.role === 'free' &&
        s.series.state === 'idle' && peers.every(mac => s.devices.some(p => p.mac === mac && p.role === 'free')));
    }
    assert(c.frames.filter(f => f.type === 'state').every(f => f.status.bootId === c.boot &&
      f.status.droppedEvents === initial.droppedEvents));
    console.log('Cancelled during reload, group released');
  } finally {
    c.socket.close();
  }
}

run().catch(error => { console.error(error.message.slice(0, 400)); process.exitCode = 1; });
