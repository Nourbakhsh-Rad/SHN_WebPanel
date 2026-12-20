/* SHN_WebPanel built-in pages. Remove any from app.js with Panel.removePage(id). */
'use strict';

// ---------- Dashboard: network cards + whatever the firmware puts in status.cards ----------
const card = (label, value, sub, kind) => `<div class="card ${esc(kind || '')}"><div class="muted">${esc(label)}</div><div class="metric">${esc(value)}</div><div class="muted">${esc(sub || '')}</div></div>`;
function dashboardHtml(s) {
  const eth = S.dev && S.dev.hasEthernet ? card('Ethernet', s.ethLinked ? 'Linked' : 'Down', (s.eth && s.eth.ip) || '—', s.ethLinked ? 'ok' : 'warn') : '';
  return `<div class="grid">${eth}${card('Wi-Fi', s.wifiLinked ? 'Linked' : 'Not linked', (s.wifi && s.wifi.ip) || '—', s.wifiLinked ? 'ok' : 'off')}
    ${(s.cards || []).map((c) => card(c.label, c.value, c.sub, c.kind)).join('')}</div>`;
}
Panel.addPage({ id: 'dashboard', title: 'Dashboard', icon: '▦', group: 'DEVICE', desc: 'Live status of the device.',
  async render(b) { b.innerHTML = dashboardHtml(S.status || await refreshStatus()); },
  onStatus(s, b) { b.innerHTML = dashboardHtml(s); } });

// ---------- Network ----------

const ipRule = (opt) => (v) => (opt && !v) ? '' : (isIPv4(v) ? '' : 'Enter a valid IPv4 address.');
const dhcpSelected = (p) => $('#' + fid(`network.${p}Dhcp`)).value === 'true';
const addrFields = (p) => {
  // Static values only matter with DHCP off and, for Wi-Fi, a network name.
  const skip = () => dhcpSelected(p) || (p === 'wifi' && !$('#' + fid('network.wifiSsid')).value.trim());
  const needStatic = (rule) => (v) => skip() ? '' : rule(v);
  return [
    { path: `network.${p}Dhcp`, label: 'Addressing', type: 'select', bool: true, options: [[true, 'DHCP'], [false, 'Static']] },
    { path: `network.${p}Ip`, label: 'IP address', type: 'text', validate: needStatic(ipRule(false)) },
    { path: `network.${p}Mask`, label: 'Subnet mask', type: 'text', validate: needStatic(ipRule(false)) },
    { path: `network.${p}Gw`, label: 'Gateway', type: 'text', validate: needStatic(ipRule(true)) },
    { path: `network.${p}Dns`, label: 'DNS', type: 'text', validate: needStatic(ipRule(true)) },
  ];
};
// The device never sends the saved Wi-Fi password back, so this field always starts empty and
// whatever it holds when the tab is saved IS the password: empty means an open network.
const wifiFields = [
  { path: 'network.wifiSsid', label: 'Network (SSID)', type: 'text', maxLen: 32 },
  { path: 'network.wifiPass', label: 'Password', type: 'password', maxLen: 64, placeholder: 'Empty = open network',
    hint: 'Leave empty for an open network!' },
];

// In DHCP mode the address fields are read-only and show the live lease; in Static mode they are
// editable and show the saved configuration.
function applyAddressing(p) {
  const dhcp = dhcpSelected(p), live = S.status && S.status[p], linked = S.status && (p === 'eth' ? S.status.ethLinked : S.status.wifiLinked);
  [['Ip', 'ip'], ['Mask', 'mask'], ['Gw', 'gateway'], ['Dns', 'dns']].forEach(([k, sk]) => {
    const el = $('#' + fid(`network.${p}${k}`));
    if (!el) return;
    el.readOnly = dhcp; el.classList.toggle('live', dhcp);
    if (dhcp) { if (linked && live) el.value = live[sk] || ''; }
    else el.value = getPath(S.cfg, `network.${p}${k}`) || '';
  });
}

