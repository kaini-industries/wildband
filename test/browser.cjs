// Execute the built HTML and its real WebAssembly in isolated, deterministic
// tabs. The DOM, clock, Web Locks and localStorage are simulated in memory.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const html = fs.readFileSync(path.join(__dirname,'../dist/Play-Wildband.html'),'utf8');
const scripts = [...html.matchAll(/<script>([\s\S]*?)<\/script>/gi)]
  .map(m=>new vm.Script(m[1].replaceAll('\0','\uFFFD')));
const settle = ()=>new Promise(resolve=>setImmediate(resolve));
const HOME=0, TEAM=2, LOBBY=4, BATTLE=5, RESULT=6, STARTER=8, WORLD=9, PACK=10, WILD=12, REWARD=13, WARNING=14;
const MAP=15, CHALLENGE=16, PRIZE=17, TUNE=18, JOURNAL=19;

function element() {
  return {
    classList: {add(){},remove(){},toggle(){}}, append(){}, blur(){},
    setAttribute(name,value){this[name]=value}, removeAttribute(name){delete this[name]},
    addEventListener(name,fn){this[name]=fn},
    querySelector: element, querySelectorAll: ()=>[element(),element()], setPointerCapture(){},
    getContext: ()=>({
      createImageData: ()=>({data:new Uint8Array(240*135*4)}), putImageData(){}
    })
  };
}

function origin() {
  return {records:new Map(), busy:new Set(), lockErrors:[], writes:0};
}
function record(store, name='0a') {
  return Buffer.from(store.records.get('wildband.trail'+name),'hex');
}
async function tab(store, seed=1, support=true, setup) {
  let time=0, held=null;
  const control={};
  const locks={async request(name,options,run) {
    await Promise.resolve();
    if(control.reject)throw Error('Storage blocked');
    if(control.delay)await new Promise(resolve=>control.release=resolve);
    if(store.busy.has(name))return run(null);
    store.busy.add(name);
    held=name;
    try{return run({name})}finally{held=null;store.busy.delete(name)}
  }};
  const events=()=>({addEventListener(name,fn){this[name]=fn}});
  const c=vm.createContext({
    window:events(), document:{...events(),createElement:element,querySelector:element},
    navigator:support?{locks}:{}, crypto:{getRandomValues(a){a[0]=seed;return a}},
    console, TextDecoder, URL, performance:{now:()=>time}, requestAnimationFrame(){}, setTimeout(){},
    localStorage:{
      getItem(k){
        if(control.unreadable)throw Error('Read failed');
        return store.records.get(k)??null;
      },
      setItem(k,v){
        if(held!==k.slice(0,-1).replace('wildband.trail','wildband.journey'))store.lockErrors.push(k);
        if(control.unwritable || k===control.failedKey)throw Error('Write failed');
        ++store.writes;
        store.records.set(k,v);
      }
    }
  });
  if(setup)setup(c);
  for(const script of scripts)script.runInContext(c);
  for(let i=0;i<500 && !vm.runInContext('ready',c);++i)
    await new Promise(resolve=>setTimeout(resolve,10));
  assert.ok(vm.runInContext('ready',c),'Game startup timed out');
  const ports=vm.runInContext('ports',c);
  for(const port of ports)port.canvas.focus=()=>port.unit.focusin();
  const page=(i=0)=>c.Module._wb_page(i);
  // The map's top 14 rows contain the fixed status bar and NO SAVE badge.
  const status=()=>Buffer.from(ports[0].image.data.subarray(0,14*240*4));
  const tick=async(ms=33)=>{
    c.render(time+=ms);
    await settle();
    assert.deepEqual(store.lockErrors,[],'write without the correct exclusive slot lock');
    return page();
  };
  const enqueue=chars=>{
    for(const key of chars)c.document.keydown({
      key:key==='\n'?'Enter':key, preventDefault(){}, target:{matches:()=>false}
    });
  };
  const keys=async(chars,burst=false)=>{
    if(burst)enqueue(chars);
    for(const key of chars){if(!burst)enqueue(key);await tick()}
    return page();
  };
  const down=(element,pointerId=0)=>element.onpointerdown({button:0,pointerId,clientX:20,clientY:22});
  const up=(element,pointerId=0,hit=element)=>{
    c.document.elementFromPoint=()=>hit;
    element.onpointerup({pointerId,clientX:20,clientY:22,offsetX:20,offsetY:22});
  };
  const tap=(key,i=0)=>{
    const button=ports[i].buttons[key];
    assert.ok(!button.disabled && !button.hidden,'inactive touch button '+key);
    down(button);
    up(button);
    // WebKit follows touch ID 0 with a mouse click using ID 1.
    button.onclick({detail:1,pointerId:1});
  };
  const hide=async hidden=>{
    c.document.hidden=hidden;
    c.document.visibilitychange();
    await settle();
  };
  await tick();
  return {c,ports,control,keys,tap,down,up,tick,enqueue,hide,page,status};
}

async function catchFirst(a) {
  await a.keys('dd',true);
  assert.equal(await a.tick(250),WILD);
  assert.equal(await a.keys('k\n',true),WILD,'unseen flee confirmation');
  await a.keys('k');
  for(const move of '1114'){
    await a.keys(move+'\n',true);
    await a.tick(1100);
  }
  assert.equal(a.page(),REWARD);
}

async function trailDirections() {
  const a=await tab(origin());
  a.c.showBoth(true);
  for(const [i,p] of a.ports.entries()){
    a.c.setExpanded(i===1);
    p.canvas.focus();
    const other=()=>a.ports[1-i].spoken.textContent, before=other();
    const text=()=>p.spoken.textContent, enter=()=>p.buttons[10]['aria-description'];
    await a.keys('\n1\nm');
    assert.match(text(),/0 of 8 signals.*First catch: grass east of camp.*Enter Track/);
    await a.keys('2');
    assert.match(text(),/Start wild fights with 1 charge.*Enter Track.*Selected 2, Sun coil/);
    assert.equal(enter(),'Track');
    await a.keys('\n');
    assert.match(text(),/Gold arrow right.*Find the Sun coil.*Enter Read/);
    assert.equal(enter(),'Read');
    await a.keys('\n');
    assert.match(text(),/Gold arrow right.*Head east into the tall grass/);
    await a.keys('d');
    assert.match(text(),/Gold arrow down.*Find the Sun coil.*Enter Read/);
    await a.keys('m6');
    assert.match(enter(),/Win your first duel/);
    assert.doesNotMatch(text(),/Enter Fly/);
    await a.keys('5');
    assert.match(text(),/Return to camp now.*Enter Fly/);
    assert.equal(enter(),'Fly');
    await a.keys('\ns');
    assert.match(text(),/Find the Sun coil.*Enter Duel Pico/);
    assert.equal(enter(),'Duel Pico');
    await a.keys('i2');
    assert.match(text(),/Sunchime\. Not caught\. SUN\. Look in Ember Meadow/);
    await a.keys('km5\n');
    // Reach the box using only the announced directions.
    const moves={up:'w',left:'a',down:'s',right:'d'};
    for(let n=0;n<60;n++){
      const step=text().match(/Gold arrow (up|left|down|right)/);
      if(!step)break;
      await a.keys(moves[step[1]]);
    }
    assert.doesNotMatch(text(),/Gold arrow/);
    assert.match(text(),/Enter Tune Sun coil/);
    assert.equal(enter(),'Tune Sun coil');
    await a.keys('\n1\n3\n\n');
    assert.match(text(),/Enter Inspect Sun coil/);
    await a.keys('m2');
    assert.match(text(),/Already tuned.*Enter Track story/);
    assert.equal(enter(),'Track story');
    await a.keys('\nm5\ns\ni\n');
    for(let n=0;n<12 && a.page(i)===BATTLE;n++){
      await a.keys('1\n',true);
      await a.tick(1700);
    }
    await a.keys('\nm');
    assert.match(text(),/1 of 8 signals.*Nell.*West Bridge.*Enter Track/);
    await a.keys('6');
    assert.match(text(),/Return to last beaten trainer.*Enter Fly/);
    await a.keys('\n');
    assert.match(text(),/Find Nell at West Bridge.*Enter Practice Pico/);
    assert.equal(other(),before,'movement changed the other console');
  }
}

