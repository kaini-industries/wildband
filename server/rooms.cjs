'use strict';

// A code admits one guest. Only a private seat
// token can resume either seat, including while an old socket is still alive.
const {randomBytes, randomInt} = require('node:crypto');
const {WebSocket} = require('ws');
const rules = require('./rules.cjs');

const alphabet = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
function roomCode() {
  return Array.from(randomBytes(8), byte => alphabet[byte & 31]).join('');
}

function seat() {
  return {token:randomBytes(24).toString('base64url'), connection:null, dropped:null,
          team:null, move:null, rematch:false};
}

function send(socket, data) {
  if (socket?.readyState !== WebSocket.OPEN) return;
  if (socket.bufferedAmount > 65536) return socket.terminate();
  socket.send(JSON.stringify(data));
}

function refuse(socket, message) {
  if (socket?.readyState !== WebSocket.OPEN) return;
  send(socket, {type:'error', fatal:true, message});
  socket.close(4000, message);
}

// Build a separate view for each seat. Never serialize the room or a seat
// directly. Only the previous resolved turn's moves are public.
function snapshot(socket, room, side) {
  const seats = room.seats, own = seats[side];
  send(socket, {
    type:'room', code:room.code, match:room.match, token:own.token, side,
    team:own.team, state:room.state, moves:room.moves,
    full:!!seats[1], connected:seats.map(s => !!s?.connection),
    ready:seats.map(s => !!s?.team),
    locked:seats.map(s => s?.move != null),
    rematch:seats.map(s => !!s?.rematch)
  });
}

function begin(room) {
  // A rematch keeps the teams and opens with either other weather.
  const weather = room.state ? (room.state[1] + 1 + randomInt(2)) % 3 : randomInt(3);
  room.state = rules.start(room.seats.map(s => s.team), weather);
  room.moves = null;
  for (const seat of room.seats) seat.rematch = false;
}

// Only change the working copy. Resolve again from fresh state if another
// server wins a concurrent write. A stale or duplicate choice just resyncs.
function play(room, side, msg, now) {
  const {seats, state} = room, own = seats[side];
  if (msg.match !== room.match) return false;
  switch (msg.type) {
    case 'team':
      if (!rules.valid(msg.team)) return 'Choose two different creatures.';
      if (own.team) {
        if (own.team.some((id, i) => id !== msg.team[i])) return 'Team already locked.';
        return false;
      }
      own.team = msg.team;
      if (seats.every(s => s?.team)) begin(room);
      break;
    case 'move':
      if (!state || state[2] !== 0 || msg.turn !== state[0]) return false;
      if (own.move !== null) {
        if (own.move !== msg.move) return 'Move already locked.';
        return false;
      }
      if (!rules.legal(state, side, msg.move)) return 'Choose an available move.';
      own.move = msg.move;
      if (seats.every(s => s.move !== null)) {
        room.moves = seats.map(s => s.move);
        room.state = rules.resolve(state, room.moves);
        for (const seat of seats) seat.move = null;
      }
      break;
    case 'rematch':
      if (!state?.[2] || own.rematch) return false;
      own.rematch = true;
      if (seats.every(s => s.rematch)) {
        ++room.match;
        begin(room);
      }
      break;
    default: return 'Unknown room action.';
  }
  room.progress = now;
  return true;
}

// Store only JSON. Each write must be create-only (null) or match the
// revision read by this writer. A conflict returns null without writing.
function memoryStore(maxRooms) {
  const rooms = new Map();
  return {
    rooms,
    async read(code) { return structuredClone(rooms.get(code)); },
    async write(room, expected) {
      if ((rooms.get(room.code)?.etag ?? null) !== expected) return null;
      if (expected === null && rooms.size >= maxRooms) return null;
      const etag = String(room.rev);
      if (room.closed) rooms.delete(room.code);
      else rooms.set(room.code, {room:structuredClone(room), etag});
      return etag;
    }
  };
}

