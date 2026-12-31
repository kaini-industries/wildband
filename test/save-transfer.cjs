// Exercise the shipped buttons, WebAssembly decoder and locked writer together.
const assert=require('node:assert/strict');
const {tab,origin,record,versioned}=require('./browser.cjs');

async function open(store=origin(),support=true,beforeFrame){
  const controls={},ui={accept:true};
  const game=await tab(store,1,support,c=>{
    const create=c.document.createElement, query=c.document.querySelector;
    const actions=query();
    actions.append=b=>{controls[b.textContent || b.type]=b};
    c.document.querySelector=s=>s==='#webActions'?actions:query(s);
    c.document.body=create();
    c.document.createElement=tag=>({...create(tag),click(){if(tag==='input')ui.picked=true},remove(){}});
    if(beforeFrame)c.requestAnimationFrame=()=>{
      c.requestAnimationFrame=()=>{};
      beforeFrame(c,controls);
    };
    c.Blob=Blob;
    c.URL=class extends URL {static createObjectURL(blob){ui.download=blob;return 'blob:test'}};
    c.alert=msg=>{ui.notice=msg};
    c.confirm=msg=>{ui.question=msg;return ui.accept};
  });
  async function save(expected=true){
    ui.download=ui.question=null;
    controls['Export save'].onclick();
    if(!expected)return assert.equal(ui.download,null,'cancelled export produced a file');
    assert.ok(ui.download,ui.notice);
    return Buffer.from(await ui.download.arrayBuffer());
  }
  async function load(bytes){
    ui.notice=ui.question=null;
    controls.file.onchange=null;
    await controls['Import save'].onclick();
    if(controls.file.onchange){
      controls.file.files=[new Blob([bytes])];
      await controls.file.onchange();
    }
    assert.deepEqual(store.lockErrors,[]);
    return ui.notice;
  }
  return {...game,save,load,store,ui,controls};
}

async function transferControls(file){
  const actions=['Export save','Import save'];
  let checked=false;
  const game=await open(origin(),true,(c,controls)=>{
    // The runtime is loaded, but no playable frame has arrived yet.
    c.showBoth(true);
    for(const i of [0,1,0]){
      c.focusBoard(i);
      for(const name of actions)assert.equal(controls[name].disabled,true);
    }
    checked=true;
  });
  assert.ok(checked);
  const {controls,ui,c,down,up}=game;
  for(const name of actions)assert.equal(controls[name].disabled,false);
  for(const i of [0,1]){
    c.focusBoard(i);
    assert.match(await game.load(file),/save imported/);
  }
  for(const name of actions){
    const button=controls[name];
    ui.download=null;ui.picked=false;
    const release=id=>{
      up(button,id);
      button.onclick({detail:1,pointerId:1}); // May differ from the touch ID.
    };
    for(const id of [1,7]){
      c.focusBoard(0);
      down(button,id);
      c.focusBoard(1);
      if(id===7)c.focusBoard(0); // Returning to the first player must not revive it.
      release(id);
      down(button,id);
      button.onpointercancel({pointerId:id});
      release(id);
      assert.equal(ui.download,null);
      assert.equal(ui.picked,false);
    }
    c.focusBoard(1);
    for(const keyboard of [false,true]){
      ui.download=null;ui.picked=false;
      if(keyboard)button.onclick({detail:0});
      else{down(button,7);release(7)}
      if(name==='Export save')assert.equal(Buffer.from(await ui.download.arrayBuffer())[3],1);
      else assert.equal(ui.picked,true);
    }
  }
}