Panel.addPage({ id: 'network', title: 'Network', icon: '⌁', group: 'CONFIGURATION', tabs: [['eth', 'Ethernet'], ['wifi', 'Wi-Fi']],
  desc: 'Network settings. Each tab is saved independently.',
  onStatus(s) {
    const p = S.tab.network === 'eth' ? 'eth' : 'wifi', linked = p === 'eth' ? s.ethLinked : s.wifiLinked, el = $('#netBadge');
    if (el) el.innerHTML = badge(linked ? '● linked' : (p === 'eth' ? '● down' : 'not linked'), linked ? 'ok' : 'off');
    const sel = $('#' + fid(`network.${p}Dhcp`));
    if (sel && sel.value === 'true') applyAddressing(p);
  },
  async render(b) {
    const cfg = await loadConfig(), t = S.tab.network, p = t === 'eth' ? 'eth' : 'wifi';
    const linked = S.status ? (p === 'eth' ? S.status.ethLinked : S.status.wifiLinked) : false;
    const fields = p === 'eth' ? addrFields('eth') : [...wifiFields, ...addrFields('wifi')];
    let html = `<div class="form"><div class="formHead"><h3>${p === 'eth' ? 'Ethernet' : 'Wi-Fi'}</h3><span id="netBadge">${badge(linked ? '● linked' : (p === 'eth' ? '● down' : 'not linked'), linked ? 'ok' : 'off')}</span></div><div class="fgrid">`;
    if (p === 'wifi') {
      const ssid = fid('network.wifiSsid');
      html += `<div class="field"><label for="${ssid}">Network (SSID)</label>
        <div class="ctl"><div class="scanRow"><input id="${ssid}" type="text" maxlength="32" value="${esc(cfg.network.wifiSsid || '')}" autocomplete="off"><button class="btn" id="wifiScan" type="button">Scan</button></div>
        <div class="scanList hidden" id="scanList"></div></div>
        <div class="msg"><div class="fhint" id="scanNote"></div><div class="fieldError" id="${ssid}-err"></div></div></div>`;
      html += fieldsHtml(wifiFields.slice(1), cfg);
    }
    html += fieldsHtml(addrFields(p), cfg) + `</div></div>` + saveBar('netSave', 'netNote', true);
    if (p === 'wifi' && cfg.network.wifiSsid) html += `<div class="buttons"><button class="btn danger" id="netForget">Remove network</button></div>`;
    b.innerHTML = html;

    const dsel = $('#' + fid(`network.${p}Dhcp`));
    dsel.onchange = () => applyAddressing(p);
    applyAddressing(p);
    $('#netSaveRev').onclick = () => render();

    if (p === 'wifi') {
      $('#wifiScan').onclick = scanWifi;
      note('scanNote', 'Leave empty to use only the access point.');
      const forget = $('#netForget');
      if (forget) forget.onclick = () => modal('Remove network', `Forget "${cfg.network.wifiSsid}"? After a restart the device uses only its own access point.`, 'Remove', true, async () => {
        try {
          const r = await api.post('/api/config', { network: { wifiSsid: '', wifiPass: '', wifiDhcp: true } });
          S.cfg.network.wifiSsid = ''; S.cfg.network.wifiDhcp = true;
          toast(r.rebootRequired ? STR.savedReboot : 'Network removed.');
          if (r.rebootRequired) showRebootBanner();
          render();
        } catch (e) { toast(e.message || 'Failed to save settings.', true); }
      });
      $('#netSave').onclick = (e) => saveFields(e.target, fields, 'netNote', (payload) => {
        // wifiPass is always sent: empty string = open network (see the comment on wifiFields).
        // No network name: forget the network, whatever else is on the form.
        if (!payload.network.wifiSsid) payload.network = { wifiSsid: '', wifiPass: '', wifiDhcp: true };
        else if (payload.network.wifiDhcp) payload.network = { wifiSsid: payload.network.wifiSsid, wifiPass: payload.network.wifiPass, wifiDhcp: true };
      }).then(() => { const el = $('#' + fid('network.wifiPass')); if (el) el.value = ''; });
    } else {
      $('#netSave').onclick = (e) => saveFields(e.target, fields, 'netNote', (payload) => {
        if (payload.network.ethDhcp) payload.network = { ethDhcp: true }; // keep the saved static values untouched
      });
    }
  },
});

async function scanWifi() {
  const btn = $('#wifiScan'), list = $('#scanList');
  btn.disabled = true; note('scanNote', 'Scanning…');
  try {
    let nets = null;
    for (let i = 0; i < 25 && !nets; i++) {
      const d = await api.get('/api/network/wifi-scan');
      if (Array.isArray(d)) nets = d;
      else if (d && d.error) throw { message: d.error };
      else await sleep(800);
    }
    if (!nets) throw { message: 'Scan timed out.' };
    list.innerHTML = nets.map((n) => `<button type="button" data-ssid="${esc(n.ssid)}"><span>${esc(n.ssid)}</span><span class="muted">${n.secure ? '🔒 ' : ''}${esc(n.rssi)} dBm</span></button>`).join('');
    list.classList.toggle('hidden', !nets.length);
    list.querySelectorAll('button').forEach((x) => { x.onclick = () => { $('#' + fid('network.wifiSsid')).value = x.dataset.ssid; list.classList.add('hidden'); }; });
    note('scanNote', `Found ${nets.length} network(s) — pick one from the list.`, 'ok');
  } catch (e) { note('scanNote', 'Scan failed — ' + (e.message || STR.unreachable), 'err'); }
  btn.disabled = false;
}

