// Installed by site.cjs only in hosted multiplayer builds. The server keeps
// both seats and their accepted choices while the game's frame clock sleeps.
online = (() => {
  const endpoint = document.querySelector('meta[name="wildband-socket"]').content;
  const $ = id => document.getElementById(id);
  const menu = $('duel'), open = $('online'), bar = $('room'), status = $('roomStatus');
  const create = $('createRoom'), join = $('joinRoom'), code = $('joinCode');
  const copy = $('copyInvite'), link = $('inviteLink');
  const HOME = 0, TEAM = 2, LOBBY = 4, RESULT = 6;
  const storageKey = 'wildband.room.v1';
  const clean = s => s.toUpperCase().replace(/[\s-]/g, '');
  const valid = s => /^[A-HJ-NP-Z2-9]{8}$/.test(s);
  const format = s => s.slice(0,4) + ' ' + s.slice(4);
  let room, ws, pending, retry, timeout, deadline = 0, attempts = 0;
  let syncing = false, started = false, copied;
  toggle.before(open);

  // Clear old presses before changing modes or accepting a restored turn.
  function resetKeys() {
    cancelInput(ports[0]);
    heldDirections.clear();
  }
  function saveSeat(seat) {
    try {
      if (seat) sessionStorage.setItem(storageKey, JSON.stringify(seat));
      else sessionStorage.removeItem(storageKey);
    } catch {} // Storage is optional. Live sockets can still reconnect.
  }
  function dialog(message = '') {
    resetKeys();
    create.disabled = join.disabled = code.disabled = false;
    $('duelStatus').textContent = message;
    if (!menu.open) menu.showModal();
  }
  function invite() {
    if (!location.hash.startsWith('#room=') || room || syncing || !ready ||
        ports[0].page !== HOME || dual) return;
    const id = clean(new URLSearchParams(location.hash.slice(1)).get('room') || '');
    code.value = valid(id) ? format(id) : '';
    dialog(valid(id) ? 'You’re invited. Choose Join room to play.' : 'This invitation has an invalid room code.');
    (valid(id) ? join : code).focus();
  }
  function clearInvite() {
    if (location.hash.startsWith('#room=')) history.replaceState(null, '', location.pathname + location.search);
  }
  function update() {
    open.hidden = !ready || dual || !!room || ports[0].page !== HOME;
    if (!started && !open.hidden) {
      started = true;
      if (location.hash.startsWith('#room=')) return invite();
      // A new tab can inherit sessionStorage. Only reclaim a seat on reload.
      if (performance.getEntriesByType('navigation')[0]?.type === 'reload') {
        let saved;
        try { saved = JSON.parse(sessionStorage.getItem(storageKey)); } catch {}
        if (saved && valid(saved.code) && typeof saved.token === 'string') {
          dialog();
          connect({type:'resume', code:saved.code, token:saved.token});
        }
      }
    }
    if (!room) return;
    const {side, connected, ready:teams, locked, state, rematch} = room, other = 1-side;
    const joined = room.full;
    copy.hidden = joined;
    if (joined) link.hidden = true;
    status.classList.toggle('warn', syncing || (joined && !connected[other]));
    status.textContent = syncing ? 'Connection lost. Reconnecting…' :
      !joined ? 'Share the code or invite link with one friend.' :
      !connected[other] ? 'Your rival disconnected. Waiting for them to return…' :
      pending ? 'Sending your choice…' :
      !state ? teams[other] ? 'Your rival is ready. Choose your team.' :
        teams[side] ? 'Your team is ready. Your rival is choosing.' : 'Rival connected. Choose your teams.' :
      ports[0].waiting === ANIMATING ? 'Playing turn ' + (state[0]-1) + '…' :
      state[2] ? rematch[side] ? 'Rematch requested. Waiting for your rival.' :
        rematch[other] ? 'Your rival wants a rematch. Press Enter to accept.' : 'Duel complete. Both players can request a rematch.' :
      locked[side] ? 'Move locked. Waiting for your rival.' :
      locked[other] ? 'Your rival has locked a move. Choose yours.' : 'Choose a move. Both choices stay hidden until locked.';
  }
  function help() {
    const p = ports[0];
    if (p.overlay === QUIT) return 'Leave this duel? Enter closes the room for both players. K keeps playing.';
    if (p.overlay === ROSTER) return 'Press I or Return to resume the duel.';
    if (p.page === TEAM) return 'Choose a lead and a different reserve with 1–6. Press Enter after each choice.';
    if (p.page === LOBBY) return 'The battle starts when both teams are ready. Idle rooms close after 10 minutes.';
    if (p.page === RESULT) return 'Enter requests another duel with the same teams and new weather. K leaves the room.';
    return 'Your team is on the left. Use 1–4 to highlight a move and Enter to lock it. Press I to check both teams.';
  }
  function disconnect() {
    clearTimeout(timeout);
    clearTimeout(retry);
    const old = ws;
    ws = null;
    old?.close();
  }
  function end(message = '') {
    disconnect();
    clearTimeout(copied);
    resetKeys();
    if (room) {
      const result = room.state?.[2];
      if (message && result) {
        const outcome = result === 3 ? 'Draw.' : result === room.side+1 ? 'You won.' : 'Your rival won.';
        message = outcome + ' ' + message;
      }
      Module._wb_online_end();
    }
    room = pending = null;
    attempts = deadline = 0;
    syncing = units.inert = toggle.hidden = false;
    bar.hidden = link.hidden = true;
    copy.textContent = 'Copy invite link';
    main.classList.remove('in-room');
    saveSeat(null);
    update();
    hint();
    if (message) dialog(message);
    else {
      code.value = '';
      clearInvite();
      menu.close();
    }
  }
  function send(msg) {
    if (ws?.readyState === WebSocket.OPEN) ws.send(JSON.stringify(msg));
  }
  function leave() {
    // Let the function finish closing the shared room before the last
    // connection goes away. The player can return to local play immediately.
    if (ws?.readyState === WebSocket.OPEN) {
      send({type:'leave'});
      const closing = ws;
      ws = null;
      const fallback = setTimeout(() => closing.close(), 5000);
      closing.onclose = () => clearTimeout(fallback);
    }
    end();
  }
  function poll() {
    const event = Module._wb_online_event();
    if (!event) return;
    if (event === 4) return leave();
    const v = Module._wb_online_value(), match = room.match;
    if (event === 1) pending = {type:'team',match,team:[v & 7,v >> 3]};
    if (event === 2) pending = {type:'move',match,turn:room.state[0],move:v};
    if (event === 3) pending = {type:'rematch',match};
    send(pending);
  }
  function apply(data) {
    clearTimeout(timeout);
    const resume = syncing && room;
    if (!room) {
      resetKeys();
      if (!Module._wb_online_begin(data.side)) return end('Return to the title to start an online duel.');
      saveSeat({code:data.code,token:data.token});
      clearInvite();
      menu.close();
      open.hidden = toggle.hidden = true;
      main.classList.add('in-room');
      $('roomCode').textContent = format(data.code);
      link.value = location.origin + location.pathname + '#room=' + data.code;
      bar.hidden = false;
      ports[0].canvas.focus({preventScroll:true});
    }
    room = data;
    syncing = units.inert = false;
    attempts = deadline = 0;
    const {state, team, moves, side, match, locked, rematch} = room;
    $('roomLabel').textContent = (side ? 'Guest' : 'Host') + ' · ' + (state ? 'Duel ' + match : 'Room');
    // Only retry an unacknowledged command for this exact match and turn.
    if (pending && (pending.match !== match ||
        (pending.type === 'team' && team) ||
        (pending.type === 'move' && (pending.turn !== state?.[0] || locked[side])) ||
        (pending.type === 'rematch' && rematch[side]))) pending = null;
    if (state) {
      new Uint8Array(Module.HEAPU16.buffer, Module._wb_online_data(), 17).set(state);
      const lock = !!pending || (state[2] ? rematch[side] : locked[side]);
      if (!Module._wb_online_sync(match, moves?.[0] ?? -1, moves?.[1] ?? -1, +lock))
        return end('Battle rules disagree. Reload the game and try again.');
    } else if (team && !Module._wb_online_ready(...team)) {
      return end('Unable to restore this team. Create a new room.');
    }
    if (resume && pending) send(pending);
    update();
  }
  function lost() {
    disconnect();
    if (!room) return end('Could not reach the room server. Check your connection and try again.');
    if (!deadline) deadline = Date.now() + 90000;
    if (Date.now() >= deadline) return end('Could not reconnect in time. Start a new room.');
    syncing = units.inert = true;
    resetKeys();
    update();
    retry = setTimeout(reconnect, Math.min(500 * 2**attempts++, 5000));
  }
  function reconnect() {
    if (room && syncing) connect({type:'resume',code:room.code,token:room.token});
  }
  function connect(hello) {
    disconnect();
    syncing = true;
    if (!room) {
      create.disabled = join.disabled = code.disabled = true;
      $('duelStatus').textContent = hello.type === 'resume' ? 'Rejoining your room…' : 'Connecting…';
    }
    const url = endpoint.startsWith('wss://') ? endpoint :
      (location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host + (endpoint || '/online');
    let socket;
    try { socket = ws = new WebSocket(url); }
    catch { return end('This browser cannot connect to online rooms.'); }
    timeout = setTimeout(lost, 9000);
    socket.onopen = () => { if (socket === ws) send({...hello, version:1}); };
    socket.onclose = () => { if (socket === ws) lost(); };
    socket.onmessage = event => {
      if (socket !== ws) return;
      try {
        const data = JSON.parse(event.data);
        if (data.type === 'room') return apply(data);
        if (data.type === 'error') {
          if (data.fatal) return end(data.message);
          pending = null;
          tip.textContent = data.message;
          return;
        }
      } catch {}
      end('Unexpected room response. Reload the game and try again.');
    };
  }

  open.onclick = () => { dialog(); create.focus(); };
  $('duelClose').onclick = () => end();
  menu.oncancel = e => { e.preventDefault(); end(); };
  create.onclick = () => connect({type:'create'});
  $('joinForm').onsubmit = e => {
    e.preventDefault();
    const id = clean(code.value);
    if (!valid(id)) {
      dialog('Enter the eight letters and numbers from your friend’s room.');
      code.select();
    } else connect({type:'join',code:id});
  };
  $('leaveRoom').onclick = () => {
    if (!room.state || room.state[2] || confirm('Leave the duel and close the room for both players?')) leave();
  };
  copy.onclick = async () => {
    const id = room.code;
    try {
      await navigator.clipboard.writeText(link.value);
      if (room?.code !== id || room.full) return;
      copy.textContent = 'Link copied!';
      clearTimeout(copied);
      copied = setTimeout(() => copy.textContent = 'Copy invite link', 2000);
    } catch {
      if (room?.code !== id || room.full) return;
      link.hidden = false;
      link.select();
      status.textContent = 'Copy this invitation link or share the room code.';
    }
    copy.blur();
  };
  window.addEventListener('hashchange', invite);
  window.addEventListener('online', reconnect);
  window.addEventListener('pageshow', e => { if (e.persisted) reconnect(); });
  return {get active(){ return !!room; }, get blocked(){ return syncing || menu.open; }, poll, update, hint:help};
})();
online.update();
