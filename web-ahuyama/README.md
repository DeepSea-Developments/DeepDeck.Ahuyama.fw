# Ahuyama editor

The ESP32 serves a single local Svelte page at `/`, `/index.html` and `/ahuyama.html`. All three paths share the same gzip data. No CDN, Node runtime or filesystem image is needed on the deck.

## Build

Use Node.js 24. Run these commands from this directory.

```sh
npm ci
npm run check
npm run build
```

Vite clears `dist/` on each build. The packager inlines the JavaScript, CSS and license notices and checks the 96 KiB compressed size limit. Build the [firmware](../BETA2.md) from the repository root after each UI change. ESP-IDF embeds `dist/deepdeck.html.gz` in the application.

## Connect to the deck

Open the local address shown on the deck. Hold both knobs, choose **Edit code** and enter the six digits in the browser. Use a trusted network because the connection is plain HTTP.

- **Home** changes brightness for the active mode. **Lighting** applies mode, color, brightness, speed and saturation as you edit them.
- The first input sends a temporary update to RAM. Subsequent updates are spaced at least 85 ms apart. After 450 ms of inactivity the editor checks the profile revision, saves the latest settings and reads them back. Changing pages flushes the pending save. Wait for **Saved on deck** before disconnecting.
- A failed save keeps the edited value for retry. If another editor saved first, reload the deck settings before editing again.
- **Keymap**, gesture and wake settings on **Device** still use explicit saves. Profile downloads contain private key mappings. They exclude Wi-Fi credentials.

## Networks and local addresses

Use **Device → Manage networks** in the embedded editor to save up to four password-protected 2.4 GHz networks. Scan for nearby access points or type a hidden name. Selecting a saved network reuses its password. To change one, enter the same name and its new password. Use a trusted network because the browser sends settings over local HTTP.

**Test & connect** temporarily disconnects the editor. The deck saves the new settings once it joins the chosen network and gets an IP address. A failed connection returns to the previous working network or the setup hotspot. On startup the deck tries the last confirmed choice first, then cycles through the saved list.

