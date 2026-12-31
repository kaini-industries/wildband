// A .wildband file is a single 32-byte checkpoint. The game validates and
// decodes it, then writes a new revision for the selected local player.
(()=>{
  const actions=document.querySelector('#webActions');
  if(!actions)return;
  const recordSize=32, TITLE=0, TRAIL=9;
  const buffer=()=>new Uint8Array(Module.HEAPU16.buffer,Module._wb_transfer(),recordSize);
  function button(label,click){
    const b=document.createElement('button');
    b.type='button';b.textContent=label;
    b.onclick=e=>{if(e?.detail)b.blur();click()};
    actions.append(b);
  }
  function idle(i){
    return ready && active===i && !document.hidden && !paused &&
      !ports[i].pending && !ports[i].queue.length;
  }
  button('Export save',()=>{
    const i=active;
    if(!idle(i) || ![TITLE,TRAIL].includes(Module._wb_page(i)))
      return alert('Return to the trail or title screen to export your adventure.');
    if(!Module._wb_export(i))
      return alert('No compatible adventure to export for Player '+(i+1)+'.');
    const link=document.createElement('a');
    const file=new Blob([buffer().slice()],{type:'application/octet-stream'});
    link.download='Wildband-P'+(i+1)+'-'+new Date().toISOString().slice(0,19).replaceAll(':','-')+'.wildband';
    link.href=URL.createObjectURL(file);
    document.body.append(link);
    link.click();
    link.remove();
    setTimeout(()=>URL.revokeObjectURL(link.href),60000);
  });

  const picker=document.createElement('input');
  picker.type='file';picker.hidden=true;
  // Do not restrict the picker to a custom extension. Some mobile browsers
  // would disable every file. Validate size, format, CRC and contents instead.
  actions.append(picker);
  function atTitle(i){
    return idle(i) && Module._wb_page(i)===TITLE && !Module._wb_dirty(i);
  }
  const returnToTitle='Save and exit to the title screen for the selected player before importing.';
  button('Import save',()=>{
    const i=active;
    if(ready && Module._wb_page(i)===TITLE && Module._wb_dirty(i))
      return alert('You have unsaved progress. Choose Continue and save before importing.');
    if(!atTitle(i))return alert(returnToTitle);
    picker.value='';
    picker.onchange=()=>importFile(i,picker.files[0]);
    picker.click();
  });

  // These values match wb::WriteSave in save.h.
  const SAVED=0,DAMAGED=2,CONFLICT=3,OFFLINE=7,NEWER=9,PARTIAL=10;
  const invalid='Choose a valid .wildband file exported by this version of Wildband.';
  async function importFile(i,file){
    if(!file)return;
    if(file.size!==recordSize)return alert(invalid);
    let bytes;
    try{bytes=new Uint8Array(await file.arrayBuffer())}
    catch{return alert('Could not read this file. Try selecting it again.')}
    if(bytes.length!==recordSize)return alert(invalid);
    if(!atTitle(i))return alert(returnToTitle);
    buffer().set(bytes);
    const check=Module._wb_import(i,0);
    if(check===DAMAGED)return alert(invalid);
    if(check===OFFLINE)return alert('Import needs browser storage and Web Locks. Try opening Wildband over HTTPS.');
    if(check===NEWER)return alert('This player has a newer save format. Open it in a newer version of Wildband before importing.');
    if(check!==SAVED)return alert('Resolve the save warning before importing. If only one copy survived, choose Continue, press P on the trail, then save and exit.');
    const player='Player '+(i+1);
    const steps=new DataView(bytes.buffer).getUint32(24,true);
    if(!confirm('Import this adventure for '+player+'?\n'+steps+' '+(steps===1?'step':'steps')+
      ' · '+(bytes[12]>>4)+' of 9 trainers defeated\n\nThis replaces the current adventure for '+player+
      '. Export a backup first if you want to keep it.'))return;
    if(!atTitle(i))return alert(returnToTitle);

    let result;
    await withSlot(i,lock=>{
      if(!lock || !atTitle(i))return;
      // Never trust a shared buffer across a file read or lock request.
      buffer().set(bytes);
      result=Module._wb_import(i,1);
    });
    if(result===SAVED)return alert(player+' save imported. Choose Continue to play.');
    if(result===PARTIAL)return alert('Imported one copy. Choose Continue, then press P to finish saving.');
    if(result===CONFLICT)return alert('The save changed in another tab. Choose Continue, check your team, then save and exit before retrying.');
    if(result===undefined)return alert('Save busy. Stay at the title screen and try again.');
    alert('Import could not be verified. Check the current save and any other Wildband tabs before retrying.');
  }
})();
