// Vercel uses the tested, single-file game. No SDK or package install is needed.
const fs = require('node:fs');
const path = require('node:path');
const {createHash} = require('node:crypto');
process.chdir(path.join(__dirname, '..'));

function digest(files) {
  const hash = createHash('sha256');
  for (const name of Object.keys(files).sort()) {
    hash.update(name).update('\0').update(files[name]).update('\0');
  }
  return hash.digest('hex');
}

// preview.py records this in the game. Refuse to publish stale code even
// when the browser UI changes without a firmware version bump.
function fingerprint() {
  const paths = ['tools/play.html', 'tools/save-transfer.js', 'tools/desktop.cpp',
    'tools/preview.py', 'tools/version.py', 'LICENSE.chess'];
  const hardware = /^(esp_now_transport|nvs_guard|main)\.(cpp|h)$/;
  for (const dir of ['src', 'lib/cardgfx/src']) {
    for (const name of fs.readdirSync(dir)) {
      if (hardware.test(name)) continue;
      if (name.endsWith('.h') || (dir === 'src' ? name.endsWith('.cpp') : name === 'cardgfx_canvas.cpp'))
        paths.push(dir + '/' + name);
    }
  }
  return digest(Object.fromEntries(paths.map(name =>
    [name, fs.readFileSync(name, 'utf8').replace(/\r\n/g, '\n')])));
}

function buildSite() {
  const html = fs.readFileSync('dist/Play-Wildband.html', 'utf8');
  if (!html.includes('<!-- Wildband sources ' + fingerprint() + ' -->') ||
      !html.includes('</head>') || !html.includes('</html>')) {
    throw Error('Stale browser game. Run python3 tools/preview.py and commit dist/Play-Wildband.html.');
  }
  const assets = {};
  for (const file of ['manifest.webmanifest', 'install.js', 'sw.js', 'apple-touch-icon.png',
                      'icon-192.png', 'icon-512.png', 'maskable-512.png']) {
    assets[file] = fs.readFileSync('web/' + file);
  }
  const manifest = JSON.parse(assets['manifest.webmanifest']);
  const tags = [
    '<meta name="theme-color" content="' + manifest.theme_color + '">',
    '<link rel="manifest" href="/manifest.webmanifest">',
    '<link rel="icon" type="image/png" sizes="192x192" href="/icon-192.png">',
    '<link rel="apple-touch-icon" href="/apple-touch-icon.png">',
    '<style>body{background:' + manifest.background_color + ';color:#fff1ce;font-family:system-ui,sans-serif}' +
      '#startup{margin:1em;text-align:center;text-wrap:balance;line-height:1.5}' +
      'body:has(#webActions) #startup{display:none}</style>'
  ];
  // A plain static site can still be deployed without a room service.
  // npm start uses the same origin. Split deployments set a public WSS URL.
  const endpoint = process.env.WILDBAND_WS_URL || '';
  let game = html;
  if (endpoint || !process.argv.includes('--static')) {
    if (endpoint) {
      const url = new URL(endpoint);
      if (url.protocol !== 'wss:' || url.username || url.password || url.search ||
          url.hash || url.pathname !== '/online' || endpoint !== url.href)
        throw Error('WILDBAND_WS_URL must be wss://your-host/online');
    }
    const socket = endpoint || (process.argv.includes('--vercel') ? '/api/online' : '');
    tags.push(`<meta name="wildband-socket" content="${socket}">`);
    const source = ext => fs.readFileSync('web/online.' + ext, 'utf8');
    game = game.replace('</style>', () => '</style>\n<style>\n' + source('css') + '</style>');
    game = game.replace('<div id="units">', () => source('html') + '<div id="units">')
      .replace('</body>', () => '<script>\n' + source('js') + '</script>\n</body>')
      .replace('<title>Wildband •', '<title>Wildband Online •')
      .replace('Play Wildband solo or with a friend on one screen.', 'Duel a friend online or play together on one screen.');
  }
  // A broken connection can strand the parser inside the stylesheet without
  // ever creating a body. Put a readable status and the installer first.
  // Keep serving install.js for returning clients with the previous HTML.
  const installer = assets['install.js'].toString();
  const loading = 'Starting the game…';
  const styles = /(<style>[\s\S]*?<\/style>)\s*<\/head>\s*<body>/;
  if (!styles.test(html) || !html.includes(loading) ||
      !html.includes('id="webActions"') || /<\/script/i.test(installer))
    throw Error('Cannot embed offline installer');
  assets['index.html'] = game
    .replace(loading, loading + ' If the game doesn’t start, reload online.')
    .replace(styles, (_, css) => [
      ...tags, '</head>', '<body>',
      '<p id="startup" role="status">Loading Wildband… If it stalls, reconnect and reload this page.</p>',
      '<script>', installer, '</script>', css
    ].join('\n'));

  const worker = assets['sw.js'].toString();
  const key = digest(assets);
  // Pin both initial installation and later cache repairs to this exact build.
  const shell = {};
  for (const [name, bytes] of Object.entries(assets)) {
    if (name === 'sw.js' || name === 'install.js') continue;
    const url = name === 'index.html' ? '/' : '/' + name;
    shell[url] = 'sha256-' + createHash('sha256').update(bytes).digest('base64');
  }
  if (worker.split('%%BUILD_HASH%%').length !== 2 || worker.split('%%SHELL%%').length !== 2)
    throw Error('Invalid worker template');
  assets['sw.js'] = worker.replace('%%BUILD_HASH%%', key).replace('%%SHELL%%', JSON.stringify(shell));

  fs.mkdirSync('public', {recursive: true});
  for (const entry of fs.readdirSync('public', {withFileTypes: true})) {
    if (!entry.isFile() || !Object.hasOwn(assets, entry.name))
      throw Error('Unexpected file in site output: public/' + entry.name);
  }
  for (const [name, value] of Object.entries(assets)) fs.writeFileSync('public/' + name, value);
  console.log('Built public/index.html and offline app assets (' + key.slice(0, 12) + ').');
}

if (process.argv[2] === '--fingerprint') console.log(fingerprint());
else buildSite();
