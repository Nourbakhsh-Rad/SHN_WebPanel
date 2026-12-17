# SHN_WebPanel

A modular web configuration panel for ESP32. You declare your settings and pages; the library handles the rest.

## Features

- Sign-in with PBKDF2 password hashing, sessions and lockout
- HTTP, plus optional HTTPS with a certificate generated on each device
- Settings stored in NVS with type checking and your own validation
- Dashboard, Network, Security, System, Diagnostics and About pages
- Wi-Fi scan, reboot, factory reset and optional OTA update
- Day and night theme, with an offline browser preview

## Requirements

ESP32 (Arduino core 3.x, tested with 3.0.7) and [ArduinoJson](https://arduinojson.org) 7.

## Installation

- **Arduino IDE:** download the repository as ZIP, then *Sketch > Include Library > Add .ZIP Library*. Uploading the web files needs the LittleFS uploader plugin.
- **PlatformIO:** add the repository URL to `lib_deps` and set `board_build.filesystem = littlefs`.

## Quick start

1. Open *File > Examples > SHN_WebPanel > Basic* and save a copy.
2. Upload its `data` folder to LittleFS, then upload the sketch.
3. Join the Wi-Fi network `shn-panel` (password `12345678`) and open `http://192.168.4.1`.

Change the example password and set a panel password before real use.

## Examples

| Example | Shows |
|---|---|
| [Basic](examples/Basic) | One setting group, one card, one action |
| [Advanced](examples/Advanced) | Validation, secrets, reboot settings, custom pages, chart, event log |

## Documentation

- [User guide](docs/GUIDE.md): settings, pages, actions and status
- [Offline preview](extras/data-preview/README.md)

## Repository layout

    src/          library source
    examples/     sketches, each with its own web data folder
    extras/web/   shared web core (edit here, then run extras/tools/sync_web.py)
    extras/       offline preview and tools
    docs/         documentation

## License

[MIT](LICENSE)
