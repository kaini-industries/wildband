// The site build hashes the game and web assets, even for an unchanged
// firmware version. Only this fixed set of public files enters Cache Storage.
const prefix = 'wildband-shell-';
const cacheName = prefix + '%%BUILD_HASH%%';
const shell = [
  '/', '/install.js', '/manifest.webmanifest', '/apple-touch-icon.png',
  '/icon-192.png', '/icon-512.png', '/maskable-512.png'
];

self.addEventListener('install', event => {
  event.waitUntil((async () => {
    const cache = await caches.open(cacheName);
    // A partial or redirected installation must leave the last good build live.
    await cache.addAll(shell.map(path => new Request(path, {cache: 'reload', redirect: 'error'})));
    // The entire game is inline. A new worker can handle future requests
    // without reloading a tab or interrupting an adventure in progress.
    await self.skipWaiting();
  })());
});

self.addEventListener('activate', event => {
  event.waitUntil((async () => {
    const names = await caches.keys();
    await Promise.all(names.filter(name => name.startsWith(prefix) && name !== cacheName)
      .map(name => caches.delete(name)));
    await self.clients.claim();
  })());
});

self.addEventListener('fetch', event => {
  const request = event.request;
  if (request.method !== 'GET') return;
  const url = new URL(request.url);
  if (url.origin !== self.location.origin) return;
  const path = url.pathname === '/index.html' ? '/' : url.pathname;
  if (!shell.includes(path)) return;

  // Prefer the live build. Fall back to the complete installed set on
  // outages, never replacing a cached file with a redirect or an error page.
  event.respondWith((async () => {
    let response;
    try {
      response = await fetch(request);
      if (response.status < 500) return response;
    } catch (error) {
      const cached = await caches.match(path, {cacheName});
      if (!cached) throw error;
      return cached;
    }
    return (await caches.match(path, {cacheName})) || response;
  })());
});
