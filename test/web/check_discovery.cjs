'use strict';
const assert = require('node:assert/strict');
const {setTimeout: delay} = require('node:timers/promises');

const [, , base, self, ...peers] = process.argv;
assert(base && peers.length && [self, ...peers].every(mac => /^(?:[A-F0-9]{2}:){5}[A-F0-9]{2}$/.test(mac))
  && new Set([self, ...peers]).size === peers.length + 1, 'Usage: node check_discovery.cjs http://<device> SELF PEER [PEER...]');

async function read(path) {
  const response = await fetch(new URL(path, base), {signal: AbortSignal.timeout(5000)});
  assert.equal(response.status, 200);
  const doc = await response.json();
  assert.equal(doc.self, self);
  return doc;
}

async function run() {
  const {build, bootId} = await read('/api/ota');
  const samples = [];
  const start = performance.now();
  for (let i = 0; i < 30; ++i) {
    if (i) await delay(1000);
    const state = await read('/api/status');
    assert.equal(state.bootId, bootId, 'Device restarted');
    assert.equal(state.discoveryReady, true);
    const ages = peers.map(mac => {
      const peer = state.devices.find(d => d.mac === mac);
      if (!peer) return null;
      assert.equal(peer.compatible, true, mac);
      assert(Number.isInteger(peer.ageMs) && peer.ageMs >= 0, mac);
      return peer.ageMs;
    });
    samples.push({ms: Math.round(performance.now() - start), ages, dropped: state.droppedEvents});
  }
  const summary = peers.map((mac, i) => {
    const ages = samples.map(s => s.ages[i]).filter(age => age !== null);
    return {mac, visible: ages.length, maxAgeMs: ages.length ? Math.max(...ages) : null};
  });
  console.log(JSON.stringify({self, build, bootId, summary, samples}));
  if (summary.some(peer => peer.visible < samples.length) || samples.at(-1).dropped !== samples[0].dropped)
    process.exitCode = 1;
}

run().catch(error => { console.error(error); process.exitCode = 1; });
