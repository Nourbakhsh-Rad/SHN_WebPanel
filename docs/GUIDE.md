# SHN_WebPanel user guide

## 1. Web files

Each sketch has a `data` folder that is uploaded to LittleFS. Edit only `app.js` and your own `*.js` files.
`panel-core.js`, `panel-pages.js`, `style.css`, `qr.js` and `index.html` belong to the library.

For a new project, copy `examples/Basic/data` next to your sketch (PlatformIO: the project root).
Add each extra script to `index.html` **before** `app.js`, and keep file names short.

## 2. Firmware skeleton

```cpp
SHNWebPanel panel;

void setup() {
  panel.addDefaults(R"({"motor":{"speed":50,"mode":"auto","invert":false}})");
  panel.onApply(applySettings);      // and the other registrations
  PanelInfo info;
  info.deviceName = "Motor Box";
  panel.begin(info);

  JsonDocument cfg;
  panel.getConfig(cfg);
  applySettings(cfg);                // onApply is not called at boot
  startMyNetwork(cfg);               // your code, see the examples
  panel.startServer("motorbox");
}

void loop() { panel.loop(); }
```

Call every `add...`, `on...` and `requireReboot` **before** `begin()`.

### Device information, links and credits

All texts and links that identify the device come from `PanelInfo` (set before `begin()`). Nothing needs to be edited in the web files.

| Field | Shown in |
|---|---|
| `deviceId`, `deviceName`, `deviceDesc` | header, sign-in screen, About, System |
| `vendor` | About, footer line (`All rights reserved © year vendor`) |
| `website` | link on every logo and on the About logo (no link if empty) |
| `contact` | support e-mail on About (hidden if empty) |
| `about` | description on About |
| `designer`, `designerContact` | credit line `designed by ...` on About; the name links to the e-mail address if given. Default: Sh. Nourbakhsh Rad; set `designer = ""` to hide the line |
| `fwVersion`, `hwVersion`, `webVersion`, `devVersion` | About and System |
| `hasEthernet` | shows the Ethernet settings |

The logos are `data/logo.png`, `data/logo-day.png` (light theme) and `data/icon.png`. Avoid long `delay()` calls in `loop()`.

## 3. Settings

Every key must be declared in `addDefaults`; unknown keys are ignored.

- Types: number, string, boolean and nested objects. Arrays are not supported.
- Do not change the type of a key in a later firmware version; use a new name.
- `network`, `security` and `system` already exist.

```cpp
// Runs in the server task: only check values here.
panel.onValidate([](const JsonDocument &c, String &error) {
  int speed = c["motor"]["speed"];
  if (speed < 0 || speed > 100) { error = "Speed must be 0-100."; return false; }
  return true;
});

// Runs in loop() after a successful save.
void applySettings(const JsonDocument &cfg) { int speed = cfg["motor"]["speed"]; }
```

- `panel.requireReboot("motor")`: changes in this section apply after a reboot.
- `panel.addSecret("mqtt.password")`: never sent to the browser; an empty field keeps the saved value.

## 4. A settings page

```js
Panel.formPage({
  id: 'motor', title: 'Motor', icon: '⚙', desc: 'Motor settings.',
  fields: [
    { path: 'motor.speed', label: 'Speed', type: 'number', min: 0, max: 100, unit: '%' },
    { path: 'motor.mode', label: 'Mode', type: 'select', options: [['auto', 'Automatic'], ['manual', 'Manual']] },
    { path: 'motor.invert', label: 'Reverse direction', type: 'toggle' },
  ],
}, 'security');
```

The second argument places the page before another one; without it the page is added last.

| `type` | Useful properties |
|---|---|
| `text` | `required`, `maxLen`, `placeholder` |
| `password` | `placeholder`, `hint` |
| `number` | `min`, `max`, `step`, `unit` |
| `select` | `options`; `num: true` for numeric values, `bool: true` for booleans |
| `toggle` | `hint` |
| `terminator` | a single character such as `\n` |

All fields accept `hint` and `validate: (value) => 'error text'` (empty string means valid).

## 5. Custom pages, tabs, live values and actions