async function conflictingAdventures(){
  const other=await open();
  await other.keys('\n2\n');
  const replacement=await other.save();
  for(const edited of [false,true]){
    const a=await open();
    await a.keys('\n4\naap');
    const b=await open(a.store);
    assert.match(await b.load(replacement),/save imported/);
    if(edited)await a.keys('a');
    const local=await a.save();
    assert.equal(local[11],3);
    assert.equal(local.readUInt32LE(24),edited?3:2);
    const shared=new Map(a.store.records);
    assert.equal(await a.keys('k4\n'),14);
    assert.match(a.ports[0].spoken.textContent,/Exit unsaved.*Save changed.*Enter Leave unsaved.*K Retry menu/);
    assert.deepEqual(await a.save(),local,'conflict warning must allow Export');
    assert.equal(await a.keys('k'),11);
    assert.match(a.ports[0].spoken.textContent,/Trail menu.*Save changed.*Export first.*Save and exit/);
    assert.deepEqual(await a.save(),local,'retry menu must allow Export');
    assert.equal(await a.keys('4\n\n'),0,'Leave unsaved');
    assert.match(a.ports[0].spoken.textContent,/Unsaved game in memory.*Continue/);
    await a.keys('2');
    assert.match(a.ports[0].spoken.textContent,/Unsaved game in memory.*CPU duel/);
    await a.keys('1');
    assert.deepEqual(await a.save(),local,'title must keep the adventure that failed to save');
    assert.equal(await a.keys('\n'),9);
    assert.deepEqual(await a.save(),local,'Continue must match Export');
    assert.equal(await a.keys('k4\n\n'),0);
    a.ui.accept=false;
    await a.load(replacement);
    assert.match(a.ui.question,/another tab[\s\S]*Export save first[\s\S]*reloads the shared save/);
    assert.deepEqual(await a.save(),local,'cancelled reload lost the old adventure');
    a.ui.accept=true;
    a.control.unreadable=true;
    assert.match(await a.load(local),/still in memory/);
    assert.deepEqual(await a.save(),local,'failed reload lost the old adventure');
    a.control.unreadable=false;
    assert.match(await a.load(local),/Shared save loaded/);
    await a.tick();
    assert.doesNotMatch(a.ports[0].spoken.textContent,/Unsaved|Save changed/);
    assert.deepEqual(await a.save(),replacement);
    assert.deepEqual(a.store.records,shared,'conflict resolution wrote without an import');
    assert.match(await a.load(local),/save imported/);
    assert.deepEqual(await b.save(),local,'explicit restore did not persist');
  }
}

async function autosaveFeedback(){
  for(const failure of ['catch','lead','write']){
    const a=await open();
    const spoken=()=>a.ports[0].spoken.textContent;
    const compete=async()=>{
      const b=await open(a.store);
      await b.keys('\nap'); // continue, walk left and save the competing branch
    };
    const checkWarning=()=>{
      const message=spoken();
      const cause=failure==='write'?'Write failed':'Save changed';
      assert.equal(message.split(cause).length,2,message);
      assert.match(message,/Export/);
      assert.doesNotMatch(message,/Progress saved/);
    };
    await a.keys('\n\ndd');
    assert.equal(await a.tick(250),12);
    if(failure==='catch')await compete();
    if(failure==='write')a.control.unwritable=true;
    for(const move of '1114'){
      await a.keys(move+'\n');
      await a.tick(1100);
    }
    assert.equal(a.page(),13);
    assert.match(spoken(),/Caught Sunchime.*XP/);
    if(failure==='lead')assert.doesNotMatch(spoken(),/Save changed/);
    else checkWarning();
    await a.keys('t2');
    if(failure==='lead')await compete();
    const shared=new Map(a.store.records);
    await a.keys('\n');
    assert.match(spoken(),/Column .*row .*Lead ready for the trail/);
    checkWarning();
    for(let i=0;i<3;i++)await a.tick(950);
    assert.doesNotMatch(spoken(),/Lead ready/);
    checkWarning();
    for(const key of 'akkp'){
      await a.keys(key);
      checkWarning();
      if(a.page()===11)assert.match(spoken(),/Trail menu.*Selected 1, Resume/);
    }
    assert.deepEqual(a.store.records,shared);
    const local=await a.save();
    assert.equal(local[11],1);
    assert.equal(local.readUInt32LE(24),3);
    if(failure==='write'){
      a.control.unwritable=false;
      await a.keys('k3\n');
      assert.match(spoken(),/Progress saved/);
      assert.doesNotMatch(spoken(),/Write failed|Export/);
      assert.deepEqual(await (await open(a.store)).save(),local);
    }
  }
}