async function accessibleWild() {
  const store=origin(), a=await tab(store);
  a.c.showBoth(true);
  for(const [i,p] of a.ports.entries()){
    a.c.setExpanded(i===1);
    p.canvas.focus();
    const other=a.ports[1-i].spoken.textContent;
    const text=()=>p.spoken.textContent, enter=()=>p.buttons[10]['aria-description'];
    const strike=async()=>{
      await a.keys('1\n');
      assert.match(text(),/Resolving move/);
      assert.doesNotMatch(text(),/Selected|damage|will KO/);
      await a.tick(1100);
    };
    await a.keys('\n1\ndd');
    await a.tick(250);
    assert.equal(a.page(i),WILD);
    assert.match(text(),/Selected 1, Strike\. 4 damage\..*Catch at 6 HP or less/);
    await a.keys('3');
    assert.match(text(),/Selected 3, Burst\. Burst needs 2 charges/);
    assert.doesNotMatch(text(),/damage/);
    assert.match(enter(),/Burst needs 2 charges/);
    await strike();
    await strike();
    assert.equal(p.buttons[51]['aria-description'],'Burst. 8 damage.');
    await a.keys('3');
    assert.match(text(),/12 HP.*Heavy hit!.*Selected 3, Burst\. 8 damage\. Burst for a sure catch next!/);
    await strike();
    await a.keys('3');
    assert.match(text(),/8 HP.*87 percent.*Selected 3, Burst\. 8 damage\. Strike instead\. Burst will KO!/);
    assert.equal(p.buttons[51]['aria-current'],'true');
    assert.match(enter(),/Burst will KO!/);
    await a.keys('1');
    assert.match(text(),/Selected 1, Strike\. 4 damage\. Strike for a sure catch next!/);
    assert.doesNotMatch(text(),/will KO/);
    assert.equal(p.buttons[51]['aria-description'],'Burst. 8 damage.');
    await strike();
    assert.match(text(),/4 HP.*100 percent\. Sure catch!.*Selected 4, Catch\. Catch \w+ now!/);
    await a.keys('1');
    assert.match(text(),/Catch instead\. This hit will KO!/);
    await a.keys('4\n');
    await a.tick(1100);
    assert.equal(a.page(i),REWARD);
    assert.match(text(),/Caught/);
    await a.keys('t1');
    assert.match(text(),/Team\. 2 of 6 caught.*Mistfin\. Level 2, lead\. 22 HP\. RAIN\. XP 0 of 11/);
    assert.equal(enter(),p.buttons[49]['aria-description']);
    await a.keys('3');
    assert.match(text(),/Kitecap\. Not caught\. GALE\. Look in Kite Ridge/);
    assert.doesNotMatch(text(),/Level|HP|XP/);
    assert.equal(enter(),'Not caught');
    assert.equal(a.ports[1-i].spoken.textContent,other);
    // Make the same save exercise the last XP threshold and a maxed partner.
    for(const slot of [i+'a',i+'b']){
      const data=record(store,slot);
      data[12]=9;
      data[18]=31;
      data[14]=10;
      store.records.set('wildband.trail'+slot,versioned(data,4));
    }
  }
  const b=await tab(store);
  b.c.showBoth(true);
  for(const p of b.ports){
    p.canvas.focus();
    await b.keys('\nt1');
    assert.match(p.spoken.textContent,/Mistfin\. Level 9, lead\. 36 HP\. RAIN\. XP 31 of 32/);
    await b.keys('3');
    assert.match(p.spoken.textContent,/Kitecap\. Level 10\. 38 HP\. GALE\. Max level/);
    assert.doesNotMatch(p.spoken.textContent,/XP|Not caught|Look in|lead/);
  }
}

