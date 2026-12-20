/* SHN_WebPanel core: state, API, form engine, shell, session. Project code goes in app.js. */
'use strict';

// ---------- Central strings (kept together to ease future localization) ----------

const STR = {
  save: 'Save Changes', saving: 'Saving…', revert: 'Revert',
  unreachable: 'Unable to reach the device.',
  sessionExpired: 'Session expired. Please sign in again.',
  fixFields: 'Please fix the highlighted fields.',
  saved: 'Saved and applied immediately — no reboot needed.',
  savedReboot: 'Saved. Reboot the device for these changes to take effect.',
};

// ---------- Navigation (data-driven; groups and tabs are optional) ----------

const NAV = [];
const PAGES = {};

const S = {
  page: 'dashboard',
  tab: {},
  theme: localStorage.theme || (matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light'),
  dev: null,        // GET /api/device (public): model, versions, vendor
  cfg: null,        // last GET /api/config (never contains passwords)
  status: null,     // last GET /api/status
  authRequired: false,
};
const $ = (s) => document.querySelector(s);

let authToken = null;
let pollTimer = null;

// ---------- API layer ----------
// Every request carries X-Panel (anti-CSRF)
// and, once signed in, the bearer token. Replies use the template envelope:
//   { ok: true, data } | { ok: false, error: { code, message } }

function reqHeaders(extra) {
  const h = { 'X-Panel': '1', ...(extra || {}) };
  if (authToken) h.Authorization = 'Bearer ' + authToken;
  return h;
}

async function apiHandle(res, quiet401) {
  let body;
  try { body = await res.json(); } catch (e) { throw { message: 'Invalid response from device.' }; }
  if (res.status === 401 && !quiet401) { showLogin(STR.sessionExpired); throw { message: STR.sessionExpired, code: 'UNAUTHENTICATED' }; }
  if (!body.ok) throw body.error || { message: 'Request failed.' };
  return body.data;
}

const api = {
  async get(path, quiet401) {
    let res;
    try { res = await fetch(path, { headers: reqHeaders() }); } catch (e) { throw { message: STR.unreachable }; }
    return apiHandle(res, quiet401);
  },
  async post(path, body, quiet401) {
    let res;
    try {
      res = await fetch(path, { method: 'POST', headers: reqHeaders({ 'Content-Type': 'application/json' }), body: JSON.stringify(body || {}) });
    } catch (e) { throw { message: STR.unreachable }; }
    return apiHandle(res, quiet401);
  },
  async upload(path, formData) {
    let res;
    try { res = await fetch(path, { method: 'POST', headers: reqHeaders(), body: formData }); } catch (e) { throw { message: STR.unreachable }; }
    return apiHandle(res);
  },
};

// ---------- Small helpers ----------

function esc(v) {
  return String(v ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
}
const isIPv4 = (v) => /^(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3}$/.test(v);
const isHost = (v) => isIPv4(v) || /^[a-zA-Z0-9]([a-zA-Z0-9.-]{0,251}[a-zA-Z0-9])?$/.test(v);
const fmtNum = (n) => (n === undefined || n === null) ? '—' : Number(n).toLocaleString();
function fmtUptime(sec) {
  const d = Math.floor(sec / 86400), h = Math.floor((sec % 86400) / 3600), m = Math.floor((sec % 3600) / 60);
  return d ? `${d}d ${h}h ${m}m` : `${h}h ${m}m`;
}
function getPath(o, path) { return path.split('.').reduce((a, k) => (a && a[k] !== undefined) ? a[k] : undefined, o); }
function setPath(o, path, v) {
  const k = path.split('.');
  k.slice(0, -1).forEach((p) => { if (typeof o[p] !== 'object' || o[p] === null) o[p] = {}; o = o[p]; });
  o[k[k.length - 1]] = v;
}
function deepMerge(t, s) {
  for (const k in s) {
    if (s[k] && typeof s[k] === 'object' && !Array.isArray(s[k])) { if (typeof t[k] !== 'object' || !t[k]) t[k] = {}; deepMerge(t[k], s[k]); }
    else t[k] = s[k];
  }
  return t;
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

// ---------- Toast / banner / modal ----------

function toast(m, isError) {
  const x = $('#toast'); x.textContent = m; x.classList.toggle('error', !!isError);
  x.classList.add('show'); clearTimeout(toast.t); toast.t = setTimeout(() => x.classList.remove('show'), 3500);
}
function showBanner(html) { const b = $('#banner'); b.innerHTML = html; b.classList.remove('hidden'); }
function hideBanner() { $('#banner').classList.add('hidden'); }
function showRebootBanner() {
  showBanner(`<span><b>Reboot required.</b> Network or HTTPS changes take effect after a reboot.</span><button class="btn primary" id="bannerReboot">Reboot now</button>`);
  $('#bannerReboot').onclick = () => confirmAction('restart');
}
function modal(title, text, okLabel, danger, onOk) {
  $('#modal').innerHTML = `<div class="modalBack"><div class="modal" role="dialog" aria-modal="true">
    <h2>${esc(title)}</h2><p>${esc(text)}</p>
    <div class="modalActions"><button class="btn" id="modalCancel">Cancel</button>
    <button class="btn ${danger ? 'danger' : 'primary'}" id="modalOk">${esc(okLabel)}</button></div></div></div>`;
  $('#modalCancel').onclick = () => { $('#modal').innerHTML = ''; };
  $('#modalOk').onclick = () => { $('#modal').innerHTML = ''; onOk(); };
  $('#modalCancel').focus();
}

// ---------- Form engine ----------
// A field descriptor: { path, label, type, hint, options, num, bool, min, max, step,
//                       required, maxLen, placeholder, validate }
// type: text | password | number | select | toggle | terminator
// `path` is the dotted position in the config JSON ("network.ethIp").

const fid = (path) => 'f_' + path.replace(/[^A-Za-z0-9]/g, '_');
const plainField = (id, label, hint, value) => `<div class="field"><label for="${id}">${esc(label)}</label><div class="ctl"><input id="${id}" type="number" min="0" max="255" value="${value}"></div><div class="msg"><div class="fhint">${esc(hint)}</div></div></div>`;

// The firmware stores the terminator as a raw character; a text box cannot hold a
// real newline, so show \n \r \t \0 as readable escapes and decode them on save.
const termEnc = (c) => ({ '\n': '\\n', '\r': '\\r', '\t': '\\t', '\0': '\\0' }[c] ?? (c ?? '\\n'));
const termDec = (s) => ({ '\\n': '\n', '\\r': '\r', '\\t': '\t', '\\0': '\0' }[s] ?? (s && s.length ? s[0] : '\n'));

function fieldHtml(f, cfg) {
  const id = fid(f.path);
  let v = getPath(cfg || {}, f.path);
  const hint = f.hint ? `<div class="fhint">${esc(f.hint)}</div>` : '';

  if (f.type === 'toggle') {
    return `<div class="field tog"><div class="switchRow"><div><div class="tt">${esc(f.label)}</div>${f.hint ? `<div class="ts">${esc(f.hint)}</div>` : ''}</div>
      <label class="switch"><input id="${id}" type="checkbox" ${v ? 'checked' : ''}><span class="slider"></span></label></div></div>`;
  }
  let control, wrap = '';
  if (f.type === 'select') {
    const cur = f.bool ? String(!!v) : String(v ?? '');
    control = `<select id="${id}">${f.options.map(([val, txt]) => `<option value="${esc(val)}" ${String(val) === cur ? 'selected' : ''}>${esc(txt)}</option>`).join('')}</select>`;
  } else if (f.type === 'password') {
    control = `<input id="${id}" type="password" autocomplete="new-password" placeholder="${esc(f.placeholder || '')}"><button type="button" class="pwBtn" data-for="${id}" aria-label="Show password">👁</button>`;
    wrap = 'pw';
  } else {
    if (f.type === 'terminator') v = termEnc(v);
    const attrs = [f.min !== undefined ? `min="${f.min}"` : '', f.max !== undefined ? `max="${f.max}"` : '', f.step ? `step="${f.step}"` : '',
      f.placeholder ? `placeholder="${esc(f.placeholder)}"` : '', f.maxLen ? `maxlength="${f.maxLen}"` : ''].filter(Boolean).join(' ');
    control = `<input id="${id}" type="${f.type === 'number' ? 'number' : 'text'}" value="${esc(v ?? '')}" ${attrs} autocomplete="off">`;
    if (f.unit) { control += `<span class="u">${esc(f.unit)}</span>`; wrap = 'unit'; }
  }
  // Three rows — label / control / message — so a subgrid can align them across a row.
  return `<div class="field"><label for="${id}">${esc(f.label)}${f.required ? ' *' : ''}</label><div class="ctl ${wrap}">${control}</div>
    <div class="msg">${hint}<div class="fieldError" id="${id}-err"></div></div></div>`;
}
const fieldsHtml = (fields, cfg) => fields.map((f) => fieldHtml(f, cfg)).join('');

// Password reveal buttons (works for fields rendered at any time).
document.addEventListener('click', (e) => {
  const b = e.target.closest('.pwBtn');
  if (!b) return;
  const inp = document.getElementById(b.dataset.for);
  inp.type = inp.type === 'password' ? 'text' : 'password';
});

function fieldError(f, msg) {
  const id = fid(f.path), el = $('#' + id + '-err'), input = $('#' + id);
  if (el) el.textContent = msg || '';
  if (input) input.setAttribute('aria-invalid', msg ? 'true' : 'false');
}
function readField(f) {
  const el = $('#' + fid(f.path));
  if (!el) return undefined;
  if (f.type === 'toggle') return el.checked;
  if (f.type === 'number') return el.value === '' ? NaN : Number(el.value);
  if (f.type === 'select') return f.bool ? el.value === 'true' : (f.num ? parseInt(el.value, 10) : el.value);
  if (f.type === 'terminator') return termDec(el.value);
  return el.value;
}

// Validates a list of fields; returns { ok, payload } where payload is nested by path.
function collect(fields) {
  const payload = {};
  let ok = true;
  fields.forEach((f) => {
    const v = readField(f);
    if (v === undefined) return;
    let err = '';
    if (f.type === 'number') {
      if (Number.isNaN(v)) err = 'Enter a number.';
      else if ((f.min !== undefined && v < f.min) || (f.max !== undefined && v > f.max)) err = `Must be between ${f.min} and ${f.max}.`;
    } else if (typeof v === 'string' && f.type !== 'password') {
      if (f.required && !v.trim()) err = 'This field is required.';
      else if (f.maxLen && v.length > f.maxLen) err = `At most ${f.maxLen} characters.`;
    }
    if (!err && f.validate) err = f.validate(v) || '';
    fieldError(f, err);
    if (err) ok = false;
    setPath(payload, f.path, typeof v === 'string' && f.type !== 'password' && f.type !== 'terminator' ? v.trim() : v);
  });
  return { ok, payload };
}

function setBusy(btn, label) { btn.dataset.label = btn.dataset.label || btn.textContent; btn.disabled = true; btn.textContent = label; }
function clearBusy(btn) { btn.disabled = false; btn.textContent = btn.dataset.label; }
function note(id, msg, kind) { const el = $('#' + id); if (el) { el.textContent = msg || ''; el.className = (id === 'scanNote' ? 'fhint ' : 'saveNote ') + (kind || ''); } }

// Generic save: validate `fields`, let `extra(payload)` add/adjust values (return a string to abort
// with that message), POST /api/config, then merge the result into the cached config.
async function saveFields(btn, fields, noteId, extra) {
  const { ok, payload } = collect(fields);
  if (!ok) { toast(STR.fixFields, true); note(noteId, STR.fixFields, 'err'); return null; }
  if (extra) {
    const problem = extra(payload);
    if (problem) { toast(problem, true); note(noteId, problem, 'err'); return null; }
  }
  // An empty secret field keeps the saved value (Wi-Fi is the exception: empty = open network).
  ((S.dev && S.dev.secrets) || []).forEach((p) => {
    if (p === 'network.wifiPass' || getPath(payload, p) !== '') return;
    const k = p.split('.');
    delete getPath(payload, k.slice(0, -1).join('.'))[k[k.length - 1]];
  });
  setBusy(btn, STR.saving);
  try {
    const r = await api.post('/api/config', payload);
    // Secrets are write-only: never keep them in the cached config.
    const keep = JSON.parse(JSON.stringify(payload));
    if (keep.security) delete keep.security.newPassword;
    ((S.dev && S.dev.secrets) || []).forEach((p) => { if (getPath(keep, p) !== undefined) setPath(keep, p, ''); });
    if (S.cfg) deepMerge(S.cfg, keep);
    note(noteId, r.rebootRequired ? STR.savedReboot : STR.saved, 'ok');
    toast(r.rebootRequired ? STR.savedReboot : 'Settings saved.');
    if (r.rebootRequired) showRebootBanner();
    if (r.reloginRequired) { toast('Credentials changed — please sign in again.'); showLogin(); clearBusy(btn); return r; }
    clearBusy(btn);
    return r;
  } catch (e) {
    note(noteId, e.message || 'Failed to save settings.', 'err');
    toast(e.message || 'Failed to save settings.', true);
    clearBusy(btn);
    return null;
  }
}

async function loadConfig() {
  S.cfg = await api.get('/api/config');
  return S.cfg;
}

// ---------- Theme ----------

// logo.png has white lettering (made for dark bars); the day theme uses logo-day.png (dark lettering).
function fixLogos() {
  const src = S.theme === 'dark' ? 'logo.png' : 'logo-day.png';
  document.querySelectorAll('img[data-logo]').forEach((i) => { if (i.getAttribute('src') !== src) i.setAttribute('src', src); });
}

function applyTheme() {
  document.documentElement.dataset.theme = S.theme;
  fixLogos();
  $('#theme').textContent = S.theme === 'dark' ? '☀' : '☾';
  localStorage.theme = S.theme;
}

// ---------- Branding (from GET /api/device — PanelInfo in the sketch) ----------

function applyDevice() {
  const d = S.dev;
  if (!d) return;
  const text = { name: d.deviceName, nameUpper: [d.deviceId, d.deviceName].filter(Boolean).join(' · ').toUpperCase(), desc: d.deviceDesc };
  document.querySelectorAll('a[data-site]').forEach((x) => { if (d.website) x.href = d.website; else x.removeAttribute('href'); });
  document.querySelectorAll('[data-dev]').forEach((el) => { const v = text[el.dataset.dev]; if (v !== undefined) el.textContent = v; });
  document.title = `${d.deviceName} · Configuration Console`;
}

// ---------- Rendering shell ----------

function renderNav() {
  let lastGroup = null, html = '';
  NAV.forEach((n) => {
    if (n.group && n.group !== lastGroup) { html += `<span class="nav-group">${esc(n.group)}</span>`; lastGroup = n.group; }
    html += `<button class="nav ${n.id === S.page ? 'active' : ''}" data-page="${n.id}"><span class="nav-ic">${n.i}</span>${esc(n.t)}</button>`;
  });
  $('#nav').innerHTML = html;
  document.querySelectorAll('[data-page]').forEach((x) => { x.onclick = () => { S.page = x.dataset.page; render(); closeMenu(); }; });
}
function tabsHtml() {
  const n = NAV.find((x) => x.id === S.page);
  if (!n.tabs) return '';
  if (!S.tab[S.page]) S.tab[S.page] = n.tabs[0][0];
  return `<div class="tabs" role="tablist">${n.tabs.map((x) => `<button class="tab ${S.tab[S.page] === x[0] ? 'active' : ''}" role="tab" data-tab="${x[0]}">${esc(x[1])}</button>`).join('')}</div>`;
}
function closeMenu() { $('#side').classList.remove('open'); $('#overlay').classList.remove('visible'); }

async function render() {
  renderNav();
  const n = NAV.find((x) => x.id === S.page);
  const tabs = tabsHtml();
  $('#content').innerHTML = `<h1>${esc(n.t)}</h1><p class="desc">${esc(PAGES[S.page].desc)}</p>${tabs}<div id="pageBody"></div>`;
  document.querySelectorAll('[data-tab]').forEach((x) => { x.onclick = () => { S.tab[S.page] = x.dataset.tab; render(); }; });
  const body = $('#pageBody');
  body.innerHTML = '<p class="muted">Loading…</p>';
  try { await PAGES[S.page].render(body); }
  catch (e) { if (e.code !== 'UNAUTHENTICATED') body.innerHTML = `<p class="muted">${esc(e.message || 'Failed to load.')}</p>`; }
  $('#content').scrollTop = 0;
  fixLogos();
}

// ---------- Small UI builders ----------

const metric = (label, value) => `<div class="card"><div class="muted">${esc(label)}</div><div class="metric">${esc(value)}</div></div>`;
const badge = (text, kind) => `<span class="badge ${kind || ''}">${esc(text)}</span>`;
const callout = (html) => `<div class="callout">${html}</div>`;
const infoRows = (rows) => `<table>${rows.map(([k, v, id]) => `<tr><td class="k">${esc(k)}</td><td class="mono" ${id ? `id="${id}"` : ''}>${esc(v)}</td></tr>`).join('')}</table>`;
function saveBar(saveId, noteId, withRevert) {
  return `<div class="buttons"><button class="btn primary" id="${saveId}">${STR.save}</button>${withRevert ? `<button class="btn" id="${saveId}Rev">${STR.revert}</button>` : ''}</div><div class="saveNote" id="${noteId}"></div>`;
}

// ============================================================
// Public API for project code (app.js)
// ============================================================
const Panel = {
  // page: { id, title, icon, group, tabs, desc, render(el), onStatus(status, el) }
  addPage(p, beforeId) {
    const entry = { id: p.id, t: p.title, i: p.icon || '•', group: p.group, tabs: p.tabs };
    const k = NAV.findIndex((n) => n.id === beforeId);
    NAV.splice(k < 0 ? NAV.length : k, 0, entry);
    PAGES[p.id] = p;
  },
  removePage(id) { const k = NAV.findIndex((n) => n.id === id); if (k >= 0) NAV.splice(k, 1); delete PAGES[id]; },
  // A complete settings page from field descriptors only.
  formPage(p, beforeId) {
    this.addPage({ ...p, async render(b) {
      const cfg = await loadConfig();
      b.innerHTML = `<div class="form"><div class="formHead"><h3>${esc(p.title)}</h3></div><div class="fgrid">${fieldsHtml(p.fields, cfg)}</div></div>` + saveBar('fpSave', 'fpNote', true);
      $('#fpSaveRev').onclick = () => render();
      $('#fpSave').onclick = (e) => saveFields(e.target, p.fields, 'fpNote');
    } }, beforeId);
  },
  // Runs firmware action registered with panel.onAction(name, ...).
  action(name, data) { return api.post('/api/action/' + name, data); },
};

// ============================================================
// Live status, actions, session
// ============================================================

function setOnline(on) {
  $('#statusText').textContent = on ? 'Online' : 'Offline';
  $('#statusPill').style.color = on ? 'var(--ok)' : 'var(--danger)';
}

async function refreshStatus() {
  try {
    const s = await api.get('/api/status');
    S.status = s;
    setOnline(true);
    const d = S.dev || {};
    $('#tickerText').textContent = `All rights reserved © ${new Date().getFullYear()} ${d.vendor || ''} · ${d.deviceName || ''} · Firmware v${d.fwVersion || ''} · ${s.hostname || ''} · IP ${(s.eth && s.eth.ip) || (s.wifi && s.wifi.ip) || '—'}     `;
    return s;
  } catch (e) { if (e.code !== 'UNAUTHENTICATED') setOnline(false); throw e; }
}

// After each status poll a page may update its read-only parts via onStatus(status, bodyEl).
function pageStatusHook() {
  const p = PAGES[S.page], body = $('#pageBody');
  if (S.status && body && p && p.onStatus) p.onStatus(S.status, body);
}

async function pollOnce() {
  if (document.hidden || !authToken && S.authRequired) return;
  try { await refreshStatus(); pageStatusHook(); } catch (e) { /* offline indicator already set */ }
}
function startPolling() { stopPolling(); pollTimer = setInterval(pollOnce, 2500); }
function stopPolling() { if (pollTimer) { clearInterval(pollTimer); pollTimer = null; } }

function confirmAction(a) {
  const factory = a === 'factory';
  modal(factory ? 'Factory reset' : 'Reboot device',
    factory ? 'All saved configuration will be erased and the device will restart with defaults.' : 'The device will restart and the console is unavailable for a few seconds. ',
    factory ? 'Factory reset' : 'Reboot', factory, async () => {
      try { await api.post(factory ? '/api/system/factory-reset' : '/api/system/reboot'); toast((factory ? 'Factory reset' : 'Reboot') + ' command sent.'); waitForDevice(); }
      catch (e) { toast(e.message || 'Command failed.', true); }
    });
}

// After reboot/OTA/factory reset: wait for the device, then reload (init() decides sign-in vs app).
async function waitForDevice() {
  stopPolling();
  $('#statusText').textContent = 'Restarting…';
  $('#statusPill').style.color = 'var(--danger)';
  await sleep(3000); // give it time to actually go down first
  for (;;) {
    try { const r = await fetch('/api/device', { headers: { 'X-Panel': '1' } }); if (r.ok) { location.reload(); return; } } catch (e) { /* still down */ }
    await sleep(2000);
  }
}

function hideBoot() { const b = $('#boot'); if (b) b.remove(); }

function showLogin(msg) {
  stopPolling();
  hideBoot();
  hidePasswords();
  $('#pw-screen').classList.add('hidden');
  authToken = null;
  hideBanner();
  $('#appRoot').classList.add('hidden');
  $('#login-screen').classList.remove('hidden');
  $('#login-pass').value = '';
  $('#login-err').textContent = msg || '';
  $('#login-user').value = localStorage.lastUser || '';
  ($('#login-user').value ? $('#login-pass') : $('#login-user')).focus();
}
function showApp() {
  hideBoot();
  $('#pw-screen').classList.add('hidden');
  const net = NAV.find((n) => n.id === 'network');
  if (net && !(S.dev && S.dev.hasEthernet)) { net.tabs = [['wifi', 'Wi-Fi']]; S.tab.network = 'wifi'; }
  $('#login-screen').classList.add('hidden');
  $('#appRoot').classList.remove('hidden');
  $('#logoutBtn').classList.toggle('hidden', !S.authRequired);
  applyTheme(); applyDevice();
  render();
  pollOnce();
  startPolling();
}

async function doLogin() {
  const user = $('#login-user').value, pass = $('#login-pass').value, err = $('#login-err'), btn = $('#login-btn');
  err.textContent = '';
  setBusy(btn, 'Signing in…');
  try {
    const d = await api.post('/api/auth/login', { username: user, password: pass }, true);
    authToken = d.token || null; S.sessionSec = d.expiresInSec;
    localStorage.lastUser = user;
    if (d.mustChange) showPasswordChange(); else showApp();
  } catch (e) { err.textContent = e.message || 'Login failed.'; $('#login-pass').value = ''; }
  clearBusy(btn);
}

// Default password still in use: nothing else works until it is replaced.
function showPasswordChange() {
  stopPolling();
  hideBoot();
  hidePasswords();
  hideBanner();
  $('#appRoot').classList.add('hidden');
  $('#login-screen').classList.add('hidden');
  $('#pw-screen').classList.remove('hidden');
  $('#pw-new').value = '';
  $('#pw-new2').value = '';
  $('#pw-err').textContent = '';
  $('#pw-new').focus();
}
async function doPasswordChange() {
  const a = $('#pw-new').value, b = $('#pw-new2').value, err = $('#pw-err'), btn = $('#pw-btn');
  const min = (S.dev && S.dev.minPassword) || 6;
  err.textContent = '';
  if (a.length < min) { err.textContent = `Use at least ${min} characters.`; return; }
  if (a !== b) { err.textContent = 'The two passwords do not match.'; return; }
  setBusy(btn, 'Saving…');
  try {
    await api.post('/api/config', { security: { newPassword: a } }, true);
    showLogin('Password changed. Sign in with the new password.');
  } catch (e) { err.textContent = e.message || 'Failed to save settings.'; }
  clearBusy(btn);
}
async function doLogout() {
  try { await api.post('/api/auth/logout', {}, true); } catch (e) { /* ignore */ }
  showLogin();
}

// ---------- Wiring ----------

$('#login-btn').onclick = doLogin;
$('#pw-btn').onclick = doPasswordChange;
$('#pw-new2').addEventListener('keydown', (e) => { if (e.key === 'Enter') doPasswordChange(); });
$('#login-pass').addEventListener('keydown', (e) => { if (e.key === 'Enter') doLogin(); });
document.querySelectorAll('.action').forEach((x) => { x.onclick = () => { const a = x.dataset.action; closeMenu(); a === 'logout' ? doLogout() : confirmAction(a); }; });
$('#theme').onclick = () => { S.theme = S.theme === 'dark' ? 'light' : 'dark'; applyTheme(); };
$('#menu').onclick = () => { $('#side').classList.add('open'); $('#overlay').classList.add('visible'); };
$('#overlay').onclick = closeMenu;
document.addEventListener('keydown', (e) => { if (e.key === 'Escape') { closeMenu(); $('#modal').innerHTML = ''; } });
document.addEventListener('visibilitychange', () => { if (!document.hidden) pollOnce(); });

document.addEventListener('DOMContentLoaded', async function init() {
  applyTheme();
  try { S.dev = await api.get('/api/device', true); applyDevice(); } catch (e) { /* branding is optional */ }
  try {
    const a = await api.get('/api/auth/status', true);
    S.authRequired = a.authRequired;
    if (!a.authRequired || a.authenticated) showApp(); else showLogin(a.lockoutSec ? `Too many attempts. Try again in ${a.lockoutSec} s.` : '');
  } catch (e) { showLogin(e.message || STR.unreachable); }
});

// The sign-in screens are outside the field renderer, so they reset the reveal state here.
function hidePasswords() { ['login-pass', 'pw-new', 'pw-new2'].forEach((id) => { $('#' + id).type = 'password'; }); }
