// Static shell regressions. Run with Node, without a browser or hosted build.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const asset = file => fs.readFileSync(path.join(__dirname, '../web', file));
const manifest = JSON.parse(asset('manifest.webmanifest'));
assert.equal(manifest.start_url, '/');
assert.equal(manifest.display, 'standalone');
const icons = manifest.icons.concat({src:'/apple-touch-icon.png', sizes:'180x180'});
for (const {src, sizes} of icons) {
  const png = asset(src.slice(1));
  assert.equal(png.subarray(0,8).toString('hex'), '89504e470d0a1a0a');
  assert.equal(png.readUInt32BE(16) + 'x' + png.readUInt32BE(20), sizes);
}
assert(manifest.icons.some(icon => icon.purpose === 'maskable'));

async function worker() {
  const origin = 'https://wildband.example';
  const events = {};
  const shell = new Set();
  const removed = [];
  const current = 'wildband-shell-123';
  let fail = true, claimed = false, activated = false;
  let network = {status:200};
  const self = {
    location: {origin},
    addEventListener(type, fn) { events[type] = fn; },
    skipWaiting() { activated = true; },
    clients: {claim() { claimed = true; }}
  };
  const caches = {
    async open(name) {
      assert.equal(name, current);
      return {async addAll(requests) {
        if (fail) throw new Error('install interrupted');
        requests.forEach(request => {
          assert.equal(request.redirect, 'error');
          assert.equal(request.cache, 'reload');
          shell.add(new URL(request.url).pathname);
        });
      }};
    },
    keys: async () => [current, 'wildband-shell-prev', 'unrelated'],
    delete: async name => removed.push(name),
    async match(file, options) {
      assert.equal(options.cacheName, current);
      if (shell.has(file)) return {cached:file};
    }
  };
  const source = asset('sw.js').toString().replace('%%BUILD_HASH%%', '123');
  vm.runInNewContext(source, {
    URL, self, caches,
    Request: class { constructor(file, options) { Object.assign(this, options, {url:origin+file}); } },
    async fetch() { if (!network) throw new Error('offline'); return network; }
  });
  const lifecycle = type => new Promise(resolve => events[type]({waitUntil:resolve}));
  const load = (file, method='GET') => {
    let reply;
    events.fetch({request:{url:new URL(file,origin).href, method}, respondWith(p) { reply = p; }});
    return reply;
  };
  await assert.rejects(lifecycle('install'), /interrupted/);
  assert(!activated);
  assert.equal(removed.length, 0);
  fail = false;
  await lifecycle('install');
  await lifecycle('activate');
  assert(activated && claimed);
  assert.deepEqual(removed, ['wildband-shell-prev']);
  assert.deepEqual(shell, new Set(['/', '/install.js', '/manifest.webmanifest', ...icons.map(i=>i.src)]));
  assert.equal(await load('/'), network);
  network = {status:403};
  assert.equal(await load('/'), network);
  network = {status:503};
  assert.equal((await load('/')).cached, '/');
  network = null;
  for (const url of shell) assert.equal((await load(url)).cached, url);
  assert.equal((await load('/index.html?from=home')).cached, '/');
  assert.equal(load('/save.json'), undefined);
  assert.equal(load('https://elsewhere.example/'), undefined);
  assert.equal(load('/', 'POST'), undefined);
}

async function installPrompt() {
  const events = {};
  let visible = false, prompts = 0;
  const button = {
    setAttribute() {},
    addEventListener(type, fn) { events[type] = fn; },
    remove() { visible = false; }
  };
  const context = {
    window: {isSecureContext:true, addEventListener(type, fn) { events[type] = fn; }},
    navigator: {serviceWorker: {register:async url => { assert.equal(url, '/sw.js'); }}},
    document: {createElement:()=>button, querySelector:()=>({append() { visible = true; }})}
  };
  vm.runInNewContext(asset('install.js').toString(), context);
  assert(!visible);
  events.beforeinstallprompt({preventDefault() {}, async prompt() { prompts++; }});
  assert(visible);
  await events.click();
  assert(!visible);
  await events.click();
  assert.equal(prompts, 1);
}

Promise.all([worker(), installPrompt()]).then(() =>
  console.log('Offline shell passed: icons, cache updates, failed installs, fallback and install prompt.'));
