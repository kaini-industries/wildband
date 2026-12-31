// Only the hosted edition loads this file. Storage or installation may be
// disabled by the browser, but neither is needed to start playing.
(() => {
  if (!window.isSecureContext || !('serviceWorker' in navigator)) return;
  // Access to navigator.serviceWorker itself may be denied in a restricted tab.
  async function enableOfflinePlay() {
    try {
      await navigator.serviceWorker.register('/sw.js', {updateViaCache: 'none'});
    } catch (error) {
      console.warn('Wildband could not enable offline play.', error);
    }
  }
  enableOfflinePlay();

  const actions = document.querySelector('#webActions');
  if (!actions) return;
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
    actions.append(install);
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
