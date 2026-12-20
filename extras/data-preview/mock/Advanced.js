/* Sample data for the Advanced example. addDefaults() -> config, onStatus() -> status. */
window.MOCK = {
  auth: false,
  device: { deviceId: 'ADV', deviceName: 'Climate Controller', deviceDesc: 'Offline preview', about: 'Offline preview.', vendor: 'Vendor', designer: 'Your Name', designerContact: 'you@example.com', fwVersion: '1.0.0', hwVersion: '1.0',
    webVersion: '1.0.0', devVersion: '1.0', hasEthernet: false, minPassword: 6, secrets: ['network.wifiPass', 'device.apPassword'] },
  config: {
    network: { ethDhcp: true, wifiSsid: 'Office-WiFi', wifiDhcp: true },
    security: { webUiPasswordEnabled: false, webUiUsername: 'admin', webUiTlsEnabled: false },
    system: { logLevel: 3 },
    device: { name: 'climate-01' },
    control: { mode: 'manual', setpoint: 24, hysteresis: 1, sampleSec: 2 },
    outputs: { fanEnabled: true, heaterEnabled: true, auxEnabled: true, activeLow: false },
  },
  status: { hostname: 'climate-01', macAddress: 'AA:BB:CC:11:22:33', wifiLinked: true, wifiRssi: -58,
    wifi: { ip: '192.168.1.20', mask: '255.255.255.0', gateway: '192.168.1.1', dns: '192.168.1.1' },
    uptimeSec: 93784, freeHeap: 180000, resetReason: 'Power on', otaAvailable: false,
    cards: [{ label: 'Temperature', value: '23.4 °C', sub: 'Setpoint 24.0 °C', kind: 'ok' }, { label: 'Humidity', value: '46 %', sub: 'Manual mode' }],
    info: [['Sensor', 'Simulated']],
    climate: { temperature: 23.4, humidity: 46, setpoint: 24, auto: false,
      outputs: [{ name: 'Fan', on: false, enabled: true }, { name: 'Heater', on: true, enabled: true }, { name: 'Aux', on: false, enabled: true }],
      history: [22, 22.3, 22.7, 23, 23.2, 23.1, 23.3, 23.4], events: [[120, 'Heater on'], [1, 'Started']] },
  },
  scan: [{ ssid: 'Office-WiFi', rssi: -52, secure: true }, { ssid: 'Guest', rssi: -71, secure: false }],
  onAction(name, data) {
    const c = this.status.climate;
    if (name === 'set_output') c.outputs[data.id].on = data.on;
    if (name === 'clear_log') c.events = [];
  },
};
