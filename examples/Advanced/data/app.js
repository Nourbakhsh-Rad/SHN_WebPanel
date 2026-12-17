/* Settings pages of the climate controller (field descriptors only). */
'use strict';

Panel.formPage({ id: 'control', title: 'Control', icon: '◎', desc: 'Automatic temperature control.',
  fields: [
    { path: 'control.mode', label: 'Mode', type: 'select', options: [['auto', 'Automatic'], ['manual', 'Manual']] },
    { path: 'control.setpoint', label: 'Setpoint', type: 'number', min: 5, max: 40, step: 0.5, unit: '°C' },
    { path: 'control.hysteresis', label: 'Hysteresis', type: 'number', min: 0.2, max: 5, step: 0.1, unit: '°C' },
    { path: 'control.sampleSec', label: 'Sample interval', type: 'number', min: 1, max: 60, unit: 's' },
  ] }, 'security');

Panel.formPage({ id: 'outputs', title: 'Outputs', icon: '⏻', desc: 'Which outputs are fitted.',
  fields: [
    { path: 'outputs.fanEnabled', label: 'Fan', type: 'toggle' },
    { path: 'outputs.heaterEnabled', label: 'Heater', type: 'toggle' },
    { path: 'outputs.auxEnabled', label: 'Aux', type: 'toggle' },
    { path: 'outputs.activeLow', label: 'Active-low relay board', type: 'toggle' },
  ] }, 'security');

Panel.formPage({ id: 'device', title: 'Device', icon: '▣', desc: 'Changes here restart the device.',
  fields: [
    { path: 'device.name', label: 'Host name', type: 'text', required: true, maxLen: 31,
      validate: (v) => (/^[A-Za-z0-9-]+$/.test(v) ? '' : "Letters, digits and '-' only.") },
    { path: 'device.apPassword', label: 'Access point password', type: 'password', placeholder: 'Unchanged',
      validate: (v) => (v && (v.length < 8 || v.length > 63) ? '8 to 63 characters.' : '') },
  ] }, 'security');