async function lifecycleFeedback(){
  const a=await open();
  a.c.showBoth(true);a.c.focusBoard(1);
  const spoken=()=>a.ports[1].spoken.textContent;
  const resume=async()=>{
    await a.hide(true);await a.hide(false);await a.tick();
    assert.doesNotMatch(a.ports[0].spoken.textContent,/failed|skipped|One copy|Export/);
  };
  a.control.failedKey='wildband.trail1b';
  await a.keys('\n\n');
  assert.match(spoken(),/One copy saved.*P to retry/);
  await a.keys('ak');
  assert.match(spoken(),/One copy left.*Changes pending/);
  assert.doesNotMatch(spoken(),/Progress saved|One copy saved/);
  a.control.failedKey=null;
  await resume();
  assert.doesNotMatch(spoken(),/One copy|Changes pending/);
  await a.keys('ka');
  a.store.busy.add('wildband.journey1');
  await resume();
  assert.match(spoken(),/Save skipped.*Export/);
  a.store.busy.clear();
  // Acknowledged writes can still fail their read-back verification.
  const storage=a.c.localStorage, write=storage.setItem;
  const writes=a.store.writes;
  storage.setItem=(k,v)=>{write(k,v);a.control.unreadable=true};
  await resume();
  assert.equal(a.store.writes,writes+1);
  assert.match(spoken(),/Read failed.*unverified.*Export/);
  assert.doesNotMatch(spoken(),/Progress saved|One copy saved/);
  storage.setItem=write;
  a.control.unreadable=false;
  await resume();
  assert.doesNotMatch(spoken(),/skipped|failed|unverified|Export/);
  assert.equal(a.c.Module._wb_dirty(1),0);
}

async function readFailures(file,advanced){
  const old=await open();
  await old.load(file);
  const other=await open(old.store);
  await other.load(advanced);
  old.control.unreadable=true;
  old.ui.accept=false;
  await old.save(false);
  assert.match(old.ui.question,/Player 1[\s\S]*1 step · 0 of 9 trainers[\s\S]*retry/);
  old.control.unreadable=false;
  assert.deepEqual(await old.save(),advanced,'retry should use the newer save');
  old.control.unreadable=true;
  old.ui.accept=true;
  assert.deepEqual(await old.save(),file,'the memory copy must remain exportable');
  assert.match(old.ui.question,/copy in memory may be older/);
}

async function savePrompts(file,other){
  for(const i of [0,1]){
    const slot='wildband.trail'+i;
    for(const [issue,message,action] of [
      ['offline',/Storage offline.*last this session/i,'Play unsaved'],
      ['damaged',/Damaged save.*starter replaces/i,'Choose starter'],
      ['newer',/Newer save.*unchanged/i,'Back to title']
    ]){
      const store=origin();
      const fixture=Buffer.from(file);
      fixture[3]=i;
      if(issue!=='offline')
        for(const suffix of ['a','b'])store.records.set(slot+suffix,issue==='newer'?versioned(fixture,5):'broken');
      const g=await open(store);
      if(i){g.c.showBoth(true);g.c.focusBoard(i)}
      g.control.unreadable=issue==='offline';
      await g.keys('\n');
      assert.equal(g.page(i),14);
      const p=g.ports[i];
      assert.match(p.spoken.textContent,message);
      assert.doesNotMatch(p.spoken.textContent,/Progress saved/i);
      assert.equal(p.buttons[10]['aria-description'],action);
      assert.match(p.buttons[107]['aria-description'],/Back/);
      await g.keys('k');
      assert.equal(p.buttons[10]['aria-description'],'');
      assert.equal(store.writes,0);
    }
    const g=await open();
    if(i){g.c.showBoth(true);g.c.focusBoard(i)}
    await g.keys('\n4\naapk4\n');
    const local=await g.save(),writes=g.store.writes;
    for(const suffix of ['a','b'])g.store.records.delete(slot+suffix);
    for(let attempt=0;attempt<2;attempt++){
      assert.match(await g.load(other),new RegExp('Player '+(i+1)+'.*missing.*Export save.*Continue.*press P.*restore.*exit.*Import save','i'));
      assert.equal(g.store.writes,writes);
    }
    assert.deepEqual(await g.save(),local);
    await g.keys('\np');
    const p=g.ports[i];
    assert.equal(g.page(i),14);
    assert.match(p.spoken.textContent,/Restore save.*missing.*Enter Restore.*K Cancel/i);
    await g.keys('k');
    assert.equal(g.store.writes,writes);
    await g.keys('p\nk4\n');
    assert.equal(g.page(i),0);
    assert.deepEqual(await g.save(),local);
    assert.match(await g.load(other),/save imported/);
    assert.deepEqual((await g.save()).subarray(8,28),other.subarray(8,28));
  }
}

