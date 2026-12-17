# Ahuyama editor

The ESP32 serves a single local Svelte page at `/`, `/index.html` and `/ahuyama.html`. All three paths share the same gzip data. No CDN, Node runtime or filesystem image is needed on the deck.

## Build

Use Node.js 24. Run these commands from this directory.

```sh
npm ci
npm run check
npm run build
```

Vite clears `dist/` on each build. The packager inlines the JavaScript, CSS and license notices and checks the 75 KiB compressed size limit. Build the [firmware](../BETA2.md) from the repository root after each UI change. ESP-IDF embeds `dist/deepdeck.html.gz` in the application.

## Connect to the deck

Open the local address shown on the deck. Hold both knobs, choose **Edit code** and enter the six digits in the browser. Use a trusted network because the connection is plain HTTP.

- **Home** changes brightness for the active mode. **Lighting** applies mode, color, brightness, speed and saturation as you edit them.
- The first input sends a temporary update to RAM. Subsequent updates are spaced at least 85 ms apart. After 450 ms of inactivity the editor checks the profile revision, saves the latest settings and reads them back. Changing pages flushes the pending save. Wait for **Saved on deck** before disconnecting.
- A failed save keeps the edited value for retry. If another editor saved first, reload the deck settings before editing again.
- **Keymap** and wake settings on **Device** still use explicit saves. Wi-Fi setup is available in hotspot mode and requires confirmation before restart. Profile downloads contain private key mappings.

## Layers

On **Home**, select a layer to view or edit it. **Switch on deck** separately activates an enabled layer for the current session. A reboot starts with the first enabled layer. If a physical control switches layers during editing, the **On deck** indicator follows the deck while your selection stays put.

Open **Manage layers** to create a blank layer, duplicate one, rename, enable, disable or delete it. Drag a row onto its destination or use the selected layer’s up and down buttons. The device keeps 10 slots, requires at least one enabled layer and accepts up to 14 UTF-8 bytes per name. Reordering preserves the active layer by ID. Disabling or deleting it selects the first enabled layer. An older firmware without management support still allows browsing.

## Test

Use Python 3.11, Playwright for Python and Chrome. Run from this directory after building the page.

```sh
python -m pip install playwright==1.66.0
python tools/test_editor.py
python tools/test_layers.py
python tools/check_image.py ../build/DeepDeck.bin
```

The browser suite uses a simulated deck. It checks responsive layouts, sign-in, editing, lighting request ordering, Wi-Fi setup, backup and errors.

For a compatible deck on the LAN, replace `DECK_IP` with the address from the display.

```sh
python tools/test_live.py DECK_IP
python tools/preview.py DECK_IP --port 4187
```

The first command checks the sign-in screen with GET requests only. The second serves the local build at [127.0.0.1:4187](http://127.0.0.1:4187/) and forwards supported requests to the physical deck. **Changes in the preview are real.** The bridge keeps one session in memory. Sign out and stop it with Ctrl+C when done.

After installing the matching firmware, `python tools/test_embedded.py DECK_IP` checks the served bytes, aliases and sign-in screen. `python tools/test_hardware.py DECK_IP` prompts for the Edit code in Chrome, checks the signed-in views on an existing Wi-Fi network and signs out. It blocks profile and lighting writes.
