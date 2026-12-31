// The build provides the public paths and their subresource integrity hashes.
const prefix = 'wildband-shell-';
const cacheName = prefix + '%%BUILD_HASH%%';
const shell = JSON.parse('%%SHELL%%');

async function ensureShell() {
  const cache = await caches.open(cacheName);
  const paths = Object.keys(shell);
  const present = await Promise.all(paths.map(path => cache.match(path)));
  const missing = paths.filter((path, i) => !present[i]);
  if (!missing.length) return;

  // addAll writes atomically. A newer deployment, redirect or partial download
  // must never replace a good file or mix two builds during a repair.
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), 12000);
  try {
    await cache.addAll(missing.map(path => new Request(path, {
      cache: 'reload', redirect: 'error', integrity: shell[path], signal: controller.signal
    })));
  } finally {
    clearTimeout(timer);
  }
}

self.addEventListener('install', event => {
  // The game is inline, so a new worker can take over without reloading a tab.
  event.waitUntil(ensureShell().then(() => self.skipWaiting()));
});

self.addEventListener('activate', event => {
  event.waitUntil((async () => {
    const names = await caches.keys();
    await Promise.all(names.filter(name => name.startsWith(prefix) && name !== cacheName)
      .map(name => caches.delete(name)));
    await self.clients.claim();
  })());
});

self.addEventListener('message', event => {
  if (event.data !== 'check-offline' || !event.ports[0]) return;
  const reply = ready => event.ports[0].postMessage(ready);
  event.waitUntil(ensureShell().then(() => reply(true), () => reply(false)));
});

async function liveOrCached(request, path) {
  const cached = await caches.match(path, {cacheName}).catch(() => undefined);
  if (!cached) return fetch(request);

  // Bound the entire transfer, including a stall after successful headers.
  // Read a clone to preserve the original response URL, headers and encoding.
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), 2000);
  try {
    const response = await fetch(request, {signal: controller.signal});
    if (response.status >= 500) return cached;
    if (!response.ok) return response; // Preserve access errors and redirects.
    if (path === '/') {
      const html = await response.clone().text();
      // A cleanly closed connection may omit Content-Length altogether.
      if (!html.trimEnd().endsWith('</html>')) return cached;
    } else {
      await response.clone().arrayBuffer();
    }
    return response;
  } catch {
    return cached;
  } finally {
    clearTimeout(timer);
  }
}

self.addEventListener('fetch', event => {
  const request = event.request;
  if (request.method !== 'GET') return;
  const url = new URL(request.url);
  if (url.origin !== self.location.origin) return;
  const path = url.pathname === '/index.html' ? '/' : url.pathname;
  if (Object.hasOwn(shell, path)) event.respondWith(liveOrCached(request, path));
});