async function dawnChorus() {
  const store=origin(), a=await tab(store);
  assert.equal(await a.keys('\n\n'),WORLD);
  assert.equal(record(store)[11],3,'Bramble should be the suggested starter');
  await a.keys('dd',true);
  assert.equal(await a.tick(250),WILD);
  for(let turn=0;turn<4;turn++){
    a.tap(10);
    await a.tick();
    await a.tick(1100);
  }
  assert.equal(a.page(),REWARD,'three strikes then automatic Catch focus');
  assert.equal(await a.keys('\n'),WORLD);
  a.tap(109);
  assert.equal(await a.tick(),MAP);
  a.tap(105);
  assert.equal(await a.tick(),JOURNAL);
  const entries=[
    /First friends\. 2 of 2\. Complete\..*Catch a friend in the tall grass/,
    /Signal hunt\. 0 of 8\..*Follow the gold arrow/,
    /Field guide\. 2 of 6\..*Sunchime caught.*Bramble caught.*meadow, reeds and ridge/,
    /Tinker\. 0 of 3\. Three boxes power up your team\. Track one with M and choose 2-4/,
    /Trail master\. \d+ of 10\. Train any creature to level 10/,
    /Dawn Chorus\. 0 of 9\..*Beat Dawn and play the encore.*Enter returns to the trail/
  ];
  for(const [index,entry] of entries.entries()){
    await a.keys(String(index+1));
    assert.match(a.ports[0].spoken.textContent,entry);
    assert.equal(a.ports[0].buttons[49+index]['aria-current'],'true');
  }
  assert.equal(await a.keys('kk'),WORLD);
  assert.equal(await a.keys('aas\n'),CHALLENGE);
  assert.ok(a.ports[0].buttons[116].disabled,'only two creatures in team');
  a.tap(105);
  await a.tick();
  a.tap(10);
  assert.equal(await a.tick(),BATTLE);
  for(let i=0;i<12 && a.page()===BATTLE;i++){
    await a.keys('1\n',true);
    await a.tick(1700);
  }
  assert.equal(a.page(),PRIZE);
  const last=['0a','0b'].map(slot=>record(store,slot)).sort((x,y)=>y.readUInt32LE(4)-x.readUInt32LE(4))[0];
  assert.equal(last[12]>>4,1,'story victory saved under slot lock');
  const b=await tab(store);
  assert.equal(await b.keys('\nm5\nm6\n\n'),CHALLENGE,'reloaded flag returns to Pico for practice');
  await b.keys('k');
  // Walk the safe roads from camp and solve each box with touch hints.
  const roads=['dssdddddddwwddwwwwwddwwwddwwaaaaaasaaa',
               'wwwwaaawwwwwaaaaaaaawaaaaaaasa','dssdddddddwwddwwwwwddwdddddds'];
  const rewards=['Start wild fights with 1 charge.','Find missing species first.',
                 'Start trainer duels with +1 charge.'];
  const spoken=()=>b.ports[0].spoken.textContent;
  for(const [box,road] of roads.entries()){
    await b.keys('m5\nm'+(2+box)+'\n');
    const tracking=await tab(store);
    await tracking.keys('\nm'+(2+box)+'\nk4\n');
    const other=box<2?await tab(store):null;
    if(other)await other.keys('\nm'+(3+box)+'\nk4\n');
    assert.equal(await b.keys(road+'\n'),TUNE);
    assert.equal(b.ports[0].buttons[105].disabled,false);
    for(let i=1;i<=6;i++) assert.equal(b.ports[0].buttons[48+i].disabled,i>4+box);
    if(box===0){
      assert.match(spoken(),/Selected switch 1.*Sun coil.*1 off, 2 on, 3 off, 4 off.*Enter flips/);
      await b.keys('i');
      assert.match(spoken(),/Hint selected switch 1/,'hint may keep the current selection');
      await b.keys('1\n');
      assert.match(spoken(),/Flipped switch 1.*1 on, 2 off, 3 off, 4 off/);
    }
    const writes=store.writes;
    for(let i=0;i<4+box && store.writes===writes;i++){
      b.tap(105);
      await b.tick();
      assert.ok(spoken().includes('Hint selected switch '+(b.ports[0].selected+1)));
      if(!box)assert.match(spoken(),/Hint selected switch 3/);
      b.tap(10);
      await b.tick();
    }
    assert.equal(store.writes,writes+1,'box completion checkpoint');
    for(let visit=0;visit<2;visit++){
      if(visit)assert.equal(await b.keys('\n\n'),TUNE);
      for(const k of [49,50,51,52,53,54,105])assert.equal(b.ports[0].buttons[k].disabled,true);
      for(const k of [10,107])assert.equal(b.ports[0].buttons[k].disabled,false);
      assert.match(vm.runInContext('tip.innerHTML',b.c),/tuned.*Enter or Back/);
      assert.ok(spoken().includes('All '+(4+box)+' lamps on. '+rewards[box]));
      assert.match(spoken(),/Signal box tuned.*Upgrade active.*returns to the trail/);
      assert.doesNotMatch(spoken(),/selected switch|Enter flips/i);
    }
    assert.equal(await tracking.keys('\nm'),MAP);
    assert.equal(tracking.ports[0].selected,0,'drop a target completed in another tab');
    if(other){
      assert.equal(await other.keys('\nm'),MAP);
      assert.equal(other.ports[0].selected,box+2,'preserve an unfinished target');
    }
    assert.equal(store.writes,writes+1);
    assert.equal(await b.keys('\nj4'),JOURNAL);
    assert.ok(spoken().includes('Tinker. '+(box+1)+' of 3.'));
    assert.equal(spoken().includes('Complete.'),box===2);
    assert.equal(await b.keys('\n'),WORLD);
  }
  // Load a completed journey with distinct current and best encore streaks.
  const finale=origin();
  for(const i of [0,1])for(const copy of ['a','b']){
    const data=record(store,'0'+copy);
    data[3]=i;
    data[12]=(data[12]&15)|(9<<4);
    data[14]|=(2+i)<<4;
    data[16]|=5<<4;
    data[18]|=(2+i)<<5;
    finale.records.set('wildband.trail'+i+copy,versioned(data,4));
  }
  const replay=await tab(finale);
  assert.equal(await replay.keys('\nj2'),JOURNAL);
  assert.match(replay.ports[0].spoken.textContent,/Signal hunt\. 8 of 8\. Complete/);
  await replay.keys('6');
  assert.match(replay.ports[0].spoken.textContent,/Dawn Chorus\. 9 of 9\. Complete.*Win streak 2\. Best 5\. Enter replays the ending/);
  assert.equal(await replay.keys('\n'),20);
  for(const [i,p] of replay.ports.entries()){
    if(i===1)replay.c.showBoth(true);
    p.canvas.focus();
    const text=()=>p.spoken.textContent, enter=()=>p.buttons[10]['aria-description'];
    const streak='Win streak '+(2+i)+'. Best 5.';
    await replay.keys('\nm6\n\n');
    assert.equal(replay.page(i),CHALLENGE);
    assert.match(text(),/Tower encore.*Leaving the battle ends your streak.*K now to go back safely/);
    if(!i)assert.match(vm.runInContext('tip.innerHTML',replay.c),/K backs out safely.*ends your streak/);
    assert.ok(text().includes(streak));
    await replay.keys('k\n'); // Back out of the preview and return without breaking the streak.
    assert.ok(text().includes(streak));
    await replay.keys('\nk');
    assert.match(text(),/Leave this battle\?.*Leaving ends your streak.*K to stay/);
    if(!i)assert.match(vm.runInContext('tip.innerHTML',replay.c),/Leaving ends your streak/);
    assert.ok(text().includes(streak));
    assert.equal(p.buttons[10].textContent,'Leave');
    assert.equal(enter(),streak+' Leaving ends your streak.');
    replay.tap(107,i); // Stay
    await replay.tick();
    assert.match(text(),/Turn 1/);
    assert.doesNotMatch(enter(),/streak/);
    await replay.keys('k');
    assert.ok(enter().includes(streak));
    replay.tap(10,i); // Leave
    await replay.tick();
    await replay.keys('j6');
    assert.match(text(),/Win streak 0\. Best 5/);
    // An ordinary duel must ignore the previous story match.
    await replay.keys('kkk4\n2\n\n\n2\nk');
    assert.equal(text(),'Player '+(i+1)+'. Leave this battle?');
    if(!i)assert.doesNotMatch(vm.runInContext('tip.innerHTML',replay.c),/streak/);
    assert.equal(enter(),'');
  }
}

