'use strict';
const assert = require('node:assert/strict');
const {connect} = require('./check_device.cjs');

const [, , url, self, peer, peerBoot, mode] = process.argv;
const mac = /^(?:[A-F0-9]{2}:){5}[A-F0-9]{2}$/;
assert(url && mac.test(self) && (!peer || (mac.test(peer) && peer !== self && Number(peerBoot) > 0))
  && (!mode || mode === '--stale'), 'Usage: node check_network.cjs ws://<device>/ws SELF [PEER BOOT [--stale]]');

async function run() {
  const clients = [];
  async function open(options) {
    const c = connect(url, options);
    clients.push(c);
    await c.ready();
    assert.equal(c.frames.find(f => f.type === 'state').status.mac, self);
    return c;
  }
  try {
    let a = await open();
    const bootId = a.boot;
    const state = a.frames.find(f => f.type === 'state').status;
    const report = {self, bootId, heap: state.heap, samplesBefore: state.samples};
    if (!peer) {
      const uptime = await a.command('uptime.read');
      assert(Number.isInteger(uptime.operation.uptimeMs));
      const local = await a.command('sample.read');
      assert.deepEqual(local.operation, {result: 'ok', number: state.samples + 1, sourceBoot: bootId});
      return {...report, local: local.operation};
    }

    const target = parseInt(peer.replaceAll(':', ''), 16);
    const targetBoot = Number(peerBoot);
    const request = {type: 'command', bootId, seq: 1, action: 'sample.read', target, targetBoot};
    const b = await open();
    a.send(request);
    const accepted = await a.wait(f => f.type === 'command' && f.phase === 'accepted');
    assert(accepted.requestId > 0);
    const token = a.token;
    const busy = b.command('uptime.read');
    await a.close();
    const denied = await busy;
    assert.equal(denied.phase, 'rejected');
    assert.equal(denied.error, 'busy');
    assert.equal(denied.requestId, 0);
    a = await open({token, seq: 1, pending: {seq: 1, bootId}});
    const completed = await a.wait(f => f.type === 'command' && f.phase === 'completed');
    assert.equal(completed.requestId, accepted.requestId);
    assert.equal(completed.seq, 1);
    assert.equal(completed.bootId, bootId);
    if (mode === '--stale') {
      assert.deepEqual(completed.operation, {result: 'timeout'});
    } else {
      assert.equal(completed.operation.result, 'ok');
      assert.equal(completed.operation.sourceBoot, targetBoot);
      assert(Number.isInteger(completed.operation.number));
    }
    a.frames.length = 0;
    a.send(request);
    const replay = await a.wait(f => f.type === 'command');
    assert.equal(replay.requestId, accepted.requestId);
    assert.equal(replay.phase, 'completed');
    assert.deepEqual(replay.operation, completed.operation);
    assert(!b.frames.some(f => f.type === 'command' && f.requestId === accepted.requestId));
    if (!mode) {
      a.send({...request, seq: 2});
      const next = await a.wait(f => f.type === 'command' && f.seq === 2 && f.phase === 'completed');
      assert.deepEqual(next.operation, {...completed.operation, number: completed.operation.number + 1});
    }
    assert.equal((await b.command('uptime.read')).operation.result, 'ok');
    return {...report, remote: completed.operation, busy: denied.error, replay: replay.requestId};
  } finally {
    for (const client of clients) client.socket.close();
  }
}

run().then(report => console.log(JSON.stringify(report))).catch(error => {
  console.error(error.message.slice(0, 500));
  process.exitCode = 1;
});
