// Two independent servers share only serialized rooms and conditional writes.
const assert = require('node:assert/strict');
const {on, once} = require('node:events');
const {WebSocket, WebSocketServer} = require('ws');
const {attachRooms} = require('../server/rooms.cjs');
const rules = require('../server/rules.cjs');

function sharedStore() {
  const rooms = new Map();
  const clone = data => JSON.parse(JSON.stringify(data));
  let race = false, release, serial = 0;
  return {
    conflicts:0,
    raceNextPair() { race = true; },
    async read(code) { return clone(rooms.get(code) ?? null); },
    async write(room, expectedEtag) {
      // Hold the first writer until the other has read the same version.
      if (race && !release) await new Promise(resolve => { release = resolve; });
      else if (race) {
        race = false;
        release();
        release = null;
      }
      if ((rooms.get(room.code)?.etag ?? null) !== expectedEtag) {
        this.conflicts++;
        return null;
      }
      const etag = String(++serial);
      rooms.set(room.code, {room:clone(room), etag});
      return etag;
    }
  };
}

async function connect(server, hello) {
  const ws = new WebSocket('ws://127.0.0.1:' + server.address().port);
  await once(ws, 'open');
  const messages = on(ws, 'message', {close:['close']});
  function send(msg) { ws.send(JSON.stringify(msg)); }
  async function read(until = () => true, type = 'room') {
    for (;;) {
      const {value, done} = await messages.next();
      assert(!done, 'Unexpected closed connection');
      const msg = JSON.parse(value[0].toString());
      if (type === 'error' && msg.type === 'room') continue;
      assert.equal(msg.type, type, msg.message);
      if (until(msg)) return msg;
    }
  }
  async function closed() {
    assert.equal((await read(() => true, 'error')).fatal, true);
    assert((await messages.next()).done);
  }
  send({version:1, ...hello});
  return {send, read, closed, drop:() => ws.terminate(), close:() => ws.close()};
}

async function run() {
  const store = sharedStore();
  const servers = [0, 1].map(() => new WebSocketServer({host:'127.0.0.1', port:0}));
  const cleanups = servers.map(wss => attachRooms(wss, {store, pollMs:30, sweepMs:10}));
  const [a, b] = servers;
  try {
    await Promise.all(servers.map(wss => once(wss, 'listening')));
    let host = await connect(a, {type:'create'});
    const first = await host.read(), {code} = first;
    let guest = await connect(b, {type:'join', code});
    const joined = await guest.read();
    assert.equal(joined.side, 1);
    assert.notEqual(first.token, joined.token);
    await host.read(m => m.connected[1]);
    await (await connect(a, {type:'join', code})).closed();

    const teams = [[0, 2], [1, 5]];
    async function both(until) {
      const [x, y] = await Promise.all([host.read(until), guest.read(until)]);
      assert.equal(x.side, 0);
      assert.equal(x.token, first.token);
      assert.deepEqual(x.team, teams[0]);
      assert.deepEqual(y, {...x, side:1, token:joined.token, team:teams[1]});
      return x;
    }
    store.raceNextPair();
    host.send({type:'team', match:1, team:teams[0]});
    guest.send({type:'team', match:1, team:teams[1]});
    const start = await both(m => m.state);
    assert.equal(store.conflicts, 1);
    assert.deepEqual(start.state, rules.start(teams, start.state[1]));

    const move = (turn, move) => ({type:'move', match:1, turn, move});
    host.send(move(1, 0));
    const pending = await both(m => m.locked[0]);
    assert.deepEqual(pending, {...start, locked:[true, false]});
    assert.equal(pending.moves, null);
    host.send(move(1, 0));
    assert.deepEqual(await host.read(), pending);

    // Reconnect on the other node, then replace a live socket across nodes.
    guest.drop();
    await host.read(m => !m.connected[1]);
    guest = await connect(a, {type:'resume', code, token:joined.token});
    assert.deepEqual(await both(m => m.connected[1]), pending);
    const old = host;
    host = await connect(b, {type:'resume', code, token:first.token});
    await old.closed();
    assert.deepEqual(await host.read(), pending);
    guest.send(move(1, 3));
    const resolved = await both(m => m.state?.[0] === 2);
    assert.deepEqual(resolved.moves, [0, 3]);
    assert.deepEqual(resolved.state, rules.resolve(start.state, [0, 3]));

    store.raceNextPair();
    host.send(move(2, 0));
    guest.send(move(2, 0));
    const next = await both(m => m.state?.[0] === 3);
    assert.equal(store.conflicts, 2);
    assert.deepEqual(next.state, rules.resolve(resolved.state, [0, 0]));
    assert.deepEqual(next.locked, [false, false]);
    guest.send(move(2, 1));
    assert.deepEqual(await guest.read(), {...next, side:1, token:joined.token, team:teams[1]});
    guest.send({type:'leave'});
    guest.close(); // A close frame in the same packet must not cancel the leave.
    await host.closed();
    await (await connect(b, {type:'resume', code, token:first.token})).closed();
    console.log('Distributed rooms passed. Concurrent turns, private choices, retries, migration and leave.');
  } finally {
    for (const cleanup of cleanups) cleanup();
    for (const server of servers) server.close();
  }
}

const watchdog = setTimeout(() => { throw Error('Distributed room tests timed out'); }, 15000);
run().finally(() => clearTimeout(watchdog));