async function inputs() {
  const store=origin(), a=await tab(store);
  assert.equal(await a.keys('\n\n',true),STARTER);
  assert.equal(store.writes,0);
  assert.equal(await a.keys('4\n',true),WORLD);
  assert.equal(record(store)[11],3,'queued number then Enter should select Bramble');
  await catchFirst(a);
  assert.equal(a.ports[0].buttons[116].textContent,'Team');
  a.tap(116);
  assert.equal(await a.tick(),PACK);

  const b=await tab(origin());
  assert.equal(await b.keys('2\n\n'),TEAM);
  assert.equal(await b.keys('4\n\n',true),TEAM,'unseen reserve');
  assert.equal(await b.keys('5\n',true),BATTLE);
  assert.equal(await b.keys('k\n',true),BATTLE,'unseen quit confirmation');
  await b.keys('k');
  await b.keys('1\n',true);
  await b.tick(1650);
  await b.keys('1\n',true);
  b.enqueue('3\n');
  await b.tick(1650);
  await b.tick();
  assert.equal(b.c.Module._wb_gated(0),0,'unexpected Strike after the animation');
  await b.keys('3\n',true);
  assert.equal(b.c.Module._wb_gated(0),1,'fresh Burst should animate');
}

async function pointerTransitions(){
  const a=await tab(origin(),192);
  const port=a.ports[0], enter=port.buttons[10];
  const {down,up}=a;
  const ignored=async()=>{
    assert.equal(port.queue.length,0,'an earlier pointer gesture crossed a transition');
    await a.tick();
    assert.equal(a.c.Module._wb_gated(0),0);
    assert.equal(enter.disabled,false);
  };
  await a.keys('2\n\n4\n5\n');
  assert.equal(a.page(),BATTLE);
  down(enter);
  await a.keys('2');
  up(enter);await ignored(); // A different move is selected.
  down(enter);await a.keys('k');
  up(enter);assert.equal(port.queue.length,0,'a click on Enter became Leave');
  await a.keys('k');
  down(enter);await a.keys('1\n');
  assert.ok(enter.disabled && port.buttons[49].disabled && port.buttons[107].disabled);
  await a.tick(1700);up(enter);await ignored();
  await a.keys('1\n');await a.tick(1555);
  down(enter);down(port.canvas);
  await a.tick(200);
  up(enter);await ignored();
  port.canvas.clientWidth=240;port.canvas.clientHeight=135;
  up(port.canvas);
  port.canvas.onclick({detail:1,pointerId:7,offsetX:30,offsetY:109});
  assert.equal(port.queue.length,0,'stale canvas tap');
  down(enter);await a.hide(true);await a.hide(false);up(enter);await ignored();
  down(enter);enter.onpointercancel({pointerId:0});up(enter);await ignored();
  // Keyboard/assistive activation does not have a pointerdown event.
  port.buttons[51].onclick({detail:0});await a.tick();
  assert.equal(port.selected,2);
  enter.onclick({detail:0});await a.tick();
  assert.equal(enter.disabled,true,'fresh activation should still resolve Burst');
}

async function playerGestures(){
  const store=origin(), a=await tab(store);
  a.c.showBoth(true);
  const [one,two]=a.ports;
  const active=()=>vm.runInContext('active',a.c);
  const enter=two.buttons[10];
  a.down(two.canvas);
  assert.equal(active(),0,'starting a scroll changed the selected save');
  two.canvas.onpointercancel({pointerId:0});
  a.up(two.canvas);
  a.down(two.canvas);
  a.c.window.scrollY=180;
  a.up(two.canvas);
  a.down(enter);
  enter.onpointermove({pointerId:0,clientX:20,clientY:100});
  a.up(enter);
  a.down(enter);a.up(enter,0,null);
  a.down(enter);a.up(enter,1);
  enter.onlostpointercapture({pointerId:0});
  a.up(enter);
  assert.equal(active(),0,'cancelled gestures selected the other player');
  assert.equal(two.queue.length,0);

  two.canvas.focus();
  assert.equal(active(),1);
  await a.keys('2\n');
  assert.equal(a.page(),HOME);
  assert.equal(a.page(1),1,'keyboard shortcuts follow focused display');
  a.tap(10);
  assert.equal(one.queue.length,1,'compatibility click duplicated the touch');
  assert.equal(await a.tick(),STARTER);
  a.tap(10);
  assert.equal(await a.tick(),WORLD);
  const up=one.buttons[130],down=one.buttons[131];
  two.canvas.focus();
  a.down(up,2);
  up.onpointermove({pointerId:2,clientX:20,clientY:70});
  await a.tick(400);a.up(up,2);
  assert.equal(one.queue.length,0);
  assert.equal(active(),1,'swiping across an arrow changed the selected save');
  assert.equal(one.hold,null);
  a.down(up,4);await a.tick(130);
  a.down(down,5);await a.tick(100);
  a.up(up,4);
  up.onlostpointercapture({pointerId:4});
  two.canvas.focus();
  for(let n=0;n<4;++n)await a.tick(150);
  assert.equal(active(),1,'a held arrow stole focus');
  a.up(down,5);
  assert.equal(one.hold,null);
  a.tap(105);await a.tick();
  assert.equal(record(store).readUInt32LE(24),5,'releasing Up stopped Down');

  a.down(up,4);await a.tick(200);
  a.down(down,5);await a.tick(200);
  two.canvas.focus();
  a.up(down,5);
  down.onlostpointercapture({pointerId:5});
  for(let n=0;n<3;++n)await a.tick(150);
  assert.equal(active(),1,'a resumed hold stole focus');
  a.up(up,4);
  assert.equal(one.queue.length,0,'lifting a resumed hold added a tap');
  a.tap(105);await a.tick();
  assert.equal(record(store,'0b').readUInt32LE(24),10,'releasing Down stopped Up');

  // Up did not get its first step before Down took priority.
  a.down(up,4);a.down(down,5);await a.tick(400);
  two.canvas.focus();
  a.up(down,5);await a.tick(150);await a.tick();
  assert.equal(active(),1);
  a.up(up,4);
  a.tap(105);await a.tick();
  assert.equal(record(store).readUInt32LE(24),12,'a delayed hold should resume one step at a time');

  // A canceled contact cannot resume, even if it was in the background.
  a.down(up,4);a.down(down,5);a.down(up,6);
  up.onpointercancel({pointerId:6});
  assert.equal(one.hold.key,131);
  up.onpointermove({pointerId:4,clientX:20,clientY:70});
  down.onlostpointercapture({pointerId:5});
  assert.equal(one.hold,null);
  a.up(up,4);a.up(down,5);a.up(up,6);
  assert.equal(one.queue.length,0);

  for(const reset of [
    ()=>a.c.window.blur(),
    ()=>{a.c.showBoth(false);a.c.showBoth(true)},
    async()=>{await a.hide(true);await a.hide(false)},
    async()=>{a.c.window.scrollY+=50;await a.tick(150)},
    async()=>{assert.equal(await a.keys('m'),MAP);assert.equal(await a.keys('k'),WORLD)}
  ]){
    a.down(up,4);a.down(down,5);
    await reset();
    a.up(down,5);
    assert.equal(one.hold,null,'an obsolete hold resumed');
    a.up(up,4);
    assert.equal(one.queue.length,0);
  }
  a.down(up,4);a.down(down,5);
  a.up(down,5);a.up(up,4);
  assert.deepEqual([...one.queue],[131],'overlapping quick taps replayed an older direction');
}