```cpp
panel.onStatus([](JsonObject s) { s["rpm"] = readRpm(); });
panel.onAction("jog", [](JsonVariantConst d) { jog(d["steps"] | 0); });
```

```js
Panel.addPage({
  id: 'jogging', title: 'Jog', icon: '▶', desc: 'Manual control.',
  tabs: [['live', 'Live'], ['move', 'Move']],
  async render(el) {
    if (S.tab.jogging === 'move') {
      el.innerHTML = '<div class="form"><div class="buttons"><button class="btn primary" id="jog">Jog 10 steps</button></div></div>';
      $('#jog').onclick = () => Panel.action('jog', { steps: 10 })
        .then(() => toast('Sent.'), (e) => toast(e.message, true));
      return;
    }
    const s = S.status || await refreshStatus();
    el.innerHTML = `<div class="grid">${metric('RPM', s.rpm ?? '-')}</div>`;
  },
  onStatus(s, el) {
    if (S.tab.jogging === 'live') el.innerHTML = `<div class="grid">${metric('RPM', s.rpm ?? '-')}</div>`;
  },
}, 'security');
```

- `render` runs when the page or a tab is opened.
- `onStatus` runs about every 2.5 s. Do not rebuild input fields there.
- A successful action reply only means "queued". Report results through the status.
- Pass any dynamic text through `esc()` before putting it into HTML.

To build a form inside a custom page:

```js
async render(el) {
  const cfg = await loadConfig();
  const fields = [{ path: 'motor.speed', label: 'Speed', type: 'number', min: 0, max: 100 }];
  el.innerHTML = `<div class="form"><div class="fgrid">${fieldsHtml(fields, cfg)}</div></div>` + saveBar('mSave', 'mNote');
  $('#mSave').onclick = (e) => saveFields(e.target, fields, 'mNote');
}
```

Helpers: `toast(message, isError)`, `modal(title, text, okLabel, danger, onOk)`, `metric`, `badge(text, kind)`,
`callout(html)`, `infoRows(rows)`, `api.get(path)`, `api.post(path, body)`, `render()`.
`kind` is `ok`, `warn`, `off` or `info`.

## 6. Dashboard cards and device information (no JavaScript)

```cpp
panel.onStatus([](JsonObject s) {
  JsonObject card = s["cards"].to<JsonArray>().add<JsonObject>();
  card["label"] = "Motor"; card["value"] = "Running"; card["sub"] = "1200 rpm"; card["kind"] = "ok";

  JsonArray row = s["info"].to<JsonArray>().add<JsonArray>();
  row.add("Serial number"); row.add("SN-0001");
});
```

Only one `onStatus` callback can be registered; fill everything in it.

## 7. Removing and replacing pages

`Panel.removePage('diagnostics');` hides a page. To replace one, remove it and add your own. Page ids must be unique.

## 8. Ethernet

Set `info.hasEthernet = true`, start Ethernet in your code and fill `ethLinked` and `eth.ip`, `eth.mask`,
`eth.gateway`, `eth.dns` in `onStatus`.

## 9. Security and options

- Set a panel password on the Security page and change any example access point password.
- Or let the device start protected: call `panel.setDefaultPassword("...")` before `panel.begin()`. A device without a password then starts with sign-in on and that password, and the first sign-in must replace it (every other request gets HTTP 403 until then). Factory reset restores the default. This also applies to a device that is updated from firmware without a password.
- HTTPS is enabled on the same page and needs a reboot. The certificate is self-signed, so browsers warn.
- OTA: set `SHN_PANEL_OTA` to 1 in `src/SHNPanelConfig.h`. It requires a panel password and plain HTTP.
- Limits: 12 actions, 7 extra secrets, 5 extra reboot sections, 4 KB request body.

## 10. Troubleshooting

| Problem | Likely cause |
|---|---|
| "Not found" in the browser | The `data` folder was not uploaded |
| A field is empty or not saved | The key is missing from `addDefaults` |
| "Wrong type for ..." | The web field type differs from the default (for example `num: true` is missing) |
| Blank page | A script error; check the browser console |
| "Unknown endpoint" on an action | `onAction` was not registered |
