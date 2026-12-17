'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const http = require('node:http');
const {createHash} = require('node:crypto');
const {gunzipSync} = require('node:zlib');

const [, , base, mac, mode] = process.argv;
assert(base && mac && (!mode || ['--baseline', '--sensor'].includes(mode)),
  'Usage: node check_http.cjs http://<device> MAC [--baseline|--sensor]');
const sensor = mode === '--sensor';
const root = path.join(__dirname, '..', '..', 'web');
const shared = path.join(__dirname, '..', '..', '..', 'Prestatir_Network', 'web');
const roots = sensor ? [shared] : [root, shared, path.join(shared, '..', 'web-ota'), path.join(shared, '..', 'web-control')];
const game = ['game.html', 'styles.css', 'connection.js', 'ui.js', 'common.js', 'game.js'];
const aliases = new Map();

function embedded(name) {
  const bytes = fs.readFileSync(path.join(roots.find(dir => fs.existsSync(path.join(dir, name))), name));
  if (!/\.(css|html)$/.test(name)) return bytes;
  const text = bytes.toString().replace(/\/([\w./-]+\.(?:js|css|woff2?))(?=["')])/g, (url, dependency) => {
    const content = embedded(dependency);
    const digest = createHash('sha256').update(content).digest('hex').slice(0, 32);
    const alias = `/_v/${digest}${url}`;
    aliases.set(alias, content);
    return alias;
  });
  return Buffer.from(text);
}

function get(resource, headers = {}) {
  return new Promise((resolve, reject) => {
    const request = http.get(new URL(resource, base), {headers, agent: false}, response => {
      const chunks = [];
      response.on('data', chunk => chunks.push(chunk));
      response.on('error', reject);
      response.on('end', () => resolve({code: response.statusCode, headers: response.headers, body: Buffer.concat(chunks)}));
    });
    request.on('error', reject);
    request.setTimeout(6000, () => request.destroy(new Error(`Timeout: ${resource}`)));
  });
}

async function status() {
  const {code, headers, body} = await get('/api/status');
  assert.equal(code, 200);
  assert.equal(headers['cache-control'], 'no-store');
  const state = JSON.parse(body);
  assert.equal(sensor ? state.mac : state.self, mac);
  if (mode !== '--baseline') {
    assert.equal(state.identity.mac, mac);
    assert.equal(state.identity.bootId, state.bootId);
    assert(state.capabilities.length && Number.isInteger(state.radioHealth.dequeued));
    if (sensor) assert.equal(state.samples, 0, 'Use a freshly restarted sample sensor');
  }
  console.log('boot, heap free/min/max block:', state.bootId, headers['x-free-heap'], headers['x-min-free-heap'], headers['x-max-alloc-heap']);
  return state.bootId;
}

async function run() {
  const boot = await status();
  const files = roots.flatMap(dir => fs.readdirSync(dir))
    .filter(name => /\.(html|css|js)$/.test(name));
  const headers = {'Accept-Encoding': 'deflate, gzip, br'};
  const tags = new Map();
  let raw = 0, wire = 0;
  const start = performance.now();
  for (const name of sensor ? files : game) {
    const response = await get(name, headers);
    assert.equal(response.code, 200);
    raw += response.headers['content-encoding'] === 'gzip' ? gunzipSync(response.body).length : response.body.length;
    wire += response.body.length;
    tags.set(name, response.headers.etag);
  }
  console.log({raw, wire, sequentialMs: Math.round(performance.now() - start)});
  if (mode === '--baseline') return;
  const warm = performance.now();
  for (const [name, tag] of tags) {
    const result = await get(name, {...headers, 'If-None-Match': tag});
    assert.equal(result.code, 304);
    assert.equal(result.body.length, 0);
    assert.equal(result.headers.etag, tag);
  }
  console.log(tags.size, 'revalidations (ms):', Math.round(performance.now() - warm));
  for (const name of files) {
    const expected = embedded(name);
    const compressed = await get(name, {...headers, 'If-None-Match': '"obsolete"'});
    assert.equal(compressed.code, 200);
    assert.equal(compressed.headers['content-encoding'], 'gzip');
    assert.equal(compressed.headers.vary, 'Accept-Encoding');
    assert.equal(compressed.headers['cache-control'], 'no-cache');
    assert(gunzipSync(compressed.body).equals(expected), name);
    const plain = await get(name, {'Accept-Encoding': '*;q=1, GZip;q=0'});
    assert.equal(plain.headers['content-encoding'], undefined);
    assert(plain.body.equals(expected), name);
  }
  assert((await get('/')).body.equals(embedded(sensor ? 'info.html' : 'index.html')));
  if (sensor) assert.equal((await get('/index.html')).code, 404);
  const probe = await get('/generate_204');
  assert.equal(probe.code, 302);
  assert.equal(probe.headers.location, new URL('/', base).href);
  for (const [alias, expected] of aliases) {
    const response = await get(alias, headers);
    assert.equal(response.code, 200);
    assert.equal(response.headers['cache-control'], 'public, max-age=31536000, immutable');
    const actual = response.headers['content-encoding'] === 'gzip' ? gunzipSync(response.body) : response.body;
    assert(actual.equals(expected), alias);
  }
  assert.equal((await get('/_v/obsolete/styles.css')).code, 404);
  assert.equal(await status(), boot);
  console.log(files.length, 'assets and', aliases.size, 'versioned URLs verified');
}

run().catch(error => { console.error(error); process.exitCode = 1; });