Panel.addPage({ id: 'security', title: 'Security', icon: '◇', group: 'SYSTEM',
  desc: 'Manage web panel authentication and access security. Access protection is optional — enable what your deployment needs.',
  async render(b) {
    const cfg = await loadConfig();
    const minPw = (S.dev && S.dev.minPassword) || 6;
    const toggle = { path: 'security.webUiPasswordEnabled', label: 'Web UI password', type: 'toggle', hint: 'Require sign-in to reach this console' };
    const pwFields = [
      { path: 'security.webUiUsername', label: 'Username', type: 'text', required: true, maxLen: 32, validate: (v) => v.includes(':') ? 'A colon is not allowed.' : '' },
      { path: 'ui.np', label: 'New password', type: 'password', hint: 'leave blank to keep the current one' },
      { path: 'ui.rp', label: 'Confirm new password', type: 'password' },
    ];
    const tlsWeb = { path: 'security.webUiTlsEnabled', label: 'TLS for Web UI (HTTPS)', type: 'toggle', hint: 'Adds an HTTPS listener on :443 with a per-device self-signed certificate; plain HTTP then only redirects. Needs a reboot.' };
    b.innerHTML = (cfg.security.webUiPasswordEnabled ? '' : callout('<b>Password protection is off.</b> Anyone on the network can open this console and change settings.')) +
      `<div class="forms">
        <div class="form"><div class="formHead"><h3>Web panel password</h3></div>${fieldHtml(toggle, cfg)}
          <div id="pwFields" class="fgrid">${fieldsHtml(pwFields, cfg)}</div><p class="note">Minimum ${minPw} characters. Changing the password signs every browser out.</p>
          <div class="buttons"><button class="btn primary" id="secPwSave">${STR.save}</button></div><div class="saveNote" id="secPwNote"></div></div>
        <div class="form"><div class="formHead"><h3>Encryption</h3></div>${fieldHtml(tlsWeb, cfg)}
          <div class="buttons"><button class="btn primary" id="secTlsSave">${STR.save}</button></div><div class="saveNote" id="secTlsNote"></div></div>
        ${S.authRequired ? `<div class="form"><div class="formHead"><h3>Session</h3></div><p class="note" style="margin-top:0">You are signed in. Sessions end after ${Math.round((S.sessionSec || 1800) / 60)} minutes without activity.</p>
          <div class="buttons"><button class="btn" id="secLogout">Sign out</button></div></div>` : ''}
      </div>`;

    const sync = () => { $('#pwFields').classList.toggle('hidden', !$('#' + fid(toggle.path)).checked); };
    $('#' + fid(toggle.path)).onchange = sync; sync();

    $('#secPwSave').onclick = (e) => saveFields(e.target, [toggle, ...pwFields], 'secPwNote', (payload) => {
      const ui = payload.ui || {}; delete payload.ui;
      const np = ui.np || '', rp = ui.rp || '';
      if (np || rp) {
        if (np !== rp) return 'New password and confirmation do not match.';
        if (np.length < minPw) return `Password must be at least ${minPw} characters.`;
        payload.security.newPassword = np;
      }
      if (payload.security.webUiPasswordEnabled && !S.cfg.security.webUiPasswordEnabled && !np) return 'Set a new password before enabling this — otherwise you would be locked out.';
    }).then((r) => { ['ui.np', 'ui.rp'].forEach((p) => { const el = $('#' + fid(p)); if (el) el.value = ''; }); if (r && !r.reloginRequired) render(); });
    $('#secTlsSave').onclick = (e) => saveFields(e.target, [tlsWeb], 'secTlsNote');
    const lo = $('#secLogout'); if (lo) lo.onclick = doLogout;
  },
});

