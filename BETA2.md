# Phoenix 0.7.0 RC2 development

Build for the original ESP32 Ahuyama with ESP-IDF 5.1.1, the checked-in sdkconfig, dependencies.lock and original single-app partition table. First run `npm ci` and `npm run build` in `web-ahuyama`. The application embeds [the Svelte editor](web-ahuyama/README.md) at `/`. No SPIFFS, bootloader or partition update is needed on a compatible beta 1 bench deck.

Run `python3 tests/host.py` with Ubuntu 24.04 and GCC 13. Use `DD_HOST_CJSON="$IDF_PATH/components/json/cJSON" python3 tests/host.py` to include JSON endpoint tests. CI pins that same parser revision. This extracts types and constants from the shipped headers, builds the production report and profile functions with GCC static analysis, and runs gcov, AddressSanitizer and UBSan with an in-memory flash adapter. It covers synthetic storage errors, 1,000 edit cycles, active-ID selection, duplicate actions, held keys and invalid mappings. Hardware scheduling and actual flash power loss require separate tests.

Build the normal application with `idf.py -B build -DDEEPDECK_BENCH=OFF build` and check it with `python3 tests/image.py owner build/DeepDeck.bin`. Build a temporary fixture separately with `idf.py -B build-test -DDEEPDECK_BENCH=ON build`. Verify with `python3 tests/image.py fixture build-test/DeepDeck.bin`. Only use that second image on an isolated development board. Its USB testing commands include session approval and synthetic keyboard input. Never distribute it. Release builds contain none of these commands.

See the [verification matrices](TEST-MATRIX.md) for automated results and physical checks.

The root version.txt supplies the ESP-IDF descriptor, API version and embedded editor gate. The isolated fixture appends T. Run `python3 tests/package.py build/DeepDeck.bin dist` to create the owner ZIP with checksums. Rebuild the editor before both applications if the version changes.

For a deck without a configured network, run `python3 tests/board.py --port PORT --usb-only` with the isolated fixture. It sends 32 fixed actions and a held-key combination to a private queue under five conditions. This briefly simulates peripheral faults. Keep hands clear until the test completes. If interrupted, reboot into the normal image.

To test manual disconnection on a paired fixture, run `python3 tests/ble_pause.py --port PORT`. Keep the host nearby with Bluetooth enabled. The script requests a temporary pause, checks the roster for twelve seconds, then requests the same host again. Verify input separately after reconnect. Never use a real pairing to automate a destructive forget test.

## Profile v4

New builds migrate layers, palettes, macros, RGB, proximity and OLED timeout once. The original namespaces are retained. Each profile has two alternating NVS slots, monotonically increasing generations and CRC32. The highest valid generation wins. A prior valid generation enables one-level undo. Always export a backup with the **old** firmware before upgrading. An older app may see a stale slot or its original legacy settings. Editing on it could overwrite a newer slot.

The 7,584-byte v4 .ddp includes the v3 data (macros, text, advanced controls and assignments), OLED layout, per-layer icons, contrast, highlights and LED idle timers. Treat backups as private. Wi-Fi credentials, BLE bonds, browser approvals and startup artwork are separate. Versions 1 (4,228 bytes), 2 (4,368 bytes) and 3 (7,520 bytes) are checksum-checked and upgraded in memory. The first edit writes v4 to the alternate slot. New display settings default to the grid and 80% contrast. Idle stages and highlights start disabled. Mapping reset clears layer icons with the layers but keeps global display and lighting preferences.

### Macro programs

Authenticated `GET /api/macros` returns the saved slots and device limits. Each slot stores a held chord in `key` or a sequence in `program` with an empty `key` array. The API uses standard base64 for the program. Each step starts with an opcode and a little-endian 16-bit value. Text (1) and simultaneous key taps (3) use the value as the byte length followed by US keyboard text or HID usages. Pause (2) uses the value as a duration in milliseconds. A 2,048-byte contiguous pool holds all programs in slot order. Each slot has a 16-bit length. Replacing or deleting a sequence compacts the pool. Send `program: ""` to replace a sequence with a chord or `{"keycode": 509, "remove": true}` via PUT to remove an unused slot. Mapping IDs remain stable.

The main input task queues one character or chord and its release together. Consecutive taps have at least 30 ms spacing. Delays add to that spacing. Playback waits for the keyboard queue to drain before each step and cancels after a 300 ms stall or two minutes overall.

