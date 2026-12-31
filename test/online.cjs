// npm run test:online runs locally by default. Set WILDBAND_TEST_URL to the
// deployed HTTPS origin to play in two newly created rooms on that site.
const {chromium} = require('playwright');
const {once} = require('node:events');
const assert = require('node:assert/strict');

async function test(browser, url, local) {
  const errors = [];
  async function player(width,height) {
    const context = await browser.newContext({viewport:{width,height}});
    const page = await context.newPage();
    page.setDefaultTimeout(25000);
    page.on('pageerror', error => { errors.push(error); console.error(error); });
    return page;
  }
  const host = await player(1440,900), guest = await player(375,812);
  const pair = [host,guest];
  const both = fn => Promise.all(pair.map(fn));
  const click = (p, id) => p.locator('#'+id).click();
  // A snapshot can reach WASM before the browser has drawn the new screen
  // and cleared the input gate. Wait for both before the next keypress.
  const screen = (p, page, waiting=0) => p.waitForFunction(([expected,w]) =>
    typeof ports !== 'undefined' && ports[0].page===expected && ports[0].waiting===w &&
    Module._wb_page(0)===expected && Module._wb_waiting(0)===w && !Module._wb_gated(0) &&
    !online?.blocked && !ports[0].pending && !ports[0].queue.length, [page,waiting]);
  const selected = (p, index) => p.waitForFunction(n => ports[0].selected===n &&
    !ports[0].pending && !ports[0].queue.length && !Module._wb_gated(0), index);
  const turn = n => both(p=>p.waitForFunction(expected =>
    new Uint8Array(Module.HEAPU16.buffer,Module._wb_online_data(),17)[0]===expected,n));
  const status = (p, text) => p.locator('#roomStatus').filter({hasText:text}).waitFor();
  const spoken = p => p.locator('#game-status-0[role="status"]').textContent();
  const enter = p => p.keyboard.press('Enter');
  const choose = async (p, id) => {
    await p.keyboard.press(String(id));
    await selected(p,id-1);
    await enter(p);
  };
  const snapshot = p => p.evaluate(() => Array.from(
    new Uint8Array(Module.HEAPU16.buffer,Module._wb_online_data(),17)));
  const shot = async (p,name) => {
    assert(await p.evaluate(() => document.documentElement.scrollWidth<=innerWidth), name+' overflow');
    if (process.env.WILDBAND_SHOTS)
      await p.screenshot({path:process.env.WILDBAND_SHOTS+'/wildband-'+name+'.png',fullPage:true});
  };
  await host.goto(url);
  assert.equal(host.url(),url);
  await screen(host,0);
  await shot(host,'home');
  await click(host,'online');
  await shot(host,'menu');
  await click(host,'createRoom');
  await screen(host,2);
  assert.match(await spoken(host),/Choose lead\. Online host/);
  await shot(host,'host');
  const code = (await host.locator('#roomCode').innerText()).replace(' ','');
  assert.match(code,/^[A-HJ-NP-Z2-9]{8}$/);
  // Do not access the system clipboard during automated tests.
  await host.evaluate(() => Object.defineProperty(navigator,'clipboard',
    {value:{writeText: async text => { window.copiedInvite = text; }}}));
  await click(host,'copyInvite');
  await host.waitForFunction(() => !!window.copiedInvite);
  const invitation = await host.evaluate(() => window.copiedInvite);
  assert.equal(invitation, url + '#room=' + code);
  await choose(host,4);
  await selected(host,4);
  await enter(host);
  await screen(host,4,1);
  assert.match(await spoken(host),/Online host\. Team ready\. Lead Bramble, reserve Puddle/);
  await guest.goto(invitation);
  assert.equal(guest.url(),invitation);
  await guest.locator('#duel[open]').waitFor();
  assert.equal((await guest.inputValue('#joinCode')).replace(' ',''),code);
  await shot(guest,'invite');
  await click(guest,'joinRoom');
  await screen(guest,2);
  await guest.waitForURL(url);
  assert.match(await spoken(guest),/Choose lead\. Online guest/);
  await shot(guest,'guest');
  await guest.getByRole('button',{name:'Player 1 Enter',exact:true}).click();
  await selected(guest,1);
  await guest.getByRole('button',{name:'Player 1 6',exact:true}).click();
  await selected(guest,5);
  await guest.getByRole('button',{name:'Player 1 Enter',exact:true}).click();
  await both(p=>screen(p,5));
  await shot(guest,'battle');
  await guest.setViewportSize({width:844,height:390});
  await shot(guest,'landscape');
  assert(await guest.evaluate(()=>ports[0].buttons[10].getBoundingClientRect().bottom <= innerHeight));
  await guest.setViewportSize({width:768,height:1024});
  await shot(guest,'tablet');
  const initial = await snapshot(host);
  assert.deepEqual(initial,await snapshot(guest));
  assert.deepEqual([initial[3],initial[4],initial[10],initial[11]],[3,4,0,5]);
  // The nine-turn playtest is deterministic in all opening weather.
  for (const [i,move] of [...'111113213'].entries()) {
    await choose(host,Number(move));
    await status(host,'Move locked');
    await status(guest,'rival has locked');
    if (i===0) {
      await host.reload();
      await screen(host,5,2);
      await status(host,'Move locked');
      await status(guest,'rival has locked');
      assert.deepEqual(await snapshot(host),initial);
    }
    await choose(guest,i===2?4:1);
    await turn(i+2);
    await both(p=>screen(p,i===8 ? 6 : 5));
    assert.deepEqual(await snapshot(host),await snapshot(guest));
  }
  assert.equal((await snapshot(guest))[2],1);
  assert.match(await spoken(host),/Victory\. You 12 HP\. Rival 0 HP\. Turn 9\. Knockout\./);
  assert.match(await spoken(guest),/Defeat\. You 0 HP\. Rival 12 HP\. Turn 9\. Knockout\. Enter requests a rematch/);
  await shot(host,'result');
  await guest.getByRole('button',{name:'Player 1 Rematch',exact:true}).click();
  await status(host,'wants a rematch');
  await screen(guest,6,1);
  await status(guest,'Rematch requested');
  assert.match(await spoken(guest),/Waiting for a rematch/);
  await enter(host);
  await both(p=>screen(p,5));
  const next = await snapshot(host);
  assert.notEqual(next[1],initial[1]);
  assert.deepEqual(next.slice(2),initial.slice(2));
  assert.deepEqual(next,await snapshot(guest));
  assert.equal(next[0],1);
  // Drop the first rematch move before send. Resume must resubmit exactly
  // that choice, and a second reload must keep the server's lock intact.
  await guest.evaluate(() => {
    const send = WebSocket.prototype.send;
    WebSocket.prototype.send = function(data) {
      if (JSON.parse(data).type !== 'move') return send.call(this,data);
      WebSocket.prototype.send = send;
      this.close();
    };
  });
  await choose(guest,4);
  await status(host,'rival has locked');
  await guest.reload();
  await screen(guest,5,2);
  await status(guest,'Move locked');
  await status(host,'rival has locked');
  await choose(host,1);
  await turn(2);
  await both(p => screen(p,5));
  assert.deepEqual(await snapshot(guest),await snapshot(host));
  assert.equal((await snapshot(guest))[14],1);
  await guest.keyboard.press('k');
  await guest.waitForFunction(() => ports[0].overlay===2 && !Module._wb_gated(0));
  await enter(guest);
  await screen(guest,0);
  await host.locator('#duelStatus').filter({hasText:'rival left'}).waitFor();
  await click(host,'duelClose');
  await both(p=>screen(p,0));
  // Manual lowercase/hyphenated code entry in a second, unrelated room.
  await click(guest,'online');
  // Never try to rejoin a retired code on a shared deployment.
  if (local) {
    await guest.fill('#joinCode', code);
    await click(guest,'joinRoom');
    await guest.locator('#duelStatus').filter({hasText:'expired'}).waitFor();
  }
  await click(guest,'createRoom');
  await screen(guest,2);
  const manual = (await guest.innerText('#roomCode')).toLowerCase().replace(' ','-');
  assert.match(manual,/^[a-hj-np-z2-9]{4}-[a-hj-np-z2-9]{4}$/);
  await click(host,'online');
  await host.fill('#joinCode',manual);
  await click(host,'joinRoom');
  await screen(host,2);
  await status(guest,'Rival connected');
  await click(host,'leaveRoom');
  await screen(host,0);
  await guest.locator('#duelStatus').filter({hasText:'rival left'}).waitFor();
  await both(async p => assert.equal(await p.evaluate(()=>sessionStorage.getItem('wildband.room.v1')),null));
  await click(host,'toggle');
  assert(await host.locator('#online').isHidden());
  await click(host,'toggle');
  assert(await host.locator('#online').isVisible());
  await enter(host);
  await screen(host,8);
  assert.deepEqual(errors,[]);
  console.log('Two browsers passed. Invite, codes, teams, reload while locked, nine turns, rematch, leave and local play.');
}
async function run() {
  let server, browser, timer, url;
  try {
    if (process.env.WILDBAND_TEST_URL) {
      const target = new URL(process.env.WILDBAND_TEST_URL);
      assert(target.protocol==='https:' && !target.username && !target.password &&
        target.href===target.origin+'/', 'WILDBAND_TEST_URL must be a bare HTTPS origin');
      url = target.href;
    } else {
      server = require('../server/index.cjs').createServer('');
      const listening = once(server,'listening');
      server.listen(0,'127.0.0.1');
      await listening;
      url = 'http://127.0.0.1:'+server.address().port+'/';
    }
    browser = await chromium.launch({executablePath:process.env.CHROMIUM_PATH});
    await Promise.race([
      test(browser,url,!!server),
      new Promise((_,reject) => {
        timer = setTimeout(() => reject(Error('Online test exceeded 3 minutes')),180000);
      })
    ]);
  } finally {
    clearTimeout(timer);
    try {
      // Explicitly leave on failure so the server need not wait for expiry.
      if (browser) {
        const pages = browser.contexts().flatMap(context => context.pages());
        await Promise.allSettled(pages.map(async p => {
          const leave = p.locator('#leaveRoom');
          if (!await leave.isVisible()) return;
          p.once('dialog', dialog => dialog.accept());
          await leave.click({timeout:2000});
        }));
      }
    } finally {
      try { await browser?.close(); }
      finally { server?.close(); }
    }
  }
}
run().catch(error=>{ console.error(error); process.exitCode=1; });
