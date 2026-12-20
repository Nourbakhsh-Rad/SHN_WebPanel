/* Sample data for the Basic example. addDefaults() -> config, onStatus() -> status. */
window.MOCK = {
  auth: false,
  device: { deviceId: 'DEMO', deviceName: 'Web Panel', deviceDesc: 'Offline preview', about: 'Offline preview.', vendor: 'Vendor', designer: 'Your Name', designerContact: 'you@example.com', fwVersion: '1.0.0', hwVersion: '1.0',
    webVersion: '1.0.0', devVersion: '1.0', hasEthernet: false, minPassword: 6, secrets: ['network.wifiPass'] },
  config: {
    network: { ethDhcp: true, wifiSsid: 'Office-WiFi', wifiDhcp: true },
    security: { webUiPasswordEnabled: false, webUiUsername: 'admin', webUiTlsEnabled: false },
    system: { logLevel: 3 },
    relay: { enabled: true, pulseMs: 500 },
  },
  status: { hostname: 'shn-panel', macAddress: 'AA:BB:CC:11:22:33', wifiLinked: true, wifiRssi: -58,
    wifi: { ip: '192.168.1.20', mask: '255.255.255.0', gateway: '192.168.1.1', dns: '192.168.1.1' },
    uptimeSec: 93784, freeHeap: 180000, resetReason: 'Power on', otaAvailable: false,
    cards: [{ label: 'Relay', value: 'Off', kind: 'ok' }],
  },
  scan: [{ ssid: 'Office-WiFi', rssi: -52, secure: true }, { ssid: 'Guest', rssi: -71, secure: false }],
};