async function refreshTitle(){
  const store=origin(), a=await tab(store), empty=await tab(store);
  await a.keys('\n4\n');
  const old=await tab(store);
  await catchFirst(a);await a.keys('\nk4\n');
  const durable=new Map(store.records), writes=store.writes;
  const fresh=await tab(store);
  await fresh.keys('\nk');
  for(const b of [old,empty]){
    assert.equal(await b.keys('\n'),WORLD);
    assert.equal(await b.keys('k'),11);
    assert.deepEqual(b.ports[0].image.data,fresh.ports[0].image.data,
      'Continue from an idle title must reflect the saved team and steps');
    await b.keys('kd');await b.tick(300);
    assert.equal(b.page(),WORLD,'stale tab replayed first catch');
  }
  assert.deepEqual(store.records,durable);
  assert.equal(store.writes,writes);
  const snapshot=await tab(store);
  store.records.delete('wildband.trail0a');
  assert.equal(await snapshot.keys('\np'),WARNING,'the in-memory catch should still be restorable');
  await snapshot.keys('\n');
  assert.equal(record(store,'0a')[13],1);
  const backup=origin(), first=await tab(backup);
  await first.keys('\n4\n');
  for(const k of ['0a','0b']){
    backup.records.set('wildband.journey'+k,versioned(record(backup,k),3));
    backup.records.set('wildband.trail'+k,'damaged');
  }
  const fallback=await tab(backup);
  await fallback.keys('\n');
  const header=fallback.status();
  await fallback.hide(true);await fallback.hide(false);
  assert.equal(backup.writes,2,'viewing older saves must not import them');
  await fallback.keys('p');
  assert.notDeepEqual(fallback.status(),header,'older-save badge should clear after import');
  assert.equal(backup.writes,4);
  for(const k of ['0a','0b'])assert.equal(record(backup,k)[2],4);
}

async function accessibleDuel() {
  for(const host of [0,1]){
    const guest=1-host, a=await tab(origin());
    a.c.showBoth(true);
    a.c.setExpanded(host===1);
    const spoken=i=>a.ports[i].spoken.textContent;
    const wait=async frames=>{for(let n=0;n<frames;n++)await a.tick()};
    const enterLobby=async i=>{
      a.ports[i].canvas.focus();
      await a.keys(i===host?'3\n4\n5\n':'4\n1\n6\n');
      assert.equal(a.page(i),LOBBY);
    };
    await enterLobby(0);
    assert.match(spoken(0),host===0?/Host battle.*On air.*Join battle/:/Join battle.*Listening.*Host battle/);
    assert.doesNotMatch(spoken(0),/Code/);
    await enterLobby(1);
    await wait(30);
    const code=spoken(host).match(/Host battle\. Code (\d(?: \d){5})\./);
    assert.ok(code);
    assert.ok(spoken(guest).includes('Join battle. Code '+code[1]));
    for(const i of [0,1])assert.match(spoken(i),/Compare.*Enter only if the codes match.*Back to cancel/);
    a.tap(10,1);await wait(10);
    assert.match(spoken(1),/You confirmed.*Waiting for confirmation.*Back to cancel/);
    assert.ok(spoken(1).includes(code[1]));
    assert.match(spoken(0),/Enter only if the codes match/);
    a.tap(10,0);await wait(2);
    // P2 is still in the waiting phase when P1's confirmation arrives.
    for(const i of [0,1])assert.match(spoken(i),/Both confirmed.*Syncing battle/);
    await wait(30);
    assert.match(spoken(host),/Strike\. 5 damage\. Adds 1 charge/);
    assert.match(spoken(guest),/Strike\. 4 damage\. Adds 1 charge/);
    assert.match(a.ports[host].buttons[52]['aria-description'],/Switch to Puddle/);
    assert.match(a.ports[guest].buttons[52]['aria-description'],/Switch to Whistle/);
    // Play the reported knockout, then swap roles and relay until the turn limit.
    const moves=host===0?['111113213','114111111']:['4'.repeat(12),'4'.repeat(12)];
    for(let turn=0;turn<moves[0].length;turn++){
      for(const i of [0,1]){
        assert.equal(a.page(i),BATTLE);
        assert.doesNotMatch(spoken(i),/Code |Foe:/);
        a.tap(moves[i===host?0:1].charCodeAt(turn),i);
      }
      await a.tick();
      a.tap(10,0);a.tap(10,1);await wait(78);
    }
    const [left,right,reason]=host===0?[12,0,'Turn 9. Knockout']:[40,40,'Turn 12. HP decision'];
    for(const i of [host,guest]){
      assert.equal(a.page(i),RESULT);
      const outcome=host===1?'Draw':i===host?'Victory':'Defeat';
      assert.ok(spoken(i).includes(outcome+'. Host '+left+' HP'+(i===host?' (you)':'')+
        '. Guest '+right+' HP'+(i===guest?' (you)':'')+'. '+reason+'. Compare scores'),spoken(i));
    }
  }
}

async function suspendedDuel(hidden) {
  const a=await tab(origin(),192);
  a.c.showBoth(true);
  const both=page=>assert.deepEqual([a.page(),a.page(1)],[page,page]);
  const wait=async frames=>{for(let n=0;n<frames;n++)await a.tick()};
  const pair=async(left,right=left)=>{
    // A pair of simultaneous touches can produce releases without clicks.
    const keys=[a.ports[0].buttons[left.charCodeAt(0)],a.ports[1].buttons[right.charCodeAt(0)]];
    for(const i of [0,1])a.down(keys[i],i);
    for(const i of (hidden?[0,1]:[1,0]))a.up(keys[i],i);
    await a.tick();
  };
  await pair('3','4');await pair('\n');
  await pair('2','3');await pair('\n');
  await pair('6','5');await pair('\n');
  await wait(30);await pair('\n');await wait(32);
  both(BATTLE);
  const enter=a.ports[0].buttons[10];
  a.tap(10,0);await wait(5);
  assert.ok(enter.disabled && a.ports[0].buttons[52].disabled,'move locked');
  assert.ok(!a.ports[0].buttons[107].disabled && !a.ports[0].buttons[105].disabled);
  a.down(enter,2);
  a.tap(10,1);await wait(78);
  assert.equal(enter.disabled,false);
  a.up(enter,2);await a.tick();
  assert.equal(enter.disabled,false,'a pointer held during move lock committed on the next turn');
  for(let round=2;round<=9;round++){
    await pair('1');await pair('\n');await wait(78);
  }
  // Suspend with the last receipt still in flight. Applying the elapsed
  // wall time to either board used to split the result and error screens.
  await pair('1');
  a.tap(10,1);await wait(6);
  a.tap(10,0);await wait(6);
  if(hidden){await a.hide(true);await a.hide(false)}
  await a.tick(21000);
  await wait(65);
  both(RESULT);

  // Idle in the rematch lobby longer than its timeout, dropping stale Back.
  await pair('\n');
  both(LOBBY);
  a.tap(107,0);
  if(hidden){
    await a.hide(true);
    await a.tick(61000);
    await a.hide(false);
  }
  await a.tick(61000);
  await wait(30);
  both(LOBBY);
  await pair('\n');await wait(32);
  both(BATTLE);
}

