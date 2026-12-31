// Static shell regressions. Run with Node, without a browser or hosted build.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const asset = file => fs.readFileSync(path.join(__dirname, '../web', file));
// Also check the actual deployment when the site build is available.
const site = path.join(__dirname, '../public');
if (fs.existsSync(path.join(site, 'index.html'))) {
  const html = fs.readFileSync(path.join(site, 'index.html'), 'utf8');
  assert(html.includes(asset('install.js').toString()), 'offline setup must arrive with the game');
  assert(!html.includes('src="/install.js"'));
  assert(!fs.readFileSync(path.join(site, 'sw.js'), 'utf8').includes('/install.js'));
}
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
  const files = ['/', '/manifest.webmanifest', ...icons.map(i => i.src)];
  const integrity = Object.fromEntries(files.map(file => [file, 'sha256-test-' + file]));
  let fail = true, claimed = false, activated = false, downloads = [];
  let network = async () => new Response('live</html>');
  const self = {
    location: {origin},
    addEventListener(type, fn) { events[type] = fn; },
    skipWaiting() { activated = true; },
    clients: {claim() { claimed = true; }}
  };
  const match = async file => shell.has(file) ? {cached:file} : undefined;
  const caches = {
    async open(name) {
      assert.equal(name, current);
      return {match, async addAll(requests) {
        downloads = Array.from(requests, request => {
          const file = new URL(request.url).pathname;
          assert.equal(request.redirect, 'error');
          assert.equal(request.cache, 'reload');
          assert.equal(request.integrity, integrity[file]);
          return file;
        });
        if (fail) throw new Error('install interrupted');
        downloads.forEach(file => shell.add(file));
      }};
    },
    keys: async () => [current, 'wildband-shell-prev', 'unrelated'],
    delete: async name => removed.push(name),
    async match(file, options) {
      assert.equal(options.cacheName, current);
      return match(file);
    }
  };
  const source = asset('sw.js').toString().replace('%%BUILD_HASH%%', '123')
    .replace('%%SHELL%%', JSON.stringify(integrity));
  vm.runInNewContext(source, {
    URL, self, caches, AbortController, clearTimeout,
    setTimeout: (fn, ms) => setTimeout(fn, ms / 100),
    Request: class { constructor(file, options) { Object.assign(this, options, {url:origin+file}); } },
    fetch: (...args) => network(...args)
  });
  const lifecycle = (type, event={}) => new Promise(resolve => events[type]({...event, waitUntil:resolve}));
  async function check() {
    let reply;
    await lifecycle('message', {data:'check-offline', ports:[{postMessage(value) { reply = value; }}]});
    return reply;
  }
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
  assert.deepEqual(shell, new Set(files));
  assert.equal(await (await load('/')).text(), 'live</html>');
  network = async () => new Response('denied', {status:403});
  assert.equal((await load('/')).status, 403);
  network = async () => new Response('down', {status:503});
  assert.equal((await load('/')).cached, '/');
  network = async () => new Response('<html>interrupted');
  assert.equal((await load('/')).cached, '/');
  for (const phase of ['headers', 'body']) {
    network = async (request, {signal}) => {
      const stall = () => new Promise((resolve, reject) => signal.addEventListener('abort', reject));
      return phase === 'headers' ? stall() : {ok:true, status:200, clone:() => ({text:stall})};
    };
    assert.equal((await load('/')).cached, '/');
  }
  network = async () => { throw new Error('offline'); };
  for (const url of shell) assert.equal((await load(url)).cached, url);
  assert.equal((await load('/index.html?from=home')).cached, '/');
  assert.equal(load('/save.json'), undefined);
  assert.equal(load('https://elsewhere.example/'), undefined);
  assert.equal(load('/', 'POST'), undefined);

  downloads = [];
  assert.equal(await check(), true);
  assert.deepEqual(downloads, []);
  shell.delete('/icon-192.png');
  fail = true;
  assert.equal(await check(), false);
  assert.equal((await load('/')).cached, '/');
  fail = false;
  assert.equal(await check(), true);
  assert.deepEqual(downloads, ['/icon-192.png']);
  shell.clear();
  assert.equal(await check(), true);
  assert.deepEqual(shell, new Set(files));
}

async function installPrompt() {
  const events = {};
  let visible = false, prompts = 0, registrations = 0;
  const button = {
    setAttribute() {},
    addEventListener(type, fn) { events[type] = fn; },
    remove() { visible = false; }
  };
  const status = {setAttribute(name, value) { this[name] = value; }};
  const channel = new MessageChannel();
  const answered = new Promise(resolve => channel.port1.addEventListener('message', resolve));
  const worker = {
    state:'installing',
    addEventListener(type, fn) { events[type] = fn; },
    removeEventListener() {},
    postMessage(data, ports) {
      assert.equal(data, 'check-offline');
      ports[0].postMessage(true);
    }
  };
  const serviceWorker = {
    addEventListener(type, fn) { events[type] = fn; },
    async register(url) {
      assert.equal(url, '/sw.js');
      registrations++;
      return {installing:worker};
    }
  };
  const context = {
    MessageChannel: class { constructor() { return channel; } },
    setTimeout, clearTimeout,
    window: {addEventListener(type, fn) { events[type] = fn; }},
    navigator: {serviceWorker},
    document: {
      createElement:tag => tag === 'button' ? button : status,
      querySelector:() => ({append() {}, insertBefore() { visible = true; }})
    }
  };
  vm.runInNewContext(asset('install.js').toString(), context);
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(status.role, 'status');
  assert.match(status.textContent, /Checking/);
  worker.state = 'redundant';
  events.statechange();
  assert.match(status.textContent, /reload online/);
  worker.state = 'activated';
  await events.online();
  await answered;
  assert.equal(registrations, 2);
  assert.equal(status.textContent, 'Ready offline');
  assert(!visible);
  events.beforeinstallprompt({preventDefault() {}, async prompt() { prompts++; }});
  assert(visible);
  await events.click();
  assert(!visible);
  await events.click();
  assert.equal(prompts, 1);

  // A previous build may still control an online navigation. Its cache is
  // usable even if the browser cannot load the new worker on this visit.
  let updates = 0;
  serviceWorker.controller = worker;
  serviceWorker.getRegistration = async () => ({
    async update() { updates++; throw Error('connection dropped'); }
  });
  context.navigator.onLine = true;
  for (const type of ['online', 'controllerchange']) {
    const reply = new MessageChannel();
    context.MessageChannel = class { constructor() { return reply; } };
    const ready = new Promise(resolve => reply.port1.addEventListener('message', resolve));
    await events[type]({type});
    await ready;
    assert.equal(status.textContent, 'Ready offline');
    assert.equal(updates, 1);
  }
}

Promise.all([worker(), installPrompt()]).then(() =>
  console.log('Offline shell passed: icons, updates, interruption, retry, repairs, fallback and install prompt.'));
