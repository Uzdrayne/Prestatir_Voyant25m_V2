'use strict';
const assert = require('node:assert/strict');
const {setTimeout: delay} = require('node:timers/promises');
const {connect} = require('./check_device.cjs');

const [, , url, mac, mode] = process.argv;
assert(url && mac && (!mode || mode === '--profile'), 'Usage: node check_latency.cjs ws://<device>/ws MAC [--profile]');

function summarizeProfile(first, last) {
  const delta = key => {
    assert(Number.isInteger(first[key]) && Number.isInteger(last[key]), `Missing profile counter: ${key}`);
    return (last[key] - first[key]) >>> 0;
  };
  const loops = delta('updates');
  assert(loops > 0);
  const perLoop = key => +(delta(key) / loops).toFixed(2);
  return {loops, updateUsPerLoop: perLoop('updateUs'), cleanupUsPerLoop: perLoop('cleanupUs'),
    publishUsPerLoop: perLoop('publishUs'), serializeUs: delta('serializeUs'), statesBuilt: delta('states'),
    stackFreeMin: last.stackFreeMin};
}

async function run() {
  const c = connect(url, {heartbeat: false, stateAck: true, onFrame(frame) {
    frame.pcMs = performance.now();
    if (frame.type === 'state' && c.frames[0].stateAck === true) {
      c.send({type: 'state-ack', revision: frame.revision});
    }
  }});
  try {
    await c.ready();
    const first = c.frames.find(f => f.type === 'state');
    assert.equal(first.status.self, mac);
    assert.equal(c.frames[0].stateAck, true);
    const rows = [];
    for (let id = 1; id <= 20; ++id) {
      const start = performance.now();
      c.send({type: 'ping', id, ...(mode && (id === 1 || id === 20) ? {profile: true} : {})});
      const pong = await c.wait(f => f.type === 'pong' && f.id === id);
      assert.equal(pong.bootId, first.status.bootId);
      const {dispatchMs, maxLoopGapMs} = pong;
      assert(Number.isInteger(dispatchMs) && Number.isInteger(maxLoopGapMs), 'Updated timing firmware required');
      rows.push({id, rttMs: Math.round(pong.pcMs - start), dispatchMs, maxLoopGapMs});
      if (id < 20) await delay(250);
    }
    const states = c.frames.filter(f => f.type === 'state');
    assert(states.length > 1 && states.every(f => f.status.bootId === c.boot));
    const sorted = rows.map(row => row.rttMs).sort((a, b) => a - b);
    if (mode) {
      const samples = c.frames.filter(f => f.type === 'pong' && (f.id === 1 || f.id === 20));
      console.log(JSON.stringify(summarizeProfile(samples[0], samples[1])));
    }
    console.log(JSON.stringify({boot: c.boot, states: states.length, medianMs: (sorted[9] + sorted[10]) / 2,
      p95Ms: sorted[18], worst: rows.find(row => row.rttMs === sorted[19]),
      maxDispatchMs: Math.max(...rows.map(row => row.dispatchMs)),
      maxLoopGapMs: Math.max(...rows.map(row => row.maxLoopGapMs))}));
  } finally {
    c.socket.close();
  }
}

run().catch(error => { console.error(error.message.slice(0, 300)); process.exitCode = 1; });
