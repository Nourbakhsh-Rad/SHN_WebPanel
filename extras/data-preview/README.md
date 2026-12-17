# Offline preview

Open `preview-Basic.html` or `preview-Advanced.html` in a browser. No server or ESP32 is needed.

- Edit files in `examples/<name>/data`, then reload the page.
- Sample settings and status values are in `mock/<name>.js`.
- After changing an `index.html`, run `python extras/data-preview/make_preview.py`.
- Saved settings and actions are printed in the browser console.

The preview does not run firmware. Test validation, login, reboot and OTA on a device.
