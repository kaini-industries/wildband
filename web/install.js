// Only the hosted edition loads this file. Storage or installation may be
// disabled by the browser, but neither is needed to start playing.
(() => {
  const actions = document.querySelector('#webActions');
  if (!actions) return;
  const status = document.createElement('small');
  status.id = 'offlineStatus';
  status.setAttribute('role', 'status');
  actions.append(status);

  let workers;
  // Even reading this property can throw in a restricted tab.
  try { workers = navigator.serviceWorker; } catch {}
  if (!workers) {
    status.textContent = 'Offline play unavailable';
    return;
  }

  // Registration can succeed before installation fails. Wait for activation,
  // then ask that worker to check (and if necessary repair) its own cache.
  let attempt = 0;
  async function checkOffline(event) {
    const id = ++attempt;
    status.textContent = 'Checking offline play…';
    const timer = setTimeout(() => finish(false), 15000);
    let worker, channel;
    function finish(ready) {
      clearTimeout(timer);
      worker?.removeEventListener('statechange', checkState);
      channel?.port1.close();
      if (id === attempt)
        status.textContent = ready ? 'Ready offline' : 'Offline unavailable · reload online';
    }
    function checkState() {
      if (id !== attempt || !worker || worker.state === 'redundant') return finish(false);
      if (worker.state !== 'activated') return;
      worker.removeEventListener('statechange', checkState);
      channel = new MessageChannel();
      channel.port1.onmessage = event => finish(event.data === true);
      worker.postMessage('check-offline', [channel.port2]);
    }
    try {
      worker = workers.controller;
      if (worker && navigator.onLine && (!event || event.type === 'online')) {
        // Firefox can keep a previous controller across a normal reload.
        // Check for a new build without blocking the current offline copy.
        workers.getRegistration().then(reg => reg?.update()).catch(() => {});
      } else if (!worker) {
        const reg = await workers.register('/sw.js', {updateViaCache: 'none'});
        worker = reg.active || reg.waiting || reg.installing;
      }
      worker?.addEventListener('statechange', checkState);
      checkState();
    } catch {
      finish(false);
    }
  }
  workers.addEventListener('controllerchange', checkOffline);
  window.addEventListener('online', checkOffline);
  window.addEventListener('pageshow', event => { if (event.persisted) checkOffline(); });
  checkOffline();

  const install = document.createElement('button');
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