const infoForm = () => {
  const d = S.dev || {}, s = S.status || {};
  return `<div class="form"><div class="formHead"><h3>Device information</h3></div>${infoRows([
    ['Model', [d.deviceId, d.deviceDesc].filter(Boolean).join(' · ') || '—'], ['Firmware version', d.fwVersion || '—'], ['Hardware version', d.hwVersion || '—'], ['Web UI version', d.webVersion || '—'],
    ['Hostname', s.hostname || '—'], ['MAC address', s.macAddress || '—'], ['Wi-Fi', s.wifiLinked ? 'Linked' : 'Not linked'], ...(s.info || []),
  ])}</div>`;
};

Panel.addPage({ id: 'system', title: 'System', icon: '⚙', tabs: [['info', 'Information'], ['maintenance', 'Maintenance'], ['firmware', 'Firmware']],
  onStatus(s, b) { if (S.tab.system === 'info') b.innerHTML = infoForm(); },
  desc: 'Device information, logging, firmware and maintenance operations.',
  async render(b) {
    const t = S.tab.system;
    if (t === 'info') { if (!S.status) await refreshStatus(); b.innerHTML = infoForm(); return; }

    if (t === 'maintenance') {
      const cfg = await loadConfig();
      const logF = { path: 'system.logLevel', label: 'Serial console log level', type: 'select', num: true,
        options: [[0, 'None — nothing at all'], [1, 'Error only'], [2, 'Warning + Error'], [3, 'Info + Warning + Error (default)'], [4, 'Debug — everything, verbose']] };
      b.innerHTML = `<div class="forms">
        <div class="form"><div class="formHead"><h3>Logging</h3></div>${fieldHtml(logF, cfg)}<p class="note">Controls what is written to the serial console. Takes effect immediately — no reboot needed.</p>
          <div class="buttons"><button class="btn primary" id="logSave">${STR.save}</button></div><div class="saveNote" id="logNote"></div></div>
        <div class="form"><div class="formHead"><h3>Reboot</h3></div><p class="note" style="margin-top:0">Restart without changing the configuration.</p>
          <div class="buttons"><button class="btn primary" id="mtReboot">Reboot device</button></div></div>
        <div class="form"><div class="formHead"><h3>Factory reset</h3></div><p class="note" style="margin-top:0">Erase all configuration and restore defaults.</p>
          <div class="buttons"><button class="btn danger" id="mtFactory">Factory reset</button></div></div>
      </div>`;
      $('#logSave').onclick = (e) => saveFields(e.target, [logF], 'logNote');
      $('#mtReboot').onclick = () => confirmAction('restart');
      $('#mtFactory').onclick = () => confirmAction('factory');
      return;
    }

    // Firmware tab
    if (!S.status) await refreshStatus();
    const d = S.dev || {}, s = S.status || {};
    let ota;
    if (!s.otaAvailable) ota = '<p class="note" style="margin-top:0">Firmware upload over the web panel is not compiled into this build — flash via USB.</p>';
    else if (!S.authRequired) ota = '<p class="note" style="margin-top:0">Set a Web UI password on the Security page first — firmware upload is refused while the console is unprotected.</p>';
    else if (location.protocol === 'https:') ota = '<p class="note" style="margin-top:0">Firmware upload is only available over plain HTTP (it is refused while the HTTPS redirect is active).</p>';
    else ota = `<input type="file" id="otaFile" accept=".bin" class="hidden"><div class="buttons" style="margin-top:0"><button class="btn" id="otaPick">Upload firmware file…</button></div>
      <div class="progress hidden" id="otaBar"><div id="otaFill"></div></div><div class="saveNote" id="otaNote"></div>`;
    b.innerHTML = `<div class="forms"><div class="form"><div class="formHead"><h3>Firmware</h3></div>${infoRows([['Firmware version', d.fwVersion || '—'], ['Hardware version', d.hwVersion || '—'], ['Web UI version', d.webVersion || '—'], ['Device version', d.devVersion || '—']])}</div>
      <div class="form"><div class="formHead"><h3>Update</h3></div>${ota}</div></div>`;
    const pick = $('#otaPick');
    if (pick) {
      pick.onclick = () => $('#otaFile').click();
      $('#otaFile').onchange = (e) => {
        const f = e.target.files[0]; if (!f) return;
        modal('Upload firmware', `Upload “${f.name}” (${Math.round(f.size / 1024)} KB) and reboot into it? The device is unreachable for a few seconds afterwards.`, 'Upload', false, async () => {
          pick.disabled = true; $('#otaBar').classList.remove('hidden'); note('otaNote', 'Uploading — do not close this page or power off the device…');
          try {
            await uploadFirmware(f, (p) => { $('#otaFill').style.width = Math.round(p * 100) + '%'; });
            note('otaNote', 'Update sent — the device is rebooting.', 'ok'); waitForDevice();
          } catch (err) { note('otaNote', err.message || 'Upload failed.', 'err'); pick.disabled = false; }
          e.target.value = '';
        });
      };
    }
  },
});