async function competingTabs() {
  const store=origin(), a=await tab(store), empty=await tab(store);
  await empty.keys('\n5');
  await a.keys('\n4\n');
  const starter=new Map(store.records);
  await empty.keys('\n');
  assert.deepEqual(store.records,starter,'another starter replaced the first');
  const b=await tab(store), clean=await tab(store);
  await b.keys('\n');
  await clean.keys('\n');
  await catchFirst(a);
  assert.deepEqual([...record(store,'0a').subarray(12,18)],[0,1,0,2,0,0]);
  const caught=new Map(store.records);
  await b.keys('a');
  await b.hide(true);
  assert.deepEqual(store.records,caught,'hide overwrote the catch');
  await b.hide(false);
  await b.keys('a');
  b.c.window.pagehide();
  await settle();
  assert.deepEqual(store.records,caught,'pagehide overwrote the backup');
  b.c.window.pageshow();
  await b.keys('p');
  assert.deepEqual(store.records,caught,'manual save overwrote the catch');
  assert.equal(await clean.keys('k4\n'),WARNING,'clean stale Save & exit reported success');
  assert.deepEqual(store.records,caught);
  assert.equal(await a.keys('i'),PACK);
  await a.keys('kp');
  assert.deepEqual(store.records,caught);
  assert.equal(store.writes,3);
  const resumed=await tab(store,3);
  await resumed.keys('\nd');
  assert.equal(await resumed.tick(300),WORLD,'lost post-catch protection');
}

async function lifecycle() {
  const store=origin(), a=await tab(store);
  await a.keys('\n4\nd');
  const normal=a.status();
  store.busy.add('wildband.journey0');
  await a.hide(true);
  await a.hide(false);
  await a.tick();
  assert.ok(!normal.equals(a.status()),'skipped save needs a warning after restore');
  assert.equal(store.writes,2);
  assert.ok(a.c.Module._wb_dirty(0));
  assert.equal(a.c.Module._wb_save(0),0,'unguarded checkpoint');
  a.c.showBoth(true);
  for(const key of [10,54,10]){a.tap(key,1);await a.tick()}
  assert.equal(a.page(1),WORLD);
  assert.equal(record(store,'1a')[11],5);
  assert.equal(record(store)[11],3);
  store.busy.clear();
  a.control.delay=true;
  await a.hide(true);
  await a.hide(false);
  a.control.release();
  await settle();
  assert.equal(store.writes,4,'late lifecycle callback wrote after restore');
  a.control.delay=false;
  await a.hide(true);
  await a.hide(false);
  await a.tick();
  assert.ok(normal.equals(a.status()),'successful save must clear the warning');
  assert.equal(record(store,'0a').readUInt32LE(24),1);
  const resumed=await tab(store);
  await resumed.keys('\nd');
  assert.equal(await resumed.tick(300),WILD,'lost first encounter on reload');

  const offline=await tab(store,1,false);
  await offline.keys('\nap');
  const blocked=await tab(store);
  blocked.control.reject=true;
  await blocked.keys('\nap');
  assert.equal(store.writes,5,'Web Locks unavailable or denied');
}

async function manualSave() {
  for(const command of ['p','k3\n','k4\n']){
    const store=origin(), a=await tab(store);
    await a.keys('\n4\n');
    store.records.clear();
    assert.equal(await a.keys(command),WARNING,'missing save needs confirmation');
    assert.equal(store.records.size,0);
    // Save & exit offers unsaved exit or a return to the menu to restore.
    if(command==='k4\n')assert.equal(await a.keys('k3\n'),WARNING);
    await a.keys('\n');
    assert.equal(record(store)[11],3);
  }
  for(const fault of ['unreadable','unwritable']){
    const store=origin(), a=await tab(store);
    await a.keys('\n4\na');
    a.control[fault]=true;
    assert.equal(await a.keys('k4\n'),WARNING,'failed Save & exit returned to title');
    assert.equal(store.writes,2);
    assert.ok(a.c.Module._wb_dirty(0));
    a.control[fault]=false;
    assert.equal(await a.keys('k\n'),HOME);
    assert.equal(store.writes,3);
  }
  const store=origin(), a=await tab(store);
  await a.keys('\n4\na');
  a.control.unwritable=true;
  assert.equal(await a.keys('k4\n'),WARNING);
  assert.equal(await a.keys('\n'),HOME);
  a.control.unwritable=false;
  a.c.window.pagehide();
  await settle();
  assert.equal(store.writes,2,'pagehide saved after leaving unsaved');
  a.c.window.pageshow();
  assert.equal(await a.keys('\np'),WORLD);
  assert.equal(store.writes,3,'Continue should re-enable saves');
}

async function confirmationControls() {
  const store=origin(), a=await tab(store);
  const text=()=>vm.runInContext('tip.innerHTML',a.c);
  const buttons=a.ports[0].buttons;
  await a.keys('\n\ndd');
  assert.equal(await a.tick(250),WILD);
  for(let n=0;n<3;n++){
    await a.keys('1\n');
    await a.tick(1100);
  }
  for(let n=0;n<2;n++){
    assert.equal(buttons[107].textContent,'Run');
    a.tap(107);await a.tick();
    assert.equal(buttons[107].textContent,'Stay');
    assert.equal(buttons[10].textContent,'Flee');
    assert.match(text(),/Enter flees/);
    for(const k of [49,50,51,52,105,116])assert.ok(buttons[k].disabled);
    if(!n){a.tap(107);await a.tick()}
  }
  a.tap(10);assert.equal(await a.tick(),WORLD);
  assert.equal(record(store,'0a')[13],0,'flee did not catch Sunchime');
  assert.equal(buttons[10].textContent,'Enter');
  const b=await tab(origin());
  await b.keys('2\n\n4\n5\n');
  assert.equal(b.page(),BATTLE);
  assert.equal(await b.keys('i'),BATTLE);
  assert.equal(b.ports[0].buttons[10].textContent,'Return');
  b.tap(10);await b.tick();
  assert.equal(b.ports[0].buttons[10].textContent,'Enter');
  await b.keys('k');
  assert.equal(b.ports[0].buttons[10].textContent,'Leave');
  assert.equal(b.ports[0].buttons[107].textContent,'Stay');
  b.tap(107);await b.tick();
  assert.equal(b.ports[0].buttons[49].disabled,false);
  await b.keys('k\n');
  assert.equal(b.page(),HOME);
}

