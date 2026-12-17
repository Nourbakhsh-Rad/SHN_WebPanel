/* Project-specific pages. This is the only web file you normally edit. */
'use strict';

// To hide a built-in page: Panel.removePage('diagnostics');

// A settings page from field descriptors only (keys must exist in the firmware defaults):
Panel.formPage({ id: 'relay', title: 'Relay', icon: '⏻', desc: 'Example project page.',
  fields: [
    { path: 'relay.enabled', label: 'Relay enabled', type: 'toggle' },
    { path: 'relay.pulseMs', label: 'Pulse length', unit: 'ms', type: 'number', min: 10, max: 5000 },
  ] }, 'security');

// A custom page with a firmware action:
Panel.addPage({ id: 'tools', title: 'Tools', icon: '◎', desc: 'Example action button.',
  async render(b) {
    b.innerHTML = '<div class="form"><div class="buttons"><button class="btn primary" id="pulse">Pulse relay</button></div></div>';
    $('#pulse').onclick = () => Panel.action('pulse').then(() => toast('Command sent.'), (e) => toast(e.message, true));
  } }, 'security');