function attachRooms(wss, {
  maxRooms = 1000, maxConnections = maxRooms * 2 + 100, now = Date.now,
  idleMs = 600000, reconnectMs = 90000, helloMs = 10000, pingMs = 20000,
  sweepMs = 1000, pollMs = 1000, store = memoryStore(maxRooms)
} = {}) {
  const clients = new Map(), polling = new Set();
  const missing = 'Room not found or expired.';
  const replaced = 'This player resumed in another window.';

  function expired(room, time) {
    if (time - room.progress >= idleMs) return 'Room expired after inactivity.';
    if (room.seats.some(s => s?.dropped != null && time - s.dropped >= reconnectMs))
      return 'A player did not reconnect in time.';
  }

  function publish(room, leaving) {
    for (const client of clients.values()) {
      if (client.code !== room.code || client.rev >= room.rev) continue;
      client.rev = room.rev;
      if (room.closed) refuse(client.socket, client === leaving ? 'Room closed.' : room.closed);
      else if (room.seats[client.side]?.connection !== client.id) refuse(client.socket, replaced);
      else snapshot(client.socket, room, client.side);
    }
  }

  // Retain only a closed marker so other instances can notify their players.
  async function finish({room, etag}, reason, leaving) {
    const marker = {code:room.code, rev:room.rev + 1, closed:reason};
    if (!await store.write(marker, etag)) return false;
    publish(marker, leaving);
    return true;
  }

  // A null action is a transport disconnect, not an explicit departure.
  async function act(client, msg) {
    const {socket, id} = client;
    let {code, side} = client;
    const entering = !code;
    if (entering) {
      if (!msg) return;
      if (msg.version !== 1) return refuse(socket, 'Please reload Wildband to update online play.');
      if (msg.type === 'create') {
        side = 0;
      } else if (msg.type === 'join' || msg.type === 'resume') {
        code = typeof msg.code === 'string' ? msg.code.replace(/[\s-]/g, '').toUpperCase() : '';
        if (!/^[A-HJ-NP-Z2-9]{8}$/.test(code)) return refuse(socket, missing);
      } else return refuse(socket, 'Create or join a room first.');
    }
    for (let attempt = 0; attempt < 8; ++attempt) {
      // Leave is often immediately followed by a close frame in the same packet.
      if (msg && msg.type !== 'leave' && socket.readyState !== WebSocket.OPEN) return;
      let room, etag = null;
      if (entering && msg.type === 'create') {
        if (store.rooms?.size >= maxRooms) return refuse(socket, 'All rooms are busy. Try again later.');
        code = roomCode();
        room = {code, rev:0, seats:[seat(), null], match:1, state:null, moves:null, progress:now()};
      } else {
        const found = await store.read(code);
        if (!found || found.room.closed) return refuse(socket, entering ? missing : found?.room.closed || missing);
        ({room, etag} = found);
        const reason = expired(room, now());
        if (reason) {
          if (!await finish(found, reason)) continue;
          return refuse(socket, missing);
        }
        if (entering) {
          if (msg.type === 'join') {
            if (room.seats[1]) return refuse(socket, 'This room is full.');
            side = 1;
            room.seats[1] = seat();
            room.progress = now();
          } else {
            side = room.seats.findIndex(s => s && s.token === msg.token);
            if (side < 0) return refuse(socket, 'Cannot resume this seat.');
          }
        } else {
          if (room.seats[side]?.connection !== id) return refuse(socket, replaced);
          if (!msg) {
            room.seats[side].connection = null;
            room.seats[side].dropped = now();
          } else if (msg.type === 'leave') {
            if (await finish(found, 'Your rival left the room.', client)) return;
            continue;
          } else {
            const result = play(room, side, msg, now());
            if (result !== true) {
              if (result) send(socket, {type:'error', fatal:false, message:result});
              if (room.rev >= client.rev) {
                client.rev = room.rev;
                snapshot(socket, room, side);
              }
              return;
            }
          }
        }
      }
      if (entering) {
        room.seats[side].connection = id;
        room.seats[side].dropped = null;
      }
      ++room.rev;
      if (!await store.write(room, etag)) continue;
      client.code = code;
      client.side = side;
      publish(room);
      return;
    }
    socket.terminate(); // Reconnect and read the latest committed turn.
  }

  function connect(socket) {
    socket.on('error', () => socket.terminate());
    if (clients.size >= maxConnections) return socket.terminate();
    const opened = now();
    const client = {socket, opened, ping:opened, alive:true, rev:0, lastPoll:opened,
                    id:randomBytes(16).toString('base64url')};
    clients.set(socket, client);
    let count = 0, since = opened, queued = 0, pending = Promise.resolve();
    function enqueue(msg) {
      ++queued;
      pending = pending.then(() => act(client, msg)).catch(error => {
        console.error('Room operation failed', error.name);
        socket.terminate();
      }).finally(() => --queued);
    }
    socket.on('pong', () => { client.alive = true; });
    socket.on('message', (data, binary) => {
      if (socket.readyState !== WebSocket.OPEN) return;
      const time = now();
      if (time - since >= 1000) { since = time; count = 0; }
      if (++count > 40 || queued >= 16) return refuse(socket, 'Too many messages.');
      if (binary || data.length > 1024) return refuse(socket, 'Invalid room message.');
      let msg;
      try { msg = JSON.parse(data.toString()); }
      catch { return refuse(socket, 'Invalid room message.'); }
      if (typeof msg?.type !== 'string') return refuse(socket, 'Invalid room message.');
      enqueue(msg);
    });
    socket.on('close', () => {
      clients.delete(socket);
      enqueue(null);
    });
  }

  // Different sockets can land on different function instances. Poll once per
  // active room here. Same-instance writes are also published immediately.
  async function poll(code) {
    if (polling.has(code)) return;
    polling.add(code);
    try {
      const found = await store.read(code);
      if (!found) {
        for (const c of clients.values()) if (c.code === code) refuse(c.socket, missing);
        return;
      }
      const {room} = found;
      const reason = !room.closed && expired(room, now());
      if (reason) await finish(found, reason);
      else publish(room);
    } catch (error) {
      console.error('Room refresh failed', error.name);
    } finally {
      polling.delete(code);
    }
  }

  const timer = setInterval(() => {
    const time = now();
    // In memory, also reclaim abandoned rooms with neither player present.
    if (store.rooms) for (const found of store.rooms.values()) {
      const reason = expired(found.room, time);
      if (reason) finish(found, reason);
    }
    for (const client of clients.values()) {
      const {socket, code} = client;
      if (!code && time - client.opened >= helloMs) socket.terminate();
      else if (time - client.ping >= pingMs && socket.readyState === WebSocket.OPEN) {
        if (!client.alive) { socket.terminate(); continue; }
        client.ping = time;
        client.alive = false;
        socket.ping();
      }
      if (code && !store.rooms && time - client.lastPoll >= pollMs) {
        client.lastPoll = time;
        poll(code);
      }
    }
  }, sweepMs);
  timer.unref();
  wss.on('connection', connect);
  function cleanup() {
    clearInterval(timer);
    wss.off('connection', connect);
    wss.off('close', cleanup);
    for (const socket of clients.keys()) socket.terminate();
    clients.clear();
  }
  wss.on('close', cleanup);
  return cleanup;
}

module.exports = {attachRooms};