async function newerDuringPlay(){
  for(const i of [0,1]){
    const game=await open();
    if(i){game.c.showBoth(true);game.c.focusBoard(i)}
    await game.keys('\n4\na');
    const trip=await game.save();
    assert.equal(trip[3],i);
    assert.equal(trip.readUInt32LE(24),1);
    // A different version saves to this slot while the player is walking.
    game.store.records.set('wildband.trail'+i+'b',versioned(trip,5));
    const protectedSlots=new Map(game.store.records), writes=game.store.writes;
    await game.keys('k4\n');
    assert.equal(game.page(i),14);
    await game.keys('\n');
    assert.equal(game.page(i),0);
    const message=await game.load(trip);
    assert.match(message,new RegExp('Player '+(i+1)+'.*newer save format.*Export save.*newer version'));
    assert.doesNotMatch(message,/Continue|retry/i);
    assert.equal(game.controls.file.onchange,null,'incompatible save opened the picker');
    assert.deepEqual(await game.save(),trip,'local adventure must still be exportable');
    assert.equal(game.store.writes,writes);
    assert.deepEqual(game.store.records,protectedSlots);
  }
}

async function damagedDestination(file,advanced){
  const store=origin();
  for(const key of ['wildband.trail0a','wildband.trail0b'])store.records.set(key,'broken');
  const a=await open(store), b=await open(store);
  a.ui.accept=false;
  await a.load(file);
  assert.match(a.ui.question,/Neither save copy for Player 1[\s\S]*replaces both copies/);
  assert.equal(store.writes,0);
  a.ui.accept=true;
  a.control.delay=true;
  const pending=a.load(file);
  await new Promise(resolve=>setImmediate(resolve));
  assert.match(await b.load(advanced),/save imported/);
  assert.equal(store.writes,2);
  a.control.release();
  assert.match(await pending,/changed in another tab/);
  assert.deepEqual(await a.save(),advanced);
  assert.equal(store.writes,2,'stale restore replaced another tab’s repair');
  store.records.set('wildband.trail0a','broken');
  store.records.set('wildband.trail0b','broken');
  const c=await open(store);
  store.records.set('wildband.trail0b',versioned(file,5));
  assert.match(await c.load(file),/newer save format/);
  assert.equal(store.writes,2,'restore overwrote a future version');
}

