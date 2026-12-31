// A .wildband file is a single 32-byte checkpoint. The game validates and
// decodes it, then writes a new revision for the selected local player.
var updateTransferPlayer=(()=>{
  const actions=document.querySelector('#webActions');
  if(!actions)return;
  const recordSize=32, TITLE=0, TRAIL=9, MENU=11, SAVE_WARNING=14;
  const buffer=()=>new Uint8Array(Module.HEAPU16.buffer,Module._wb_transfer(),recordSize);
  let owner=active,press=null;
  function button(label,click){
    const b=document.createElement('button');
    b.type='button';b.textContent=label;b.disabled=true;
    // Keep the press with its original player. A later synthesized click
    // can target a relabeled button and may even have a different ID.
    b.onpointerdown=e=>{
      if(b.disabled || e.button!==0)return;
      b.setPointerCapture(e.pointerId);
      press={button:b,id:e.pointerId};
    };
    function release(e){
      if(press?.button!==b || press.id!==e.pointerId)return false;
      press=null;
      return true;
    }
    b.onpointercancel=b.onlostpointercapture=release;
    b.onpointerup=e=>{
      if(!release(e) || b.disabled || document.elementFromPoint(e.clientX,e.clientY)!==b)return;
      b.blur();
      return click();
    };
    // Preserve keyboard and assistive activation.
    b.onclick=e=>{if(e?.detail)b.blur();else if(!b.disabled)return click()};
    actions.append(b);
    return b;
  }
  function idle(i){
    return ready && active===i && !document.hidden && !paused &&
      !ports[i].pending && !ports[i].queue.length;
  }
  function summary(bytes){
    const steps=new DataView(bytes.buffer,bytes.byteOffset).getUint32(24,true);
    return steps+' '+(steps===1?'step':'steps')+' · '+(bytes[12]>>4)+' of 9 trainers defeated';
  }
  // Game::Export in game.h.
  const FALLBACK=2,UNAVAILABLE=3,FUTURE=4;
  const exportButton=button('Export save',()=>{
    const i=active;
    if(!idle(i) || ![TITLE,TRAIL,MENU,SAVE_WARNING].includes(Module._wb_page(i)))
      return alert('Return to the trail or title screen to export your adventure.');
    const result=Module._wb_export(i);
    ports[i].refreshStatus=true;
    if(result===UNAVAILABLE)return alert('Could not read browser storage. Try Export save again.');
    if(result===FUTURE)return alert('This player needs a newer version of Wildband to export.');
    if(!result)
      return alert('No compatible adventure to export for Player '+(i+1)+'.');
    const bytes=buffer().slice();
    if(result===FALLBACK && !confirm('Could not verify the latest save for Player '+(i+1)+
      '. The copy in memory may be older.\n'+summary(bytes)+
      '\n\nOK exports this copy. To retry, cancel and choose Export save again.'))return;
    const link=document.createElement('a');
    const file=new Blob([bytes],{type:'application/octet-stream'});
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
    return idle(i) && Module._wb_page(i)===TITLE && Module._wb_pending_save(i)===SAVED;
  }
  const returnToTitle='Save and exit to the title screen for the selected player before importing.';
  const importButton=button('Import save',()=>{
    const i=active;
    if(!idle(i) || Module._wb_page(i)!==TITLE)return alert(returnToTitle);
    const pending=Module._wb_pending_save(i);
    if(pending===CONFLICT)return resolveConflict(i);
    if(pending===NEWER)return alert('Player '+(i+1)+' has a newer save format. Choose Export save to keep this adventure, then open the shared save in a newer version of Wildband.');
    if(pending===OFFLINE)return alert('Storage is unavailable for this adventure. Export save first. Open Wildband in a new tab with storage enabled, then import your backup.');
    if(pending!==SAVED)return alert('You have unsaved progress. Export save first to keep it. Choose Continue to retry saving.');
    picker.value='';
    picker.onchange=()=>importFile(i,picker.files[0]);
    picker.click();
  });

  // These values match wb::WriteSave in save.h.
  const SAVED=0,MISSING=1,DAMAGED=2,CONFLICT=3,WRITE_ERROR=5,OFFLINE=7,BACKUP_ONLY=8,NEWER=9,PARTIAL=10;
  async function resolveConflict(i){
    const player='Player '+(i+1);
    if(!confirm(player+' has unsaved progress. The save changed in another tab.\n\n'+
      'Cancel and choose Export save first to keep this adventure.\n\n'+
      'OK discards this copy and reloads the shared save for '+player+'. No file will be imported.'))return;
    let loaded=false;
    await withSlot(i,lock=>{
      if(lock && idle(i) && Module._wb_page(i)===TITLE && Module._wb_pending_save(i)===CONFLICT)
        loaded=Module._wb_reload_save(i);
    });
    alert(loaded?'Shared save loaded. Choose Continue to play, or Import save to restore your preferred backup.':
      'Could not reload the shared save. Your adventure is still in memory. Export it before retrying.');
    ports[i].refreshStatus=true;
  }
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
    if(check===WRITE_ERROR)return alert(invalid);
    if(check===OFFLINE)return alert('Import needs browser storage and Web Locks. Try opening Wildband over HTTPS.');
    if(check===NEWER)return alert('This player has a newer save format. Open it in a newer version of Wildband before importing.');
    const restore=check===DAMAGED;
    if(!restore && check!==SAVED)return alert('Resolve the save warning before importing. If only one copy survived, choose Continue, press P on the trail, then save and exit.');
    const player='Player '+(i+1);
    const question=restore?'Neither save copy for '+player+' is usable. Replace the damaged save with this backup?\n'+
      summary(bytes)+'\n\nThis permanently replaces both copies.':
      'Import this adventure for '+player+'?\n'+summary(bytes)+'\n\nThis replaces the current adventure for '+
      player+'. Export a backup first if you want to keep it.';
    if(!confirm(question))return;
    if(!atTitle(i))return alert(returnToTitle);

    let result;
    await withSlot(i,lock=>{
      if(!lock || !atTitle(i))return;
      // Never trust a shared buffer across a file read or lock request.
      buffer().set(bytes);
      result=Module._wb_import(i,restore?2:1);
      ports[i].refreshStatus=true;
    });
    if(result===SAVED)return alert(player+' save imported. Choose Continue to play.');
    if(result===PARTIAL)return alert('Imported one copy. Choose Continue, then press P to finish saving.');
    if(result===CONFLICT)return alert('The save changed in another tab. Nothing was imported. Review the shared save and export it before retrying.');
    if(result===NEWER)return alert('This player has a newer save format. Nothing was imported.');
    if(result===MISSING || result===BACKUP_ONLY){
      const reason=result===MISSING?'Save records for '+player+' are missing':player+' has only the previous backup';
      return alert(reason+'. Nothing was imported. Choose Export save to back up the adventure in this tab. Choose Continue, press P on the trail and confirm the restore. Save and exit, then choose Import save again.');
    }
    if(result===DAMAGED)return alert('The save became damaged. Export any progress in memory, then reload and import your backup.');
    if(result===undefined)return alert('Save busy. Stay at the title screen and try again.');
    alert('Import could not be verified. Check the current save and any other Wildband tabs before retrying.');
  }
  function label(i){
    if(owner!==i)press=null;
    owner=i;
    for(const [b,action] of [[exportButton,'Export save'],[importButton,'Import save']]){
      b.disabled=ports[i].page===undefined;
      b.textContent=action+' · P'+(i+1);
      b.setAttribute('aria-label',action+' · Player '+(i+1));
    }
  }
  label(active);
  return label;
})();