function uploadFirmware(file, onProgress) {
  return new Promise((resolve, reject) => {
    const x = new XMLHttpRequest();
    x.open('POST', '/api/system/ota');
    x.setRequestHeader('X-Panel', '1');
    if (authToken) x.setRequestHeader('Authorization', 'Bearer ' + authToken);
    x.upload.onprogress = (e) => { if (e.lengthComputable) onProgress(e.loaded / e.total); };
    x.onload = () => { try { const r = JSON.parse(x.responseText); r.ok ? resolve(r.data) : reject(r.error); } catch (e) { reject({ message: 'Invalid response from device.' }); } };
    x.onerror = () => resolve({ rebooting: true }); // the device reboots mid-response on success — expected
    const fd = new FormData(); fd.append('firmware', file, file.name);
    x.send(fd);
  });
}

// ---------- Diagnostics / About ----------

function diagHtml() {
  const s = S.status || {}, kb = (n) => n === undefined ? '—' : Math.round(n / 1024) + ' KB';
  return `<div class="grid">${metric('Uptime', s.uptimeSec === undefined ? '—' : fmtUptime(s.uptimeSec))}${metric('Free heap', kb(s.freeHeap))}
    ${metric('Wi-Fi RSSI', s.wifiLinked ? s.wifiRssi + ' dBm' : '—')}${metric('Reset reason', s.resetReason || '—')}${metric('MAC address', s.macAddress || '—')}</div>`;
}

Panel.addPage({ id: 'diagnostics', title: 'Diagnostics', icon: '⌗',
  onStatus(s, b) { b.innerHTML = diagHtml(); },
  desc: 'Live diagnostic information for field service and troubleshooting.',
  async render(b) { if (!S.status) await refreshStatus(); b.innerHTML = diagHtml(); },
});
Panel.addPage({ id: 'about', title: 'About', icon: 'ⓘ',
  desc: 'Device, firmware and software information.',
  async render(b) {
    const d = S.dev || {};
    let st = S.status;
    if (!st) { try { st = await refreshStatus(); } catch (e) { st = {}; } }
    const url = st.hostname ? `http://${st.hostname}.local/` : '';
    let qrSvg = '';
    try { if (url && typeof QR !== 'undefined') qrSvg = QR.svg(url, { size: 176 }); } catch (e) { /* QR is optional */ }
    b.innerHTML = `<div class="forms">
      <div class="aboutHero" style="grid-column:1/-1"><a href="${esc(d.website || '#')}" target="_blank"><img class="logoImg" src="logo.png" data-logo alt="${esc(d.vendor || '')}"></a><div><b>${esc(d.deviceId || '')} · ${esc(d.deviceDesc || '')}</b>
      	<small>${esc(d.about || '')}</small></div></div>
      <div class="form"><h3>Versions</h3>${infoRows([['Firmware', d.fwVersion || '—'], ['Hardware', d.hwVersion || '—'], ['Web UI', d.webVersion || '—'], ['Device', d.devVersion || '—']])}</div>
      <div class="form"><h3>Device address</h3>${qrSvg
        ? `<div class="qrBox">${qrSvg}</div><p class="mono qrUrl"><a href="${esc(url)}">${esc(url)}</a></p><p class="note" style="text-align:center">Scan with a phone on the same network to open this console.</p>`
        : '<p class="muted">Address not available.</p>'}</div>
      <div class="form"><h3>Support</h3><p class="txt3">All rights reserved © ${new Date().getFullYear()} ${esc(d.vendor || '')}</p>
      	${d.contact ? `<p><a href="mailto:${esc(d.contact)}?Subject=support%20${encodeURIComponent(d.deviceId || '')}" class="txt3" style="text-decoration:none">${esc(d.contact)}</a></p>` : ''}
				${d.designer ? (d.designerContact ? `<a href="mailto:${esc(d.designerContact)}?Subject=${encodeURIComponent(d.vendor || '')}%20${encodeURIComponent(d.deviceId || '')}" target="_top" style="text-decoration:none"><p class="txt5"><span>designed by ${esc(d.designer)}</span></p></a>` : `<p class="txt5"><span>designed by ${esc(d.designer)}</span></p>`) : ''}</div>
    </div>`;
  },
});
