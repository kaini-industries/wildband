// Serve the game here or explicitly allow the origins of separate frontends.
const http = require('node:http');
const fs = require('node:fs');
const path = require('node:path');
const { attachSockets } = require('./sockets.cjs');

const mime = {'.html':'text/html; charset=utf-8', '.js':'text/javascript; charset=utf-8',
  '.webmanifest':'application/manifest+json', '.png':'image/png'};
function createServer(origins = process.env.WILDBAND_ORIGINS || '') {
  const allowed = origins.split(',').map(s => s.trim()).filter(Boolean);
  for (const origin of allowed) {
    if (new URL(origin).origin !== origin || !/^https?:/.test(origin))
      throw Error('Expected an HTTP(S) origin without a path in WILDBAND_ORIGINS');
  }
  const files = new Map();
  const root = path.resolve(__dirname, '../public');
  for (const f of fs.readdirSync(root, {withFileTypes:true})) {
    const type = mime[path.extname(f.name)];
    if (type && f.isFile()) files.set('/' + f.name, {type, data:fs.readFileSync(path.join(root,f.name))});
  }
  if (!files.has('/index.html')) throw Error('Run node tools/site.cjs first');
  const server = http.createServer((req,res) => {
    const url = req.url.split('?')[0];
    const file = files.get(url === '/' ? '/index.html' : url);
    if (!['GET','HEAD'].includes(req.method)) return res.writeHead(405).end();
    if (!file) return res.writeHead(404).end();
    res.writeHead(200, {'Content-Type':file.type, 'Content-Length':file.data.length,
      'Cache-Control':'no-cache', 'Referrer-Policy':'no-referrer','X-Content-Type-Options':'nosniff'});
    res.end(file.data);
  });
  attachSockets(server, {allowed, route:'/online'});
  return server;
}
module.exports = {createServer};
if (require.main === module) {
  const server = createServer();
  server.listen(Number(process.env.PORT || 8080), process.env.HOST || '127.0.0.1', () => {
    const {address,port} = server.address();
    console.log(`Wildband Online · http://${address}:${port}/`);
  });
}
