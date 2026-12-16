'use strict';
const assert = require('node:assert/strict');
const {randomBytes} = require('node:crypto');
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));

function connect(url, {token = randomBytes(8).toString('hex'), seq = 0, pending = null, heartbeat = true, hello = true,
  onFrame, stateAck = false} = {}) {
  const socket = new WebSocket(url);
  const frames = [];
  let timer, boot, closed, transportError;
  const closure = new Promise(resolve => socket.addEventListener('close', event => {
    closed = event;
    clearInterval(timer);
    resolve(event);
  }));
  const send = frame => socket.send(JSON.stringify({v: 1, ...frame}));
  socket.addEventListener('message', event => {
    const frame = JSON.parse(event.data);
    frames.push(frame);
    if (frame.type === 'welcome') boot = frame.bootId;
    if (onFrame) onFrame(frame, event.data);
  });
  const open = new Promise((resolve, reject) => {
    socket.addEventListener('open', () => {
      if (hello) send({type: 'hello', client: token, seq, pending, ...(stateAck ? {stateAck: true} : {})});
      if (heartbeat) timer = setInterval(() => {
        if (socket.readyState === WebSocket.OPEN) send({type: 'ping', id: 1});
      }, 2500);
      resolve();
    });
    socket.addEventListener('error', () => {
      transportError = new Error('WebSocket transport error');
      reject(transportError);
    });
  });
  async function wait(predicate, timeout = 6000) {
    const deadline = Date.now() + timeout;
    do {
      const frame = frames.find(predicate);
      if (frame) return frame;
      if (transportError) throw transportError;
      if (closed) throw new Error('Socket closed: ' + closed.code + ' ' + closed.reason);
      await delay(10);
    } while (Date.now() < deadline);
    throw new Error('Frame timeout: ' + JSON.stringify(frames));
  }
  const api = {
    socket, frames, token, send, wait, open, closure,
    get boot() { return boot; },
    get seq() { return seq; },
    async ready() { await open; await wait(frame => frame.type === 'state'); return api; },
    async command(action, mac) {
      const sequence = ++seq;
      send({type: 'command', bootId: boot, seq: sequence, action, ...(mac ? {mac} : {})});
      return wait(frame => frame.type === 'command' && frame.seq === sequence && frame.phase !== 'accepted');
    },
    async close() { socket.close(); await closure; await delay(100); },
    async expectClose(code, timeout) {
      let timeoutId;
      try {
        const event = await Promise.race([
          closure, new Promise((_, reject) => { timeoutId = setTimeout(() => reject(new Error('Close timeout')), timeout); })
        ]);
        assert.equal(event.code, code);
      } finally {
        clearTimeout(timeoutId);
      }
    }
  };
  return api;
}

async function check(url, peer) {
  const clients = new Set();
  const make = async options => {
    const client = connect(url, options);
    clients.add(client);
    return client.ready();
  };
  const result = {};
  try {
    let a = await make();
    const initial = a.frames.find(frame => frame.type === 'state').status;
    assert.equal(initial.role, 'free', 'Start with an ungrouped test device');
    const created = await a.command('create');
    assert.equal(created.operation.result, 'ok');
    a.send({type: 'command', bootId: a.boot, seq: 1, action: 'create'});
    await delay(150);
    const replay = a.frames.filter(frame => frame.type === 'command' && frame.seq === 1 && frame.phase === 'completed');
    assert.equal(replay.length, 2);
    assert.equal(replay[0].requestId, replay[1].requestId);
    result.duplicate = 'same requestId';
    a.send({type: 'command', bootId: a.boot, seq: 1, action: 'green-on'});
    await a.wait(frame => frame.type === 'error' && frame.code === 'conflict');
    result.conflict = 'rejected';
    const b = await make();
    assert.equal((await b.command('green-off')).operation.result, 'ok');
    const token = a.token, boot = a.boot;
    await a.close();
    a = await make({token, seq: 1, pending: {bootId: boot, seq: 1}});
    const recovered = await a.wait(frame => frame.type === 'command' && frame.seq === 1);
    assert.equal(recovered.requestId, created.requestId);
    assert.equal(recovered.operation.action, 'create');
    result.recoveryAfterOtherClient = 'own completed receipt retained';
    a.send({type: 'command', bootId: boot, seq: 2, action: 'pair', mac: peer});
    const accepted = await a.wait(frame => frame.type === 'command' && frame.seq === 2 && frame.phase === 'accepted');
    await a.close();
    a = await make({token, seq: 2, pending: {bootId: boot, seq: 2}});
    const paired = await a.wait(frame => frame.type === 'command' && frame.seq === 2 && frame.phase === 'completed');
    assert.equal(paired.requestId, accepted.requestId);
    assert.equal(paired.bootId, boot);
    assert.equal(paired.operation.action, 'pair');
    assert(!b.frames.some(frame => frame.type === 'command' && frame.requestId === accepted.requestId));
    assert.equal(paired.operation.result, 'ok');
    result.disconnectWhilePairing = 'receipt recovered without replay';
    await a.wait(frame => frame.type === 'state' && frame.status.members.some(member => member.mac === peer && member.reachable));
    const on = await b.command('green-on');
    assert.equal(on.operation.result, 'ok');
    assert.equal(on.operation.targets.length, 2);
    assert.equal((await b.command('green-off')).operation.result, 'ok');
    assert.equal((await b.command('dissolve')).operation.result, 'ok');
    await a.close();
    for (let i = 0; i < 11; ++i) await (await make()).close();
    a = await make({token, seq: 2, pending: {bootId: boot, seq: 2}});
    await a.wait(frame => frame.type === 'error' && frame.code === 'unknown');
    a.send({type: 'command', bootId: boot, seq: 2, action: 'pair', mac: peer});
    await a.wait(frame => frame.type === 'error' && frame.code === 'stale');
    result.eviction = 'unknown receipt, replay blocked by sequence barrier';
    await a.close();
    await b.close();
    const malformed = await make();
    malformed.socket.send('{');
    await malformed.expectClose(1008, 3000);
    const oversize = await make();
    oversize.socket.send('x'.repeat(385));
    await oversize.expectClose(1009, 3000);
    const binary = await make();
    binary.socket.send(new Uint8Array([1, 2, 3]));
    await binary.expectClose(1003, 3000);
    result.invalidFrames = '1008 malformed, 1009 oversized, 1003 binary';
    const silent = await make({heartbeat: false});
    const start = Date.now();
    await silent.expectClose(1008, 14000);
    result.serverHeartbeatExpiryMs = Date.now() - start;
    const noHello = connect(url, {heartbeat: false, hello: false});
    clients.add(noHello);
    await noHello.open;
    await noHello.expectClose(1008, 8000);
    result.helloTimeout = 'closed';
    return result;
  } finally {
    for (const client of clients) client.socket.close();
  }
}

module.exports = {connect};
if (require.main === module) {
  const [, , url, peer] = process.argv;
  if (!/^wss?:\/\/[^/]+\/ws$/.test(url || '') || !/^(?:[0-9A-F]{2}:){5}[0-9A-F]{2}$/i.test(peer || '')) {
    console.error('Hardware test: node test\\web\\check_device.cjs ws://<test-device>/ws <peer-MAC>');
    process.exitCode = 1;
  } else {
    check(url, peer.toUpperCase()).then(result => console.log(JSON.stringify(result, null, 2)))
      .catch(error => { console.error(error); process.exitCode = 1; });
  }
}