async function repeatFocus(){
  for(const key of ['ArrowLeft','a']){
    const store=origin(), a=await tab(store);
    a.c.showBoth(true);
    for(const i of [1,0])for(let n=0;n<2;n++){a.tap(10,i);await a.tick()}
    const event=repeat=>a.c.document.keydown({key,repeat,preventDefault(){},target:{matches:()=>false}});
    event(false);await a.tick(175);
    event(true);await a.tick(175);
    a.ports[1].canvas.focus();
    for(let n=0;n<3;n++){event(true);await a.tick(175)}
    a.ports[0].canvas.focus();
    event(true);await a.tick(175);
    a.c.document.keyup({key});
    for(const i of [0,1]){a.tap(105,i);await a.tick()}
    assert.equal(record(store,'0a').readUInt32LE(24),2,'repeats must stop on focus switch');
    assert.equal(record(store,'1a').readUInt32LE(24),0,'cross-player repeat');
    event(false);await a.tick(175);
    event(true);await a.tick(175);
    a.c.window.blur();
    event(true);await a.tick(175);
    a.c.document.keyup({key});
    a.tap(105,1);await a.tick();
    assert.equal(record(store,'1a').readUInt32LE(24),2,'fresh holds work until window blur');
  }
}

async function recoveryTabs(){
  for(const damaged of [false,true]){
    const store=origin(), a=await tab(store);
    await a.keys('\n\n');
    await catchFirst(a);
    await a.keys('\n');
    const key='wildband.trail0a';
    if(damaged)store.records.set(key,'broken');
    else store.records.delete(key);
    assert.equal(await a.keys('p'),WARNING);
    const b=await tab(store);
    assert.equal(await b.keys('\n'),WORLD);
    const writes=store.writes;
    assert.equal(b.c.Module._wb_dirty(0),0);
    await b.hide(true);
    b.c.window.pagehide();await settle();
    assert.equal(store.writes,writes,'passive Continue replaced a pending recovery');
    assert.equal(await a.keys('\n'),WORLD);
    assert.equal(record(store,'0a')[13],1);
    const saved=new Map(store.records);
    await b.hide(false);await b.keys('ap');
    assert.deepEqual(store.records,saved,'stale tab overwrote recovered catch');
  }
  const store=origin(), a=await tab(store);
  a.control.failedKey='wildband.trail0b';
  await a.keys('\n\n');
  assert.equal(store.records.size,1);
  assert.equal(a.c.Module._wb_dirty(0),0);
  assert.equal(await a.keys('k4\n'),WARNING);
  assert.equal(await a.keys('\n'),HOME);
  const b=await tab(store);
  assert.equal(await b.keys('\n'),WORLD);
  assert.equal(b.c.Module._wb_dirty(0),0);
  await b.keys('p');
  assert.equal(record(store,'0b')[11],3);
}

async function tips() {
  const store=origin(), a=await tab(store);
  const text=()=>vm.runInContext('tip.innerHTML',a.c);
  const spoken=()=>a.ports[0].spoken.textContent;
  for(const key of '1234'){
    assert.equal(await a.keys(key),HOME);
    assert.ok(spoken().includes('Selected '+key+', '));
    assert.match(text(),/1 then Enter for the story/);
  }
  assert.equal(await a.keys('2\nk'),HOME);
  assert.match(text(),/1 then Enter for the story/);
  assert.equal(await a.keys('1\n'),STARTER);
  assert.match(spoken(),/4, Bramble/);
  for(const key of '123456'){
    assert.equal(await a.keys(key),STARTER);
    if(key==='2')assert.match(spoken(),/2, Sunchime/);
    assert.match(text(),/4 then Enter for Bramble/);
  }
  assert.equal(await a.keys('5\n'),WORLD);
  assert.equal(record(store)[11],4);
  const start=spoken();
  await a.keys('a');
  assert.notEqual(spoken(),start);
  assert.match(spoken(),/Ember Meadow.*Column.*row/);
  await a.keys('m4');
  assert.match(spoken(),/4, Gale cell/);
}

async function accessibleChoices(){
  const a=await tab(origin());
  a.c.showBoth(true);
  for(const [i,p] of a.ports.entries()){
    a.c.setExpanded(i===1);
    p.canvas.focus();
    const other=a.ports[1-i].spoken.textContent;
    const text=()=>p.spoken.textContent;
    const choice=async(keys,expected)=>{
      await a.keys(keys);
      const button=p.buttons[49+p.selected]['aria-description'];
      assert.match(button,expected);
      assert.ok(text().endsWith('Selected '+(p.selected+1)+', '+button),text());
      assert.equal(p.buttons[10]['aria-description'],button);
    };
    await choice('\n1',/Mistfin.*Rain boosts its Burst/);
    await choice('2',/Sunchime.*Sun boosts its Burst/);
    await choice('3',/Kitecap.*Gales boost its Burst/);
    await choice('4',/Bramble.*hardest Strike/);
    await choice('5',/Puddle.*Guard charges Burst/);
    await choice('6',/Whistle.*best Burst in gales/);
    await choice('k2\n',/Rookie.*Likes to strike.*Watch for Burst/);
    await choice('2',/Ranger.*Adapts to your available moves/);
    await choice('3',/Ace.*Plans ahead for the next forecast/);
    await choice('1\n1',/Mistfin.*Burst 12 in Rain/);
    assert.match(text(),/Choose lead\. Rookie/);
    await choice('\n2',/Sunchime.*Burst 12 in Sun/);
    assert.match(text(),/Choose reserve\. Lead Mistfin/);
    await a.keys('1');
    assert.match(text(),/Mistfin\. Already leading\. Pick another/);
    assert.doesNotMatch(text(),/Burst/);
    await choice('k5',/Puddle.*RAIN.*Strike 3.*Guard/);
    await choice('\n4',/Bramble.*SUN.*Strike 5/);
    await choice('\n',/Strike\. 3 damage\. Adds 1 charge/);
    assert.equal(p.buttons[51]['aria-description'],'Burst. Need 2 charges');
    await choice('2',/Guard\. Blocks up to 6 damage\. Adds 1 charge/);
    await a.keys('\n');
    assert.match(text(),/Resolving moves/);
    assert.equal(p.buttons[50]['aria-description'],'');
    assert.equal(p.buttons[10]['aria-description'],'');
    await a.tick(1700);
    await a.keys('2');
    assert.match(text(),/1 charge.*Guard on cooldown/);
    assert.doesNotMatch(text(),/Blocks|Adds/);
    await a.keys('1\n');
    await a.tick(1700);
    assert.match(text(),/Strike\. 3 damage\. Full charge\. Burst ready/);
    await choice('2',/Guard\. Blocks up to 6 damage\.$/);
    await choice('3',i===0?/Burst\. 12 damage\. Uses 2 charges/:/Burst\. 8 damage\. Uses 2 charges/);
    assert.match(text(),i===0?/RAIN for 2 turns/:/SUN for 2 turns/);
    await choice('4',/Relay\. Switch to Bramble before hits/);
    await a.keys('\n');
    await a.tick(1700);
    assert.match(text(),/Strike\. 5 damage\./);
    await choice('4',/Relay\. Switch to Puddle before hits/);
    assert.equal(a.ports[1-i].spoken.textContent,other);
  }
}

