'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {connect} = require('./check_device.cjs');

// Physical LED bench only. Keep PC intervals separate from ESP uptime.
const [, , url, master, peerList, file, ...options] = process.argv;
const peers = (peerList || '').split(',');
const pairsOnly = options.includes('--pairs');
const single = options.includes('--single');
const mac = /^(?:[0-9A-F]{2}:){5}[0-9A-F]{2}$/;
if (!/^ws:\/\/[^/]+\/ws$/.test(url) || !mac.test(master) || !peers.every(p => mac.test(p))
    || peers.length > 4 || new Set([master, ...peers]).size !== peers.length + 1 || !file
    || options.some(option => !['--pairs', '--single'].includes(option))) {
  throw new Error('Usage: node check_timing.cjs ws://<device>/ws MASTER_MAC PEER_MAC[,PEER_MAC] new-file.jsonl [--pairs] [--single]');
}
const output = fs.openSync(file, 'wx');
const rows = [];
const record = row => rows.push(JSON.stringify(row));
const clients = [];
const now = () => Math.round(performance.now());
const elapsed = (end, start) => (end - start) >>> 0;

async function open(index) {
  const c = connect(url, {stateAck: true, onFrame(f, raw) {
    f.pcMs = now();
    if (f.type === 'state') {
      const s = f.status;
      if (c.frames[0].stateAck === true) c.send({type: 'state-ack', revision: f.revision});
      record({client: index, pcMs: f.pcMs, serverMs: f.serverMs, revision: f.revision, boot: s.bootId,
        request: s.operation.requestId, phase: s.series.phase, bytes: Buffer.byteLength(raw),
        ready: s.members.length ? s.members.every(m => m.clockReady) : null, drops: s.droppedEvents});
    }
  }});
  clients.push(c);
  await c.ready();
  const first = c.frames.find(f => f.type === 'state');
  record({client: index, stateAck: c.frames[0].stateAck === true});
  assert.equal(first.status.self, master);
  assert.equal(first.status.role, 'free');
  assert.equal(first.status.series.state, 'idle');
  assert(Number.isInteger(first.serverMs), 'Timing firmware required');
  assert(peers.every(peer => first.status.devices.some(d => d.mac === peer && d.compatible && d.role === 'free')));
  return c;
}

async function run() {
  const a = await open(0);
  if (!single) assert.equal(a.boot, (await open(1)).boot);
  let seq = 0;
  async function command(action, extra = {}) {
    const start = now();
    a.send({type: 'command', bootId: a.boot, seq: ++seq, action, ...extra});
    const match = f => f.type === 'command' && f.seq === seq;
    const done = await a.wait(f => match(f) && f.phase !== 'accepted', 15000);
    const accepted = a.frames.find(f => match(f) && f.phase === 'accepted');
    assert.equal(done.phase, 'completed', done.error);
    assert(accepted && Number.isInteger(accepted.receivedMs) && Number.isInteger(done.serverMs));
    const op = done.operation;
    const row = {action, request: done.requestId, result: op.result, totalMs: done.pcMs - start,
      acceptedMs: accepted.pcMs - start, receiptGapMs: done.pcMs - accepted.pcMs,
      serverGapMs: elapsed(done.serverMs, accepted.serverMs),
      serverMs: elapsed(done.serverMs, accepted.receivedMs),
      admissionMs: elapsed(accepted.serverMs, accepted.receivedMs),
      queues: [accepted.queued, done.queued], blocked: done.blockedPolls,
      timeouts: done.probeTimeouts, sendFailures: done.probeSendFailures,
      refusal: op.refusal, rollback: op.rollbackComplete};
    record(row);
    if (op.result !== 'ok' || row.totalMs - row.serverMs > 150) console.log(JSON.stringify(row));
    if (op.result !== 'ok') throw new Error(`${action}: ${op.result}`);
    assert(op.targets.every(t => t.confirmation === 'confirmed'));
    if (action.startsWith('series-')) {
      assert.deepEqual(op.targets.map(t => t.mac).sort(), [master, ...peers].sort());
    }
    return done.requestId;
  }
  let last;
  for (let round = 0; round < (pairsOnly ? 20 : 1); ++round) {
    await command('create');
    let pair;
    for (const peer of peers) pair = await command('pair', {mac: peer});
    const paired = now();
    await a.wait(f => f.type === 'state' && f.status.operation.requestId === pair
      && peers.every(peer => f.status.members.some(m => m.mac === peer && m.reachable && m.clockReady)));
    record({readyAfterPairMs: now() - paired});
    if (!pairsOnly) {
      for (let i = 0; i < 20; ++i) {
        await command('series-prepare', {config: {reloadMs: 60000, redMs: 7000, greenMs: 3000, repetitions: 1}});
        await command('series-start');
        await command('series-skip-reload');
        await command('series-stop');
      }
      await command('series-cancel');
    }
    last = await command('dissolve');
    await a.wait(f => f.type === 'state' && f.status.operation.requestId === last && f.status.role === 'free'
      && peers.every(peer => f.status.devices.some(d => d.mac === peer && d.role === 'free')));
  }
  for (const c of clients) {
    await c.wait(f => f.type === 'state' && f.status.operation.requestId === last
      && f.status.role === 'free' && f.status.series.state === 'idle');
    assert(c.frames.filter(f => f.type === 'state').every(f => f.status.bootId === a.boot && !f.status.droppedEvents));
  }
  console.log(pairsOnly ? '20 pairings confirmed' : '20 cycles confirmed', clients.length, 'client(s) idle');
}

run().catch(error => {
  console.error(error.message.slice(0, 300));
  process.exitCode = 1;
}).finally(() => {
  for (const c of clients) c.socket.close();
  fs.writeSync(output, rows.join('\n') + '\n');
  fs.closeSync(output);
});
