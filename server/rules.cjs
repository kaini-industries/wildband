// The same C++ rules run on the Cardputer, in the browser and here.
const {createHash} = require('node:crypto');
const {readFileSync} = require('node:fs');
const path = require('node:path');

const engine = new WebAssembly.Module(readFileSync(path.join(__dirname, 'battle.wasm')));
const hash = createHash('sha256');
for (const file of ['src/battle.h', 'src/battle.cpp', 'src/online.h', 'server/rules.cpp', 'tools/rules.py']) {
  hash.update(readFileSync(path.join(__dirname, '..', file), 'utf8').replace(/\r\n/g, '\n')).update('\0');
}
const [stamp] = WebAssembly.Module.customSections(engine, 'wildband');
if (!stamp || !hash.digest().equals(Buffer.from(stamp))) {
  throw Error('Stale battle engine. Run python3 tools/rules.py and commit server/battle.wasm.');
}

const rules = new WebAssembly.Instance(engine).exports;
rules._initialize();
// Never retain a room in the module. Copy in synchronously and return a
// fresh snapshot, so another room can never change a published result.
const snapshot = new Uint8Array(rules.memory.buffer, rules.snapshot(), 17);
const byte = n => Number.isInteger(n) && n >= 0 && n <= 255;
const pair = p => Array.isArray(p) && p.length === 2 && byte(p[0]) && byte(p[1]);

function load(state) {
  if (!Array.isArray(state) || state.length !== snapshot.length) return false;
  for (const value of state) if (!byte(value)) return false;
  snapshot.set(state);
  return true;
}

function valid(team) {
  return pair(team) && !!rules.valid(...team);
}

function start(teams, weather) {
  if (!Array.isArray(teams) || teams.length !== 2 || !pair(teams[0]) || !pair(teams[1]) ||
      !byte(weather) || !rules.start(...teams[0], ...teams[1], weather)) {
    throw RangeError('Invalid teams or weather');
  }
  return Array.from(snapshot);
}

function legal(state, side, move) {
  return byte(side) && byte(move) && load(state) && !!rules.legal(side, move);
}

function resolve(state, moves) {
  if (!pair(moves) || !load(state) || !rules.resolve(...moves)) {
    throw RangeError('Invalid state or moves');
  }
  return Array.from(snapshot);
}

module.exports = {valid, start, legal, resolve};
