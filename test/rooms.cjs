// Real independent WebSocket clients, the production room server and C++ WASM.
const assert = require('node:assert/strict');
const {on, once} = require('node:events');
const {WebSocket, WebSocketServer} = require('ws');
const {attachRooms} = require('../server/rooms.cjs');
const rules = require('../server/rules.cjs');

async function run() {
  let now = 0;
  const wss = new WebSocketServer({host:'127.0.0.1', port:0, maxPayload:1024});
  const cleanup = attachRooms(wss, {maxRooms:1, now:() => now, sweepMs:10});
  await once(wss, 'listening');

  async function connect(hello) {
    const ws = new WebSocket('ws://127.0.0.1:' + wss.address().port);
    await once(ws, 'open');
    const messages = on(ws, 'message', {close:['close']});
    function send(msg) { ws.send(JSON.stringify(msg)); }
    async function read(type = 'room') {
      const {value, done} = await messages.next();
      assert(!done, 'Unexpected closed connection');
      const msg = JSON.parse(value[0].toString());
      assert.equal(msg.type, type, JSON.stringify(msg));
      return msg;
    }
    async function error(fatal = true) {
      const msg = await read('error');
      assert.equal(msg.fatal, fatal);
      assert(msg.message);
      if (fatal) assert((await messages.next()).done);
    }
    send({version:1, ...hello});
    return {send, read, error, drop:() => ws.terminate()};
  }
  const denied = async hello => (await connect(hello)).error();
  const team = pair => ({type:'team', match:1, team:pair});
  const move = (turn, action) => ({type:'move', match:1, turn, move:action});
  const rematch = {type:'rematch', match:1};
  try {
    await denied({type:'create', version:2});
    const host = await connect({type:'create'});
    const first = await host.read(), {code} = first;
    assert.match(code, /^[A-HJ-NP-Z2-9]{8}$/);
    assert.equal(first.side, 0);
    assert.equal(first.match, 1);
    assert.deepEqual(first.connected, [true, false]);
    assert.deepEqual(first.locked, [false, false]);
    assert.equal(first.state, null);
    await denied({type:'create'}); // Room capacity
    await denied({type:'join', code:'missing'});
    await denied({type:'resume', code, token:'invalid'});
    host.send(team([1, 1]));
    await host.error(false);
    assert.equal((await host.read()).team, null);
    const teams = [[0, 2], [1, 5]];
    host.send(team(teams[0]));
    assert.deepEqual((await host.read()).team, teams[0]);
    host.send(team([3, 5]));
    await host.error(false);
    assert.deepEqual((await host.read()).team, teams[0]);

    const join = {type:'join', code:code.slice(0, 4).toLowerCase() + '-' + code.slice(4)};
    let guest = await connect(join);
    const joined = await guest.read();
    assert.equal(joined.side, 1);
    assert.notEqual(joined.token, first.token);
    assert.deepEqual(joined.ready, [true, false]);
    assert.deepEqual(joined.connected, [true, true]);
    assert.equal(joined.team, null);
    assert.equal(joined.state, null);
    assert.deepEqual((await host.read()).connected, [true, true]);
    await denied(join);

    async function both() {
      const [a, b] = await Promise.all([host.read(), guest.read()]);
      assert.deepEqual(b, {...a, token:joined.token, side:1, team:teams[1]});
      assert.equal(a.token, first.token);
      assert.deepEqual(a.team, teams[0]);
      return a;
    }
    guest.send(team(teams[1]));
    const initial = await both();
    let state = rules.start(teams, initial.state[1]);
    assert.deepEqual(initial.state, state);
    guest.send(move(1, 2)); // Burst needs two charges
    await guest.error(false);
    assert.deepEqual((await guest.read()).locked, [false, false]);
    host.send(move(1, 0)); // Strike is move zero, still a valid lock
    const pending = await both();
    assert.equal(pending.moves, null);
    assert.deepEqual(pending.state, state);
    assert.deepEqual(pending.locked, [true, false]);
    host.send(move(1, 3));
    await host.error(false);
    assert.deepEqual(await host.read(), pending);
    host.send(move(1, 0));
    assert.deepEqual(await host.read(), pending);

    // Only the guest's own token can reclaim their seat. The server keeps
    // the host's choice hidden through both kinds of reconnection.
    const resume = {type:'resume', code, token:joined.token};
    guest.drop();
    assert.deepEqual((await host.read()).connected, [true, false]);
    await denied(join);
    now += 85000;
    guest = await connect(resume);
    assert.deepEqual(await both(), pending);
    const previous = guest;
    guest = await connect(resume);
    await previous.error();
    assert.deepEqual(await both(), pending);

    for (let turn = 1; turn <= 10; turn++) {
      if (turn > 1) {
        host.send(move(turn, 0));
        assert.deepEqual((await both()).locked, [true, false]);
      }
      guest.send(move(turn, 0));
      state = rules.resolve(state, [0, 0]);
      const resolved = await both();
      assert.deepEqual(resolved.moves, [0, 0]);
      assert.deepEqual(resolved.state, state);
      assert.deepEqual(resolved.locked, [false, false]);
      guest.send(move(turn, 1)); // Late retry cannot lock the next turn
      assert.deepEqual((await guest.read()).state, state);
    }
    assert.equal(state[2], 3); // Simultaneous knockout, draw
    guest.send(rematch);
    assert.deepEqual((await both()).rematch, [false, true]);
    guest.send(rematch);
    assert.equal((await guest.read()).match, 1);
    host.send(rematch);
    const again = await both();
    assert.equal(again.match, 2);
    assert.equal(again.moves, null);
    assert.deepEqual(again.state, rules.start(teams, again.state[1]));
    assert.notEqual(again.state[1], state[1]);
    assert.deepEqual(again.rematch, [false, false]);
    host.send(move(1, 3)); // Same turn number, previous match
    assert.deepEqual(await host.read(), again);
    guest.send({...move(1, 3), match:2});
    const ownLock = await both();
    assert.deepEqual(ownLock.locked, [false, true]);
    assert.equal(ownLock.moves, null);
    guest.drop();
    assert.deepEqual((await host.read()).connected, [true, false]);
    guest = await connect(resume);
    assert.deepEqual(await both(), ownLock);
    host.send({...move(1, 0), match:2});
    const swapped = await both();
    assert.deepEqual(swapped.moves, [0, 3]);
    assert.deepEqual(swapped.state, rules.resolve(again.state, [0, 3]));
    guest.send({type:'leave'});
    await Promise.all([guest.error(), host.error()]);
    await denied(resume);

    const second = await connect({type:'create'});
    const lobby = await second.read();
    guest = await connect({type:'join', code:lobby.code});
    const entry = await guest.read();
    await second.read();
    guest.drop();
    assert.deepEqual((await second.read()).connected, [true, false]);
    now += 90000;
    await second.error();
    await denied({type:'resume', code:entry.code, token:entry.token});

    const idle = await connect({type:'create'});
    const waiting = await idle.read();
    idle.send(team(teams[0]));
    await idle.read();
    now += 550000;
    idle.send(team(teams[0])); // A duplicate doesn't reset the idle timer
    assert.equal((await idle.read()).code, waiting.code);
    now += 50000;
    await idle.error();
    console.log('Online rooms passed. Private teams and choices, reconnect, full duel, rematch, leave and expiry.');
  } finally {
    cleanup();
    wss.close();
  }
}

const watchdog = setTimeout(() => { throw Error('Online room tests timed out'); }, 15000);
run().finally(() => clearTimeout(watchdog));
