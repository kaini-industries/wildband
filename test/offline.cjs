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
  const installer = '<script>\n' + asset('install.js') + '\n</script>';
  assert(html.indexOf('id="webActions"') < html.indexOf('</footer>'));
  // A socket can close without an HTML end-of-file or DOMContentLoaded.
  // At 4 KiB even the installer is incomplete, so the text must stand alone.
  const bytes = Buffer.from(html);
  const beforeScript = bytes.subarray(0, 4096).toString().split('<script>')[0];
  assert.match(beforeScript, /<\/head>\s*<body>\s*<p id="startup" role="status">[^<]*reconnect and reload[^<]*<\/p>/);
  const early = bytes.subarray(0, 8192).toString();
  assert.ok(early.includes(installer), 'an 8 KiB first response must include the complete installer');
  assert(html.indexOf(installer) < html.lastIndexOf('<style>'));
  assert.match(html, /id="tip"[^>]*>Starting the game…[^<]*reload online/);
  assert.equal(html.indexOf(installer), html.indexOf('<script>'), 'offline setup must run first');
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
      addEventListener(type, fn) { events[type] = fn; },
      createElement:tag => tag === 'button' ? button : status,
      querySelector:selector => selector === '#webActions' ? {append() {}, insertBefore() { visible = true; }} : null
    }
  };
  vm.runInNewContext(asset('install.js').toString(), context);
  events.DOMContentLoaded();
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

// Drive activation, parsing, timeouts and worker replies independently. An
// interrupted response may never emit DOMContentLoaded in Chromium.
function page({controlled=false, started=false, legacy=false, fallback=null, disabled=false}={}) {
  const events = {}, timers = new Map(), replies = [], status = {setAttribute() {}};
  const listen = (type, fn) => { events[type] = fn; };
  const worker = {
    state:'activated', addEventListener:listen, removeEventListener() {},
    postMessage(data, [port]) {
      assert.equal(data, 'check-offline');
      replies.push(value => port.onmessage({data:value}));
    }
  };
  const workers = {
    controller:controlled ? worker : null, addEventListener:listen,
    async register() { return {active:worker}; },
    async getRegistration() {}
  };
  let reloads = 0;
  const context = {
    setTimeout(fn, ms) { timers.set(ms,fn); return ms; },
    clearTimeout(ms) { timers.delete(ms); },
    MessageChannel:class { constructor() { this.port1 = this.port2 = {close() {}}; } },
    window:{addEventListener:listen, wildbandStarted:started, location:{reload() { reloads++; }}},
    navigator:{serviceWorker:disabled ? undefined : workers, onLine:true},
    document:{
      currentScript:{src:legacy ? '/install.js' : ''}, addEventListener:listen,
      createElement:tag => tag === 'button' ? {setAttribute() {}, addEventListener:listen} : status,
      querySelector:selector => selector === '#startup' ? fallback : {append() {}}
    }
  };
  vm.runInNewContext(asset('install.js').toString(), context);
  const fire = (type, options) => events[type]({type, ...options});
  return {fire, worker, workers, timers, replies, status, context, reloads:() => reloads};
}

function startup() {
  for (const scenario of ['early','late','interrupted','controlled','started','legacy']) {
    const p = page({[scenario]:true});
    p.workers.controller = p.worker;
    p.fire('controllerchange');
    if (scenario === 'early') p.fire('DOMContentLoaded');
    p.replies.at(-1)(true);
    if (scenario !== 'early') assert.equal(p.reloads(), 0);
    if (scenario === 'interrupted') p.timers.get(5000)();
    else if (scenario !== 'early') p.fire('DOMContentLoaded');
    p.fire('visibilitychange');
    p.replies.at(-1)(true);
    assert.equal(p.reloads(), ['early','late','interrupted'].includes(scenario) ? 1 : 0, scenario);
  }
}