The deck copies the active sequence once and plays it locally. A key press during playback cancels it and consumes that press. A repeated program trigger, diagnostic input capture, menu entry, layer change or Bluetooth interruption also cancels playback. The deck refuses to begin while keys are held. No web request starts playback. The authenticated health field `programEvent` packs an event counter in bits 12–31, the macro ID in 2–11 and the result in bits 0–1 (1 running, 2 completed, 3 cancelled).

## Operation

Hold both knobs and choose **Edit code**. Sign in with the six digits within two minutes. The code works once, with at most five attempts. Check **Remember this browser** on a private computer to stay signed in at the same deck address across restarts. The cookie lasts up to a year. The deck keeps the last four approvals until revoked or displaced, using SHA-256 digests in a separate NVS namespace. Backups, imports and undo do not change trust. Uncheck the box to use a single temporary session for 15 minutes or until restart.

**Sign out** revokes this browser. **Forget browsers → Forget all** on the deck revokes all approvals, including a lost browser. Only version, sign-in state and static editor files are available before signing in. The connection uses plain HTTP. Use a trusted local network.

For API tests, start control testing with all controls released. The 60-second mode suppresses mapped input. Keys are 1–16 in row order. IDs 17–21 and 22–26 are left and right clockwise, counterclockwise, press, hold and double press. IDs 27–32 are up, down, left, right, near and far. During an authorized test the health API returns the latest event, a sequence counter, a 32-bit seen mask and up to eight ordered wave events. The mask tracks distinct inputs across polls. Pace repeated actions to observe them individually. A new test starts with a clear mask. See the [gesture settings](web-ahuyama/README.md#gestures).

### Mouse controls

In **Keymap**, choose a key or knob action, open **Mouse** and save the assignment. This build also accepts mouse actions on gestures. The **Mouse** tab is disabled for assignments against older firmware that does not advertise `mouseV2`.

- Movement sends one relative step per press, knob event or gesture. **Slow pointer**, **Normal pointer** and **Fast pointer** set the step for subsequent movement to 4, 15 and 48 HID units respectively. The selection applies across layers until changed. It resets to normal on startup, Bluetooth reconnect or entering or leaving control tests. Host acceleration and scaling affect screen distance.
- Hold a physical button mapping to drag. Releasing it ends that hold even if the layer changed. Knobs and gestures click once and preserve other held buttons. Wheel actions send a single tick on the selected axis.
- Normal Bluetooth report mode uses the existing five-byte report ID 1. Five button bits and three padding bits precede signed X, Y, wheel and [AC Pan](https://www.usb.org/sites/default/files/hut1_5.pdf#page=133) bytes. [Boot mouse mode](https://www.usb.org/sites/default/files/documents/hid1_11.pdf#page=71) sends three bytes with only three buttons and X/Y. The host or application may remap or ignore side buttons or horizontal scrolling.
- Some hosts cache the old report map. If scrolling sideways or buttons 4 and 5 are missing after upgrading, first reconnect and check the host's device information. Refreshing a cached descriptor may require pairing again. The upgrade does not clear Bluetooth bonds.

The host suite checks the descriptor, wire bytes, movement levels, wheel signs, simultaneous buttons and queue pressure offline. For physical verification on each target OS, use a horizontally scrollable view, test both knobs and a key in each direction, check held-button drags, then reconnect and check the default speed and saved assignments.

### Lighting

In **Keymap**, open **Lights** to assign shortcuts to keys, knobs or gestures. The deck advertises `lightingShortcuts` in health when its queues are ready. These actions are local and send no HID input.

| Action | ID | Behavior |
| --- | ---: | --- |
| Toggle lights | 420 | Turn off or restore the previous effect, including after reboot |
| Next or previous effect | 421–422 | Cycle through the eleven public effects, skipping Off and legacy Mapped keys |
| Brightness up or down | 423–424 | Adjust the current effect by five percentage points within 0–100% |
| Effect faster or slower | 425–426 | Change the delay by 13 ticks within 1–255 on animated effects |

Changes appear on the next LED refresh. Wait 600 ms after the last adjustment before disconnecting power so the deck can save the updated effects together. Unchanged settings skip the write. A newer menu or browser lighting change takes precedence. The input queue holds 32 actions and favors the latest input when full. Off stores the previous effect in its unused hue byte as `0xf0 | mode` to retain the profile format. Older profiles without a valid tag default to Rainbow when toggled on.

Adjust brightness on **Home**, open **Lighting** for all effect settings, or select a lighting mode and brightness in the on-device menu. Every mode remembers its settings, including brightness. When migrating from v1, Rainbow and Progressive use the old brightness multiplied by HSV value, rounded to a percent. Other modes inherit the previous brightness. Legacy Pulsating becomes a two-beat response. Speed ranges from 0% (slowest) to 100% (fastest). The existing API delay code is 255 at the slowest end and 1 at the fastest. Layer palettes and individual key colors stay in **Keymap**.

| Mode | Number | Behavior |
| --- | ---: | --- |
| Off | 0 | Clear the key LEDs |
| Pulsating | 1 | Two diminishing beats on the pressed key |
| Progressive | 2 | Cycle all key colors together |
| Rainbow | 3 | Crossfade three moving groups of keys |
| Solid color | 4 | Use one color on all keys |
| Mapped keys | 5 | Legacy mode for one color on assigned keys |
| Key colors | 8 | Use the layer's individual colors |
| Layer color | 9 | Light assigned keys with the current layer color |
| Reactive | 10 | One fading highlight per key press |
| Ripple | 11 | Expand from the pressed key across the 4 × 4 grid |
| Breathing | 12 | Ease all keys in and out together |
| Wave | 13 | Move a continuous diagonal rainbow across the grid |
| Heatmap | 14 | Cool each key over time and warm it on a tap |

The driver consumes key-down edges once per refresh. It retains recent heat levels only in RAM and clears animation state on effect change. A tap during **Test controls** still produces lighting without sending a shortcut. Repeated taps on a single key in one frame coalesce. Changing speed adjusts the phase or decay over time instead of inserting an off interval. Solid colors interpolate across four frames.

The editor previews at most once per 85 ms with only one lighting request in flight. It saves automatically after a 450 ms pause. The retry button appears on a failed save. Authenticated POST requests to `/api/led/preview` update only RAM and expire after 2.5 seconds. GET `/api/led` returns the saved settings and an `effects` array. POST `/api/led` loads the selected effect, applies the supplied fields and saves it in the profile. A repeat save leaves the undo slot intact. The v2 value field is fixed at 100. Slot numbers 6 and 7 stay reserved.

The original ESP32 RMT blocks 0 through 6 hold the entire keyboard frame. Channel 7 drives notification LEDs. The USB fixture reads the encoded keyboard symbols from the transmit buffer with `DD FRAME`. It cannot measure the physical LEDs.

### Bench smoke test

A single Wi-Fi task handles startup and reconnection. Joining the router and waiting for an IPv4 address each have a 15-second deadline. Failed attempts retry after 1, 2, 4, 8 and 16 seconds. After six consecutive startup failures the deck enters setup mode. If there is a saved network and no connected setup client at the next 60-second check, it returns to station mode and tries again. With no saved network it stays in setup mode. Once a lease has been acquired, later outages retry in station mode with a maximum 16-second delay. The radio never needs simultaneous setup and station interfaces. Retry state is volatile.

With pyserial installed, run `python3 tests/wifi.py --port PORT` on a provisioned bench deck with the matching private fixture firmware. This runs the two failure cases below and checks HTTP after each automatic recovery. Do not use an active setup client during the idle fallback test. Observe the USB markers at 115200 baud. All four commands are excluded from the everyday image.

| Command | Expected result |
| --- | --- |
| DD NOIP | Reboot and ignore the first address notification. Expect DROPPED, TIMEOUT, a new START and a station address without another reset. |
| DD REJECT | Reboot and simulate six failed driver calls. Expect AP, RESUME and a successful station address after the idle window. |
| DD AP | Simulate first use. The setup hotspot should persist until provisioning or reset. |
| DD LINK | Drop the established link. Expect a station address without a reboot or setup hotspot. |

On each recovery, confirm that the editor responds and existing settings match. Connection events log numeric codes and timing markers. Do not store raw serial data or session cookies in test reports.

On a single USB-connected development deck with the matching fixture image, install pyserial and run `python3 tests/board.py --port PORT --ip ADDRESS` with its actual serial port and local IP. The fixture listens for 15 minutes from boot. This verifies 68 full report buffers on 32 inputs plus a held-key chord, isolated from BLE. It temporarily sets the OLED timeout to four seconds in RAM. Reboot afterward. For the owner image, the serial fixture commands must be absent. The private Windows hardware suite also checks the BLE Raw Input collection with an isolated foreground receiver.
