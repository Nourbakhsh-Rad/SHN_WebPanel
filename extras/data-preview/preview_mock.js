/* Offline preview: fake device API and a toolbar. Never uploaded to the ESP32. */
(function () {
  'use strict';
  const M = window.MOCK;
  const realFetch = window.fetch.bind(window);
  const reply = (data) => Promise.resolve(new Response(JSON.stringify({ ok: true, data }), { headers: { 'Content-Type': 'application/json' } }));
  const fail = (status, code, message) => Promise.resolve(new Response(JSON.stringify({ ok: false, error: { code, message } }), { status, headers: { 'Content-Type': 'application/json' } }));
  let failures = 0, lockedUntil = 0;
  const copy = (v) => reply(JSON.parse(JSON.stringify(v)));
  const merge = (t, s) => { for (const k in s) { if (s[k] && typeof s[k] === 'object') merge(t[k] = t[k] || {}, s[k]); else t[k] = s[k]; } };

  window.fetch = function (url, opts) {
    const path = String(url), post = opts && opts.method === 'POST';
    if (!path.startsWith('/api/')) return realFetch(url, opts);
    if (path === '/api/device') return copy(M.device);
    if (path === '/api/status') return copy(M.status);
    if (path === '/api/network/wifi-scan') return copy(M.scan || []);
    if (path === '/api/auth/status') return reply({ authRequired: !!M.auth, authenticated: !M.auth });
    if (path === '/api/auth/login') {
      // Like the device: user name and password are checked, five failures lock sign-in for 30 s.
      if (!M.auth) return reply({ token: '', authRequired: false });
      const left = Math.ceil((lockedUntil - Date.now()) / 1000);
      if (left > 0) return fail(429, 'LOCKED', 'Too many attempts. Try again in ' + left + ' s.');
      const body = JSON.parse((opts && opts.body) || '{}');
      if (body.username === (M.username || 'admin') && body.password === M.password) {
        failures = 0;
        return reply({ token: 'preview', expiresInSec: 1800, authRequired: true, mustChange: !!M.mustChange });
      }
      if (++failures >= 5) { failures = 0; lockedUntil = Date.now() + 30000; }
      return fail(401, 'INVALID_CREDENTIALS', 'Invalid username or password.');
    }
    const token = opts && opts.headers && /^Bearer /.test(opts.headers.Authorization || '');
    if (M.auth && !token) return fail(401, 'UNAUTHENTICATED', 'Session expired or invalid.');
    // M.mustChange mimics a device that still has its default password.
    if (M.mustChange && !(post && path === '/api/config')) return fail(403, 'PASSWORD_CHANGE_REQUIRED', 'Change the default password first.');
    if (path === '/api/config') {
      if (!post) return copy(M.config);
      const body = JSON.parse(opts.body);
      console.log('[preview] POST config', body);
      const np = body.security && body.security.newPassword;
      if (np === '12345678') return fail(400, 'INVALID_VALUE', 'Choose a password different from the default one.');
      if (np && np.length < 6) return fail(400, 'INVALID_VALUE', 'Password is too short.');
      if (M.mustChange && !np) return fail(403, 'PASSWORD_CHANGE_REQUIRED', 'Change the default password first.');
      if (np) { M.mustChange = false; M.password = np; M.auth = true; return reply({ rebootRequired: false, reloginRequired: true }); }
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
    // Sign-in is checked like on the device. Preview passwords are shown on the sign-in screen.
    btn('Login', () => { M.auth = true; M.mustChange = false; M.password = M.password && M.password !== '12345678' ? M.password : 'preview123'; S.authRequired = true; showLogin('Preview password: ' + M.password); });
    btn('First use', () => { M.auth = true; M.mustChange = true; M.password = '12345678'; S.authRequired = true; showLogin('Default password: 12345678'); });
    NAV.forEach((n) => btn(n.t, () => { showApp(); S.page = n.id; render(); }));
    btn('✕', () => bar.remove());
    document.body.appendChild(bar);
  });
})();