For initial setup or recovery, hold both knobs and open **Wi-Fi setup**. Choose **Start setup** or **Show setup QR**. Scan the QR or join **AHUYAMA** with the hotspot password on the screen. Stay connected even if the phone reports no internet. If the setup prompt does not open, visit [192.168.4.1/setup](http://192.168.4.1/setup). Press the left knob on the QR screen to request an Edit code.

The deck opens setup automatically on first use or after six unsuccessful startup attempts. With saved networks it retries after an unattended minute, or after three idle minutes when configuring. **Stop setup** returns to saved Wi-Fi immediately. With no saved network the hotspot remains available until you connect or stop it. Reopen it from the deck or restart.

Forgetting the current network disconnects the editor and tries the remaining networks. Removing the last one leaves the setup hotspot. Upgrading from single-network firmware keeps the existing entry.

Use **Device → Local address** to choose a short hostname. The initial name is **deepdeck.local**. When two decks request the same name, mDNS adds or increments a suffix such as **deepdeck-2.local**. Check the effective name and numeric IP in **Device info → Wi-Fi** on the deck. If the client cannot resolve .local, use the IP. The deck also supplies the requested hostname when joining a DHCP network. Router support for short names varies. Changing addresses can require a fresh Edit code.

## Deck and display

On Home and Keymap, click the OLED to enlarge its 128 × 64 layout. The first 16 rows are yellow. The layer name and 16 key labels use the blue area below. The diagram previews the selected layer, including unsaved labels. It does not stream temporary messages or lock indicators.

Open **Device → Edit dashboard** to switch between a key grid and a compact layer name and number. Pick a preview layer to assign one of ten icons. Icons follow the layer when you move or duplicate it. Changing the preview layer leaves the active layer on the deck alone. Adjust contrast from 10 to 100% to preview it on the OLED. Cancel restores the saved contrast. If you disconnect, the preview expires after 20 seconds. Save to include the layout, contrast and icons in profile backups. **Restore original dashboard** selects the grid, removes all icons and sets contrast to 80%.

The deck draws these symbols directly on the OLED — ⌘ ⇧ ⌥ ⌃ ♪ ▶ ★ ✎ ⚙ ⌂ ← → ↑ ↓ ↵ ⌫ ⎋. Supported text includes printable ASCII and Latin-1. The preview flags unsupported characters that display as `?`. The preview approximates font shapes and brightness.

Open **Device → Startup logo** to download the current logo or choose a 128 × 64 PNG up to 64 KiB. The browser converts it locally to monochrome against black. Light pixels turn on and transparent pixels stay off. Include both light and dark areas. **Save logo** replaces the startup sequence on the next boot. Choose **Restore built-in** and save to bring both original frames back. The deck stores the 1 KiB bitmap separately from profile backups and undo. Keep a downloaded PNG if you want to move it to another deck.

Click the gesture sensor next to the screen to choose a direction, Near or Far. Click a knob to select its left turn, right turn, press, double press or hold. Select a mapping and save the layer. Use **Device → Test controls** to check the physical input without sending it to your computer.

Hold both knobs to enter settings. Turn the left knob to browse or press it to select. Turn the right knob to page or press it to go back. Open **Device info** for Bluetooth, Wi-Fi and system pages. Use **Bluetooth** to select a saved host, disconnect, pair or forget. Select **Pair new** on the deck before pairing another host and enable Bluetooth on that host. Switching targets a single host for up to 60 seconds. Forgetting a bond may require removing the old DeepDeck entry on the host before pairing again. To leave without changing a selection, go back or wait for the menu timeout.

## Key highlights and idle lighting

In **Lighting**, turn on **Press highlights** to flash the pressed keys over the current effect. Choose a color and a fade of 100–3,000 ms. Repeated presses restart the fade for that key. Other keys and animated effects continue independently. **Off** always stays dark. Highlights and idle timers start disabled on older profiles.

Set **Dim after** and **Turn off after** separately. Both timers count from the last input. Choose **Never** to disable either stage. If both are active, choose an earlier time for dimming. **Dim to** scales each effect’s saved brightness, so 20% dimming on an effect set to 50% gives 10% output. Any key, knob or recognized gesture wakes the LEDs and still runs its assigned action. The OLED has its own standby setting in **Device**.

These options affect the LEDs only. Bluetooth, Wi-Fi and the editor remain available. Full device sleep remains disabled pending hardware wake and power measurements.

## Keymap and macros

Open **Macros** and choose **New macro** or edit a saved one. Name it, add keys and modifiers, then use the arrows to reorder them or × to remove any entry. A chord holds its keys together while pressed. **Save macro** accepts an empty chord to clear a slot while preserving its ID and assignments. Use **Delete macro** to remove an unassigned entry and release its storage. The firmware keeps up to 40 slots, 12 keys per chord and 9 UTF-8 bytes per name.

Choose **Text**, **Keys** or **Pause** to build a sequence that runs once per press. Adding the first step turns an existing held chord into a single tap. Click any step to edit it. Use the icons to move, duplicate or remove it. For a paragraph, start with **Text**. Line breaks press Enter, tabs press Tab, and repeated letters stay intact. Text entry assumes a US English keyboard layout with Caps Lock off. It supports printable ASCII, tabs and line feeds. No Enter is added automatically. Snippets are plain text on the deck and in backups. Never store passwords or secrets.

All sequences share 2,048 bytes. Each step uses three bytes plus one per character or key. A single text step can use 2,045 characters when the pool is empty. Each sequence can have 32 steps, with pauses of 1–10,000 ms and a 30,000 ms total pause limit. The editor shows the remaining capacity as you type.

**Preview** highlights steps without sending input. To verify on a paired computer, save the macro and assign it in **Keymap**. Open **Test with deck** to monitor its status, focus an empty document and use the assigned control. Press any deck key to cancel playback. Stopping the monitor only ends the browser status display. Playback also works with the editor closed. Release held keys before starting. A second trigger, layer change or Bluetooth interruption cancels the sequence. Reconnecting does not resume it.

On **Keymap**, select a key, a knob motion or a wave, then find the macro by name. The Macros filter shows the full chord or a summary of each sequence. Edit labels and colors, review changes and choose **Save edits**. **Mouse** includes horizontal scroll and three pointer speeds. **Lights** provides seven local controls including toggle, effect changes, speed and brightness.

**Device → Test controls** collects up to 32 distinct inputs during a 60-second pause in shortcut output. Release all controls before starting. The deck ends the test automatically even if the browser disconnects. Memory, restart and storage details appear below the test.

An idle editor checks the deck every 12 seconds and when the tab becomes visible. It refreshes a clean view and preserves the selected layer when possible. A conflicting save leaves your draft open. Record changes you want to keep before reloading. There is no automatic merge.

See the [classic editor migration checklist](MIGRATION.md) for coverage and limitations.

## Advanced actions

Open **Keymap**, select a physical key and choose **Advanced actions**. Choose a preset or start a new definition. **Save & assign** writes the definition and its key assignment in one revision. **Save action** edits the shared definition without changing assignments. **Unassign key** clears the selected position. Remove every assignment before deleting a shared action or the last Leader sequence.

- **Tap Dance** supports 10 definitions with up to six unique counts from 1 to 255 each. The interval is 100–1,000 ms after release. One final count runs when the interval ends or another key is pressed. A layer switch cancels a pending count. Unlisted counts do nothing.
- **Mod-Tap** supports 15 definitions. A release before the 100–1,500 ms threshold sends the tap once. A second key press starts the keyboard hold immediately for a chord. Releasing the physical key, changing the profile or switching layers ends its hold. A separately held modifier remains active.
- **Leader Key** supports 15 shared sequences of 1–10 positions. Enter the positions in order, following the numbered OLED hints. Press the leader again to cancel. Sequences using that leader’s own position cannot run from it. Invalid input, a layer switch or 300–5,000 ms of inactivity ends entry. No sequence can duplicate or be the prefix of another. Captured positions stay off the host.

Tap and sequence results can be keyboard keys, media controls or saved macros. Holds use keyboard keys, including modifiers. Names allow 12 UTF-8 bytes. A v3 profile carries the definitions, timing and assignments through backup, restore and undo. Older backups read the deck’s original supported definitions. Unsupported legacy entries remain in the original storage and stay inactive.

## Gestures

Choose **Device → Gestures** to set the mode and sensitivity for all layers. **Keymap → Gestures** holds the six actions for the layer you are editing. **Simple** runs each assigned gesture once. Existing profiles keep Simple on upgrade. Fresh setups start in **Compound**, which waits for the return stroke. Left then Right runs Left. The same pattern works in reverse and up or down. Near and Far assignments stay saved for Simple. Wake on approach remains independent.

Compound starts with an 800 ms return window and 500 ms cooldown. The adjustable ranges are 300–2,000 ms and 100–1,500 ms. Enable the deck prompt for a reminder of the expected return. A wrong return or timeout cancels the action. A knob movement, layer switch, sensor fault, profile update or Bluetooth input reset also cancels a pending stroke. Move the hand away before the next pair. A cleared interrupt and two proximity readings below 12 allow rearming after cooldown.

If the sensor keeps seeing an object for two seconds, the deck pauses recognition. Clear the area above the sensor. Two low readings allow it to reinitialize without replaying old samples. The Device page distinguishes this condition from a disconnected sensor.

Use **Device → Test controls** to watch the latest four steps in order. The grid shows raw directions, including inactive gestures. A match means recognition succeeded even if the direction is unassigned. Testing suspends shortcuts until Stop or the 60-second deadline. Settings and mappings travel in the full profile backup. A single layer export carries its six mappings only.

The timing and sensitivity defaults are starting points. Check continuous and separated waves, knob reaches and ordinary typing on the actual sensor before choosing thresholds. The automated tests use simulated sensor readings and browser responses.

## Layers

On **Home**, select a layer to view or edit it. **Switch on deck** separately activates an enabled layer for the current session. A reboot starts with the first enabled layer. If a physical control switches layers during editing, the **On deck** indicator follows the deck while your selection stays put.

Open **Manage layers** to create a blank layer, duplicate one, rename, enable, disable or delete it. Drag a row onto its destination or use the selected layer’s up and down buttons. The device keeps 10 slots, requires at least one enabled layer and accepts up to 14 UTF-8 bytes per name. Reordering preserves the active layer by ID. Disabling or deleting it selects the first enabled layer. An older firmware without management support still allows browsing.

## Share one layer

On **Home → Manage layers**, choose **Export layer**, inspect the 32 assignments and macro chords, then choose **Download layer**. Review custom labels and shortcuts before sharing. Use **Import layer** on the receiving deck to inspect the file locally. Resolve any blockers, choose a unique name and confirm **Add layer**. It occupies a free slot with a new ID and keeps the source layer’s enabled state. Existing layers and macros stay intact. Cancel the preview to make no change, or use one-step undo immediately after import to remove the new layer.

A `.ddlayer` file is UTF-8 JSON, up to 8 KiB. Version 1 uses `format: "deepdeck-layer"`, `version: 1`, `layer` and `macros`. The layer contains the same fields as the layer API’s GET response, without a UUID. Each referenced macro has an ID (`id`), `name` and ordered HID usages (`key`). The importer matches the exact chord, preferring the same name when multiple slots match. If there is no unique match, create or rename a macro on the receiving deck before trying again. The device validates the resolved references against its saved chords during import.

Device-specific advanced actions and text sequences cannot be shared in this format. Unsupported bindings block transfer and identify the control to change. No network credentials, Bluetooth bonds, browser approvals or unrelated layers are included.

## Snapshot history

In **Device → Profile backup → Snapshot history**, choose **Save snapshot** to keep the current saved profile in this browser. No snapshots are created automatically. The list shows the timestamp, firmware version, revision and layer count. **Preview snapshot** asks the connected deck to check the saved file before offering a restore. A confirmed restore creates a new profile revision. **Download** exports the original `.ddp` file. Deleting a snapshot requires confirmation and affects the browser copy only.

The newest five snapshots share a single IndexedDB store per browser profile and site address, including protocol and port. Saving a sixth removes the oldest in the same transaction. A failed save keeps the previous five. One current profile occupies 7,520 bytes, so five require 37,600 bytes plus browser metadata. Saving uses a profile download and consumes no additional ESP32 flash writes. The device keeps its separate one-step undo.

Snapshots contain private mappings and macros. Wi-Fi credentials, browser approvals and Bluetooth bonds are excluded. The browser holds these files without extra encryption and keeps them after sign-out or a deck reboot. Avoid saving on shared computers or temporary network addresses that another device might reuse. Changing browser or deck address starts a separate list. Clearing site data, private browsing and storage eviction can erase local copies. Download important backups separately.

## Test

Use Python 3.11, Playwright for Python and Chrome. Run from this directory after building the page.

```sh
python -m pip install playwright==1.66.0
python tools/test_editor.py
python tools/test_energy.py
python tools/test_display.py
python tools/test_macros.py
python tools/test_layers.py
python tools/test_waves.py
python tools/test_advanced.py
python tools/test_history.py
python tools/check_image.py ../build/DeepDeck.bin
```

The optional firmware API tests use ESP-IDF’s cJSON parser. From the firmware root, run `DD_HOST_CJSON="$IDF_PATH/components/json/cJSON" python3 tests/host.py` with ESP-IDF 5.5 installed.

The browser suite uses a simulated deck. It checks responsive layouts, sign-in, editing, lighting request ordering, Wi-Fi setup, backup and errors.

For a compatible deck on the LAN, replace `DECK_IP` with the address from the display.

```sh
python tools/test_live.py DECK_IP
python tools/preview.py DECK_IP --port 4187
```

The first command checks the sign-in screen with GET requests only. The second serves the local build at [127.0.0.1:4187](http://127.0.0.1:4187/) and forwards supported requests to the physical deck. **Changes in the preview are real.** The bridge keeps one temporary session in memory. Use the embedded page for remembered access and Wi-Fi setup. Sign out and stop it with Ctrl+C when done.

After installing the matching firmware, `python tools/test_embedded.py DECK_IP` checks the served bytes, aliases and sign-in screen. `python tools/test_hardware.py DECK_IP` prompts for the Edit code in Chrome, checks the signed-in views on an existing Wi-Fi network and signs out. It blocks profile and lighting writes.