async function accessibleDetails(){
  for(const expanded of [false,true]){
    const a=await tab(origin()), {buttons,spoken,canvas}=a.ports[0];
    a.c.setExpanded(expanded);
    assert.equal(canvas['aria-describedby'],spoken.id);
    assert.equal(spoken.role,'status');
    const pages=['WASD or arrows walk','Catch always works','Equal HP means a draw',
                 'Burst uses two charges','Compare both six-digit codes'];
    for(let i=0;i<pages.length;i++){
      await a.keys(i?'\n':'i');
      assert.ok(spoken.textContent.includes((i+1)+'/5'));
      assert.ok(spoken.textContent.includes(pages[i]));
    }
    assert.match(spoken.textContent,/Enter done/);
    assert.equal(await a.keys('\n2\n\n\n1'),TEAM);
    assert.match(spoken.textContent,/Already leading/);
    assert.equal(await a.keys('2\n3'),BATTLE);
    assert.doesNotMatch(spoken.textContent,/Foe:/,'CPU moves are private');
    assert.match(spoken.textContent,/Burst\. Need 2 charges/);
    assert.match(buttons[51]['aria-description'],/Need 2 charges/);
    assert.equal(buttons[10]['aria-description'],'Need 2 charges');
    await a.keys('\ni');
    assert.match(spoken.textContent,/Your team.*Mistfin, 20 HP.*Strike 4.*Burst.*Reserve Sunchime.*Rival team.*Reserve/);
    assert.equal(buttons[10]['aria-description'],'');
    await a.keys('k2\n');
    await a.tick(1700);
    await a.keys('2');
    assert.match(spoken.textContent,/Guard on cooldown/);
    assert.equal(await a.keys('k\n1\n\nm6\n'),MAP);
    assert.match(spoken.textContent,/Fly to flag\. Win your first duel to unlock/);
    await a.keys('kdd');
    assert.equal(await a.tick(250),WILD);
    await a.keys('3');
    assert.match(spoken.textContent,/Burst needs 2 charges/);
    for(const move of '1114'){
      await a.keys(move+'\n');
      await a.tick(1100);
    }
    assert.equal(await a.keys('\naas\n'),CHALLENGE);
    assert.equal(buttons[105]['aria-pressed'],'false');
    assert.match(spoken.textContent,/Pico\. Assist off/);
    buttons[105].onclick({detail:0});
    await a.tick();
    assert.equal(buttons[105]['aria-pressed'],'true');
    assert.match(spoken.textContent,/Assist on.*14 HP/);
    assert.equal(await a.keys('\n'),BATTLE);
    assert.equal(buttons[105]['aria-pressed'],undefined);
    assert.match(spoken.textContent,/Foe: Strike/);
    assert.match(spoken.textContent,/Strike\. 5 damage\. Full charge\. Burst ready/);
    await a.keys('i');
    assert.doesNotMatch(spoken.textContent,/Foe:/);
    assert.match(spoken.textContent,/Rival team.*Puddle, 14 HP.*Whistle, 14 HP/);
    await a.keys('k1\n');
    assert.doesNotMatch(spoken.textContent,/Foe:/,'no forecast during animation');
  }
}

function versioned(record, version) {
  const data=Buffer.from(record);
  data[2]=version;
  let sum=0xffffffff;
  for(const byte of data.subarray(0,28)){
    sum^=byte;
    for(let n=0;n<8;n++)sum=(sum>>>1)^((sum&1)?0xedb88320:0);
  }
  data.writeUInt32LE(~sum>>>0,28);
  return data.toString('hex');
}

async function upgrade() {
  const example=origin(), first=await tab(example);
  await first.keys('\n4\n');
  assert.equal(example.writes,2);
  for(const key of ['0a','0b']){
    const store=origin();
    const legacy='wildband.journey'+key;
    const before=versioned(record(example),3);
    store.records.set(legacy,before);
    const a=await tab(store);
    assert.equal(await a.keys('\np'),WORLD);
    assert.equal(store.records.get(legacy),before);
    for(const slot of ['0a','0b'])assert.equal(record(store,slot)[2],4);
    await a.keys('dp');
    const latest='wildband.trail'+key;
    store.records.delete(latest);
    const b=await tab(store);
    assert.equal(await b.keys('\n'),WORLD);
    assert.equal(b.c.Module._wb_dirty(0),0,'recovery alone must not queue an autosave');
    await b.keys('p');
    assert.equal(record(store,key)[2],4);
    assert.equal(store.records.get(legacy),before);
    // An intact newer record is never a repair target, even with an old tab.
    store.records.set(latest,versioned(record(store,key),5));
    const snapshot=new Map(store.records);
    await b.keys('ap');
    const c=await tab(store);
    assert.equal(await c.keys('\n'),WARNING);
    assert.equal(await c.keys('\n'),HOME);
    assert.equal(await c.keys('\nk'),HOME);
    assert.deepEqual(store.records,snapshot);
  }
}

module.exports={tab,origin,record,versioned};
if(require.main===module)(async()=>{
  await pointerTransitions();
  await playerGestures();
  await refreshTitle();
  await confirmationControls();
  await repeatFocus();
  await recoveryTabs();
  await tips();
  await accessibleDetails();
  await accessibleChoices();
  await upgrade();
  await inputs();
  await trailDirections();
  await accessibleWild();
  await dawnChorus();
  await accessibleDuel();
  await suspendedDuel(true);
  await suspendedDuel(false);
  await competingTabs();
  await lifecycle();
  await manualSave();
  console.log('Offline browser tests passed: first catch, Pico, map, puzzles, touch, suspended duels, saves, competing tabs and recovery.');
})().catch(error=>{console.error(error);process.exitCode=1});