function earlyDocument() {
  // The first response ended inside the style block. There is no footer
  // yet and the worker's first attempt to fetch the game fails as well.
  const p = page();
  const document = p.context.document;
  const notices = [];
  document.querySelector = () => null;
  document.body = {prepend(node) { notices.push(node); }};
  document.createElement = () => ({setAttribute() {}, remove() { notices.pop(); }});
  p.workers.controller = p.worker;
  p.fire('controllerchange');
  p.replies.at(-1)(false);
  p.timers.get(5000)();
  assert.equal(notices.length, 1);
  assert.match(notices[0].textContent, /reload online/);
  assert.equal(p.reloads(), 0);
  p.fire('online');
  p.replies.at(-1)(true);
  assert.equal(p.reloads(), 1);
  // A slow original response can finish before the replacement arrives.
  const actions = {append(node) { node.parentNode = this; }};
  document.querySelector = () => actions;
  p.fire('DOMContentLoaded');
  assert.equal(p.status.parentNode, actions);
  assert.equal(notices.length, 0);
  assert.equal(p.reloads(), 1);
}

function interruptedStyles() {
  // No worker, no footer and no DOMContentLoaded. Reuse the visible notice.
  const fallback = {textContent:'Loading Wildband…', remove() { this.removed = true; }};
  const p = page({disabled:true, fallback});
  const document = p.context.document;
  document.body = {};
  document.querySelector = () => null;
  p.timers.get(5000)();
  assert.match(fallback.textContent, /Reconnect and reload online/);
  assert(!fallback.removed);
  assert.equal(p.reloads(), 0);
  // A slow response can still finish. No notice should remain over the game.
  const actions = {append(node) { node.parentNode = this; }};
  document.querySelector = selector => selector === '#webActions' ? actions : null;
  p.context.window.wildbandStarted = true;
  p.fire('DOMContentLoaded');
  assert(fallback.removed);
  assert.equal(p.status.parentNode, actions);
  assert.equal(p.status.textContent, 'Offline play unavailable');
}

function clippedTip() {
  // A partial paragraph can exist even though the footer has no controls.
  for (const textContent of ['', 'Starting the game…', 'Starting the game… If the game']) {
    const fallback = {remove() { this.removed = true; }};
    const p = page({fallback});
    const tip = {textContent};
    p.context.document.body = {};
    p.context.document.querySelector = selector => selector === '#tip' ? tip : null;
    p.fire('DOMContentLoaded');
    assert(fallback.removed);
    assert.match(tip.textContent, /reload online/);
    assert.equal(p.reloads(), 0);
  }
}

async function pendingReconnect() {
  const p = page({started:true});
  p.fire('DOMContentLoaded');
  p.worker.state = 'installing';
  await p.fire('online');
  p.worker.state = 'redundant';
  const replacement = {...p.worker, state:'activated'};
  p.workers.register = async () => ({active:replacement});
  await p.fire('statechange');
  p.replies[0](true);
  assert.equal(p.status.textContent, 'Ready offline');
}

function readiness() {
  const p = page({controlled:true, started:true});
  p.fire('DOMContentLoaded');
  p.replies[0](true);
  assert.equal(p.status.textContent, 'Ready offline');
  p.context.document.hidden = true;
  p.fire('visibilitychange');
  assert.equal(p.replies.length, 1);
  p.context.document.hidden = false;
  p.fire('visibilitychange');
  assert.match(p.status.textContent, /Checking/);
  p.context.navigator.onLine = false;
  p.fire('offline');
  p.replies[2](false);
  p.replies[1](true); // stale success from before the disconnect
  assert.match(p.status.textContent, /reload online/);
  p.fire('pageshow', {persisted:true});
  p.timers.get(15000)();
  p.replies[3](true);
  assert.match(p.status.textContent, /reload online/);
  p.context.navigator.onLine = true;
  p.fire('online');
  p.replies[4](true);
  assert.equal(p.status.textContent, 'Ready offline');
  assert.equal(p.timers.size, 0);
}

startup();
earlyDocument();
interruptedStyles();
clippedTip();
readiness();
Promise.all([worker(), installPrompt(), pendingReconnect()]).then(() =>
  console.log('Offline shell passed: startup, readiness, updates, retry, repairs, fallback and install prompt.'));
