/* Offline preview: fake device API and a toolbar. Never uploaded to the ESP32. */
(function () {
  'use strict';
  const M = window.MOCK;
  const realFetch = window.fetch.bind(window);
  const reply = (data) => Promise.resolve(new Response(JSON.stringify({ ok: true, data }), { headers: { 'Content-Type': 'application/json' } }));
  const copy = (v) => reply(JSON.parse(JSON.stringify(v)));
  const merge = (t, s) => { for (const k in s) { if (s[k] && typeof s[k] === 'object') merge(t[k] = t[k] || {}, s[k]); else t[k] = s[k]; } };

  window.fetch = function (url, opts) {
    const path = String(url), post = opts && opts.method === 'POST';
    if (!path.startsWith('/api/')) return realFetch(url, opts);
    if (path === '/api/device') return copy(M.device);
    if (path === '/api/status') return copy(M.status);
    if (path === '/api/network/wifi-scan') return copy(M.scan || []);
    if (path === '/api/auth/status') return reply({ authRequired: !!M.auth, authenticated: !M.auth });
    if (path === '/api/auth/login') return reply({ token: 'preview', expiresInSec: 1800 });
    if (path === '/api/config') {
      if (!post) return copy(M.config);
      const body = JSON.parse(opts.body);
      console.log('[preview] POST config', body);
      merge(M.config, body);
      return reply({ rebootRequired: !!(body.network || body.device), reloginRequired: false });
    }
    if (path.startsWith('/api/action/')) {
      const name = path.slice(12), data = JSON.parse(opts.body || '{}');
      console.log('[preview] action', name, data);
      if (M.onAction) M.onAction(name, data);
    }
    return reply({});
  };

  window.addEventListener('load', function () {
    const bar = document.createElement('div');
    bar.style.cssText = 'position:fixed;left:50%;bottom:46px;transform:translateX(-50%);z-index:9999;display:flex;gap:4px;flex-wrap:wrap;justify-content:center;width:max-content;max-width:96vw;padding:6px;border-radius:12px;background:#111c;';
    const btn = (label, fn) => {
      const b = document.createElement('button');
      b.textContent = label; b.type = 'button'; b.onclick = fn;
      b.style.cssText = 'padding:6px 10px;border:0;border-radius:8px;background:#fff2;color:#fff;cursor:pointer;font:12px system-ui,sans-serif';
      bar.appendChild(b);
    };
    const theme = (t) => () => { S.theme = t; applyTheme(); };
    btn('Day', theme('light'));
    btn('Night', theme('dark'));
    btn('Login', () => showLogin());
    NAV.forEach((n) => btn(n.t, () => { showApp(); S.page = n.id; render(); }));
    btn('✕', () => bar.remove());
    document.body.appendChild(bar);
  });
})();
