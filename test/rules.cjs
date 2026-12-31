// Exercise the actual server WebAssembly boundary and the snapshot format.
const assert = require('node:assert/strict');
const {valid, start, legal, resolve} = require('../server/rules.cjs');
const strike = 0, guard = 1, burst = 2, relay = 3;
const teams = [[0, 2], [1, 2]];
const opening = Object.freeze(start(teams, 0));
assert.deepEqual(opening, [1, 0, 0, 0, 2, 20, 20, 0, 0, 0, 1, 2, 20, 20, 0, 0, 0]);
assert(valid([5, 0]));
for (const team of [null, {}, [], [0], [0, 1, 2], [0, 0], [0, 6], [, 2]]) {
  assert.equal(valid(team), false);
  assert.throws(() => start([team, teams[1]], 0), RangeError);
}

// None of these may be silently converted to a valid byte by JS or Wasm.
for (const x of [null, undefined, false, '0', -256, 256, 0.5, NaN, Infinity, [], {}]) {
  assert.equal(valid([x, 1]), false);
  assert.throws(() => start(teams, x), RangeError);
  assert.equal(legal(opening, x, strike), false);
  assert.equal(legal(opening, 1, x), false);
  assert.throws(() => resolve(opening, [strike, x]), RangeError);
}
assert.throws(() => start(teams, 3), RangeError);
for (const state of [null, [], opening.slice(1), opening.with(5, 256), opening.with(9, 2)]) {
  assert.equal(legal(state, 0, strike), false);
  assert.throws(() => resolve(state, [strike, strike]), RangeError);
}
assert.equal(legal(opening, 1, burst), false);
assert.throws(() => resolve(opening, [strike, burst]), RangeError);

// Interleave two rooms. Resolving one must leave all saved snapshots intact.
const first = resolve(opening, [strike, strike]);
const second = resolve(start([[4, 0], [3, 2]], 1), [guard, strike]);
assert.deepEqual(second, [2, 1, 0, 4, 0, 20, 20, 0, 1, 1, 3, 2, 20, 20, 0, 1, 0]);
const charged = resolve(first, [strike, strike]);
assert.equal(legal(second, 0, guard), false);
assert.equal(legal(charged, 0, burst), true);
assert.deepEqual(resolve(charged, [burst, relay]),
  [4, 0, 0, 0, 2, 12, 20, 0, 0, 0, 1, 2, 12, 8, 1, 2, 0]);
assert.deepEqual(resolve(charged, [burst, burst]),
  [4, 0, 0, 0, 2, 4, 20, 0, 0, 0, 1, 2, 0, 20, 1, 0, 0]);
assert.deepEqual(first, resolve(opening, [strike, strike]));

let last = opening;
for (let i = 0; i < 11; ++i) last = resolve(last, [relay, relay]);
assert.deepEqual(resolve(last, [relay, relay]).slice(0, 3), [13, 0, 3]);
assert.deepEqual(resolve(last, [strike, relay]).slice(0, 3), [13, 0, 1]);
assert.deepEqual(resolve(last, [relay, strike]).slice(0, 3), [13, 0, 2]);

// Same fixed-policy fixtures as test/battle_test.cpp, traversing the JS API.
const outcomes = [0, 0, 0, 0];
const pairs = [[0, 1], [0, 2], [1, 0], [1, 2], [2, 0], [2, 1]];
for (const host of pairs) for (const guest of pairs) for (const sky of [0, 1, 2]) {
  let state = start([host, guest], sky);
  while (!state[2]) {
    assert(state[0] <= 12);
    const move = state[0] % 3 ? strike : burst;
    state = resolve(state, [move, move]);
  }
  assert.equal(legal(state, 0, strike), false);
  assert.throws(() => resolve(state, [strike, strike]), RangeError);
  ++outcomes[state[2]];
}
assert.deepEqual(outcomes, [0, 33, 33, 42]);
console.log('Server battle rules passed, including 108 native forecast fixtures.');