(async()=>{
  const source=await open();
  await source.keys('\n4\na');
  assert.equal(source.c.Module._wb_dirty(0),1);
  const file=await source.save();
  assert.equal(file.length,32);
  assert.equal(file.readUInt32LE(24),1,'export includes unsaved steps');
  assert.equal(source.store.writes,2,'export changed the local save');
  assert.match(await source.load(file),/title screen/);
  await transferControls(file);

  const target=await open(),oldTab=await open(target.store);
  const idleTitle=await open(target.store);
  const corrupt=Buffer.from(file);corrupt[8]^=1;
  const badLead=Buffer.from(file);badLead[11]=99;
  for(const bad of [file.subarray(1),Buffer.alloc(33),corrupt,
      Buffer.from(versioned(badLead,4),'hex'),Buffer.from(versioned(file,5),'hex')]){
    assert.match(await target.load(bad),/valid .wildband/);
    assert.equal(target.ui.question,null);
    assert.equal(target.store.writes,0);
  }
  target.ui.accept=false;
  assert.equal(await target.load(file),null);
  assert.equal(target.store.writes,0);
  target.ui.accept=true;
  target.store.busy.add('wildband.journey0');
  assert.match(await target.load(file),/busy/);
  target.store.busy.clear();
  assert.equal(target.store.writes,0);
  assert.match(await target.load(file),/Player 1 save imported/);
  assert.equal(target.store.writes,2);
  assert.deepEqual(await target.save(),file);
  assert.equal(await target.keys('\n'),9,'Continue reads the import without reloading');
  assert.deepEqual(await (await open(target.store)).save(),file);

  await source.keys('a');
  const advanced=await source.save();
  const titleItems=game=>Buffer.from(game.ports[0].image.data.subarray(73*240*4,119*240*4));
  const emptyTitle=titleItems(oldTab);
  assert.match(await oldTab.load(advanced),/changed in another tab/);
  assert.equal(target.store.writes,2,'stale title replaced a newer save');
  const fresh=await open(target.store);
  await oldTab.tick();
  assert.notDeepEqual(titleItems(oldTab),emptyTitle,'conflict left New story visible');
  assert.deepEqual(titleItems(oldTab),titleItems(fresh),'stale title must now show Continue');
  assert.deepEqual(await idleTitle.save(),file);
  await idleTitle.tick();
  assert.deepEqual(titleItems(idleTitle),titleItems(fresh),'exporting the new save must show Continue');
  // Verify the shared adventure was already loaded before Continue.
  oldTab.control.unreadable=true;
  assert.equal(await oldTab.keys('\n'),9);
  assert.deepEqual(await oldTab.save(),file);
  oldTab.control.unreadable=false;
  await oldTab.keys('k4\n');
  fresh.ui.accept=false;
  await fresh.load(advanced);
  assert.equal(target.store.writes,2);
  fresh.ui.accept=true;
  assert.match(await fresh.load(advanced),/save imported/);
  assert.equal(target.store.writes,3,'overwrite should retain one previous checkpoint');
  assert.deepEqual(await oldTab.save(),advanced,'clean titles export the newest checkpoint');

  fresh.c.showBoth(true);fresh.c.focusBoard(1);
  for(const action of ['Import save','Export save'])assert.match(fresh.controls[action].textContent,/P2$/);
  assert.match(await fresh.load(file),/Player 2 save imported/);
  assert.equal(record(target.store,'1b')[3],1);
  assert.deepEqual(record(target.store,'1b').subarray(8,28),file.subarray(8,28));
  fresh.c.focusBoard(0);
  for(const action of ['Import save','Export save'])assert.match(fresh.controls[action].textContent,/P1$/);
  assert.deepEqual(await fresh.save(),advanced,'Player 2 changed Player 1');

  const interrupted=await open();
  interrupted.control.failedKey='wildband.trail0b';
  assert.match(await interrupted.load(file),/one copy/);
  await interrupted.tick();
  assert.match(interrupted.ports[0].spoken.textContent,/One copy saved.*Continue.*P/);
  assert.deepEqual(await interrupted.save(),file);
  assert.match(await interrupted.load(advanced),/save warning.*press P/);
  assert.deepEqual(await interrupted.save(),file,'import changed the only surviving checkpoint');

  const newer=origin();
  newer.records.set('wildband.trail0a',versioned(file,5));
  assert.match(await (await open(newer)).load(file),/newer save format/);
  assert.equal(newer.writes,0,'an import overwrote a future save');

  const switched=await open();
  switched.control.delay=true;
  const pending=switched.load(file);
  await new Promise(resolve=>setImmediate(resolve));
  switched.c.showBoth(true);switched.c.focusBoard(1);
  switched.control.release();
  assert.match(await pending,/busy/);
  assert.equal(switched.store.writes,0,'the selected player changed during import');

  const offline=await open(origin(),false);
  assert.match(await offline.load(file),/Web Locks/);
  assert.equal(offline.store.writes,0);
  await offline.keys('\n\n\na');
  assert.match(offline.ports[0].spoken.textContent,/Storage offline.*Export save/);
  assert.deepEqual(await offline.save(),file,'export works without durable storage');
  await offline.keys('k4\n\n');
  assert.equal(offline.page(),0);
  assert.match(await offline.load(file),/Export save first.*new tab/,'unsaved title should reject import');
  const blocked=await open();
  blocked.control.unreadable=true;
  assert.equal(await blocked.keys('\n'),14);
  blocked.control.unreadable=false;
  await blocked.keys('\n\nak4\n\n');
  assert.match(await blocked.load(file),/Export save first.*new tab/);
  assert.deepEqual(await blocked.save(),file);
  assert.equal(blocked.store.writes,0);
  await savePrompts(file,advanced);
  await autosaveFeedback();
  await lifecycleFeedback();
  await conflictingAdventures();
  await newerDuringPlay();
  await readFailures(file,advanced);
  await damagedDestination(file,advanced);
  console.log('Save transfer passed: both slots, conflict recovery, newer formats, damaged saves, failed reads, locks and offline play.');
})().catch(error=>{console.error(error);process.exitCode=1});
