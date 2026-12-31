// Only the hosted edition loads this file. Storage or installation may be
// disabled by the browser, but neither is needed to start playing.
(() => {
  const actions = document.querySelector('#webActions');
  if (!actions) return;
  const tip = document.querySelector('#tip');
  if (tip?.textContent === 'Starting the game…')
    tip.textContent += ' If the game doesn’t start, reload online.';
  const status = document.createElement('small');
  status.id = 'offlineStatus';
  status.setAttribute('role', 'status');
  actions.append(status);

  // An interrupted first visit may end before the game script closes. Only
  // retry when the new controller has a full copy. A controlled reload,
  // a running game or a legacy page never retries.
  let workers, canRecover = false, verified, waitingForGame = true;
  function recover() {
    if (!canRecover || waitingForGame || window.wildbandStarted ||
        !verified || verified !== workers.controller) return;
    canRecover = false;
    window.location.reload();
  }

  // Show the check immediately, even if the rest of the page never arrives.
  // Keep Export and Import first in the reading and tab order, even if a
  // broken connection prevents DOMContentLoaded from ever firing.
  const install = document.createElement('button');
  function placeActions() {
    if (!status.nextSibling) return;
    if (install.parentNode) actions.append(install);
    actions.append(status);
  }
  function checkStartup() {
    clearTimeout(startupTimer);
    placeActions();
    waitingForGame = false;
    recover();
  }
  const startupTimer = setTimeout(checkStartup, 5000);
  document.addEventListener('DOMContentLoaded', checkStartup, {once:true});

  // Even reading this property can throw in a restricted tab.
  try {
    workers = navigator.serviceWorker;
    canRecover = workers && !workers.controller && document.currentScript?.src === '';
  } catch {}
  if (!workers) {
    status.textContent = 'Offline play unavailable';
    return;
  }

  // Registration can succeed before installation fails. Wait for activation,
  // then ask that worker to check (and if necessary repair) its own cache.
  let cancelCheck;
  async function checkOffline(event) {
    cancelCheck?.();
    verified = null;
    status.textContent = 'Checking offline play…';
    const timer = setTimeout(() => finish(false), 15000);
    let worker, channel, done = false;
    function cancel() {
      done = true;
      clearTimeout(timer);
      worker?.removeEventListener('statechange', checkState);
      channel?.port1.close();
    }
    cancelCheck = cancel;
    function finish(ready) {
      if (done) return;
      cancel();
      status.textContent = ready ? 'Ready offline' : 'Offline unavailable · reload online';
      if (ready) {
        placeActions();
        verified = worker;
        recover();
      }
    }
    function installFailed() {
      // register() on reconnect can return the still-installing worker from
      // before the disconnect. Retry once after that installation fails.
      if (!done && event?.type === 'online' && navigator.onLine)
        return checkOffline();
      finish(false);
    }
    function checkState() {
      if (done) return;
      if (!worker || worker.state === 'redundant') return installFailed();
      if (worker.state !== 'activated') return;
      worker.removeEventListener('statechange', checkState);
      try {
        channel = new MessageChannel();
        channel.port1.onmessage = event => finish(event.data === true);
        worker.postMessage('check-offline', [channel.port2]);
      } catch {
        finish(false);
      }
    }
    try {
      worker = workers.controller;
      if (worker && navigator.onLine && (!event || event.type === 'online')) {
        // Firefox can keep a previous controller across a normal reload.
        // Check for a new build without blocking the current offline copy.
        workers.getRegistration().then(reg => reg?.update()).catch(() => {});
      } else if (!worker) {
        if (navigator.onLine === false) return finish(false);
        const reg = await workers.register('/sw.js', {updateViaCache: 'none'});
        if (done) return;
        worker = reg.active || reg.waiting || reg.installing;
      }
      worker?.addEventListener('statechange', checkState);
      checkState();
    } catch {
      installFailed();
    }
  }
  workers.addEventListener('controllerchange', checkOffline);
  window.addEventListener('online', checkOffline);
  window.addEventListener('offline', checkOffline);
  window.addEventListener('pageshow', event => { if (event.persisted) checkOffline(event); });
  document.addEventListener('visibilitychange', event => {
    if (!document.hidden) checkOffline(event);
  });
  checkOffline();

  install.type = 'button';
  install.textContent = 'Install';
  install.setAttribute('aria-label', 'Install Wildband');
  let pending;
  function reset() {
    pending = null;
    install.remove();
  }
  window.addEventListener('beforeinstallprompt', event => {
    event.preventDefault();
    pending = event;
    actions.insertBefore(install, status);
  });
  window.addEventListener('appinstalled', reset);
  install.addEventListener('click', async () => {
    if (!pending) return;
    const request = pending;
    reset();
    try {
      await request.prompt();
    } catch (error) {
      console.warn('Wildband installation is unavailable.', error);
    }
  });
})();
