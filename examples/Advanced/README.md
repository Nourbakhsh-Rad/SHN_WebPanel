# Advanced example: climate controller

Runs on a bare ESP32; the sensor is simulated.

| File | Purpose |
|---|---|
| `Advanced.ino` | Panel setup, validation, Wi-Fi, factory reset button |
| `Controller.h/.cpp` | Application logic, independent of the web server |
| `data/app.js` | Settings pages built from field descriptors |
| `data/climate.js` | Custom page: live values, outputs, chart, event log |

1. Upload the `data` folder to LittleFS, then upload the sketch.
2. Join the Wi-Fi network `climate-01` (password `change-me-123`) and open `http://192.168.4.1`.
3. Change the access point password on the **Device** page and set a panel password on **Security**.

Optional relay outputs: fan GPIO25, heater GPIO26, aux GPIO27.
Hold BOOT for 10 seconds to restore factory settings.
