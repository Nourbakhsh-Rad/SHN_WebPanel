/* Custom page with tabs, live values, a chart, action buttons and a confirm dialog. */
'use strict';

(function () {
  function chart(values) {
    if (values.length < 2) return '<p class="note">Collecting samples…</p>';
    const lo = Math.min(...values) - 0.5, hi = Math.max(...values) + 0.5;
    const points = values.map((v, i) => `${(i / (values.length - 1)) * 300},${100 - ((v - lo) / (hi - lo)) * 100}`).join(' ');
    return `<div class="form"><svg viewBox="0 0 300 100" preserveAspectRatio="none" style="width:100%;height:220px">
      <polyline points="${points}" fill="none" stroke="var(--pb)" stroke-width="2" vector-effect="non-scaling-stroke"/></svg>
      <p class="note">${lo.toFixed(1)} to ${hi.toFixed(1)} °C, last ${values.length} samples</p></div>`;
  }

  const views = {
    live: (c) => `<div class="grid">${metric('Temperature', c.temperature + ' °C')}${metric('Humidity', c.humidity + ' %')}
      ${metric('Setpoint', c.setpoint + ' °C')}</div>`,
    outputs: (c) => `<div class="form">${c.auto ? '<p class="note">Switch to Manual on the Control page to use these buttons.</p>' : ''}
      <div class="buttons">${c.outputs.map((o, i) => `<button class="btn ${o.on ? 'primary' : ''}" data-output="${i}" data-on="${!o.on}"
        ${c.auto || !o.enabled ? 'disabled' : ''}>${esc(o.name)}: ${o.on ? 'On' : 'Off'}</button>`).join('')}</div></div>`,
    history: (c) => chart(c.history),
    log: (c) => `<div class="form">${c.events.length ? infoRows(c.events.map(([sec, text]) => [sec + ' s', text])) : '<p class="note">No events.</p>'}
      <div class="buttons"><button class="btn danger" id="clearLog">Clear log</button></div></div>`,
  };

  function draw(status, el) {
    if (!status || !status.climate) return;
    el.innerHTML = views[S.tab.climate](status.climate);
    el.querySelectorAll('[data-output]').forEach((b) => {
      b.onclick = () => Panel.action('set_output', { id: Number(b.dataset.output), on: b.dataset.on === 'true' })
        .catch((e) => toast(e.message, true));
    });
    const clear = el.querySelector('#clearLog');
    if (clear) clear.onclick = () => modal('Clear log', 'Delete all events?', 'Clear', true,
      () => Panel.action('clear_log').then(() => toast('Log cleared.'), (e) => toast(e.message, true)));
  }

  Panel.addPage({ id: 'climate', title: 'Climate', icon: '≈', desc: 'Live values and manual control.',
    tabs: [['live', 'Live'], ['outputs', 'Outputs'], ['history', 'History'], ['log', 'Log']],
    async render(el) { draw(S.status || await refreshStatus(), el); },
    onStatus: draw,
  }, 'network');
})();
