// The Vercel Node runtime owns the listener and sends upgrades to this server.
const {createServer} = require('node:http');
const {attachSockets} = require('../server/sockets.cjs');
const {createBlobStore} = require('../server/blob.cjs');
const {version} = require('../package.json');

const server = createServer((req, res) => {
  const ready = !!process.env.BLOB_READ_WRITE_TOKEN;
  res.writeHead(ready ? 200 : 503, {'Content-Type':'application/json', 'Cache-Control':'no-store'});
  res.end(JSON.stringify({version, ready}));
});

const allowed = ['wildband.vercel.app', process.env.VERCEL_PROJECT_PRODUCTION_URL, process.env.VERCEL_URL]
  .filter(Boolean).map(host => 'https://' + host);
if (process.env.BLOB_READ_WRITE_TOKEN) {
  attachSockets(server, {allowed, store:createBlobStore()});
}
module.exports = server;
