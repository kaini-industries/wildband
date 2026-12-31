// Exercise the shipped buttons, WebAssembly decoder and locked writer together.
const assert=require('node:assert/strict');
const {tab,origin,record,versioned}=require('./browser.cjs');

async function open(store=origin(),support=true){
  const controls={},ui={accept:true};
  const game=await tab(store,1,support,c=>{
    const create=c.document.createElement, query=c.document.querySelector;
    const actions=query();
    actions.append=b=>{controls[b.textContent || b.type]=b};
    c.document.querySelector=s=>s==='#webActions'?actions:query(s);
    c.document.body=create();
    c.document.createElement=tag=>({...create(tag),click(){},remove(){}});
    c.Blob=Blob;
    c.URL=class extends URL {static createObjectURL(blob){ui.download=blob;return 'blob:test'}};
    c.alert=msg=>{ui.notice=msg};
    c.confirm=msg=>{ui.question=msg;return ui.accept};
  });
  async function save(){
    ui.download=null;
    controls['Export save'].onclick();
    assert.ok(ui.download,ui.notice);
    return Buffer.from(await ui.download.arrayBuffer());
  }
  async function load(bytes){
    ui.notice=ui.question=null;
    controls.file.onchange=null;
    controls['Import save'].onclick();
    if(controls.file.onchange){
      controls.file.files=[new Blob([bytes])];
      await controls.file.onchange();
    }
    assert.deepEqual(store.lockErrors,[]);
    return ui.notice;
  }
  return {...game,save,load,store,ui};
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

  const target=await open(),oldTab=await open(target.store);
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
  assert.match(await oldTab.load(advanced),/changed in another tab/);
  assert.equal(target.store.writes,2,'stale title replaced a newer save');
  const fresh=await open(target.store);
  fresh.ui.accept=false;
  await fresh.load(advanced);
  assert.equal(target.store.writes,2);
  fresh.ui.accept=true;
  assert.match(await fresh.load(advanced),/save imported/);
  assert.equal(target.store.writes,3,'overwrite should retain one previous checkpoint');
  assert.deepEqual(await oldTab.save(),advanced,'clean titles export the newest checkpoint');

  fresh.c.showBoth(true);fresh.c.focusBoard(1);
  assert.match(await fresh.load(file),/Player 2 save imported/);
  assert.equal(record(target.store,'1b')[3],1);
  assert.deepEqual(record(target.store,'1b').subarray(8,28),file.subarray(8,28));
  fresh.c.focusBoard(0);
  assert.deepEqual(await fresh.save(),advanced,'Player 2 changed Player 1');

  const interrupted=await open();
  interrupted.control.failedKey='wildband.trail0b';
  assert.match(await interrupted.load(file),/one copy/);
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
  assert.deepEqual(await offline.save(),file,'export works without durable storage');
  await offline.keys('k4\n\n');
  assert.equal(offline.page(),0);
  assert.match(await offline.load(file),/unsaved progress/,'unsaved title should reject import');
  console.log('Save transfer passed: round trips, both slots, corruption, stale tabs, lock failure and offline play.');
})().catch(error=>{console.error(error);process.exitCode=1});
