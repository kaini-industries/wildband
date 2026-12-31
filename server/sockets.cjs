const { WebSocketServer } = require('ws');
const { attachRooms } = require('./rooms.cjs');

function attachSockets(server, {allowed, route, store}) {
  const wss = new WebSocketServer({noServer:true, maxPayload:1024, perMessageDeflate:false});
  const cleanup = attachRooms(wss, {store});
  server.on('upgrade', (req, socket, head) => {
    const {origin, host} = req.headers;
    if ((route && req.url !== route) || !origin || !host || !(allowed.length ? allowed.includes(origin)
      : [`http://${host}`,`https://${host}`].includes(origin))) {
      socket.end('HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n');
      return;
    }
    wss.handleUpgrade(req, socket, head, ws => wss.emit('connection', ws, req));
  });
  server.once('close', cleanup);
}
module.exports = {attachSockets};
